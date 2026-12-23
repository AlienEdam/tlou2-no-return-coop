#pragma once
#include "encounter_outcome.hpp"
#include "failed_board.hpp"
#include "interaction_history.hpp"
#include "lib/join-run/native_memory.hpp"
#include "lib/join-run/shared.hpp"
#include "retail_pins.hpp"

namespace standalone::failed_board::retirement {
namespace mem = native_join::native;
using Handle = mem::Handle;

// KillTree may clear a dead body's generation before the deleting destructor.
inline bool DyingPartner(Handle partner, Id player, bool witnessed) {
    Handle dying{};
    if (!mem::Read(player + 0x80, dying.slot) || dying.slot != partner.slot ||
        !mem::Read(player + 0x94, dying.generation)) return false;
    if (dying.generation == partner.generation) return true;
    std::uint8_t flags{};
    Id occupant{};
    return witnessed && !dying.generation && mem::Read(player + 0xc, flags) && (flags & 1) &&
        mem::Read(dying.slot + 8, occupant) && (!occupant || occupant == player);
}

namespace run_end {
using encounter_outcome::ReturnKey;
using native_join::Scene;
inline Id ResultsTicket(const native_join::Flow& flow) {
    return flow.Paired() && flow.State() == native_join::Stage::Joined ?
        flow.Attempt() : flow.OfflineResultsAttempt();
}
inline ReturnKey FirstRelease(bool firstHub, bool retiring, Id ticket, Id sequence, ReturnKey owned,
                              Handle partner, Handle local, const encounter_outcome::Journal& journal) {
    if (!firstHub || retiring || ticket != owned.ticket || (sequence && sequence != owned.start) ||
        !journal.ScoredReturn(owned, partner.slot, partner.generation, local.slot, local.generation)) return {};
    return owned;
}

struct Witness {
    ReturnKey key{};
    Id body{};
    Handle partner{}, local{}, root{};
};
struct View {
    Id ticket{};
    Handle local{}, second{}, root{};
    bool hub{};
};
inline Handle Root() {
    Handle h{};
    if (!mem::game || !mem::Read(mem::game + standalone::retail::sharedHudHandle, h)) return {};
    h.reserved = 0;
    return mem::Resolve(h) ? h : Handle{};
}
inline View Current() {
    View v{};
    if (mem::CurrentScene() != Scene::Hub || !mem::Read(mem::game + 0x41227c0, v.second)) return {};
    v.second.reserved = 0;
    v.local = mem::Seat(0);
    v.root = Root();
    std::unique_lock lock(native_join::shared.mutex, std::try_to_lock);
    if (!lock) return {};
    v.ticket = ResultsTicket(native_join::shared.flow);
    v.hub = true;
    return v;
}
inline bool SameReturn(const Witness& w, const View& v, const encounter_outcome::Journal& journal) {
    return v.hub && v.ticket == w.key.ticket && v.local == w.local && mem::Resolve(v.local) &&
        (!v.second.slot || v.second == w.partner) && !lifetime.Active() &&
        journal.ScoredReturn(w.key, w.partner.slot, w.partner.generation, w.local.slot, w.local.generation);
}

// Only this one removal owns permission. Losing a race must never defer that
// permission to a subsequent kill, destructor or cleanup on a reused slot.
class Guard {
    Witness watch_{};
    std::atomic<Id> target_{}, permit_{};
    Id last_{};
public:
    std::mutex mutex;
    std::atomic<unsigned> missed{};
    bool Targets(Id body) const { return body && target_.load() == body; }
    void Cancel() { permit_ = 0; target_ = 0; }
    void CheckSeats(Handle local, Handle second) {
        if (!permit_.load()) return;
        std::unique_lock lock(mutex, std::try_to_lock);
        if (!lock) { ++missed; Cancel(); return; }
        if (local != watch_.local || (second.slot && second != watch_.partner)) Cancel();
    }

    bool Arm(Witness w, const View& v, const encounter_outcome::Journal& journal) {
        std::unique_lock lock(mutex, std::try_to_lock);
        if (!lock) { ++missed; Cancel(); return false; }
        if (!w.key.token || w.key.token <= last_) return false;
        Cancel();
        last_ = w.key.token;
        if (!w.body || v.second != w.partner || mem::Resolve(w.partner) != w.body ||
            !SameReturn(w, v, journal)) return false;
        w.root = {};
        watch_ = w;
        permit_ = w.key.token;
        target_ = w.body;
        return true;
    }
    bool Kill(Id body, const View& v, const encounter_outcome::Journal& journal) {
        if (!Targets(body)) return false;
        std::unique_lock lock(mutex, std::try_to_lock);
        if (!lock) { ++missed; Cancel(); return false; }
        const auto& w = watch_;
        if (body != w.body || permit_.load() != w.key.token || w.root.slot ||
            mem::Resolve(w.partner) != body || !DyingPartner(w.partner, body, false) ||
            !mem::Resolve(v.root) || v.root.slot == w.partner.slot || v.root.slot == w.local.slot ||
            !SameReturn(w, v, journal)) {
            Cancel();
            return false;
        }
        watch_.root = v.root;
        return true;
    }
    Witness TakeRetirement(Id body) {
        if (!Targets(body)) return {};
        std::unique_lock lock(mutex, std::try_to_lock);
        if (!lock) { ++missed; Cancel(); return {}; }
        if (watch_.body != body || !target_.compare_exchange_strong(body, 0)) return {};
        if (!watch_.root.slot || permit_.load() != watch_.key.token) { Cancel(); return {}; }
        return watch_;
    }
    bool Preserve(const Witness& w, Id player, Id caller, const View& v, const encounter_outcome::Journal& journal) {
        if (!w.key.token || !player || player != w.body || caller != mem::game + standalone::retail::destroyHudReturn)
            return false;
        Id token = w.key.token;
        Id occupant{};
        std::unique_lock lock(mutex, std::try_to_lock);
        if (!lock) { ++missed; permit_.compare_exchange_strong(token, 0); return false; }
        // A cleared generation is safe only for this previously witnessed dying
        // body. Also reject a replacement occupying a still-numbered slot.
        const bool keep = !target_.load() && watch_.key == w.key && watch_.body == player &&
            watch_.partner == w.partner && watch_.root == w.root && watch_.local == w.local &&
            v.root == w.root && mem::Resolve(w.root) && DyingPartner(w.partner, player, true) &&
            mem::Read(w.partner.slot + 8, occupant) && (!occupant || occupant == player) &&
            SameReturn(w, v, journal);
        return permit_.compare_exchange_strong(token, 0) && keep;
    }
};
inline Guard guard;

// Keep the observation alive beyond ForgetOwned and the single-use permission.
// The old local teardown can precede the hideout by several seconds.
struct HudLife {
    Handle root{}, stack{};
    bool operator==(const HudLife&) const = default;
};
struct Decision {
    Id token{}, caller{};
    const char* action{};
    int seat{-1};
    HudLife before{}, after{};
    bool operator==(const Decision&) const = default;
};
struct PostState {
    Id token{}, state{}, page{};
    HudLife hud{};
    int pending{-1}, card{-1}, animation{-1}, info{-1}, allow{-1}, run{-1};
    bool operator==(const PostState&) const = default;
};
inline interaction_history::History<Decision, int> decisions;
inline interaction_history::History<PostState, int> posts;
inline std::atomic<Id> scored{}, observing{}, attempt{}, start{}, firstStatistics{};
inline bool (*readStack)(Handle&){};
inline HudLife Snapshot() {
    HudLife h{Root()};
    if (readStack) readStack(h.stack);
    return h;
}
inline void Record(Id token, const char* action, int seat = -1, Id caller = 0,
                   HudLife before = {}, HudLife after = {}) {
    if (token) decisions.Observe(GetTickCount64(), {token, caller, action, seat, before, after}, 0);
}
inline void End() {
    guard.Cancel();
    observing = 0;
    scored = 0;
}
inline void Event(encounter_outcome::Event event, Id token) {
    using E = encounter_outcome::Event;
    if (event == E::Score && token && scored.load() != token) {
        End();
        scored = token;
    }
    const auto current = scored.load();
    if (!current || (token && token != current)) return;
    if (event == E::Statistics && firstStatistics.exchange(current) != current)
        Record(current, "first Statistics");
    if (event == E::PostFlow || event == E::RunFailed || event == E::ObjectiveFailed ||
        event == E::FailedBanner || event == E::Abandoned) {
        Record(current, event == E::PostFlow ? "post complete" : "failed or abandoned");
        End();
    }
}
inline void SceneChanged(Scene scene, Id ticket, Id sequence, Id token) {
    if (!scored.load()) return;
    const auto active = observing.load();
    if (scene == Scene::Menu || (token && token != scored.load()) ||
        (active && (scene != Scene::Hub || ticket != attempt.load() || (sequence && sequence != start.load()))))
        End();
}
inline void Arm(Witness w, const View& v) {
    if (!w.key.token || scored.load() != w.key.token) return;
    attempt = w.key.ticket;
    start = w.key.start;
    observing = w.key.token;
    const bool armed = guard.Arm(w, v, encounter_outcome::journal);
    if (scored.load() != w.key.token) End();
    Record(w.key.token, armed ? "removal armed" : "removal unverified", 1, 0, Snapshot());
}

inline void Write(std::ostream& out) {
    out << ",\"runEndWatchMisses\":" << guard.missed.load() << ",\"runEndHud\":";
    decisions.Write(out, [](auto& o, const Decision& d, int) {
        o << ",\"token\":" << d.token << ",\"decision\":\"" << d.action << "\",\"caller\":" << d.caller
          << ",\"dyingSeat\":" << d.seat << ",\"rootBefore\":" << d.before.root.generation
          << ",\"rootAfter\":" << d.after.root.generation << ",\"stackBefore\":" << d.before.stack.generation
          << ",\"stackAfter\":" << d.after.stack.generation;
    });
    out << ",\"runEndPost\":";
    posts.Write(out, [](auto& o, const PostState& p, int) {
        o << ",\"token\":" << p.token << ",\"root\":" << p.hud.root.generation
          << ",\"stack\":" << p.hud.stack.generation << ",\"post\":" << p.state << ",\"page\":" << p.page
          << ",\"pending\":" << p.pending << ",\"waitingCard\":" << p.card << ",\"waitingAnimation\":" << p.animation
          << ",\"waitingInfo\":" << p.info << ",\"allowContinue\":" << p.allow << ",\"runFocused\":" << p.run;
    });
}
}
}
