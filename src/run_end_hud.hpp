#pragma once
#include "result_trace.hpp"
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
inline const char* ReleaseRefusal(bool firstHub, bool retiring, Id ticket, Id sequence, ReturnKey owned,
                                  Handle partner, Handle local, const encounter_outcome::Journal& journal) {
    if (!firstHub) return "not first carried release";
    if (retiring) return "already retiring";
    if (!ticket || ticket != owned.ticket) return "release ticket changed";
    if (sequence && sequence != owned.start) return "release sequence changed";
    return journal.ReturnRefusal(owned, partner.slot, partner.generation, local.slot, local.generation);
}
inline ReturnKey FirstRelease(bool firstHub, bool retiring, Id ticket, Id sequence, ReturnKey owned,
                              Handle partner, Handle local, const encounter_outcome::Journal& journal,
                              const char** refusal = nullptr) {
    const auto reason = ReleaseRefusal(firstHub, retiring, ticket, sequence, owned, partner, local, journal);
    if (refusal) *refusal = reason;
    return reason ? ReturnKey{} : owned;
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
    Id token{}, state{}, page{}, focus{};
    int command{-1}, focusRead{}, pageRead{};
    HudLife hud{};
    int pending{-1}, card{-1}, animation{-1}, info{-1}, allow{-1}, run{-1};
    bool operator==(const PostState&) const = default;
};
inline interaction_history::History<Decision, int> decisions;
inline interaction_history::History<PostState, int> posts;
inline std::atomic<Id> scored{}, observing{}, attempt{}, start{}, firstStatistics{};
// Observation is independent of the single-use cleanup permission. Retain
// the score identity even if the short-lived destructor marker was lost.
inline std::atomic<Id> tracked{}, scoreAt{}, firstHubAt{}, closedThrough{}, refused{}, released{};
inline std::atomic<const char*> firstRefusal{""};
struct Transition {
    Id token{}, ticket{}, sequence{}, active{}, marker{};
    Scene raw{}, published{};
    bool operator==(const Transition&) const = default;
};
inline interaction_history::History<Transition, int> scenes;
inline bool (*readStack)(Handle&){};
inline HudLife Snapshot() {
    HudLife h{Root()};
    if (readStack) readStack(h.stack);
    return h;
}
inline void Record(Id token, const char* action, int seat = -1, Id caller = 0,
                   HudLife before = {}, HudLife after = {}) {
    if (token) result_trace::Result(action, {token, Id(seat), caller, before.root.generation, after.root.generation,
                                             before.stack.generation, after.stack.generation});
    if (token) decisions.Observe(GetTickCount64(), {token, caller, action, seat, before, after}, 0);
}
inline void Refuse(Id token, const char* reason) {
    Id none{};
    if (!token || token != tracked.load() || !refused.compare_exchange_strong(none, token)) return;
    firstRefusal = reason;
    result_trace::Decision(reason, {token, attempt.load(), start.load(), scoreAt.load(), firstHubAt.load()});
    Record(token, reason);
}
inline void End(const char* why = "ended") {
    guard.Cancel();
    const auto token = tracked.exchange(0);
    if (token) {
        closedThrough = token;
        result_trace::Decision(why, {token, scoreAt.load(), firstHubAt.load(), scored.load()});
    }
    observing = 0;
    scored = 0;
}
inline void Event(encounter_outcome::Event event, Id token, Id ticket = 0, Id sequence = 0, Id sampledAt = 0) {
    using E = encounter_outcome::Event;
    if (event == E::Score && token && token > closedThrough.load() && token != tracked.load()) {
        End("new score");
        refused = released = firstHubAt = 0;
        firstRefusal = "";
        attempt = ticket;
        start = sequence;
        scoreAt = sampledAt ? sampledAt : GetTickCount64();
        scored = token;
        tracked = token;
        result_trace::Decision("score", {token, ticket, sequence, scoreAt.load()});
    }
    const auto current = tracked.load();
    if (!current || (token && token != current)) return;
    if (event == E::Statistics && firstStatistics.exchange(current) != current)
        Record(current, "first Statistics");
    if (event == E::PostFlow || event == E::RunFailed || event == E::ObjectiveFailed ||
        event == E::FailedBanner || event == E::Abandoned) {
        Record(current, event == E::PostFlow ? "post complete" : "failed or abandoned");
        const auto reason = encounter_outcome::Names[static_cast<unsigned>(event)];
        if (released.load() != current) Refuse(current, reason);
        End(reason);
    }
}
inline void Score(encounter_outcome::Journal& journal, ReturnKey key, const encounter_outcome::Sample& sample) {
    if (!journal.SubmitScore(key, sample)) {
        result_trace::Decision("unverified score", {key.token, key.ticket, key.start, sample.liveSequence,
            sample.tick, sample.player.generation, sample.partner.generation});
        return;
    }
    Event(encounter_outcome::Event::Score, key.token, key.ticket, key.start, sample.tick);
}
inline void SceneChanged(Scene raw, Id ticket, Id sequence, Id token, Scene published, bool confirmed = true) {
    const auto current = tracked.load();
    if (!current) return;
    const auto now = GetTickCount64();
    const Transition next{current, ticket, sequence, token, scored.load(), raw, published};
    if (scenes.Observe(now, next, 0))
        result_trace::Result("scene", {current, ticket, sequence, token, next.marker, Id(raw), Id(published)});
    if (!confirmed) return;
    const char* why = nullptr;
    if (raw == Scene::Menu && published != Scene::Loading) why = "menu exit";
    else if (token && token != current) why = "encounter replaced";
    else if (attempt.load() && ticket != attempt.load()) why = "ticket changed";
    else if (sequence && start.load() && sequence != start.load()) why = "sequence changed";
    else if (observing.load() && raw != Scene::Hub) why = "left results hub";
    if (why) {
        Refuse(current, why);
        End(why);
    }
}
inline void SceneChanged(Scene scene, Id ticket, Id sequence, Id token) {
    SceneChanged(scene, ticket, sequence, token, scene);
}
inline void FirstHub(Id now, Id ticket, Id sequence, Id token, Handle copy, Handle local) {
    const auto current = tracked.load();
    Id none{};
    if (!current || !firstHubAt.compare_exchange_strong(none, now)) return;
    observing = current;
    result_trace::Decision("first hub", {current, ticket, sequence, token, scored.load(), copy.generation,
                                         local.generation, scoreAt.load(), now});
}
// This is the only recovery point. Even a missing marker cannot substitute
// for an exact, still-open score, the first recorded hub and two live seats.
inline ReturnKey Release(bool carried, bool retiring, Id ticket, Id sequence, ReturnKey owned,
                         Handle partner, Handle local, const encounter_outcome::Journal& journal) {
    const auto current = tracked.load();
    Id none{};
    if (!current || refused.load() == current || !released.compare_exchange_strong(none, current)) return {};
    // A suspended producer may no longer expose Active(). This is only a
    // candidate key. The journal must still prove the exact latest return.
    if (!owned.token && ticket && ticket == attempt.load() && sequence && sequence == start.load())
        owned.token = current;
    const char* why{};
    const auto key = FirstRelease(carried, retiring, ticket, sequence, owned, partner, local, journal, &why);
    if (!why && ((attempt.load() && attempt.load() != ticket) || (start.load() && start.load() != owned.start)))
        why = "score identity changed";
    if (!why && current != key.token) why = "different tracked score";
    if (!why && (observing.load() != current || !firstHubAt.load())) why = "missing first hub";
    auto marker = scored.load();
    if (!why && marker && marker != current) why = "different score marker";
    if (!why && !marker) {
        if (ticket != attempt.load() || !sequence || sequence != start.load() ||
            !scored.compare_exchange_strong(marker, current)) why = "unverified recovery";
        else result_trace::Decision("score recovered", {current, ticket, sequence, partner.generation, local.generation});
    }
    if (why) { Refuse(current, why); return {}; }
    if (tracked.load() != current || closedThrough.load() >= current) {
        auto expected = current;
        scored.compare_exchange_strong(expected, 0);
        return {};
    }
    return key;
}
inline void Arm(Witness w, const View& v) {
    if (!w.key.token || scored.load() != w.key.token || tracked.load() != w.key.token) {
        Refuse(w.key.token, "lost score before arm"); return;
    }
    attempt = w.key.ticket;
    start = w.key.start;
    observing = w.key.token;
    const bool armed = guard.Arm(w, v, encounter_outcome::journal);
    if (scored.load() != w.key.token || tracked.load() != w.key.token) guard.Cancel();
    if (!armed) Refuse(w.key.token, !v.hub ? "hub view unavailable" :
        v.ticket != w.key.ticket ? "arm ticket changed" : v.second != w.partner ? "arm partner changed" :
        v.local != w.local ? "arm local changed" : "guard refused removal");
    Record(w.key.token, armed ? "removal armed" : "removal unverified", 1, 0, Snapshot());
}
inline void Post(Id now, const PostState& p) {
    if (observing.load() == p.token && posts.Observe(now, p, 0))
        result_trace::Result("page", {p.token, p.state, p.page, p.focus, Id(p.command+1), Id(p.run+1),
            Id(p.allow+1), Id(p.card+1), Id(p.animation+1), Id(p.info+1), Id(p.pending+1),
            Id(p.focusRead + 2*p.pageRead)});
}

inline void Write(std::ostream& out) {
    out << ",\"runEndReturn\":{\"token\":" << tracked.load() << ",\"scoreAt\":" << scoreAt.load()
        << ",\"firstHub\":" << firstHubAt.load() << ",\"ticket\":" << attempt.load() << ",\"sequence\":" << start.load()
        << ",\"refusedToken\":" << refused.load() << ",\"firstRefusal\":\"" << firstRefusal.load()
        << "\",\"scenes\":";
    scenes.Write(out, [](auto& o, const Transition& s, int) {
        o << ",\"token\":" << s.token << ",\"ticket\":" << s.ticket << ",\"sequence\":" << s.sequence
          << ",\"active\":" << s.active << ",\"marker\":" << s.marker << ",\"raw\":" << unsigned(s.raw)
          << ",\"published\":" << unsigned(s.published);
    });
    out << '}';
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
          << ",\"pageRead\":" << p.pageRead << ",\"focusRead\":" << p.focusRead
          << ",\"focus\":" << p.focus << ",\"continueActive\":" << p.command
          << ",\"pending\":" << p.pending << ",\"waitingCard\":" << p.card << ",\"waitingAnimation\":" << p.animation
          << ",\"waitingInfo\":" << p.info << ",\"allowContinue\":" << p.allow << ",\"runFocused\":" << p.run;
    });
}
}
}
