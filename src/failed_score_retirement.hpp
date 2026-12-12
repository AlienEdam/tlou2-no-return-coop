#pragma once
#include "failed_board.hpp"
#include "interaction_history.hpp"
#include "lib/join-run/native_memory.hpp"

namespace standalone::failed_board::retirement {
namespace mem = native_join::native;
using Handle = mem::Handle;

// parents[0] is the score stack. Higher entries are its process ancestors.
struct Watch {
    Id token{};
    Handle page{}, partner{};
    std::array<Handle, 12> parents{};

    int Match(Handle target) const {
        if (!target.slot || !target.generation) return 0;
        if (target == page) return -1;
        if (target == partner) return -2;
        for (size_t i = 0; i < parents.size(); ++i)
            if (target == parents[i]) return static_cast<int>(i + 1);
        return 0;
    }
};

inline std::mutex watchMutex;
inline Watch current;
inline std::atomic<unsigned> missedWatches{};
inline Handle Identity(Id body) {
    Handle h{};
    if (body && mem::Read(body + 0x80, h.slot) && mem::Read(body + 0x94, h.generation)
        && mem::Resolve(h) == body) return h;
    return {};
}

inline void Arm(Id token, const Incarnation& score) {
    Watch watch{};
    watch.token = token;
    watch.page = {score.topSlot, score.topGeneration, 0};
    watch.partner = mem::Seat(1);
    watch.parents[0] = {score.slot, score.generation, 0};
    for (size_t i = 1; i < watch.parents.size(); ++i) {
        Id parent{}, body{};
        if (!mem::Read(watch.parents[i-1].slot + 0x28, parent) || !parent
            || !mem::Read(parent + 8, body)) break;
        const auto h = Identity(body);
        if (!h.slot || h.slot != parent) break;
        watch.parents[i] = h;
    }
    std::unique_lock lock(watchMutex, std::try_to_lock);
    if (lock) current = watch;
    else ++missedWatches;
}

inline Watch Snapshot(Id token) {
    std::unique_lock lock(watchMutex, std::try_to_lock);
    if (!lock) { ++missedWatches; return {}; }
    return current.token == token ? current : Watch{};
}

// Distinguish an unreadable slot from a retired or recycled generation.
inline int Live(Handle h) {
    Id body{};
    unsigned generation{};
    std::uint8_t flags{};
    if (!h.slot || !mem::Read(h.slot + 8, body)) return -1;
    if (!body) return 0;
    if (!mem::Read(body + 0x94, generation)) return -1;
    if (generation != h.generation) return 0;
    if (!mem::Read(body + 0xc, flags)) return -1;
    return (flags & 1) ? 0 : 1;
}

struct Call {
    Id token{};
    Handle target{}, stack{};
    int match{}, before{}, after{};
    std::array<unsigned, 8> retailFrames{};
    bool operator==(const Call&) const = default;
};

inline interaction_history::History<Call, int> calls;
inline void (__fastcall* originalKillTree)(Id){};

inline void __fastcall KillTree(Id body) {
    const auto token = lifetime.Active();
    if (!token || !interaction_history::enabled.load(std::memory_order_relaxed)) {
        originalKillTree(body);
        return;
    }
    const auto incoming = GetLastError();
    const auto w = Snapshot(token);
    if (!w.token) {
        SetLastError(incoming);
        originalKillTree(body);
        return;
    }
    Call row{};
    row.token = token;
    row.target = Identity(body);
    row.stack = w.parents[0];
    row.match = w.Match(row.target);
    row.before = Live(row.stack);
    SetLastError(incoming);
    originalKillTree(body);
    const auto result = GetLastError();
    row.after = Live(row.stack);
    if (row.match || (row.before == 1 && row.after == 0)) {
        void* frames[24]{};
        const auto count = CaptureStackBackTrace(0, 24, frames, nullptr);
        size_t n = 0;
        for (unsigned i = 0; i < count && n < row.retailFrames.size(); ++i) {
            const auto pc = reinterpret_cast<Id>(frames[i]);
            if (pc >= mem::game && pc - mem::game < 0x2a8bc2c)
                row.retailFrames[n++] = static_cast<unsigned>(pc - mem::game);
        }
        calls.Observe(GetTickCount64(), row, 0);
    }
    SetLastError(result);
}

struct Missing {
    Id token{};
    Handle stack{};
    int live{};
    bool operator==(const Missing&) const = default;
};
inline interaction_history::History<Missing, int> missing;
inline void MissingStack(Id token, Id now) {
    const auto w = Snapshot(token);
    if (w.token) missing.Observe(now, {token, w.parents[0], Live(w.parents[0])}, 0);
}
inline void Write(std::ostream& out) {
    out << ",\"scoreRetirementWatchMisses\":" << missedWatches.load() << ",\"scoreTreeRetirements\":";
    calls.Write(out, [](auto& o, const Call& c, int) {
        o << ",\"token\":" << c.token << ",\"targetSlot\":" << c.target.slot
          << ",\"targetGeneration\":" << c.target.generation << ",\"stackSlot\":" << c.stack.slot
          << ",\"stackGeneration\":" << c.stack.generation << ",\"relationship\":" << c.match
          << ",\"stackLiveBefore\":" << c.before << ",\"stackLiveAfter\":" << c.after << ",\"retailFrames\":[";
        for (size_t i = 0; i < c.retailFrames.size() && c.retailFrames[i]; ++i) {
            if (i) o << ',';
            o << c.retailFrames[i];
        }
        o << ']';
    });
    out << ",\"missingScoreStackLife\":";
    missing.Write(out, [](auto& o, const Missing& m, int) {
        o << ",\"token\":" << m.token << ",\"stackSlot\":" << m.stack.slot
          << ",\"stackGeneration\":" << m.stack.generation << ",\"live\":" << m.live;
    });
}
}
