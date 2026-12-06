#pragma once
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include "look_catalog.hpp"
#pragma warning(push)
// Native poses are SIMD-aligned; wire encoding never transmits struct padding.
#pragma warning(disable:4324)

// Deliberately separate from the standalone OnlineLab wire format.
namespace nr {
using Clock = std::uint64_t;
using Digest = std::array<std::uint8_t, 32>;
using Tag = std::array<std::uint8_t, 16>;
constexpr std::uint32_t Magic = 0x524e3254; // T2NR
constexpr std::uint16_t Version = 9;
constexpr std::size_t SignedBytes = 320, WireBytes = SignedBytes + 32;
constexpr Clock FreshMs = 300, CaptureFreshMs = 150, TimeoutMs = 2000;
// r90 (r89 play: P2->P1 packets queued 0.3-1.1 s twice; with only a 300 ms echo both PCs called the peer gone, suspended pose
// replication and P2's character froze on P1 for 2.2-2.5 s): an echo of one of this process's packets up to LateEchoConnectedMs
// old still makes the sample connected. HMAC, boot and the sequence check already refuse replays. LateEchoMs in NoReturnOnline.ini
// (300 = r89), capped below TimeoutMs and the 64-packet send ring.
constexpr Clock LateEchoConnectedMs = 1500, MaxEchoConnectMs = 1900;
// Paused: the sender's own player has the game paused (never a pause opened for us).
// HasWeapon: weapon carries the sender's player weapon StringId64 (0 = none in hand).
enum Flag : std::uint32_t { Encounter = 1, HasPose = 2, Armed = 4, HasReplica = 8, HasScene = 16, HasInput = 32, HasAppearance = 64, HasMovement = 128, Hub = 256, Paused = 512, HasWeapon = 1024 };
constexpr std::uint32_t PoseFlags = Encounter | HasPose | Armed | HasReplica | HasScene;
constexpr std::uint32_t HubPoseFlags = Hub | HasPose | Armed | HasReplica | HasScene;
constexpr std::uint32_t AreaFlags = Encounter | Hub;
constexpr std::uint32_t AllFlags = PoseFlags | HasInput | HasAppearance | HasMovement | Hub | Paused | HasWeapon;
inline bool ValidArea(std::uint32_t flags) { const auto area=flags&AreaFlags;return area==Encounter || area==Hub; }

// Native movement intent; no actor, pad or camera pointers cross the network.
// The sample counter and age prevent repeated packets from extending an old hold.
struct MovementState {
    std::uint64_t stream{},sample{};
    std::uint32_t ageMs=0xffffffffu;
    float x{},z{},amount{};
    bool operator==(const MovementState&) const = default;
};
inline bool Valid(const MovementState& m) {
    return m.stream && m.sample && std::isfinite(m.x) && std::isfinite(m.z) && std::isfinite(m.amount)
        && m.amount>=0 && m.amount<=1.05f && m.x*m.x+m.z*m.z<=1.1025f;
}

// Independent of pose arming: cosmetics can be exchanged in a No Return hub.
struct AppearanceState {
    std::uint64_t look{};
    std::uint32_t phase{},seed{},mode{}; // phase 1 = hub, 2 = encounter
    bool operator==(const AppearanceState&) const = default;
};
inline bool Valid(const AppearanceState& a) {
    return FindLook(a.look) && (a.phase==1 || a.phase==2) && a.mode<=2;
}

// Script StringId64 values, never pointers. World is the active task definition's
// world ID. Matching these fields is a compatibility barrier, not shared simulation.
struct SceneIdentity {
    std::uint64_t world{}, node{}, subnode{};
    std::uint32_t seed{}, mode{};
    bool operator==(const SceneIdentity&) const = default;
};
inline bool Valid(const SceneIdentity& s) {
    return s.world && s.node && s.subnode && s.mode <= 2;
}

struct alignas(16) Pose {
    std::array<float, 4> position{};
    std::array<float, 4> rotation{0, 0, 0, 1};
};
static_assert(sizeof(Pose) == 32);
inline bool Valid(const Pose& p) {
    float norm = 0;
    for (float x : p.position) if (!std::isfinite(x) || std::abs(x) > 100000.0f) return false;
    for (float x : p.rotation) {
        if (!std::isfinite(x) || std::abs(x) > 1.01f) return false;
        norm += x * x;
    }
    return norm >= 0.95f && norm <= 1.05f;
}
inline float Distance2(const Pose& a, const Pose& b) {
    float result = 0;
    for (int i = 0; i < 3; ++i) { const auto d = a.position[i] - b.position[i]; result += d * d; }
    return result;
}
inline float RotationDot(const Pose& a, const Pose& b) {
    float result = 0;
    for (int i = 0; i < 4; ++i) result += a.rotation[i] * b.rotation[i];
    return std::abs(result);
}
enum InputButton : std::uint32_t { InputAim=1, InputTrigger=2, InputPosture=4, InputCrouch=8, InputProne=16, InputBackpack=32 };
// The bits above these carry the action commands (action_follow.hpp); any value is valid there.
inline bool ValidInputButtons(std::uint32_t buttons) {
    return (buttons&(InputCrouch|InputProne))!=(InputCrouch|InputProne)
        && (!(buttons&(InputCrouch|InputProne|InputBackpack)) || (buttons&InputPosture));
}
struct InputState {
    std::uint64_t stream{},fireSequence{};
    std::uint32_t fireAgeMs=0xffffffffu,buttons{};
    std::array<float,4> camera{0,0,0,1},shotCamera{0,0,0,1};
    bool operator==(const InputState&) const = default;
};
inline bool Valid(const InputState& input) {
    Pose camera,shot;camera.rotation=input.camera;shot.rotation=input.shotCamera;
    return input.stream && ValidInputButtons(input.buttons) && Valid(camera) && Valid(shot)
        && (input.fireSequence || (input.fireAgeMs==0xffffffffu && input.shotCamera==InputState{}.shotCamera));
}
inline std::uint32_t InputAge(std::uint32_t age,Clock elapsed) {
    return elapsed>=0xffffffffu || age>=0xffffffffu-elapsed?0xffffffffu:age+static_cast<std::uint32_t>(elapsed);
}
constexpr int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
template<std::size_t N> constexpr std::array<std::uint8_t, N> Hex(const char* s) {
    std::array<std::uint8_t, N> out{};
    for (std::size_t i = 0; i < N; ++i) out[i] = static_cast<std::uint8_t>((HexDigit(s[i*2]) << 4) | HexDigit(s[i*2+1]));
    return out;
}
inline constexpr auto GameHash = Hex<32>("5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31");
inline constexpr auto ModHash = Hex<32>("82c50843d47e74f42c77eeeb1ec603faa926c20dd3eb129a3fe02c70c200409b");

struct Packet {
    std::uint64_t boot{}, echoBoot{}, sequence{}, epoch{}, ackEpoch{}, ackSequence{};
    Tag encounterTag{}; // Explicit shared encounter label, NOT an inferred level identity.
    Digest gameHash = GameHash, modHash = ModHash;
    std::uint32_t flags{};
    Pose pose{};
    SceneIdentity scene{};
    InputState input{};
    AppearanceState appearance{};
    MovementState movement{};
    std::uint64_t weapon{};
};
using Wire = std::array<std::uint8_t, WireBytes>;
inline bool Valid(const Packet& p) {
    if (!p.boot || !p.sequence || !p.epoch || (p.flags & ~AllFlags) || !Valid(p.pose)) return false;
    if ((p.flags&AreaFlags)==AreaFlags) return false;
    if ((p.flags & Paused) && !ValidArea(p.flags)) return false;
    if (p.flags & HasWeapon) { if (!ValidArea(p.flags)) return false; } else if (p.weapon) return false;
    if ((p.flags & Armed) && (!ValidArea(p.flags) || (p.flags & (HasPose|HasReplica|HasScene)) != (HasPose|HasReplica|HasScene))) return false;
    if ((p.flags & HasPose) && !ValidArea(p.flags)) return false;
    if ((p.flags & HasReplica) && !(p.flags & HasPose)) return false;
    if (p.flags & HasScene) {
        if (!ValidArea(p.flags) || !Valid(p.scene)) return false;
    } else if (p.scene != SceneIdentity{}) return false;
    if(p.flags&HasInput) {
        if(!ValidArea(p.flags) || (p.flags&(HasPose|HasScene))!=(HasPose|HasScene) || !Valid(p.input)) return false;
    } else if(p.input!=InputState{}) return false;
    if(p.flags&HasAppearance) {
        if(!Valid(p.appearance) || ((p.flags&Encounter)!=0)!=(p.appearance.phase==2)) return false;
    } else if(p.appearance!=AppearanceState{}) return false;
    if(p.flags&HasMovement) {
        if(!ValidArea(p.flags) || (p.flags&(HasPose|HasScene))!=(HasPose|HasScene) || !Valid(p.movement)) return false;
    } else if(p.movement!=MovementState{}) return false;
    return true;
}
inline Wire Encode(const Packet& p) {
    Wire out{};
    std::size_t at = 0;
    auto put = [&](std::uint64_t v, unsigned n) { for (unsigned i = 0; i < n; ++i) out[at++] = static_cast<std::uint8_t>(v >> (8*i)); };
    put(Magic, 4); put(Version, 2); put(WireBytes, 2);
    put(p.boot, 8); put(p.echoBoot, 8); put(p.sequence, 8); put(p.epoch, 8); put(p.ackEpoch, 8); put(p.ackSequence, 8);
    for (auto b : p.encounterTag) put(b, 1);
    for (auto b : p.gameHash) put(b, 1);
    for (auto b : p.modHash) put(b, 1);
    put(p.flags, 4);
    for (float f : p.pose.position) put(std::bit_cast<std::uint32_t>(f), 4);
    for (float f : p.pose.rotation) put(std::bit_cast<std::uint32_t>(f), 4);
    put(p.scene.world,8); put(p.scene.node,8); put(p.scene.subnode,8); put(p.scene.seed,4); put(p.scene.mode,4);
    put(p.input.stream,8);put(p.input.fireSequence,8);put(p.input.fireAgeMs,4);put(p.input.buttons,4);
    for(float f:p.input.camera) put(std::bit_cast<std::uint32_t>(f),4);
    for(float f:p.input.shotCamera) put(std::bit_cast<std::uint32_t>(f),4);
    put(p.appearance.look,8);put(p.appearance.phase,4);put(p.appearance.seed,4);put(p.appearance.mode,4);
    put(p.movement.stream,8);put(p.movement.sample,8);put(p.movement.ageMs,4);
    for(float f:{p.movement.x,p.movement.z,p.movement.amount}) put(std::bit_cast<std::uint32_t>(f),4);
    put(p.weapon,8);
    return out; // Authentication tag is appended by platform.hpp.
}
inline bool Decode(std::span<const std::uint8_t> in, Packet& p) {
    if (in.size() != WireBytes) return false;
    std::size_t at = 0;
    auto get = [&](unsigned n) { std::uint64_t v = 0; for (unsigned i = 0; i < n; ++i) v |= std::uint64_t(in[at++]) << (8*i); return v; };
    if (get(4) != Magic || get(2) != Version || get(2) != WireBytes) return false;
    Packet out;
    out.boot = get(8); out.echoBoot = get(8); out.sequence = get(8); out.epoch = get(8); out.ackEpoch = get(8); out.ackSequence = get(8);
    for (auto& b : out.encounterTag) b = static_cast<std::uint8_t>(get(1));
    for (auto& b : out.gameHash) b = static_cast<std::uint8_t>(get(1));
    for (auto& b : out.modHash) b = static_cast<std::uint8_t>(get(1));
    out.flags = static_cast<std::uint32_t>(get(4));
    for (auto& f : out.pose.position) f = std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    for (auto& f : out.pose.rotation) f = std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    out.scene.world=get(8); out.scene.node=get(8); out.scene.subnode=get(8);
    out.scene.seed=static_cast<std::uint32_t>(get(4)); out.scene.mode=static_cast<std::uint32_t>(get(4));
    out.input.stream=get(8);out.input.fireSequence=get(8);
    out.input.fireAgeMs=static_cast<std::uint32_t>(get(4));out.input.buttons=static_cast<std::uint32_t>(get(4));
    for(float& f:out.input.camera) f=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    for(float& f:out.input.shotCamera) f=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    out.appearance.look=get(8);out.appearance.phase=static_cast<std::uint32_t>(get(4));
    out.appearance.seed=static_cast<std::uint32_t>(get(4));out.appearance.mode=static_cast<std::uint32_t>(get(4));
    out.movement.stream=get(8);out.movement.sample=get(8);out.movement.ageMs=static_cast<std::uint32_t>(get(4));
    out.movement.x=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    out.movement.z=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    out.movement.amount=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    out.weapon=get(8);
    if (at != SignedBytes || !Valid(out)) return false;
    p = out; return true;
}

struct LocalSample {
    Clock at{};
    std::uint64_t epoch = 1;
    std::uint32_t flags{};
    Pose pose{};
    SceneIdentity scene{};
    InputState input{};
    AppearanceState appearance{};
    MovementState movement{};
    std::uint64_t weapon{};
};
struct RemoteSample {
    Packet packet{};
    Clock at{};
    bool connected{};
};

// One peer at a configured endpoint. No engine objects or pointers in this class.
class Peer {
    std::uint64_t boot_, sequence_{}, remoteBoot_{}, remoteSequence_{}, remoteEpoch_{};
    Tag tag_{};
    Clock lastReceive_{};
    struct Sent { std::uint64_t sequence{}; Clock at{}; };
    std::array<Sent, 64> sent_{};
    RemoteSample latest_{};
    Clock echoAge_{};
    std::uint64_t lateEchoes_{};
    Clock echoConnectMs_ = LateEchoConnectedMs; // r90
    std::uint64_t lateConnected_{};
    // r92 stats panel: echo ages of the last packets, packets the peer numbered but never arrived, when this peer process began.
    struct EchoSample { Clock at{}, age{}; };
    std::array<EchoSample, 128> echoRing_{}; unsigned echoNext_{};
    std::uint64_t lost_{}; Clock peerSince_{};
    const char* echoState_="no_packet";
public:
    Peer(std::uint64_t boot, Tag tag) : boot_(boot), tag_(tag) {}
    void SetEchoConnectMs(Clock ms) { echoConnectMs_ = ms < FreshMs ? FreshMs : ms > MaxEchoConnectMs ? MaxEchoConnectMs : ms; }
    Clock EchoConnectMs() const { return echoConnectMs_; }
    std::uint64_t LateConnected() const { return lateConnected_; }
    std::uint64_t Lost() const { return lost_; }
    Clock PeerSince() const { return peerSince_; }
    Clock LastReceive() const { return lastReceive_; }
    // r92: min / mean / max echo age of the packets received in the last `window` ms (n = how many).
    void EchoWindow(Clock now, Clock window, Clock& low, Clock& mean, Clock& high, unsigned& n) const {
        low = mean = high = 0; n = 0; Clock sum = 0;
        for (const auto& e : echoRing_) {
            if (!e.at || now < e.at || now - e.at > window) continue;
            if (!n || e.age < low) low = e.age;
            if (e.age > high) high = e.age;
            sum += e.age; ++n;
        }
        if (n) mean = sum / n;
    }
    Clock EchoAgeMs() const { return echoAge_; }
    std::uint64_t LateEchoes() const { return lateEchoes_; }
    const char* EchoState() const { return echoState_; }
    Packet Send(const LocalSample& local, Clock now) {
        Packet p;
        p.boot = boot_; p.echoBoot = remoteBoot_; p.sequence = ++sequence_; p.epoch = local.epoch;
        p.ackEpoch = remoteEpoch_; p.ackSequence = remoteSequence_; p.encounterTag = tag_;
        if (now >= local.at && now - local.at <= CaptureFreshMs) {
            p.flags = local.flags; p.pose = local.pose;
            if(p.flags & HasScene) p.scene=local.scene;
            if(p.flags & HasInput) { p.input=local.input;p.input.fireAgeMs=InputAge(p.input.fireAgeMs,now-local.at); }
            if(p.flags & HasAppearance) p.appearance=local.appearance;
            if(p.flags & HasMovement) { p.movement=local.movement;p.movement.ageMs=InputAge(p.movement.ageMs,now-local.at); }
            if(p.flags & HasWeapon) p.weapon=local.weapon;
        }
        sent_[p.sequence % sent_.size()] = {p.sequence, now};
        return p;
    }
    bool Receive(const Packet& p, Clock now) {
        if (!Valid(p) || p.boot == boot_ || p.encounterTag != tag_ || p.gameHash != GameHash || p.modHash != ModHash) return false;
        if (p.echoBoot && p.echoBoot != boot_) return false;
        if (p.boot != remoteBoot_) {
            if (remoteBoot_ && now - lastReceive_ <= TimeoutMs) return false;
            remoteBoot_ = p.boot; remoteSequence_ = remoteEpoch_ = 0; latest_ = {}; peerSince_ = now; // r92
        }
        if (p.sequence <= remoteSequence_ || p.epoch < remoteEpoch_) return false;
        if (remoteSequence_ && p.sequence > remoteSequence_ + 1) lost_ += p.sequence - remoteSequence_ - 1; // r92
        // A fresh echo proves the datagram is a response to this process, and bounds delayed replay.
        const auto& ack = sent_[p.ackSequence % sent_.size()];
        const bool echoFresh = p.echoBoot == boot_ && p.ackSequence && ack.sequence == p.ackSequence
            && now >= ack.at && now - ack.at <= FreshMs;
        // r90: a late echo (P2's upload queued) keeps the sample connected; EchoState still says "late".
        const bool echoConnected = echoFresh || (p.echoBoot == boot_ && p.ackSequence && ack.sequence == p.ackSequence
            && now >= ack.at && now - ack.at <= echoConnectMs_);
        if (echoConnected && !echoFresh) ++lateConnected_;
        if (p.echoBoot == boot_ && p.ackSequence && ack.sequence == p.ackSequence && now >= ack.at)
            echoRing_[echoNext_++ % echoRing_.size()] = {now, now - ack.at}; // r92
        // Diagnostic only: admission above is unchanged. Age is meaningful
        // only for fresh/late echoes with a matching entry in our send ring.
        echoAge_=0;
        if(p.echoBoot!=boot_ || !p.ackSequence) echoState_="missing";
        else if(ack.sequence!=p.ackSequence) echoState_="untracked";
        else if(now<ack.at) echoState_="clock_rollback";
        else {
            echoAge_=now-ack.at;echoState_=echoFresh?"fresh":"late";
            if(!echoFresh) ++lateEchoes_;
        }
        remoteSequence_ = p.sequence; remoteEpoch_ = p.epoch; lastReceive_ = now;
        latest_ = {p, now, echoConnected};
        return true;
    }
    RemoteSample Latest(Clock now) const {
        auto sample = latest_;
        if (now < sample.at || now - sample.at > FreshMs) sample.connected = false;
        return sample;
    }
};
}
#pragma warning(pop)
