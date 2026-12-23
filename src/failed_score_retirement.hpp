#pragma once
#include "failed_board.hpp"
#include "partner_hud.hpp"
#include "retail_pins.hpp"
#include <intrin.h>
#include "interaction_history.hpp"
#include "run_end_hud.hpp"
#include "lib/join-run/native_memory.hpp"

namespace standalone::failed_board::retirement {
namespace mem = native_join::native;
using Handle = mem::Handle;

// parents[0] is the score stack. Higher entries are its process ancestors.
struct Watch {
    Id token{};
    Handle page{}, partner{}, local{};
    Id partnerBody{};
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
inline Watch current, retiringPartner;
inline std::atomic<Id> visibleScoreToken{}, retiringBody{};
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
    watch.local = mem::Seat(0);
    watch.partner = mem::Seat(1);
    watch.partnerBody = mem::Resolve(watch.partner);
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
    if (lock) {
        current = watch;
        visibleScoreToken.store(token);
    }
    else ++missedWatches;
}

inline Watch Snapshot(Id token, Id killing = 0) {
    std::unique_lock lock(watchMutex, std::try_to_lock);
    if (!lock) { ++missedWatches; return {}; }
    if (current.token != token) return {};
    if (killing && current.partnerBody == killing && current.partner.slot &&
        visibleScoreToken.load() == token && Identity(killing) == current.partner) {
        retiringPartner = current;
        retiringBody.store(killing);
    }
    return current;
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

// The stock deleting destructor calls the player destructor synchronously. Its HUD
// component tears down the process-global HUD, even for the second playable.
// KillTree clears the generation before the dead-list destructor. Carry the
// identity observed while it was live into exactly that body's destructor.
inline Watch TakeRetirement(Id player) {
    if (!player || retiringBody.load() != player) return {};
    std::unique_lock lock(watchMutex, std::try_to_lock);
    if (!retiringBody.compare_exchange_strong(player, 0)) return {};
    if (!lock) { ++missedWatches; return {}; }
    return retiringPartner;
}
inline thread_local Watch destroyingPartner{};
inline thread_local run_end::Witness destroyingReturn{};
inline thread_local Id destroyingBody{};
inline thread_local int dyingSeat{-1};
inline Id (__fastcall* originalPlayerDestroy)(Id){};
inline void (__fastcall* originalHudCleanup)(){};
inline std::atomic<unsigned> preservedPartnerHud{};

inline Id __fastcall DestroyPlayer(Id player) {
    const auto token = run_end::scored.load();
    if (!token && !destroyingBody && !destroyingPartner.token && retiringBody.load() != player &&
        !run_end::guard.Targets(player)) return originalPlayerDestroy(player);
    const auto incoming = GetLastError();
    const auto previous = destroyingPartner;
    const auto previousReturn = destroyingReturn;
    const auto previousBody = destroyingBody;
    const auto previousSeat = dyingSeat;
    destroyingPartner = TakeRetirement(player);
    destroyingReturn = run_end::guard.TakeRetirement(player);
    destroyingBody = player;
    unsigned index{};
    dyingSeat = token && player && mem::Read(player + 0x5528, index) && index <= 1 ? static_cast<int>(index) : -1;
    const auto before = token ? run_end::Snapshot() : run_end::HudLife{};
    SetLastError(incoming);
    const auto result = originalPlayerDestroy(player);
    const auto outgoing = GetLastError();
    if (token) run_end::Record(token, destroyingReturn.body ? "witnessed destructor" : "other destructor",
        dyingSeat, 0, before, run_end::Snapshot());
    destroyingBody = previousBody;
    dyingSeat = previousSeat;
    destroyingReturn = previousReturn;
    destroyingPartner = previous;
    SetLastError(outgoing);
    return result;
}

inline bool PartnerScoreHud(const Watch& w, Id player, Handle local, Handle root, bool witnessed = false) {
    if (!player || player != w.partnerBody || !w.partner.slot || w.partner == local ||
        w.local != local || !local.slot || !root.slot || root != w.parents[1]) return false;
    // The dead list may already have made Resolve(partner) unavailable.
    if (!DyingPartner(w.partner, player, witnessed)) return false;
    return Live(local) == 1 && Live(root) == 1 && Live(w.parents[0]) == 1 && Live(w.page) == 1;
}

template<class ReadView> inline void DispatchHud(Id caller, ReadView currentView) {
    if (destroyingPartner.token && caller == mem::game + standalone::retail::destroyHudReturn) {
        const auto error = GetLastError();
        const auto token = lifetime.Active();
        Handle root{};
        const bool readRoot = mem::Read(mem::game + standalone::retail::sharedHudHandle, root);
        root.reserved = 0; // Stock resolves the slot and generation only.
        const bool keep = token && destroyingPartner.token == token && visibleScoreToken.load() == token &&
            readRoot && PartnerScoreHud(destroyingPartner, destroyingPartner.partnerBody, mem::Seat(0), root, true) &&
            lifetime.Active() == token && visibleScoreToken.load() == token;
        SetLastError(error);
        if (keep) { ++preservedPartnerHud; return; }
    }
    const auto observed = run_end::scored.load();
    if (!observed) { partner_hud::Cleanup(caller,originalHudCleanup); return; }
    const auto saved = GetLastError();
    const auto before = run_end::Snapshot();
    const bool keep = destroyingReturn.key.token == observed && dyingSeat == 1 &&
        caller == mem::game + standalone::retail::destroyHudReturn && run_end::guard.Preserve(
            destroyingReturn, destroyingBody, caller, currentView(), encounter_outcome::journal);
    SetLastError(saved);
    if (!keep) partner_hud::Cleanup(caller,originalHudCleanup);
    const auto result = GetLastError();
    run_end::Record(observed, keep ? "preserved" : "forwarded", dyingSeat,
        caller >= mem::game ? caller - mem::game : caller, before, run_end::Snapshot());
    SetLastError(result);
}
inline void __fastcall CleanupHud() {
    DispatchHud(reinterpret_cast<Id>(_ReturnAddress()), run_end::Current);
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

template<class ReadView> inline void RetireTree(Id body, ReadView currentView) {
    if (run_end::guard.Targets(body)) {
        const auto saved = GetLastError();
        const auto observed = run_end::observing.load();
        const auto witnessed = run_end::guard.Kill(body, currentView(), encounter_outcome::journal);
        run_end::Record(observed, witnessed ? "tree witnessed" : "tree unverified", 1, 0, run_end::Snapshot());
        SetLastError(saved);
    }
    const auto token = lifetime.Active();
    if (!token) {
        originalKillTree(body);
        return;
    }
    const auto incoming = GetLastError();
    const auto w = Snapshot(token, body);
    if (!w.token) {
        SetLastError(incoming);
        originalKillTree(body);
        return;
    }
    if (!interaction_history::enabled.load(std::memory_order_relaxed)) {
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
inline void __fastcall KillTree(Id body) {
    RetireTree(body, run_end::Current);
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
    run_end::Write(out);
    out << ",\"preservedPartnerScoreHud\":" << preservedPartnerHud.load();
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
