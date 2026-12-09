#pragma once
// Dev27: exact encounter/spawner/occurrence matching. No native pointers, game
// calls, allocation or networking in this core. The runtime serializes access.
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace nr_appearance {
using Clock = std::uint64_t;
inline constexpr unsigned Capacity = 128;
inline constexpr Clock OfferLife = 60000;
// r8's first premature deaths put the local wave over ten seconds ahead.
// Keep yielding the existing coroutine for the exact host recipe, bounded
// below offer lifetime. Skip, conflict and context cancellation still release.
inline constexpr Clock SpawnWaitMs = 15000;
inline constexpr Clock ConfirmedSpawnWaitMs = OfferLife;
inline constexpr std::uint64_t RunnerArchetype = 0xcde3f9e01b8bb326ULL;
inline constexpr std::uint64_t StalkerArchetype = 0x09d4483e35e4fefcULL;
// r77 (user: replicate clickers and shamblers; r70 Holdout: P1 had them, P2 had no copies). FNV-1a ids of
// "infected-clicker" / "infected-shambler" / "infected-bloater"; all five infected ids sit in one table of the
// exe (0x2b6bd68-0x2b6bd88) next to runner and stalker, whose class (vtable 0x2b9e658) already pairs.
inline constexpr std::uint64_t ClickerArchetype = 0x31b3bea33bf90b83ULL;
inline constexpr std::uint64_t ShamblerArchetype = 0x4e4d676d5bb22cc8ULL;
inline constexpr std::uint64_t BloaterArchetype = 0xa39a35e992387f55ULL;
inline bool Supported(std::uint64_t archetype) {
    return archetype == RunnerArchetype || archetype == StalkerArchetype || archetype == ClickerArchetype ||
        archetype == ShamblerArchetype || archetype == 0xfc26a7e6d5c71eb0ULL /* infected-shambler-wave-manager */ || archetype == BloaterArchetype;
}
inline bool KnownInfected(std::uint64_t archetype) { return Supported(archetype); }
// r77 (r70 Holdout: 4 of 8 human copies refused every P1 animation list for a different body rig; humans had no
// appearance pairing, so each PC chose its own body). Human and Seraphite classes resolve their look through the
// same native resolver (vtable slot +0x278 = 0x509190) as the infected, so the same recipe pairs their bodies.
// A human appearance is used only to choose the body: its copy keeps the r39 enemy-book mapping and stream.
inline constexpr std::uint8_t BodyInfected = 0, BodyHuman = 1;
struct Scene {
    std::uint64_t world{}, node{}, subnode{};
    std::uint32_t seed{}, mode{};
    bool operator==(const Scene&) const = default;
    explicit operator bool() const { return world && node && subnode && seed < 1000000000u && mode <= 2; }
};
struct Context {
    std::uint64_t hostBoot{}, joinBoot{};
    std::uint32_t run{}, encounter{};
    Scene scene{};
    bool operator==(const Context&) const = default;
    explicit operator bool() const { return hostBoot && joinBoot && hostBoot != joinBoot && run && encounter && scene; }
};
struct Key {
    Context context{};
    std::uint64_t spawner{};
    std::uint16_t occurrence{};
    bool operator==(const Key&) const = default;
    explicit operator bool() const { return context && spawner && occurrence < Capacity; }
};
struct LookHeader {
    std::uint64_t look{}, base{}, seed{};
    std::uint32_t collection{}, tint{}, definition{}, definition2{};
    bool operator==(const LookHeader&) const = default;
};
static_assert(sizeof(LookHeader) == 40);
struct Geometry {
    std::uint64_t topology{}, segmentsHash{};
    std::uint32_t skeleton{}, count{};
    std::uint16_t core{};
    std::uint8_t segments{}, valid{};
    std::array<std::array<std::uint16_t, 3>, 16> layout{};
    bool operator==(const Geometry&) const = default;
};
struct Appearance {
    std::uint64_t archetype{}, actorId{};
    LookHeader look{};
    Geometry geometry{};
    std::uint8_t body{}; // r77: BodyInfected or BodyHuman
    bool operator==(const Appearance&) const = default;
};
inline bool Valid(const Geometry& g) {
    if (g.valid != 1 || !g.skeleton || !g.count || g.count > 512 || !g.core || g.core > g.count ||
        !g.segments || g.segments > 16 || !g.topology || !g.segmentsHash) return false;
    unsigned end = 0;
    for (unsigned i = 0; i < 16; ++i) {
        const auto& s = g.layout[i];
        if (i < g.segments) {
            if (!s[1] || s[2] > s[1] || s[0] < end || static_cast<unsigned>(s[0]) + s[1] > 4096) return false;
            end = static_cast<unsigned>(s[0]) + s[1];
        } else if (s != std::array<std::uint16_t, 3>{}) return false;
    }
    return g.layout[0][0] == 0 && g.layout[0][1] == g.count && g.layout[0][2] == g.core;
}
inline bool Valid(const Appearance& a, bool source) {
    const bool header = a.actorId && a.look.look && a.look.definition && (source ? a.look.base == 0 : a.look.base == a.look.look);
    // r77: a human body carries its measured rig when it fits the infected layout limits, or none.
    if (a.body == BodyHuman) return header && a.archetype && !KnownInfected(a.archetype) && (a.geometry == Geometry{} || Valid(a.geometry));
    return a.body == BodyInfected && Supported(a.archetype) && header && a.look.definition2 && Valid(a.geometry);
}
inline unsigned HeaderMismatch(const LookHeader& actual, const LookHeader& source) {
    return (actual.look != source.look ? 1u : 0u) | (actual.base != source.look ? 2u : 0u) |
        (actual.seed != source.seed ? 4u : 0u) | (actual.collection != source.collection ? 8u : 0u) |
        (actual.tint != source.tint ? 16u : 0u) | (actual.definition != source.definition ? 32u : 0u) |
        (actual.definition2 != source.definition2 ? 64u : 0u) | (source.base ? 128u : 0u);
}
enum class Outcome : std::uint8_t {
    None, Applied, ArrivedEarly, AssetsUnavailable, NativeRefused, HeaderMismatch, RigMismatch, Expired, Conflict, Unsupported
};
inline const char* Name(Outcome outcome) {
    switch (outcome) {
    case Outcome::None: return "pending";
    case Outcome::Applied: return "header_and_measured_rig_match";
    case Outcome::ArrivedEarly: return "client_spawn_before_offer";
    case Outcome::AssetsUnavailable: return "assets_or_definition_unavailable";
    case Outcome::NativeRefused: return "native_contract_refused";
    case Outcome::HeaderMismatch: return "appearance_header_mismatch";
    case Outcome::RigMismatch: return "measured_rig_mismatch";
    case Outcome::Expired: return "offer_expired";
    case Outcome::Conflict: return "conflicting_recipe";
    case Outcome::Unsupported: return "ordinary_spawn_no_supported_recipe";
    }
    return "invalid";
}
enum class Kind : std::uint8_t { Offer = 1, Result = 2, Ack = 3, Skip = 4 };
struct Message {
    Kind kind{Kind::Offer}; Key key{};
    std::uint64_t serial{};
    std::uint32_t age{};
    Outcome outcome{};
    Appearance appearance{};
};
inline constexpr std::uint32_t Magic = 0x3241454e; // NEA2, independent of the diagnostic's NEL1.
inline constexpr unsigned WireRevision = 3; // r77: + body byte (r27-r76: 2)
inline constexpr unsigned PayloadBytes = 336, MacBytes = 32, WireBytes = PayloadBytes + MacBytes;
using Payload = std::array<std::uint8_t, PayloadBytes>;
inline bool IsDatagram(std::span<const std::uint8_t> bytes) {
    return bytes.size() == WireBytes && bytes[0] == 'N' && bytes[1] == 'E' && bytes[2] == 'A' && bytes[3] == '2';
}
inline bool Valid(const Message& m) {
    if (!m.key || !m.serial || m.age >= OfferLife) return false;
    if (m.kind == Kind::Offer) return m.outcome == Outcome::None && Valid(m.appearance, true);
    if (m.kind == Kind::Ack) return m.outcome == Outcome::None && m.appearance == Appearance{};
    if (m.kind == Kind::Skip) return m.outcome == Outcome::Unsupported && m.appearance == Appearance{};
    if (m.kind != Kind::Result || m.outcome == Outcome::None || m.outcome > Outcome::Unsupported) return false;
    return m.outcome == Outcome::Applied ? Valid(m.appearance, false) : m.appearance == Appearance{};
}
inline Payload Encode(const Message& m) {
    Payload out{}; unsigned at = 0;
    auto put = [&](std::uint64_t v, unsigned n) { for (unsigned i = 0; i < n; ++i) out[at++] = static_cast<std::uint8_t>(v >> (8 * i)); };
    put(Magic, 4); put(WireRevision, 2); put(static_cast<unsigned>(m.kind), 1); put(static_cast<unsigned>(m.outcome), 1);
    const auto& c = m.key.context; const auto& s = c.scene;
    put(c.hostBoot, 8); put(c.joinBoot, 8); put(c.run, 4); put(c.encounter, 4);
    put(s.world, 8); put(s.node, 8); put(s.subnode, 8); put(s.seed, 4); put(s.mode, 4);
    put(m.key.spawner, 8); put(m.key.occurrence, 2); put(m.serial, 8); put(m.age, 4);
    const auto& a = m.appearance; const auto& h = a.look; const auto& g = a.geometry;
    put(a.archetype, 8); put(a.actorId, 8);
    put(h.look, 8); put(h.base, 8); put(h.seed, 8); put(h.collection, 4); put(h.tint, 4); put(h.definition, 4); put(h.definition2, 4);
    put(g.topology, 8); put(g.segmentsHash, 8); put(g.skeleton, 4); put(g.count, 4); put(g.core, 2); put(g.segments, 1); put(g.valid, 1);
    for (const auto& segment : g.layout) for (auto value : segment) put(value, 2);
    put(a.body, 1); // r77
    return out;
}
inline bool Decode(std::span<const std::uint8_t> in, Message& out) {
    if (in.size() != PayloadBytes) return false;
    unsigned at = 0;
    auto get = [&](unsigned n) { std::uint64_t v = 0; for (unsigned i = 0; i < n; ++i) v |= std::uint64_t(in[at++]) << (8 * i); return v; };
    if (get(4) != Magic || get(2) != WireRevision) return false;
    Message m; m.kind = static_cast<Kind>(get(1)); m.outcome = static_cast<Outcome>(get(1));
    auto& c = m.key.context; auto& s = c.scene;
    c.hostBoot = get(8); c.joinBoot = get(8); c.run = static_cast<std::uint32_t>(get(4)); c.encounter = static_cast<std::uint32_t>(get(4));
    s.world = get(8); s.node = get(8); s.subnode = get(8); s.seed = static_cast<std::uint32_t>(get(4)); s.mode = static_cast<std::uint32_t>(get(4));
    m.key.spawner = get(8); m.key.occurrence = static_cast<std::uint16_t>(get(2)); m.serial = get(8); m.age = static_cast<std::uint32_t>(get(4));
    auto& a = m.appearance; auto& h = a.look; auto& g = a.geometry;
    a.archetype = get(8); a.actorId = get(8); h.look = get(8); h.base = get(8); h.seed = get(8);
    h.collection = static_cast<std::uint32_t>(get(4)); h.tint = static_cast<std::uint32_t>(get(4));
    h.definition = static_cast<std::uint32_t>(get(4)); h.definition2 = static_cast<std::uint32_t>(get(4));
    g.topology = get(8); g.segmentsHash = get(8); g.skeleton = static_cast<std::uint32_t>(get(4)); g.count = static_cast<std::uint32_t>(get(4));
    g.core = static_cast<std::uint16_t>(get(2)); g.segments = static_cast<std::uint8_t>(get(1)); g.valid = static_cast<std::uint8_t>(get(1));
    for (auto& segment : g.layout) for (auto& value : segment) value = static_cast<std::uint16_t>(get(2));
    a.body = static_cast<std::uint8_t>(get(1));
    for (; at < in.size(); ++at) if (in[at]) return false;
    if (!Valid(m)) return false;
    out = m; return true;
}

class Matches {
public:
    struct Slot {
        Key key{}; Appearance source{}, actual{}, reported{};
        Clock captured{}, expires{}, changed{}, sent{}, waitingSince{}, gateFinished{}, offerReceived{};
        std::uint64_t receivedSerial{}, token{}, resultSerial{}, constructorAt{}, pairAt{};
        std::uint32_t guestGeneration{};
        Outcome outcome{}, reportedOutcome{};
        bool hasOffer{}, attempted{}, inFlight{}, committed{}, hostResult{}, skip{}, acknowledged{}, ackPending{}, waiting{}, gateTimedOut{}, gateExtended{}, hostExpected{};
    };
    struct Ticket { Key key{}; Appearance source{}; std::uint64_t epoch{}, token{}; explicit operator bool() const { return token != 0; } };
    struct Counters {
        std::uint64_t offers{}, applied{}, early{}, expired{}, conflicts{}, duplicate{}, rejected{}, overflow{}, invalidated{},
            acknowledgements{}, skipped{}, gateWaits{}, gateReleases{}, gateTimeouts{}, gateExtensions{}, lateOffers{};
    } counts;
private:
    Context context_{}; bool host_{};
    std::uint64_t epoch_{1}, nextToken_{}, nextSerial_{};
    unsigned count_{}, cursor_{};
    std::array<Slot, Capacity> slots_{};
    Slot retired_{};bool retiredHost_{};
    Slot* Find(const Key& key) { for (unsigned i = 0; i < count_; ++i) if (slots_[i].key == key) return &slots_[i]; return nullptr; }
    Slot* Get(const Key& key) {
        if (auto* s = Find(key)) return s;
        if (count_ == Capacity) { ++counts.overflow; return nullptr; }
        auto& s = slots_[count_++]; s = {}; s.key = key; return &s;
    }
public:
    const Context& Current() const { return context_; }
    bool Host() const { return host_; }
    std::uint64_t Epoch() const { return epoch_; }
    unsigned Size() const { return count_; }
    const Slot* At(unsigned index) const { return index < count_ ? &slots_[index] : nullptr; }
    const Slot* LastResolved(bool& host)const{
        const Slot* last{};
        for(unsigned i=0;i<count_;++i){const auto& s=slots_[i];
            if((s.committed||s.hostResult||s.gateTimedOut||(host_&&s.hasOffer))&&(!last||s.changed>=last->changed))last=&s;
        }
        host=last?host_:retiredHost_;return last?last:retired_.key?&retired_:nullptr;
    }
    void SetContext(const Context& context, bool host) {
        if (context_ == context && host_ == host) return;
        bool lastHost{};const auto* last=LastResolved(lastHost);
        if(last&&last!=&retired_){retired_=*last;retiredHost_=lastHost;}
        for (unsigned i = 0; i < count_; ++i) if (slots_[i].inFlight) ++counts.invalidated;
        context_ = context; host_ = host; ++epoch_; count_ = cursor_ = 0;
        // Tokens and packet serials are never reused across a lifetime reset.
    }
    bool Capture(const Key& key, const Appearance& source, Clock now) {
        if (!host_ || !key || key.context != context_ || !Valid(source, true)) { ++counts.rejected; return false; }
        auto* s = Get(key); if (!s) return false;
        if (s->hasOffer) {
            if (s->source != source) { s->outcome = Outcome::Conflict; ++counts.conflicts; return false; }
            ++counts.duplicate; return true;
        }
        s->source = source; s->hasOffer = true; s->captured = s->changed = now; s->expires = now + OfferLife;
        ++counts.offers; return true;
    }
    bool CaptureSkip(const Key& key, Clock now) {
        if (!host_ || !key || key.context != context_) return false;
        auto* s = Get(key); if (!s || s->hasOffer) return false;
        s->hasOffer = s->skip = true; s->captured = s->changed = now; s->expires = now + OfferLife;
        s->outcome = Outcome::Unsupported; ++counts.skipped; return true;
    }
    // Called before the VM executes c-spawn-npc. A bounded wait never reserves
    // a ticket or consumes EnemyBook's occurrence. Host skip messages release
    // unsupported classes immediately, instead of delaying every human spawn.
    bool WaitBeforeSpawn(const Key& key, Clock now,bool hostSpawnExpected=false) {
        if (host_ || !key || key.context != context_) return false;
        auto* s = Get(key); if (!s || s->attempted || s->committed || s->gateTimedOut) return false;
        if (s->hasOffer || s->outcome == Outcome::Conflict) {
            if (s->waiting) { s->waiting = false; s->gateFinished=now; ++counts.gateReleases; }
            return false;
        }
        if (!s->waiting) { s->waiting = true; s->waitingSince = now; ++counts.gateWaits; }
        s->hostExpected|=hostSpawnExpected;
        const auto budget=s->hostExpected?ConfirmedSpawnWaitMs:SpawnWaitMs;
        if(now>=s->waitingSince&&now-s->waitingSince>=SpawnWaitMs&&s->hostExpected&&!s->gateExtended){
            s->gateExtended=true;++counts.gateExtensions;
        }
        if (now < s->waitingSince || now - s->waitingSince >= budget) {
            s->waiting = false; s->gateTimedOut = true;s->changed=s->gateFinished=now;++counts.gateTimeouts;return false;
        }
        return true;
    }
    bool Receive(const Message& m, Clock now) {
        if (!Valid(m) || m.key.context != context_ || (host_ ? m.kind != Kind::Result : m.kind == Kind::Result)) { ++counts.rejected; return false; }
        if (m.kind == Kind::Ack) {
            auto* s = Find(m.key);
            if (!s || !s->committed || !s->resultSerial || s->resultSerial != m.serial) { ++counts.rejected; return false; }
            if (s->acknowledged) { ++counts.duplicate; return false; }
            s->acknowledged = true; ++counts.acknowledgements; return true;
        }
        auto* s = host_ ? Find(m.key) : Get(m.key);
        if (!s || (host_ && !s->hasOffer)) { ++counts.rejected; return false; }
        if (host_ && s->hostResult) {
            if (s->resultSerial == m.serial && s->reportedOutcome == m.outcome && s->reported == m.appearance) {
                s->ackPending = true; ++counts.duplicate; return false;
            }
            ++counts.rejected; return false;
        }
        if (m.serial <= s->receivedSerial) { ++counts.duplicate; return false; }
        s->receivedSerial = m.serial;
        if (host_) {
            s->outcome = m.outcome; s->hostResult = true;
            s->resultSerial = m.serial; s->reportedOutcome = m.outcome; s->reported = m.appearance; s->ackPending = true;
            if (m.outcome == Outcome::Applied) {
                if (s->skip || m.appearance.archetype != s->source.archetype || HeaderMismatch(m.appearance.look, s->source.look)) s->outcome = Outcome::HeaderMismatch;
                else if (m.appearance.geometry != s->source.geometry) s->outcome = Outcome::RigMismatch;
                else { s->actual = m.appearance; ++counts.applied; }
            } else if (m.outcome == Outcome::ArrivedEarly) ++counts.early;
            s->changed = now; return true;
        }
        if (s->hasOffer && (s->source != m.appearance || s->skip != (m.kind == Kind::Skip))) {
            s->outcome = Outcome::Conflict; ++counts.conflicts; return false;
        }
        if (!s->hasOffer) {
            s->source = m.appearance; s->hasOffer = true; s->skip = m.kind == Kind::Skip;
            s->offerReceived=now;if(!s->skip&&s->attempted)++counts.lateOffers;
            if (s->skip) ++counts.skipped; else ++counts.offers;
        }
        // A later retry cannot extend the immutable recipe's original lifetime.
        const auto expiry = now + OfferLife - m.age;
        s->expires = s->expires ? (std::min)(s->expires, expiry) : expiry;
        return true;
    }
    Ticket Begin(const Key& key, Clock now) {
        if (host_ || !key || key.context != context_) { ++counts.rejected; return {}; }
        auto* s = Get(key); if (!s) return {};
        if (s->attempted || s->outcome == Outcome::Conflict) { ++counts.rejected; return {}; }
        s->attempted = true; s->changed = now;
        if (s->skip) { s->outcome = Outcome::Unsupported; return {}; }
        if (!s->hasOffer) { s->outcome = Outcome::ArrivedEarly; ++counts.early; return {}; }
        if (now >= s->expires) { s->outcome = Outcome::Expired; ++counts.expired; return {}; }
        s->inFlight = true; s->token = ++nextToken_;
        return {key, s->source, epoch_, s->token};
    }
    // The birth and offer arrive on independent authenticated channels. Join before
    // entering the allocator, while the wave ledger exclusively owns this birth.
    Ticket ReserveBody(const Key& key, std::uint64_t hostActor, Clock now) {
        const auto* slot = Find(key);
        if (!slot || !hostActor || key.context != context_ || host_ || slot->gateTimedOut ||
            slot->source.body != BodyInfected || slot->source.actorId != hostActor) return {};
        auto ticket=Begin(key, now);
        if(ticket)Find(key)->constructorAt=now;
        return ticket;
    }
    void PairObserved(const Ticket& t,Clock now,unsigned gen){
        if(CurrentTicket(t)){auto* s=Find(t.key);s->pairAt=now;s->guestGeneration=gen;}
    }
    bool CurrentTicket(const Ticket& t) {
        if (!t || t.epoch != epoch_ || t.key.context != context_) return false;
        const auto* s = Find(t.key);
        return s && s->inFlight && s->token == t.token && s->outcome != Outcome::Conflict;
    }
    const Slot* Lookup(const Key& key) { return Find(key); }
    bool Finish(const Ticket& ticket, const Appearance& actual, Outcome outcome, Clock now) {
        if (!ticket || ticket.epoch != epoch_ || ticket.key.context != context_ || host_) { ++counts.rejected; return false; }
        auto* s = Find(ticket.key);
        if (!s || !s->inFlight || s->token != ticket.token) { ++counts.rejected; return false; }
        s->inFlight = false; s->committed = true; s->changed = now;
        if (s->outcome == Outcome::Conflict) return false;
        if (Valid(actual,false))s->actual=actual;
        if (outcome == Outcome::Applied) {
            if (!Valid(actual, false) || actual.archetype != ticket.source.archetype || HeaderMismatch(actual.look, ticket.source.look)) outcome = Outcome::HeaderMismatch;
            else if (actual.geometry != ticket.source.geometry) outcome = Outcome::RigMismatch;
            else { s->actual = actual; ++counts.applied; }
        }
        if (outcome == Outcome::None || outcome > Outcome::Conflict) outcome = Outcome::NativeRefused;
        s->outcome = outcome; return outcome == Outcome::Applied;
    }
    void CommitPassThrough(const Key& key, std::uint64_t epoch, Clock now,const Appearance* measured=nullptr) {
        // Begin can find no offer or an expired offer. That is only a final
        // result once the real spawn has succeeded and EnemyBook recorded it.
        if (host_ || epoch != epoch_ || key.context != context_) return;
        if (auto* s = Find(key); s && s->skip && !s->attempted) {
            s->attempted = true; s->outcome = Outcome::Unsupported;
        }
        if (auto* s = Find(key); s && s->attempted && !s->inFlight && !s->committed) {
            if(measured&&(Valid(*measured,true)||Valid(*measured,false)))s->actual=*measured;
            s->committed = true; s->changed = now;
        }
    }
    void SpawnFailed(const Key& key, std::uint64_t epoch) {
        // The native call returned no actor, so EnemyBook did not consume this
        // occurrence. A retry may use the SAME recipe, never the next one.
        if (host_ || epoch != epoch_ || key.context != context_) return;
        if (auto* s = Find(key); s && s->outcome != Outcome::Conflict) {
            s->attempted = s->inFlight = s->committed = s->acknowledged = false; s->token = s->resultSerial = 0;
            s->actual = {}; s->outcome = Outcome::None; s->sent = 0;
        }
    }
    // Worker only. Bounded fair retry, no eviction of early/failed occurrences.
    bool Next(Clock now, Message& m) {
        for (unsigned step = 0; step < count_; ++step) {
            auto& s = slots_[cursor_++ % count_];
            if (host_ && s.ackPending) {
                m = {}; m.kind = Kind::Ack; m.key = s.key; m.serial = s.resultSerial; s.ackPending = false; return true;
            }
            const bool ready = host_ ? s.hasOffer && !s.hostResult && s.outcome != Outcome::Conflict && now < s.expires
                : s.attempted && s.committed && !s.acknowledged && !s.inFlight && s.outcome != Outcome::None && now >= s.changed && now - s.changed < OfferLife;
            if (!ready || (s.sent && now >= s.sent && now - s.sent < 250)) continue;
            m = {}; m.kind = host_ ? (s.skip ? Kind::Skip : Kind::Offer) : Kind::Result; m.key = s.key;
            if (!host_ && !s.resultSerial) s.resultSerial = ++nextSerial_;
            m.serial = host_ ? ++nextSerial_ : s.resultSerial;
            const auto born=host_?s.captured:s.changed;
            m.age=static_cast<std::uint32_t>(now>=born?now-born:0);
            m.outcome = host_ ? (s.skip ? Outcome::Unsupported : Outcome::None) : s.outcome;
            if (host_) m.appearance = s.source;
            else if (s.outcome == Outcome::Applied) m.appearance = s.actual;
            s.sent = now; return true;
        }
        return false;
    }
};
}
