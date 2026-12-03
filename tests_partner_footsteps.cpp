#include "tests_aim_face_replay.hpp"
#include "tests_effect_feather.hpp"
#include "tests_weighted_foot_rows.hpp"
#include <cmath>
#include <cstdio>

// The owner and observer use the game's animation command format, separate rigs,
// the real signed player codecs, and the production receiver and effect scanner
// adapter. Only the registered assets and the final native event sink are modeled.
namespace partner_footstep_tests {
namespace animation = aim_face_replay_tests;
namespace players = standalone::r97_players;
namespace state = standalone::tw_state;
using animation::Address;
using animation::Put;
using animation::Read;
using animation::Require;
using Id = std::uint64_t;

constexpr Id Sid(const char* name) {
    Id hash = 14695981039346656037ULL;
    for (; *name; ++name) hash = (hash ^ static_cast<unsigned char>(*name)) * 1099511628211ULL;
    return hash;
}
constexpr Id idle = Sid("tense-idle"), walk = Sid("tense-walk-fwd");
constexpr Id ambientChunk = 0xf7af3371fe17006bULL, tenseChunk = animation::faceName;
constexpr float dt = 1.f / 30.f;
inline bool Near(float a, float b) { return std::abs(a - b) <= .00003f; }
enum class Clip { Idle, Walk, Shuffle, Landing, AmbientFace, TenseFace, Count };

struct Asset {
    Id sid{};
    animation::Art sender, receiver;
    alignas(16) std::array<std::uint8_t, 64> events{};
    void Set(Id id, const animation::Character& rig, unsigned frames, bool audible) {
        sid = id;
        sender.Set(sid, rig, static_cast<std::uint16_t>(frames));
        receiver.Set(sid, rig, static_cast<std::uint16_t>(frames));
        Put(Address(receiver.clip) + 0x2c, dt);
        Put(Address(events) + 0x10, std::int32_t{3});
        Put(receiver.Pointer() + 0x58, audible ? Address(events) : std::uintptr_t{});
    }
};
struct Graph {
    std::vector<std::uint32_t> words;
    explicit Graph(unsigned slotCount) : words{0x20003, slotCount} {}
    void Sample(Asset& art, unsigned slot, float phase) {
        const Id pointer = art.sender.Pointer();
        words.insert(words.end(), {0x60007, 0, static_cast<std::uint32_t>(pointer),
                     static_cast<std::uint32_t>(pointer >> 32), slot, std::bit_cast<std::uint32_t>(phase)});
    }
    void Blend(unsigned a, unsigned b, unsigned result, unsigned mode, float weight) {
        words.insert(words.end(), {0x60008, a, b, result, mode, std::bit_cast<std::uint32_t>(weight)});
    }
    void FeatherWithoutMask(unsigned a, unsigned b, unsigned result) {
        words.insert(words.end(), {0xc0009, a, b, result, 2, std::bit_cast<std::uint32_t>(1.f),
                                  0, 0, 0, 0, 0xffffffffu, 0});
    }
    void Copy(unsigned source, unsigned result) { words.insert(words.end(), {0x3000f, source, result}); }
    void Empty(unsigned slot) { words.insert(words.end(), {0x2000d, slot}); }
    void Finish() { words.insert(words.end(), {0x20004, 0}); }
};
struct Scan {
    std::uintptr_t events{}, sink{}, instance{};
    float first{}, last{}, length{}, weight{}, minimum{};
    unsigned forward{}, primary{};
    Id state{};
};
struct Fixture;
static Fixture* active{};
void* __fastcall Lookup(void* out, std::uint32_t rig, Id sid);
std::uintptr_t __fastcall Stock(std::uintptr_t ac, std::uintptr_t ctx, std::uintptr_t descriptor);

struct RegisterFixture {
    RegisterFixture() {
        const auto image = reinterpret_cast<std::uintptr_t>(&Lookup) - 0x1351a30;
        native_join::native::game = image;
        players::InstallFrames(image);
    }
};
struct CommandList {
    alignas(16) std::array<std::uint32_t, 320> words{};
    alignas(16) std::array<std::uint8_t, 40> descriptor{};
    void Clear() {
        words.fill(0xdeadbeef);
        Put(Address(descriptor), Address(words));
        Put(Address(descriptor) + 12, std::uint32_t{3});
    }
};
struct Fixture {
    animation::Session restore;
    RegisterFixture install;
    animation::Scene scene;
    std::array<Asset, static_cast<unsigned>(Clip::Count)> assets;
    const Graph* graph{};
    std::vector<Scan> scans;
    state::Datagram previousAnimation;
    CommandList source, output;
    std::array<float, 20> spine{};
    const join_flow::Bytes32 key{42, 21, 11};
    const bool ownerIsGuest;
    std::uint32_t sequence = 100, clockOrigin = 1000;
    unsigned frames{}, scanCalls{};
    const state::Identity owner;

    Fixture(bool fromGuest, bool interpolation)
        : scene(fromGuest ? animation::patrol : animation::young,
                fromGuest ? animation::young : animation::patrol),
          ownerIsGuest(fromGuest), owner{{11, 13, 0}, scene.character.look, 19} {
        active = this;
        animation::current = &scene;
        g_animInterp = interpolation;
        Art(Clip::Idle).Set(idle, scene.character, 120, false);
        Art(Clip::Walk).Set(walk, scene.character, 120, true);
        // Distinct fixture assets model a pivot and a landing with an authored
        // contact even when the player's world-space position does not change.
        Art(Clip::Shuffle).Set(Sid("fixture-idle-shuffle"), scene.character, 120, true);
        Art(Clip::Landing).Set(Sid("fixture-landing"), scene.character, 120, true);
        Art(Clip::AmbientFace).Set(ambientChunk, scene.character, 31, false);
        Art(Clip::TenseFace).Set(tenseChunk, scene.character, 31, false);
        Put(Address(scene.replica.control) + 8, std::uint32_t{32});
    }
    ~Fixture() { active = nullptr; }
    Asset& Art(Clip c) { return assets[static_cast<unsigned>(c)]; }
    void Draw(animation::Body& body, bool peer, CommandList& list) {
        list.Clear();
        const auto result = players::CreateFrame(peer, Address(body.object), Address(body.control),
                                                 Address(body.ctx), Address(list.descriptor), &Stock);
        Require(result == Address(list.words) + 16, "animation command cursor");
    }
    // Simulate the ordinary hideout state and animation messages independently.
    // The signed world-space position is held for almost all the tests. The
    // scanner must still admit any eligible advancing clip on that partner.
    void Send(Graph& next, float x = 8.f) {
        next.Finish();
        graph = &next;
        ++sequence;
        ++frames;
        const std::array<float, 4> physical{x, 1.f, 5.f, 1.f};
        Put(Address(scene.sender.object) + 0x130, physical);
        state::Frame sample{};
        sample.owner = owner;
        sample.seq = sequence;
        sample.ownerAlive = true;
        sample.lifeStartSeq = 1;
        sample.locator = {{x, 1.f, 5.f}, {0.f, 0.f, 0.f, 1.f}};
        const auto pose = state::Wrap({state::Kind::State, owner, sequence, 0}, ownerIsGuest, key, state::Encode(sample));
        state::Header header{};
        join_flow::Span payload;
        state::Frame received{};
        Require(!state::Open(pose, ownerIsGuest, key, header, payload) &&
                state::Open(pose, !ownerIsGuest, key, header, payload) && header.owner == owner &&
                header.kind == state::Kind::State && state::Decode(payload, received) &&
                received.ownerAlive && received.locator.position == sample.locator.position, "signed hideout position");
        const auto& position = received.locator.position;
        Put(Address(scene.replica.object) + 0x130, std::array<float, 4>{position[0], position[1], position[2], 1.f});
        players::OwnerSpine(Address(scene.sender.object), spine.data());
        Draw(scene.sender, false, source);
        const auto captured = players::CaptureFrame(sequence, clockOrigin + 17 * sequence);
        Require(captured.size() > 11, "capture a fresh owner command list");
        auto packet = state::Wrap({state::Kind::Animation, owner, sequence, 0}, ownerIsGuest, key, captured);
        players::OwnerSpine(Address(scene.viewer.object), spine.data());
        Draw(scene.viewer, false, source);
        players::ApplyFrame(Address(scene.replica.object), nullptr, 0);
        const double at = 2000. + 17. * sequence;
        Require(!state::Open(packet, ownerIsGuest, key, header, payload) &&
                state::Open(packet, !ownerIsGuest, key, header, payload) && header.owner == owner &&
                header.kind == state::Kind::Animation && header.seq == sequence &&
                players::IngestFrame(Address(scene.replica.object), header.seq, payload, at), "signed observer animation");
        Require(!players::IngestFrame(Address(scene.replica.object), header.seq, payload, at + 1), "duplicate pose must be ignored");
        if (!previousAnimation.empty()) {
            Require(state::Open(previousAnimation, !ownerIsGuest, key, header, payload) &&
                    !players::IngestFrame(Address(scene.replica.object), header.seq, payload, at + 2),
                    "older authenticated pose must be ignored");
        }
        previousAnimation = std::move(packet);
        players::StateAlive(true);
        scans.clear();
        const auto nativeBefore = scene.nativeReplicas;
        Draw(scene.replica, true, output);
        const auto delivered = scans.size();
        Draw(scene.replica, true, output);
        Require(scans.size() == delivered && scene.nativeReplicas == nativeBefore, "redrawing the same remote phase cannot replay sound");
        Require(Read<std::array<float, 4>>(Address(scene.replica.object) + 0x130) == physical &&
                Read<std::array<float, 4>>(Address(scene.sender.object) + 0x130) == physical, "sound leaves both roots intact");
        scanCalls += static_cast<unsigned>(delivered);
    }
    void Quiet(const char* why) { Require(scans.empty(), why); }
    // Three entries at the same authored marker, one unconditional plus minimum
    // blend 0.25 and 0.75. The native adapter supplies the actual blend/range.
    unsigned Crossings(const Scan& scan, float marker) {
        if (!(scan.first < marker && marker <= scan.last)) return 0;
        return 1 + unsigned(scan.weight >= .25f) + unsigned(scan.weight >= .75f);
    }
    void Expect(std::size_t index, Clip which, float from, float to, float weight, unsigned cues, const char* why) {
        Require(index < scans.size(), why);
        const auto& s = scans[index];
        Require(s.events == Address(Art(which).events) && s.sink == Address(scene.replica.control) &&
                Near(s.first, from) && Near(s.last, to) && Near(s.length, 119.f) && Near(s.weight, weight) &&
                s.forward && (!Near(weight, 1.f) || s.primary) && s.minimum == 0.f && !s.instance && !s.state &&
                Crossings(s, (from + to) * .5f) == cues, why);
    }
    void One(Clip which, float from, float to, float weight, unsigned cues, const char* why) {
        Require(scans.size() == 1, why);
        Expect(0, which, from, to, weight, cues, why);
    }
    void BlendStep(float phase, float weight, float x = 8.f) {
        Graph next(2);
        next.Sample(Art(Clip::Idle), 0, 0.f);
        next.Sample(Art(Clip::Walk), 1, phase);
        next.Blend(0, 1, 0, 1, weight);
        Send(next, x);
    }
};

void* __fastcall Lookup(void* out, std::uint32_t rig, Id sid) {
    std::uintptr_t pointer{};
    if (active && active->scene.character.rig == rig)
        for (auto& art : active->assets) if (art.sid == sid) { pointer = art.receiver.Pointer(); break; }
    Put(reinterpret_cast<std::uintptr_t>(out) + 16, pointer);
    return out;
}
std::uintptr_t __fastcall Stock(std::uintptr_t ac, std::uintptr_t ctx, std::uintptr_t descriptor) {
    if (ac != Address(active->scene.sender.control)) return animation::Stock(ac, ctx, descriptor);
    const auto position = Read<std::uint32_t>(descriptor + 12);
    const auto data = Read<std::uintptr_t>(descriptor);
    const auto& words = active->graph->words;
    Require(position + words.size() <= active->source.words.size(), "fixture graph fits native callback");
    std::memcpy(reinterpret_cast<void*>(data + 4 * position), words.data(), 4 * words.size());
    Put(descriptor + 12, position + static_cast<std::uint32_t>(words.size()));
    return data + 4 * (position + 1);
}

void WalkAndStop(Fixture& f) {
    f.BlendStep(2.f, 1.f, 6.f); f.Quiet("first walk sample must seed");
    f.BlendStep(4.f, 1.f, 7.f); f.One(Clip::Walk, 2, 4, 1, 3, "visible moving walk reaches the observer");
    f.BlendStep(6.f, 1.f); f.One(Clip::Walk, 4, 6, 1, 3, "last ordinary step before a stop");
    f.BlendStep(8.f, 0.f); f.Quiet("a fully hidden walking layer cannot dispatch on stop");
    f.BlendStep(10.f, 0.f); f.Quiet("a hidden continuing walk cannot generate a wooden-floor cue");
    f.BlendStep(12.f, 0.f); f.Quiet("silent walking phase may continue while standing still");
    f.BlendStep(12.f, 0.f); f.Quiet("held hidden phase stays silent");
    f.BlendStep(14.f, .20f); f.Quiet("reactivation after a hidden interval seeds before any sound");
    f.BlendStep(16.f, .20f); f.One(Clip::Walk, 14, 16, .20f, 1, "authored quarter and three-quarter thresholds honor low weight");
    f.BlendStep(18.f, .50f); f.One(Clip::Walk, 16, 18, .50f, 2, "a half-weight cue crosses only the lower threshold");
    f.BlendStep(20.f, .80f); f.One(Clip::Walk, 18, 20, .80f, 3, "a high-weight cue reaches both thresholds");
    f.BlendStep(20.f, 1.f); f.Quiet("held audible phase stays silent");
    f.BlendStep(2.f, 1.f); f.Quiet("a loop or backwards phase seeds instead of replaying a full range");
    f.BlendStep(4.f, 1.f); f.One(Clip::Walk, 2, 4, 1, 3, "forward phase resumes after a loop");
}

void GraphOwnership(Fixture& f) {
    const auto overlay = [&](float phase, float secondPhase, float weight, unsigned mode) {
        Graph g(2);
        g.Sample(f.Art(Clip::Walk), 0, phase);
        g.Sample(f.Art(Clip::Shuffle), 1, secondPhase);
        g.Blend(0, 1, 0, mode, weight);
        f.Send(g);
    };
    overlay(2, 12, 0.f, 2); f.Quiet("new additive asset set must seed");
    overlay(4, 14, 0.f, 2); f.One(Clip::Walk, 2, 4, 1, 3, "a zero-weight additive overlay keeps the base footstep");
    overlay(6, 16, .5f, 2); f.One(Clip::Walk, 4, 6, 1, 3, "base feet remain live when an additive layer starts");
    overlay(8, 18, .5f, 2);
    Require(f.scans.size() == 2, "an active additive layer preserves the base and adds its own cue");
    const unsigned base = f.scans.front().events == Address(f.Art(Clip::Walk).events) ? 0 : 1;
    f.Expect(base, Clip::Walk, 6, 8, 1, 3, "additive overlay does not attenuate the base");
    f.Expect(1 - base, Clip::Shuffle, 16, 18, .5f, 2, "additive cue respects its own authored threshold");
    const auto copied = [&](float phase) {
        Graph g(3);
        g.Sample(f.Art(Clip::Landing), 2, phase);
        g.Copy(2, 1);
        g.Sample(f.Art(Clip::Walk), 2, phase + 20);
        g.Copy(1, 0);
        f.Send(g);
    };
    copied(6); f.Quiet("a new landing set seeds its own cursor");
    copied(8); f.One(Clip::Landing, 6, 8, 1, 3, "copy chain keeps the landing after its source slot is overwritten");
    const auto masked = [&](float phase) {
        Graph g(2);
        g.Sample(f.Art(Clip::Shuffle), 0, phase);
        g.Sample(f.Art(Clip::Walk), 1, phase);
        g.FeatherWithoutMask(0, 1, 0);
        f.Send(g);
    };
    masked(2); f.Quiet("missing-feather fallback seeds the replacement graph");
    masked(4); f.One(Clip::Shuffle, 2, 4, 1, 3, "a stationary pivot emits from the preserved base when the observer lacks a mask");
    const auto overwritten = [&](float phase) {
        Graph g(2);
        g.Sample(f.Art(Clip::Walk), 0, phase);
        g.Sample(f.Art(Clip::Landing), 1, phase);
        g.Empty(0);
        f.Send(g);
    };
    overwritten(2); overwritten(4); f.Quiet("overwritten and disconnected slots do not reach the published pose");
    const auto budget = [&](float phase) {
        Graph g(2);
        for (unsigned i = 0; i < 35; ++i) g.Sample(f.Art(Clip::Idle), 1, phase);
        g.Sample(f.Art(Clip::Walk), 0, phase);
        f.Send(g);
    };
    budget(6); f.Quiet("a crowded new graph seeds");
    budget(8); f.One(Clip::Walk, 6, 8, 1, 3, "the 32-clip cap reserves room for a real footstep after 35 disconnected samples");
}

void SameClip(Fixture& f) {
    const auto same = [&](float phase, float offset, float weight) {
        Graph g(2);
        g.Sample(f.Art(Clip::Walk), 0, phase);
        g.Sample(f.Art(Clip::Walk), 1, phase + offset);
        g.Blend(0, 1, 0, 1, weight);
        f.Send(g);
    };
    same(2, 0, 1); f.Quiet("duplicate clip set seeds");
    same(4, 0, 1); f.One(Clip::Walk, 2, 4, 1, 3, "a silent first instance cannot swallow the audible duplicate");
    same(6, 0, .50f);
    Require(f.scans.size() == 1 && f.scans[0].events == Address(f.Art(Clip::Walk).events) &&
            Near(f.scans[0].last, 6), "two nearly coincident copies cannot double-play the footstep");
    same(8, 40, .50f); // let both independent phases acquire a previous sample
    same(10, 40, .50f);
    Require(f.scans.size() == 2, "distinct phases of the same clip retain independent event ranges");
    const auto first = f.scans.front().first < f.scans.back().first ? 0u : 1u;
    f.Expect(first, Clip::Walk, 8, 10, .50f, 2, "first of two independent contacts");
    f.Expect(1 - first, Clip::Walk, 48, 50, .50f, 2, "second of two independent contacts");
}

void FaceChunks(Fixture& f) {
    const auto face = [&](float phase, Clip chunk, float chunkPhase) {
        Graph g(2);
        g.Sample(f.Art(Clip::Walk), 0, phase);
        g.Sample(f.Art(chunk), 1, chunkPhase);
        g.Blend(0, 1, 0, 1, .125f);
        f.Send(g);
    };
    face(20, Clip::AmbientFace, 27); f.Quiet("first body sample with a facial chunk seeds");
    face(22, Clip::AmbientFace, 29); f.One(Clip::Walk, 20, 22, 1.f, 3, "silent ambient face keeps the body cursor and leg weight");
    face(24, Clip::TenseFace, 1); f.One(Clip::Walk, 22, 24, 1.f, 3, "switching numbered face chunks preserves the footstep range");
}
void Discontinuities(Fixture& f) {
    f.BlendStep(2, 1); f.Quiet("switch to the footstep after the facial graph");
    f.BlendStep(4, 1); f.One(Clip::Walk, 2, 4, 1, 3, "establish a live range before the owner clock changes");
    f.clockOrigin += 20000000; // actual TW rebase: newer packet, 24-bit interval limit exceeded
    f.BlendStep(16, 1); f.Quiet("an actual sender-clock rebase cannot join a new phase with the old one");
    f.BlendStep(18, 1); f.One(Clip::Walk, 16, 18, 1, 3, "reacquire the new signed timeline");
    f.clockOrigin += 9000; // below rebase limit, beyond source pose freshness
    f.BlendStep(28, 1); f.Quiet("a long source interval seeds instead of replaying unheard contacts");
    f.BlendStep(30, 1); f.One(Clip::Walk, 28, 30, 1, 3, "an ordinary advance after a timing gap stays audible");
    // CreateFrame hands a held partner directly to the stock animation graph.
    // The overlapping owner phase must independently acquire a new cursor.
    const auto oldBody = players::dodgeBody.exchange(Address(f.scene.replica.object));
    const auto oldUntil = players::dodgeUntil.exchange(GetTickCount64() + 2000);
    const auto nativeBefore = f.scene.nativeReplicas;
    f.Draw(f.scene.replica, true, f.output);
    players::dodgeUntil.store(oldUntil);
    players::dodgeBody.store(oldBody);
    Require(f.scene.nativeReplicas == nativeBefore + 1, "the physical receiver really took its native contextual pose");
    f.BlendStep(44, 1); f.Quiet("returning from stock cannot replay the contact from the unseen phase range");
    f.BlendStep(46, 1); f.One(Clip::Walk, 44, 46, 1, 3, "visible motion can emit again after native ownership");
}
} // namespace partner_footstep_tests

void __fastcall PartnerFootstepFixtureScan(std::uintptr_t array, float from, float to, float length,
    std::uint8_t forward, std::uint8_t, std::uint8_t, std::uint8_t primary, float blend,
    float minimum, std::uint64_t state, std::uintptr_t sink, std::uintptr_t instance) {
    using namespace partner_footstep_tests;
    if (auto* rows = weighted_foot_rows_tests::listening) {
        rows->Scan(array, from, to, length, forward, primary, blend, minimum, state, sink, instance);
        return;
    }
    if (active) active->scans.push_back({array, sink, instance, from, to, length, blend, minimum, forward, primary, state});
}

int main() {
    using namespace partner_footstep_tests;
    try {
        effect_feather_tests::Run();
        unsigned frames = 0, calls = 0;
        for (const bool interpolation : {false, true}) for (const bool fromGuest : {false, true}) {
            Fixture route(fromGuest, interpolation);
            WalkAndStop(route);
            GraphOwnership(route);
            SameClip(route);
            FaceChunks(route);
            Discontinuities(route);
            frames += route.frames;
            calls += route.scanCalls;
        }
        const auto weightedFrames = weighted_foot_rows_tests::Run(false) + weighted_foot_rows_tests::Run(true);
        std::printf("PASS partner footsteps both observer roles, interpolation off/on, %u signed frames, %u native-scan callbacks; %u signed joint-weighted frames\n",
                    frames, calls, weightedFrames);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL partner footsteps: %s\n", error.what());
        return 1;
    }
}
