#pragma once
#include "tests_tw_player_animation.hpp"
#include "src/tw_player_state.hpp"

extern std::uintptr_t g_base;
extern volatile long g_animInterp;

namespace aim_face_replay_tests {
namespace players = standalone::r97_players;
using tw_player_animation_tests::Address;
using tw_player_animation_tests::Body;
using tw_player_animation_tests::CommandList;
using tw_player_animation_tests::Put;
using tw_player_animation_tests::Read;
using tw_player_animation_tests::Require;

struct Character {
    std::uint64_t look;
    std::uint32_t rig, hierarchy;
};
inline constexpr Character young{0x973b10e1bc98ab63ULL, 0x9a018a16u, 0x1fc2728fu};
inline constexpr Character patrol{0xb24049aeb2888ba3ULL, 0xaa644c88u, 0x5abe1b4cu};
inline constexpr Character dina{0x57e7ad8e62d36813ULL, 0x5810a940u, 0x7f459d9fu};
inline constexpr auto bodyName = tw_player_animation_tests::clipName;
inline constexpr std::uint64_t faceName = 0x87d96a37f50758c7ULL; // stream-facial-tense-b-chunk-1

struct Art {
    alignas(16) std::array<std::uint8_t, 0x80> item{}, clip{};
    std::uintptr_t Pointer() { return Address(item); }
    void Set(std::uint64_t name, Character character, std::uint16_t frames) {
        Put(Pointer() + 0x18, name);
        Put(Pointer() + 0x38, Address(clip));
        Put(Pointer() + 0x50, character.rig);
        Put(Address(clip) + 4, character.hierarchy);
        Put(Address(clip) + 0x22, frames);
    }
};

enum class Graph { body, faceOnly, faceThenDefault, blend, featherWithoutMask, recordedGaze };

struct Scene {
    Character character;
    Body sender, viewer, replica;
    Art sentBody, sentFace, localBody, localFace;
    Graph graph{Graph::blend};
    float bodyPhase{}, facePhase{};
    bool resultInOverlay{}, faceAvailable{true};
    unsigned captures{}, nativeReplicas{}, faceLookups{};
    Scene(Character performer, Character spectator)
        : character(performer), sender(101, performer.rig), viewer(202, spectator.rig),
          replica(303, performer.rig) {
        const auto setAppearance = [](Body& body, Character look) {
            Put(Address(body.object) + 0x180, look.look);
            Put(Address(body.hierarchy) + 4, look.hierarchy);
        };
        setAppearance(sender, performer);
        setAppearance(viewer, spectator);
        setAppearance(replica, performer);
        sentBody.Set(bodyName, performer, 120);
        sentFace.Set(faceName, performer, 31);
        localBody.Set(bodyName, performer, 120);
        localFace.Set(faceName, performer, 31);
    }
};
inline Scene* current{};

inline void* __fastcall Exact(void* result, std::uint32_t rig, std::uint64_t sid) {
    std::uintptr_t item{};
    if (rig == current->character.rig) {
        if (sid == bodyName) item = current->localBody.Pointer();
        if (sid == Read<std::uint64_t>(current->localFace.Pointer() + 0x18)) {
            ++current->faceLookups;
            if (current->faceAvailable) item = current->localFace.Pointer();
        }
    }
    Put(reinterpret_cast<std::uintptr_t>(result) + 16, item);
    return result;
}

inline std::uintptr_t __fastcall Stock(std::uintptr_t ac, std::uintptr_t, std::uintptr_t descriptor) {
    auto& scene = *current;
    const auto data = Read<std::uintptr_t>(descriptor);
    const auto from = Read<std::uint32_t>(descriptor + 12);
    auto cursor = from;
    const auto word = [&](std::uint32_t value) { Put(data + 4u * cursor++, value); };
    const auto clip = [&](Art& art, unsigned slot, float phase) {
        word(0x60007); word(0);
        Put(data + 4u * cursor, art.Pointer());
        cursor += 2;
        word(slot); word(std::bit_cast<std::uint32_t>(phase));
    };

    if (ac == Address(scene.sender.control) && scene.graph == Graph::recordedGaze) {
        ++scene.captures;
        const auto copy=[&](unsigned fromSlot,unsigned to){word(0x4000f);word(fromSlot);word(to);word(0);};
        const auto blend=[&](unsigned a,unsigned b,unsigned dst,unsigned mode,std::uint32_t weight){
            word(0x60008);word(a);word(b);word(dst);word(mode);word(weight);
        };
        word(0x20003);word(4);
        clip(scene.sentBody,0,scene.bodyPhase);
        copy(0,1);
        // cmds 9..15 in Young Ellie owner evaluation 346 (NAC 68808).
        clip(scene.sentFace,2,4.f);
        clip(scene.sentFace,3,5.f);
        blend(2,3,2,1,0x3f5fee85u);
        clip(scene.sentFace,3,2.f);
        blend(2,3,2,1,0x3f0b4f9cu);
        copy(1,3);
        blend(1,2,1,2,0x3f7ffd1bu);
        blend(0,1,1,1,0x3f800000u);
        blend(0,1,0,1,0x3f800000u);
    } else if (ac == Address(scene.sender.control)) {
        ++scene.captures;
        const bool layered = scene.graph == Graph::blend || scene.graph == Graph::featherWithoutMask;
        word(0x20003); word(layered ? 2 : 1);
        const unsigned a = layered && scene.resultInOverlay ? 1u : 0u;
        const unsigned b = 1u - a;
        if (scene.graph == Graph::body || layered) clip(scene.sentBody, a, scene.bodyPhase);
        if (scene.graph != Graph::body) clip(scene.sentFace, layered ? b : 0, scene.facePhase);
        if (scene.graph == Graph::faceThenDefault) { word(0x2000b); word(0); }
        if (layered) {
            const bool feather = scene.graph == Graph::featherWithoutMask;
            word(feather ? 0xc0009 : 0x60008);
            word(a); word(b); word(0); word(feather ? 2 : 1); word(std::bit_cast<std::uint32_t>(1.f));
            if (feather) {
                word(0); word(0); word(0); word(0); word(0xffffffffu); word(0);
            }
        }
    } else {
        if (ac == Address(scene.replica.control)) ++scene.nativeReplicas;
        word(0x20003); word(1);
        word(0x2000d); word(0);
    }
    word(0x20004); word(0);
    Put(descriptor + 12, cursor);
    return data + 4u * (from + 1);
}

struct Session {
    const std::uintptr_t savedGame = native_join::native::game, savedFrames = g_base;
    const long savedInterp = g_animInterp;
    Session() {
        const auto image = reinterpret_cast<std::uintptr_t>(&Exact) - 0x1351a30;
        native_join::native::game = image;
        players::InstallFrames(image);
        players::ResetFrames();
        players::BindFrameSeats(nullptr);
        standalone::tw_movement::peer.Reset();
        g_animInterp = 0; // inspect each freshly resolved command list
        players::FrameStart();
        players::FrameDelta(1.f / 60.f);
    }
    ~Session() {
        players::ResetFrames();
        players::FrameStart();
        std::array<float, 20> spine{};
        players::OwnerSpine(0, spine.data());
        standalone::tw_movement::peer.Reset();
        g_animInterp = savedInterp;
        players::InstallFrames(savedFrames);
        native_join::native::game = savedGame;
        current = nullptr;
    }
};

inline void Draw(Body& body, bool remote, CommandList& list) {
    list.Clear();
    const auto returned = players::CreateFrame(remote, Address(body.object), Address(body.control),
        Address(body.ctx), Address(list.descriptor), &Stock);
    Require(returned == Address(list.words) + 16 && list.words[2] == 0xdeadbeefu,
            "facial replay preserves the native command cursor");
}

struct Route {
    Scene& scene;
    CommandList output;
    std::uint32_t sequence{20};
    bool ownerIsGuest{};
    float receivedGrip{};

    explicit Route(Scene& fixture, bool fromGuest = false) : scene(fixture), ownerIsGuest(fromGuest) {}

    // The grip arrives in byte 11 of the separate player-state message. It can
    // change between two animation packets while the observer reuses a stored pose.
    void SetGrip(bool aiming, std::uint8_t weight) {
        namespace state = standalone::tw_state;
        const join_flow::Bytes32 key{17, 29, 41};
        state::Frame owner{};
        owner.owner = {{11, 13, 1}, scene.character.look, 19};
        owner.flags[0] = aiming ? 1u : 0u;
        owner.flags[11] = weight;
        owner.weapon = weight ? 0x226cdcf298320a8cULL : 0; // pistol-beretta
        owner.ownerAlive = true;
        const auto packet = state::Wrap({state::Kind::State, owner.owner, sequence, 0},
                                        ownerIsGuest, key, state::Encode(owner));
        state::Header header{};
        join_flow::Span payload;
        state::Frame received{};
        Require(state::Open(packet, !ownerIsGuest, key, header, payload) &&
                header.kind == state::Kind::State && header.owner == owner.owner &&
                state::Decode(payload, received) && received.flags[0] == owner.flags[0] &&
                received.flags[11] == weight && received.weapon == owner.weapon,
                "the observing seat receives the performer's pistol grip through the player-state codec");
        receivedGrip = received.flags[11] * (1.f / 255.f); // same scale as tw_player_native::Apply
        players::ApplyFrame(Address(scene.replica.object), nullptr, receivedGrip);
    }

    void CheckGrip(std::uint8_t weight) {
        const auto end = output.End();
        Require(end >= 5 && end <= output.words.size() && output.words[end - 2] == 0x20004u &&
                output.words[end - 1] == 0, "the rendered list ends by publishing pose slot zero");
        // Retail weapon-ik-feather, two shoulder/elbow/wrist chains, slot 0.
        // Compare the actual emitted dwords, including the transmitted master fade.
        const std::array<std::uint32_t, 16> stock{
            0x100019u, 0, 0x7d2e194au, 0x0bd2e9d8u, 0, 0, 0, 0,
            0x3f000000u, 0x3f800000u, std::bit_cast<std::uint32_t>(weight * (1.f / 255.f)),
            4, 18, 0x3f666666u, 1, 0
        };
        unsigned matches{};
        for (unsigned i = 3; i < end;) {
            const auto word = output.words[i], size = word >> 16;
            Require(size && size <= end - i, "the grip and facial commands fit the published list");
            if ((word & 0xffffu) == 0x19u) {
                Require(size == stock.size() && i + size == end - 2 &&
                        std::equal(stock.begin(), stock.end(), output.words.begin() + i),
                        "the stock arm solve applies the current fade once to the finished pose just before publication");
                ++matches;
            }
            i += size;
        }
        Require(matches == (weight ? 1u : 0u), "the arm solve is present only with a positive received grip");
    }

    void Send(Graph graph, float basePhase, float overlayPhase, bool intoOverlay = false, std::uint32_t stamp = 0) {
        scene.graph = graph;
        scene.bodyPhase = basePhase;
        scene.facePhase = overlayPhase;
        scene.resultInOverlay = intoOverlay;
        std::array<float, 20> spine{};
        CommandList stock;
        players::OwnerSpine(Address(scene.sender.object), spine.data());
        const auto before = scene.captures;
        Draw(scene.sender, false, stock);
        ++sequence;
        const auto sentMs = stamp ? stamp : 1000u + sequence * 17u;
        const auto bytes = players::CaptureFrame(sequence, sentMs);
        Require(scene.captures == before + 1 && bytes.size() > 11 &&
                Read<std::uint32_t>(Address(bytes[0])) == scene.character.rig &&
                Read<std::uint32_t>(Address(bytes[0]) + 4) == sentMs,
                "the sender captures a fresh native job with the performer's actual skeleton");

        // Switch simulated machines after serialization. The observer's own skeleton now
        // differs from the performer represented by its peer actor.
        players::OwnerSpine(Address(scene.viewer.object), spine.data());
        Draw(scene.viewer, false, stock);
        players::ApplyFrame(Address(scene.replica.object), nullptr, receivedGrip);
        namespace state = standalone::tw_state;
        const join_flow::Bytes32 key{17, 29, 41};
        const state::Identity owner{{11, 13, 1}, scene.character.look, 19};
        const auto packet = state::Wrap({state::Kind::Animation, owner, sequence, 0}, ownerIsGuest, key, bytes);
        state::Header header{};
        join_flow::Span payload;
        Require(!state::Open(packet, ownerIsGuest, key, header, payload) &&
                state::Open(packet, !ownerIsGuest, key, header, payload) &&
                header.kind == state::Kind::Animation && header.owner == owner && header.seq == sequence &&
                players::IngestFrame(Address(scene.replica.object), header.seq, payload, 2000.0 + sequence * 17.0),
                "the observer accepts the ordered msg7 from the opposite rig");
        players::StateAlive(true);
        Draw(scene.replica, true, output);
    }

    bool HasClip(Art& expected, float phase) {
        for (unsigned i = 3; i < output.End();) {
            const auto command = output.words[i];
            const auto words = command >> 16;
            Require(words && words <= output.End() - i, "a received animation job must tile the native list");
            if ((command & 0xffff) == 7 && words == 6 &&
                Read<std::uintptr_t>(Address(output.words[i + 2])) == expected.Pointer() &&
                output.words[i + 5] == std::bit_cast<std::uint32_t>(phase)) return true;
            i += words;
        }
        return false;
    }

    std::uintptr_t Snapshot(unsigned op, unsigned slot) {
        for (unsigned i = 3; i < output.End();) {
            const auto command = output.words[i];
            const auto words = command >> 16;
            Require(words && words <= output.End() - i, "a snapshot job must tile the native list");
            if ((command & 0xffff) == op && words == 4 && output.words[i + 1] == slot)
                return Read<std::uintptr_t>(Address(output.words[i + 2]));
            i += words;
        }
        return 0;
    }

    unsigned ClipCount() {
        unsigned count{};
        for (unsigned i = 3; i < output.End();) {
            const auto command = output.words[i];
            const auto words = command >> 16;
            Require(words && words <= output.End() - i, "received facial graph has complete commands");
            count += (command & 0xffff) == 7;
            i += words;
        }
        return count;
    }

    void Good(float basePhase, float facePhase) {
        const auto nativeBefore = scene.nativeReplicas;
        Send(Graph::blend, basePhase, facePhase);
        Require(scene.nativeReplicas == nativeBefore && ClipCount() == 2 &&
                HasClip(scene.localBody, basePhase) && HasClip(scene.localFace, facePhase) &&
                output.Find(8) >= 0 && output.Find(0x0f) < 0,
                "a matching rig, hierarchy, duration and phase preserve both local clips and the authored blend");
    }

    void Copied(unsigned base, float phase, unsigned clips) {
        const int copy = output.Find(0x0f);
        Require(HasClip(scene.localBody, phase) && ClipCount() == clips && copy >= 0 &&
                output.words[copy] == 0x4000fu && output.words[copy + 1] == base &&
                output.words[copy + 2] == 0 && output.words[copy + 3] == 0 &&
                output.Find(8) < 0 && output.Find(9) < 0,
                "the retail copy sends the usable base to the published slot without blending an unavailable input");
    }
};

inline void Direction(Character performer, Character spectator, bool ownerIsGuest) {
    Session session;
    Scene scene(performer, spectator);
    current = &scene;
    Route route{scene, ownerIsGuest};
    route.SetGrip(false, 0);
    route.Good(3.5f, 7.25f);
    route.CheckGrip(0);
    route.SetGrip(true, 96);
    route.Good(4.f, 7.75f);
    route.CheckGrip(96);
    route.SetGrip(true, 255);
    route.Good(5.f, 8.f);
    route.CheckGrip(255);

    scene.faceAvailable = false;
    route.Send(Graph::blend, 8.f, 4.5f, true);
    route.Copied(1, 8.f, 1); // A=1, output physically occupies B=0.
    route.CheckGrip(255);
    route.Send(Graph::blend, 9.f, 5.5f, false);
    route.Copied(0, 9.f, 1); // A=0 already occupies the output.

    scene.faceAvailable = true;
    scene.localFace.Set(faceName, {performer.look, performer.rig, spectator.hierarchy}, 31);
    route.Send(Graph::blend, 10.f, 6.f, true);
    route.Copied(1, 10.f, 1);
    route.CheckGrip(255);
    scene.localFace.Set(faceName, spectator, 31); // same facial name, authored for the observer's character
    route.Send(Graph::blend, 11.f, 6.5f, true);
    route.Copied(1, 11.f, 1);
    scene.localFace.Set(faceName, performer, 31);
    route.Send(Graph::blend, 12.f, 40.f, true); // the audited chunk ends at frame 30
    route.Copied(1, 12.f, 1);
    route.Good(13.f, 7.5f);

    route.Send(Graph::featherWithoutMask, 14.f, 8.f, true);
    route.Copied(1, 14.f, 2); // both native clips resolve, but the owner's mask did not
    route.CheckGrip(255);
    route.SetGrip(false, 0);

    route.Send(Graph::body, 18.25f, 0.f);
    Require(route.HasClip(scene.localBody, 18.25f), "the hold reference is a known good body pose");
    scene.faceAvailable = false;
    const auto nativeBefore = scene.nativeReplicas;
    route.Send(Graph::faceOnly, 0.f, 17.f);
    Require(route.HasClip(scene.localBody, 18.25f) || scene.nativeReplicas == nativeBefore + 1,
            "an unusable whole output holds a last good pose or invokes the native generator");
    const auto nativeAfterHold = scene.nativeReplicas;
    route.Send(Graph::faceThenDefault, 0.f, 17.5f);
    Require(scene.nativeReplicas == nativeAfterHold && !route.ClipCount() && route.output.Find(0x0b) >= 0,
            "the authored 0x0B fully replaces an unavailable slot and reaches the published output");
    scene.faceAvailable = true;
    route.Good(19.5f, 18.25f);
    route.CheckGrip(0);
}

inline void SnapshotLifecycle(Character performer, Character spectator, bool ownerIsGuest) {
    Session session;
    Scene scene(performer, spectator);
    current = &scene;
    Route route{scene, ownerIsGuest};
    g_animInterp = 1;

    scene.faceAvailable = false;
    route.Send(Graph::faceOnly, 0.f, 3.f, false, 3980);
    Require(scene.nativeReplicas == 1 && !route.Snapshot(0x22, 0),
            "before a usable peer pose, a required unregistered facial job runs the native fallback");
    scene.faceAvailable = true;
    route.Send(Graph::body, 4.f, 0.f, false, 4000);
    players::FrameStart(); // game-thread service creates the requested pose store for the replica rig
    route.SetGrip(true, 96);
    route.Send(Graph::blend, 8.25f, 6.f, false, 4020);
    route.CheckGrip(96);
    const auto committedCapture = route.Snapshot(0x22, 0);
    const auto committedRestore = route.Snapshot(0x21, 0);
    Require(route.HasClip(scene.localBody, 8.25f) && route.HasClip(scene.localFace, 6.f) &&
            committedCapture && committedRestore &&
            Read<std::uint32_t>(committedCapture + 24) == performer.hierarchy &&
            Read<std::uintptr_t>(committedCapture) &&
            Read<std::uintptr_t>(committedCapture) == Read<std::uintptr_t>(committedRestore) &&
            Read<std::uintptr_t>(committedCapture + 16) &&
            Read<std::uintptr_t>(committedCapture + 16) == Read<std::uintptr_t>(committedRestore + 16),
            "the committed facial pose and its authored joint masks use the displayed character's snapshot buffers");
    route.SetGrip(true, 255);
    Draw(scene.replica, true, route.output);
    route.CheckGrip(255);
    Require(!route.ClipCount() && !route.Snapshot(0x22, 0) && route.Snapshot(0x21, 0) == committedRestore,
            "between packets the committed generation uses its stored pose");

    scene.faceAvailable = false;
    const auto lookups = scene.faceLookups;
    route.Send(Graph::faceOnly, 0.f, 16.5f, false, 4020); // new sequence, identical sender timestamp
    Require(scene.faceLookups > lookups && !route.Snapshot(0x22, 0) &&
            (route.HasClip(scene.localBody, 8.25f) || route.Snapshot(0x21, 0) == committedRestore),
            "a newer generation with the same timestamp checks its assets and keeps the committed pose on failure");

    // The missing clip registers before another packet arrives. The pending sample
    // must still be eligible to resolve and may only advance its store on success.
    scene.faceAvailable = true;
    Draw(scene.replica, true, route.output);
    const auto recoveredCapture = route.Snapshot(0x22, 0);
    const auto recoveredRestore = route.Snapshot(0x21, 0);
    Require(route.HasClip(scene.localFace, 16.5f) && recoveredCapture && recoveredCapture != committedCapture &&
            recoveredRestore && recoveredRestore != committedRestore && !route.Snapshot(0x21, 1),
            "the same pending packet recovers into the other store without blending equal timestamps");

    route.Send(Graph::body, 24.5f, 0.f, false, 4040);
    route.CheckGrip(255);
    Require(route.HasClip(scene.localBody, 24.5f) && route.Snapshot(0x22, 0) == committedCapture &&
            route.Snapshot(0x21, 0) == committedRestore && route.Snapshot(0x21, 1) == recoveredRestore &&
            route.output.Find(8) >= 0,
            "the next distinct timestamp interpolates the two most recently accepted poses");
    route.SetGrip(false, 0);
    Draw(scene.replica, true, route.output);
    route.CheckGrip(0);
    Require(!route.ClipCount() && !route.Snapshot(0x22, 0) && route.Snapshot(0x21, 0) == committedRestore &&
            route.Snapshot(0x21, 1) == recoveredRestore && route.output.Find(8) >= 0,
            "interpolation continues from the last two committed stores without re-running their clips");
    route.SetGrip(true, 128);
    Draw(scene.replica, true, route.output);
    route.CheckGrip(128);
    Require(!route.ClipCount() && !route.Snapshot(0x22, 0) &&
            route.Snapshot(0x21, 0) == committedRestore && route.Snapshot(0x21, 1) == recoveredRestore,
            "raising the pistol again changes the grip while reusing both unsolved pose snapshots");
}

inline void Run() {
    for (const auto actor : {young, dina}) {
        Direction(actor, patrol, false); // P2 watches the host using this face and rig.
        Direction(actor, patrol, true);  // Same rigs with host and guest reversed.
        Direction(patrol, actor, true);  // P1 watches the client with adult Patrol assets.
        SnapshotLifecycle(actor, patrol, false);
        SnapshotLifecycle(actor, patrol, true);
    }
}
}
