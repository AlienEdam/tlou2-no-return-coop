#pragma once
#include <windows.h>
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <optional>
#include <ostream>
#include <type_traits>

namespace standalone::host_hang {
using Tick = std::uint64_t;
inline constexpr Tick StaleMs = 5000;
enum class Scope : Tick { Between, Callback, EnemyService, SignedStages, Placement, LocatorSetter, LocatorFinish, Reach, EnemyScript };
inline constexpr std::array ScopeNames{"between-callbacks", "script-callback", "enemy-service", "signed-stage-service",
                                      "partner-placement", "locator-setter", "locator-finish", "reach-check", "enemy-script"};
inline const char* Name(Scope s) { return ScopeNames[static_cast<size_t>(s)]; }

struct Marker {
    Tick encounter{}, frame{}, thread{}, entered{}, progress{}, completed{}, frameBeatAtProgress{};
    Scope scope{}, lastExited{};
    Tick exitEntered{}, exited{};
};

// The existing VM admission gate gives these publications one writer at a time, even across OS threads.
// A suspended writer always leaves a complete previous bank available. Atomic words also make a reader
// racing two publications safe. Such a reader discards the mixed copy and tries again on its next poll.
using Words = std::array<Tick, sizeof(Marker) / sizeof(Tick)>;
static_assert(sizeof(Words) == sizeof(Marker) && std::has_unique_object_representations_v<Marker>);
static_assert(std::atomic<Tick>::is_always_lock_free);
class Journal {
    std::array<std::array<std::atomic<Tick>, std::tuple_size_v<Words>>, 2> banks_{};
    std::atomic<Tick> version_{};
    std::atomic<Tick> eligibleSince_{};
    Marker writing_{};
    void Publish(Tick now) noexcept {
        writing_.progress = now;
        writing_.frameBeatAtProgress = frameBeat.load(std::memory_order_relaxed);
        const auto next = version_.load(std::memory_order_relaxed) + 1;
        const auto words = std::bit_cast<Words>(writing_);
        auto& bank = banks_[next & 1];
        std::atomic_thread_fence(std::memory_order_release);
        for (size_t i = 0; i < words.size(); ++i) bank[i].store(words[i], std::memory_order_relaxed);
        version_.store(next, std::memory_order_release);
    }
public:
    std::atomic<Tick> eligibleEncounter{}, frameBeat{}, networkBeat{}, statusBegin{}, statusEnd{};
    // The network worker owns encounter eligibility. Re-entering the same encounter waits for a new callback.
    void SetEncounter(Tick encounter, Tick now) noexcept {
        if (eligibleEncounter.load(std::memory_order_relaxed) == encounter) return;
        eligibleSince_.store(now, std::memory_order_relaxed);
        eligibleEncounter.store(encounter, std::memory_order_release);
    }
    struct Parent { Scope scope; Tick entered; };
    bool InPlacement() const noexcept { return writing_.scope == Scope::Placement; }
    void Begin(Tick encounter, Tick serial, Tick thread, Tick now) noexcept {
        if (writing_.encounter != encounter) writing_ = {};
        writing_.encounter = encounter;
        writing_.frame = serial;
        writing_.thread = thread;
        writing_.scope = Scope::Callback;
        writing_.entered = now;
        Publish(now);
    }
    Parent Enter(Scope next, Tick now) noexcept {
        const Parent parent{writing_.scope, writing_.entered};
        writing_.scope = next;
        writing_.entered = now;
        Publish(now);
        return parent;
    }
    void Leave(Parent parent, Tick now) noexcept {
        writing_.lastExited = writing_.scope;
        writing_.exitEntered = writing_.entered;
        writing_.exited = now;
        writing_.scope = parent.scope;
        writing_.entered = parent.entered;
        Publish(now);
    }
    void Complete(Tick now) noexcept {
        writing_.completed = writing_.frame;
        Leave({Scope::Between, now}, now);
    }
    std::optional<Marker> Read() const noexcept {
        const auto before = version_.load(std::memory_order_acquire);
        if (!before) return {};
        Words words{};
        const auto& bank = banks_[before & 1];
        for (size_t i = 0; i < words.size(); ++i) words[i] = bank[i].load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (version_.load(std::memory_order_relaxed) != before) return {};
        return std::bit_cast<Marker>(words);
    }
    std::optional<Marker> Stale(Tick now) const noexcept {
        const auto encounter = eligibleEncounter.load(std::memory_order_acquire);
        if (!encounter) return {};
        const auto m = Read();
        if (!m || m->encounter != encounter || m->progress < eligibleSince_.load(std::memory_order_relaxed) ||
            now < m->progress || now - m->progress < StaleMs ||
            encounter != eligibleEncounter.load(std::memory_order_acquire)) return {};
        return m;
    }
};
inline Journal journal;
inline thread_local Journal* active{};

class Callback {
    Journal* recorder_{};
public:
    explicit Callback(Tick serial, Journal& target = journal) noexcept {
        const auto encounter = target.eligibleEncounter.load(std::memory_order_acquire);
        if (!encounter || active) return;
        active = recorder_ = &target;
        target.Begin(encounter, serial, GetCurrentThreadId(), GetTickCount64());
    }
    ~Callback() {
        if (recorder_) { recorder_->Complete(GetTickCount64()); active = nullptr; }
    }
    Callback(const Callback&) = delete;
};
class Step {
    Journal* recorder_{active};
    Journal::Parent parent_{};
public:
    explicit Step(Scope scope) noexcept {
        if (recorder_) parent_ = recorder_->Enter(scope, GetTickCount64());
    }
    ~Step() { if (recorder_) recorder_->Leave(parent_, GetTickCount64()); }
    Step(const Step&) = delete;
};

// The locator wrappers catch native structured exceptions. __finally also closes the recorded scope on
// that path under /EHsc. Only the signed placement caller requests these two marks.
template<class Fn, class... Args>
inline void LocatorCall(Scope scope, Fn fn, Args... args) {
    auto* recorder = active;
    if (!recorder || !recorder->InPlacement()) { fn(args...); return; }
    const auto parent = recorder->Enter(scope, GetTickCount64());
    __try { fn(args...); }
    __finally { recorder->Leave(parent, GetTickCount64()); }
}
inline void WriteMarker(std::ostream& out, const Marker& m) {
    out << "{\"scope\":\"" << Name(m.scope) << "\",\"encounter\":" << m.encounter
        << ",\"pairingEpoch\":" << (m.encounter >> 32) << ",\"encounterSequence\":" << static_cast<std::uint32_t>(m.encounter)
        << ",\"frameSerial\":" << m.frame << ",\"threadId\":" << m.thread << ",\"enterTick\":" << m.entered
        << ",\"progressTick\":" << m.progress << ",\"lastCompletedSerial\":" << m.completed
        << ",\"lastExitedScope\":\"" << Name(m.lastExited) << "\",\"lastExitedEnterTick\":" << m.exitEntered
        << ",\"exitTick\":" << m.exited << ",\"gameFrameTickAtProgress\":" << m.frameBeatAtProgress << '}';
}
}
