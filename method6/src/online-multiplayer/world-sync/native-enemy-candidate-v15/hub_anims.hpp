#pragma once
// Animation beats: set-piece animations played natively on the other PC by clip name (no skeleton frames).
// r33: hideout animations (theatre map board, workbench, backpack crafting) of each PC's own player (proven in r33: 17/17).
// r34: the same beats for P1's zombies' cover/traversal clips (played on P2's copies; the state stream skips controller
//      requests since r17) and for grabs (P2's PC sends both tracks of the struggle; P1 plays them on its zombie and on P2's
//      character instead of start-melee-action, which the original mod refuses and which crashed P1 in r32/r33).
// r35: the lists are flipped: in a script or backpack state every clip of the player is sent except movement (hub_mirror.hpp);
//      zombies send any cover/traversal clip of their own sets, and a hold-only beat as soon as P1's zombie asks for such a
//      state (r34: copies slid ~0.5 s toward cover before the clip arrived). P2 sends its own hit reactions (P1 refuses the
//      ones its zombies cause on P2's character); a player beat says when its clip ended (hand-back at once, r34 snapped).
// r36: both PCs own their player: each sends its own hit reactions and grabs, and each refuses the hit reactions its game
//      makes on the other player's character. A start is proven by the request it makes on that character (animate_ can
//      answer 1 and make none: r34/r35 "--abby" struggles on P1); then the other character's variant (hub_alt.hpp) or the
//      clip without the mirrored settings is tried. Zombie cover holds go out at once (r35: copies slid ~1 m before the clip).
// r37: a grab switches only the held player's half to the other character's variant (r36: switching the zombie half too
//      put P2's copy in Abby's escape while P1's stalker played Ellie's: 4.1 m slide after). A hideout clip that makes no
//      request even without its settings is not restarted (r36: workbench gun clips). P1 does not replay P2's moves on a
//      zombie within 10 s of a struggle (r32/r33/r36 crashes at tlou-ii+0x135667b, each after a stalker struggle).
//      Sliding: copies also play P1's zombies' hit reactions, performances and cover exits (controller states the command
//      stream skips), and stop following P1's stream as soon as a zombie beat arrives. Grabs: beats start at the held
//      player's first struggle clip (r35/r36 started about 1 s late, at the loop), with the nearest struggling zombie.
// r38: P1 replays P2's parry only on a zombie that is attacking on P1 (r32/r33/r36/r37 crashes each followed a stalker parry
//      replayed on a stalker with no own move; r35's parry on an attacking stalker did not crash). While P2 is held, P1's
//      original stops its own melee. Beats run on any script call while waiting. The no-restart rule only covers the
//      workbench gun clips (r37 dropped P2's run-start clip with it).
// r41: zombie clip follow: every non-locomotion request on a P1 zombie's base layer is followed and its newest clip (not
//      movement, zombie_follow.hpp) is played on the copy, unless P2 owns that copy's action (P2's fight, a P2-owned grab, an
//      attack started on P2's PC). Death beats give the copy P1's death clip as its special death anim. A grab that pairs the
//      other player's character as the defender is refused on each PC (the held player's PC owns its grab).
// r42: follow does not wait for a request: every mapped original is looked at every beat (Sync::FeedSender), so clips the
//      motion matcher starts (traversal packs, spawn moves) are mirrored too; traversal packs are actions, not movement.
//      A free copy stuck in a non-movement pose takes P1's next locomotion request (Sync::ApplyCommands).
// A beat says "this character plays clip X at phase p, lined up at frame F" and repeats every 100 ms; the receiver
// reconciles to the latest beat: start (animate_ 0x1879350, keyword 10 = frame, 58 = start phase), keep, resync when the
// phase drifts, release when beats stop. r34 also mirrors the settings the hideout scripts pass (blend times etc.), captured
// in the animate_ body (0x187d0f0) for the sender's own player. Holds expire on their own (500 ms after the last refresh).
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <windows.h>
#include "hub_moves.hpp"
#include "actor_moves.hpp"
#include "hub_mirror.hpp"
#include "hub_alt.hpp"
#include "hub_r38.hpp"
#include "zombie_follow.hpp" // r41
#include "command_probe.hpp"

namespace nr_enemy::hub {
using Clock=std::uint64_t;
inline constexpr unsigned PayloadBytes=224,WireBytes=256,MaxKeys=8,ZombieTracks=16,Subjects=24;
inline constexpr Clock BeatMs=100,TrackMs=600000,FreshMs=400,HoldMs=500,RestartMs=700,CallGapMs=150,FrozenMs=300,ResyncMs=1500,LatencyMs=60;
inline constexpr Clock HoldOnlyMs=600,DefendMs=1800,AttackMs=60;inline constexpr unsigned EndBeats=3,GrabRestarts=8; // r35; r36 AttackMs 1500 -> 60
// r36: P2's replayed moves make their melee request inside the replay call (r35: 22/22 in the same ms); 1.5 s also kept a
//      hit reaction P1's zombie made on P2's character 109 ms later.
inline constexpr float MaxReach=2.5f,MaxReachLong=4.0f,MaxReachRise=1.8f; // r35
// r37: P1 does not replay P2's moves on a zombie this long after it was last seen in a connected grab stage or its outcome.
// r36: P2's last moves on the stalker reached P1 about 6-8 s after its struggle ended (P1's loop had stalled), then the crash.
inline constexpr Clock StruggleGuardMs=10000;
inline bool AfterStruggle(Clock struggleAt,Clock now){return struggleAt&&now>=struggleAt&&now-struggleAt<StruggleGuardMs;}
// r37: zombie states whose clips the copy plays too (any clip of the state): P1's zombie's hit reactions, performances (bullet
// hits, spawns) and cover exit come from controller callers the command stream skips (r17), so copies were dragged through
// them (r34-r36 slide samples: hit reactions 3, performances 8, cover exit not mirrored).
inline constexpr std::uint64_t ZombieHitReactionState=0x9d40ca58acc32304ULL,ZombiePerformanceState=0x17afd7ebb54c3a5bULL,CoverExitIdleState=0x70086e703def5ad3ULL;
inline bool ZombieOpenState(std::uint64_t s){return s==ZombieHitReactionState||s==ZombiePerformanceState||s==CoverExitIdleState;}
// r41 zombie clip follow: the newest clip of a followed (non-locomotion) state is mirrored unless it is movement ("-mm-").
// r38: copies showed 72 of 175 non-locomotion clips of the originals (attack -hit stages 27/76, between-attack idles 0/22,
// deaths 0/4; research/.../HITS-AND-ZOMBIE-ANIMATION-20261120.txt).
inline bool FollowClip(std::uint64_t sid){return sid&&!MovementClip(sid);}
// r41 deaths: an s_death-state beat carries P1's death clip; P2 sets it as the copy's special death anim before the kill.
inline constexpr std::uint64_t DeathState=0x44b587fec5b6de77ULL;
// r42 continuous follow: tracks the sender keeps for every mapped original without a request name this pseudo-state
// (FNV-1a 64 of "nr-zombie-continuous"; no game state has it). A track not seen for SeenMs is idle.
inline constexpr std::uint64_t ContinuousState=0x09be07a0c0bb2976ULL;inline constexpr Clock SeenMs=1000;
// r42 unstick: a free copy whose newest base clip is not movement (an end pose, e.g. its own spawn jump-down) while P1's
// zombie asks for a locomotion state takes that request (r41: 43 of 67 slide samples in the first seconds after takeover).
inline bool CopyStuck(std::uint64_t copyNewestClip){return FollowClip(copyNewestClip);}
// npc-set-special-death-anim (npc, SID, SID -> [npc+0x35d0]+0xb0/+0xb8) and the melee has-clip check (character, clip, action,
// attacker?; called twice by the melee action start 0xe3f760); FNV-1a of the first 40 bytes, and of bytes 5..40 after a jmp.
inline constexpr std::uintptr_t SpecialDeathRva=0x64a7f0,MeleeClipRva=0xe40a90;
inline constexpr std::uint64_t SpecialDeathPin=0x1d9e9e1a436a009dULL,SpecialDeathTail=0x359a7c768c3bc154ULL,MeleeClipPin=0x63e81ce9ea069086ULL;
// r41 grabs: with both infected-melee packages loaded (NoReturnOnline r41), this PC's game could pair the other player's
// character in a grab as the defender; the held player's PC owns its grab (r31/r36), so that struggle clip is reported
// missing, as the game did before the packages were loaded (r38: 3 refusals on P1, 2 on P2).
inline bool RefuseGrabDefender(bool attacker,bool peerCharacter,std::uint64_t sid){return !attacker&&peerCharacter&&GrabPlayerTrack(sid);}
inline constexpr float MinFade=0.05f,DriftSeconds=0.35f,MaxStartPhase=0.95f;
inline constexpr std::uint32_t Magic=0x3248524e; // NRH2
inline constexpr std::uintptr_t AnimateRva=0x1879350,FrameRva=0xd45510,BodyRva=0x187d0f0;
inline constexpr std::uint64_t AnimatePin=0x521a2038e5d27d1eULL,AnimateTail=0xf81107b1bf7f6808ULL,FramePin=0xb2eb342a060046aaULL,FrameTail=0xd1ba2be17718ee25ULL,
    BodyPin=0x5b409ae20ec91f69ULL;
// animate_ keywords (names from the body's own messages): 10 ap-ref (BoundFrame*), 57 start-frame, 58 start phase (same field),
// 20 end-frame / 22 end phase, 56 speed-pct, 76 desired-duration-sec, 61 stick-abort-frame, 83 bind-to-horse (pointer); 33 invalid.
inline constexpr std::int32_t KeyAlignFrame=10,KeyStartFrame=57,KeyStartPhase=58,KeyBindHorse=83,KeyInvalid=33,KeyCount=92;
enum Kind : std::uint8_t {KindPlayer=1,KindZombie=2,KindGrab=3};
inline bool KeyAllowed(std::int32_t k){return k>=0&&k<KeyCount&&k!=KeyInvalid&&k!=KeyAlignFrame&&k!=KeyBindHorse&&k!=KeyStartFrame&&k!=KeyStartPhase;}

struct Beat {
    bool host{};std::uint64_t hostBoot{},joinBoot{},serial{};std::uint8_t kind{KindPlayer};std::uint64_t spawner{};std::uint16_t occurrence{};
    std::uint64_t sid{},state{},sid2{};std::array<float,3> pos{};std::array<float,4> rot{0,0,0,1};float phase{},phase2{};bool hasFrame{},ending{};
    std::uint8_t keyCount{};std::array<std::int32_t,MaxKeys> keys{};std::array<std::uint64_t,MaxKeys> values{};
    bool operator==(const Beat&)const=default;
};
inline bool Finite(float v){return std::isfinite(v)&&std::fabs(v)<100000.f;}
inline bool UnitQuat(const std::array<float,4>& q){float n{};for(const float v:q){if(!std::isfinite(v))return false;n+=v*v;}return std::fabs(n-1.f)<0.02f;}
inline bool PhaseOk(float p){return std::isfinite(p)&&p>=0.f&&p<=1.5f;}
// r35 flipped lists. Player: a script/backpack state sends every clip but movement; hit states only the client's own hit reactions.
// r36: both PCs send their own hit reactions (r35: only the client; P2's PC showed its own hit reactions on P1's character).
inline bool PlayerClip(std::uint64_t sid,std::uint64_t state,bool){
    if(!sid)return false;if(State(state))return !PlayerExcludedClip(sid);
    return HitState(state)&&HitReaction(sid);}
inline bool ZombieMirrorState(std::uint64_t s){return (ZombieState(s)&&s!=CoverHitReaction&&s!=RagdollRecovery)||ZombieOpenState(s);} // r37 open states
inline bool ZombieClip(std::uint64_t sid){return ZombieAnimation(sid)||In(ZombieExtra,sid);}
inline bool Valid(const Beat& b){
    if(!b.hostBoot||!b.joinBoot||b.hostBoot==b.joinBoot||!b.serial||!PhaseOk(b.phase)||!PhaseOk(b.phase2))return false;
    if(b.kind==KindPlayer){if(!PlayerClip(b.sid,b.state,b.host)||b.spawner||b.occurrence||b.sid2||b.phase2!=0.f)return false;}
    else if(b.kind==KindZombie){if(!b.state||!b.spawner||b.sid2||b.phase2!=0.f||b.ending)return false;
        // r35: sid 0 = hold only (cover/traversal); r37: any clip in an open state; r41: any non-movement clip of a followed state
        if(!b.sid){if(!ZombieMirrorState(b.state)||b.phase!=0.f)return false;}
        else if(ZombieMirrorState(b.state)&&!ZombieOpenState(b.state)){if(!ZombieClip(b.sid))return false;}
        else if(!FollowClip(b.sid))return false;}
    else if(b.kind==KindGrab){if(!GrabZombieTrack(b.sid)||!GrabPlayerTrack(b.sid2)||!b.spawner||b.state||b.ending)return false;}
    else return false;
    if(b.hasFrame){for(const float v:b.pos)if(!Finite(v))return false;if(!UnitQuat(b.rot))return false;}
    else if(b.pos!=std::array<float,3>{}||b.rot!=std::array<float,4>{0,0,0,1})return false;
    if(b.keyCount>MaxKeys||(b.kind!=KindPlayer&&b.keyCount))return false;
    for(unsigned i=0;i<MaxKeys;++i){if(i<b.keyCount){if(!KeyAllowed(b.keys[i]))return false;}else if(b.keys[i]||b.values[i])return false;}
    return true;
}
inline bool Used(const Beat& b){return b.sid||b.spawner;} // r35: a hold-only beat has no clip
inline bool IsWire(std::span<const std::uint8_t> w){return w.size()>=4&&w[0]=='N'&&w[1]=='R'&&w[2]=='H'&&w[3]=='2';}
inline std::array<std::uint8_t,PayloadBytes> Encode(const Beat& b){
    std::array<std::uint8_t,PayloadBytes> o{};unsigned at{};
    const auto put=[&](std::uint64_t v,unsigned n){for(unsigned i=0;i<n;++i)o[at++]=static_cast<std::uint8_t>(v>>(i*8));};
    const auto real=[&](float v){put(std::bit_cast<std::uint32_t>(v),4);};
    put(Magic,4);put(2,1);put(b.host?1:2,1);put(b.kind,1);put((b.hasFrame?1:0)|(b.ending?2:0),1);
    put(b.hostBoot,8);put(b.joinBoot,8);put(b.serial,8);put(b.spawner,8);put(b.occurrence,2);put(b.sid,8);put(b.state,8);put(b.sid2,8);
    for(const float v:b.pos)real(v);for(const float v:b.rot)real(v);real(b.phase);real(b.phase2);put(b.keyCount,1);
    for(unsigned i=0;i<MaxKeys;++i){put(static_cast<std::uint32_t>(b.keys[i]),4);put(b.values[i],8);}
    return o;
}
inline bool Decode(std::span<const std::uint8_t> w,Beat& out){
    if(w.size()!=PayloadBytes||!IsWire(w))return false;unsigned at{};
    const auto get=[&](unsigned n){std::uint64_t v{};for(unsigned i=0;i<n;++i)v|=std::uint64_t(w[at++])<<(i*8);return v;};
    const auto real=[&](){return std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));};
    get(4);if(get(1)!=2)return false;Beat b;const auto role=get(1);b.kind=static_cast<std::uint8_t>(get(1));const auto frame=get(1);
    if((role!=1&&role!=2)||frame>3)return false;b.host=role==1;b.hasFrame=(frame&1)!=0;b.ending=(frame&2)!=0;
    b.hostBoot=get(8);b.joinBoot=get(8);b.serial=get(8);b.spawner=get(8);b.occurrence=static_cast<std::uint16_t>(get(2));b.sid=get(8);b.state=get(8);b.sid2=get(8);
    for(float& v:b.pos)v=real();for(float& v:b.rot)v=real();b.phase=real();b.phase2=real();b.keyCount=static_cast<std::uint8_t>(get(1));
    for(unsigned i=0;i<MaxKeys;++i){b.keys[i]=static_cast<std::int32_t>(static_cast<std::uint32_t>(get(4)));b.values[i]=get(8);}
    for(;at<w.size();++at)if(w[at])return false;
    if(!Valid(b))return false;out=b;return true;
}
// The request's frame: params +0x30 position (x,y,z), +0x40 rotation quaternion.
inline bool FrameOf(const std::uint8_t* params,std::array<float,3>& pos,std::array<float,4>& rot){
    if(!params)return false;std::memcpy(pos.data(),params+0x30,12);std::memcpy(rot.data(),params+0x40,16);
    for(const float v:pos)if(!Finite(v))return false;return UnitQuat(rot);
}
inline std::uint64_t Fnv(const unsigned char* p,std::size_t n){std::uint64_t h=0xcbf29ce484222325ULL;for(std::size_t i=0;i<n;++i)h=(h^p[i])*0x100000001b3ULL;return h;}
inline bool Pinned(std::uintptr_t at,std::uint64_t full,std::uint64_t tail){
    std::array<unsigned char,40> head{};if(!segmented::probe::SehRead(at,head.data(),head.size()))return false;
    return Fnv(head.data(),40)==full||(tail&&head[0]==0xe9&&Fnv(head.data()+5,35)==tail);
}
inline float YawOf(const std::array<float,4>& q){return 2.f*std::atan2(q[1],q[3]);} // yaw-only frames (x,z ~ 0)
// r46: a request's ap frame is used only near its own character. r45 play 1: attack tells of P1's zombies carried position
// (0, 0, 0) with a yaw; P2 aligned the copy at the world origin (280-1,020 m away) and the P1 action hold kept it there 1-4 s.
inline constexpr float FrameNearM=10.f;
inline bool ZeroPosition(const std::array<float,3>& p){return std::fabs(p[0])<0.01f&&std::fabs(p[1])<0.01f&&std::fabs(p[2])<0.01f;}
inline bool NearFrame(const std::array<float,3>& p,const std::array<float,3>* at){
    if(ZeroPosition(p))return false;if(!at||ZeroPosition(*at))return true; // the character's place unknown: the origin check only
    const float dx=p[0]-(*at)[0],dy=p[1]-(*at)[1],dz=p[2]-(*at)[2];return dx*dx+dy*dy+dz*dz<=FrameNearM*FrameNearM;
}
// The phase the sender has reached now: its last phase plus its measured rate over the beat's age and the network delay.
inline float StartPhase(float phase,float rate,Clock receivedAt,Clock now){
    if(!(rate>0.f)||!std::isfinite(rate))return (std::min)(phase,MaxStartPhase);
    const float age=static_cast<float>((now>=receivedAt?now-receivedAt:0)+LatencyMs)/1000.f;
    return (std::clamp)(phase+rate*age,0.f,MaxStartPhase);
}
// Seconds between two phases of a clip that plays at rate phase/s; a difference of more than half a clip is a loop wrap.
inline float DriftOf(float expected,float actual,float rate){
    if(!(rate>0.01f))return 0.f;float d=expected-actual;if(d>0.5f)d-=1.f;else if(d<-0.5f)d+=1.f;return d/rate;
}
// Where a clip is played (one of the first track instances of these layers), or -1.
inline float PhaseOn(const std::uintptr_t* layers,unsigned n,std::uint64_t sid){
    for(unsigned l=0;l<n;++l){if(!layers[l])continue;segmented::probe::Top t{};if(!segmented::probe::ReadTop(layers[l],t,segmented::probe::SehRead))continue;
        for(unsigned i=0;i<(t.count<4?t.count:4u);++i)if(t.sid[i]==sid&&t.fade[i]>MinFade&&std::isfinite(t.phase[i]))return t.phase[i];}
    return -1.f;
}

// The first clip of these layers that 'accept' takes (blended in), with its phase.
inline bool FindOn(const std::uintptr_t* layers,unsigned n,bool(*accept)(std::uint64_t),std::uint64_t& sid,float& phase){
    for(unsigned l=0;l<n;++l){if(!layers[l])continue;segmented::probe::Top t{};if(!segmented::probe::ReadTop(layers[l],t,segmented::probe::SehRead))continue;
        for(unsigned i=0;i<(t.count<4?t.count:4u);++i)if(accept(t.sid[i])&&t.fade[i]>MinFade){sid=t.sid[i];phase=std::isfinite(t.phase[i])?(std::clamp)(t.phase[i],0.f,1.f):0.f;return true;}}
    return false;
}
struct Log {
    std::atomic<std::uint64_t> tracked{},trackedReplica{},polls{},readFailed{},beats{},beatChanges{},sent{},sendSkipped{},received{},rejected{},duplicates{},stale{},
        holds{},released{},started{},startFailed{},startNoFrame{},restarts{},resyncs{},noReplica{},pinRefused{},frozen{},held{},unlisted{},lastAnswer{},lastSid{},lastSentSid{},
        captured{},captureKeys{},zombieTracked{},zombieBeats{},zombieStarted{},zombieFailed{},zombieNoCopy{},zombieResyncs{},zombieHolds{},
        grabBeats{},grabStarted{},grabFailed{},grabNoEnemy{},grabNoPeer{},grabResyncs{},grabMissingTracks{},lockSkipped{},
        endSent{},endings{},hitBeats{},holdOnly{},holdOnlyReceived{},peerHitRefused{},peerMeleeRefused{},peerMeleeKept{}, // r35
        noRequest{},keysDropped{},grabAlt{},urgent{}, // r36
        abandoned{},zombieLocal{},grabEarly{},holdsOnReceive{}, // r37
        grabZombieCancels{},beatsFast{}, // r38
        zombieFollow{},zombieTook{},zombieNoRequest{},deathAnims{},deathAnimFailed{},deathAnimNoCopy{},attacksFollowed{},followAttacksOff{}, // r41
        zombieContinuous{},zombieNoTrack{}, // r42
        zombieFarFrame{},frameFarDropped{}; // r46: frames not sent (P1) / dropped by Animate (P2)
    std::atomic<bool> pinned{},pinChecked{},bodyHooked{};
    std::string Json()const{
        const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
        char sid[96]{};std::snprintf(sid,sizeof sid,"\"0x%llx\",\"lastSentSid\":\"0x%llx\"",static_cast<unsigned long long>(lastSid.load()),static_cast<unsigned long long>(lastSentSid.load()));
        return std::string("{\"build\":\"r42\",\"pinned\":")+(pinned.load()?"true":"false")+",\"pinChecked\":"+(pinChecked.load()?"true":"false")+",\"bodyHooked\":"+(bodyHooked.load()?"true":"false")
            +",\"tracked\":"+n(tracked)+",\"trackedReplica\":"+n(trackedReplica)+",\"polls\":"+n(polls)+",\"readFailed\":"+n(readFailed)+",\"beats\":"+n(beats)+",\"beatChanges\":"+n(beatChanges)
            +",\"sent\":"+n(sent)+",\"sendSkipped\":"+n(sendSkipped)+",\"received\":"+n(received)+",\"rejected\":"+n(rejected)+",\"duplicates\":"+n(duplicates)+",\"stale\":"+n(stale)
            +",\"holds\":"+n(holds)+",\"released\":"+n(released)+",\"started\":"+n(started)+",\"startFailed\":"+n(startFailed)+",\"startNoFrame\":"+n(startNoFrame)
            +",\"restarts\":"+n(restarts)+",\"resyncs\":"+n(resyncs)+",\"noReplica\":"+n(noReplica)+",\"pinRefused\":"+n(pinRefused)+",\"frozen\":"+n(frozen)+",\"held\":"+n(held)
            +",\"unlisted\":"+n(unlisted)+",\"captured\":"+n(captured)+",\"captureKeys\":"+n(captureKeys)
            +",\"zombieTracked\":"+n(zombieTracked)+",\"zombieBeats\":"+n(zombieBeats)+",\"zombieStarted\":"+n(zombieStarted)+",\"zombieFailed\":"+n(zombieFailed)
            +",\"zombieNoCopy\":"+n(zombieNoCopy)+",\"zombieResyncs\":"+n(zombieResyncs)+",\"zombieHolds\":"+n(zombieHolds)
            +",\"grabBeats\":"+n(grabBeats)+",\"grabStarted\":"+n(grabStarted)+",\"grabFailed\":"+n(grabFailed)+",\"grabNoEnemy\":"+n(grabNoEnemy)+",\"grabNoPeer\":"+n(grabNoPeer)
            +",\"grabResyncs\":"+n(grabResyncs)+",\"grabMissingTracks\":"+n(grabMissingTracks)+",\"lockSkipped\":"+n(lockSkipped)
            +",\"endSent\":"+n(endSent)+",\"endings\":"+n(endings)+",\"hitBeats\":"+n(hitBeats)+",\"holdOnly\":"+n(holdOnly)+",\"holdOnlyReceived\":"+n(holdOnlyReceived)
            +",\"peerHitRefused\":"+n(peerHitRefused)+",\"peerMeleeRefused\":"+n(peerMeleeRefused)+",\"peerMeleeKept\":"+n(peerMeleeKept)
            +",\"noRequest\":"+n(noRequest)+",\"keysDropped\":"+n(keysDropped)+",\"grabAlt\":"+n(grabAlt)+",\"urgent\":"+n(urgent)+",\"abandoned\":"+n(abandoned)+",\"zombieLocal\":"+n(zombieLocal)+",\"grabEarly\":"+n(grabEarly)+",\"holdsOnReceive\":"+n(holdsOnReceive)+",\"grabZombieCancels\":"+n(grabZombieCancels)+",\"beatsFast\":"+n(beatsFast)
            +",\"zombieFollow\":"+n(zombieFollow)+",\"zombieTook\":"+n(zombieTook)+",\"zombieNoRequest\":"+n(zombieNoRequest)+",\"deathAnims\":"+n(deathAnims)+",\"deathAnimFailed\":"+n(deathAnimFailed)+",\"deathAnimNoCopy\":"+n(deathAnimNoCopy)+",\"attacksFollowed\":"+n(attacksFollowed)+",\"followAttacksOff\":"+n(followAttacksOff)+",\"zombieContinuous\":"+n(zombieContinuous)+",\"zombieNoTrack\":"+n(zombieNoTrack)+",\"zombieFarFrame\":"+n(zombieFarFrame)+",\"frameFarDropped\":"+n(frameFarDropped)
            +",\"lastAnswer\":"+n(lastAnswer)+",\"lastSid\":"+sid+"}";
    }
};
inline Log log;

// One timeline line per change, drained by the status thread (NoReturnHubAnims.jsonl).
struct Note {Clock at{};std::uint8_t kind{},subject{};std::uint64_t spawner{},sid{},answer{};std::array<float,3> pos{};float yaw{},phase{};};
enum NoteKind : std::uint8_t {NoteSend=1,NoteStart=2,NoteRestart=3,NoteRelease=4,NoteFailed=5,NoteResync=6,NoteUnlisted=7,NoteCapture=8,NoteEnd=9,NoteReach=10,NoteFar=11,NoteRefused=12,NoteNoRequest=13,NoteAlt=14};
class Notes {
    SRWLOCK lock_=SRWLOCK_INIT;std::array<Note,96> ring_{};unsigned count_{};
public:
    std::atomic<std::uint64_t> dropped{};
    void Add(const Note& n){if(!TryAcquireSRWLockExclusive(&lock_)){++dropped;return;}if(count_<ring_.size())ring_[count_++]=n;else ++dropped;ReleaseSRWLockExclusive(&lock_);}
    std::string Drain(){
        std::array<Note,96> copy{};unsigned n{};AcquireSRWLockExclusive(&lock_);copy=ring_;n=count_;count_=0;ReleaseSRWLockExclusive(&lock_);
        static constexpr const char* kinds[]{"?","send","start","restart","release","failed","resync","unlisted","capture","end","reach","far","refused","norequest","alt"};
        static constexpr const char* subjects[]{"?","player","zombie","grab"};std::string o;
        for(unsigned i=0;i<n;++i){const auto& x=copy[i];char b[320]{};
            std::snprintf(b,sizeof b,"{\"t\":%llu,\"kind\":\"%s\",\"subject\":\"%s\",\"spawner\":\"0x%llx\",\"sid\":\"0x%llx\",\"answer\":\"0x%llx\",\"pos\":[%.3f,%.3f,%.3f],\"yaw\":%.3f,\"phase\":%.3f}\n",
                static_cast<unsigned long long>(x.at),x.kind<15?kinds[x.kind]:"?",x.subject<4?subjects[x.subject]:"?",static_cast<unsigned long long>(x.spawner),
                static_cast<unsigned long long>(x.sid),static_cast<unsigned long long>(x.answer),
                static_cast<double>(x.pos[0]),static_cast<double>(x.pos[1]),static_cast<double>(x.pos[2]),static_cast<double>(x.yaw),static_cast<double>(x.phase));o+=b;}
        return o;
    }
};
inline Notes notes;

// The settings the sender's own scripts passed to animate_ for a clip (captured in the body hook; scalars only).
class Capture {
    SRWLOCK lock_=SRWLOCK_INIT;std::uint64_t sid_{};std::uint8_t n_{};std::array<std::int32_t,MaxKeys> keys_{};std::array<std::uint64_t,MaxKeys> values_{};
public:
    std::atomic<std::uint64_t> localId{};
    // Body hook side (script thread): args' = [object, animation, key, value, ...].
    void Observe(std::uint32_t argc,const std::uint64_t* args){
        if(argc<2||!args)return;const auto id=localId.load(std::memory_order_relaxed);if(!id||args[0]!=id||!args[1]||PlayerExcludedClip(args[1]))return; // r35: any clip but movement
        std::array<std::int32_t,MaxKeys> k{};std::array<std::uint64_t,MaxKeys> v{};std::uint8_t n{};
        for(std::uint32_t i=2;i+1<argc&&n<MaxKeys;i+=2){const auto key=static_cast<std::int32_t>(static_cast<std::uint32_t>(args[i]));if(!KeyAllowed(key))continue;k[n]=key;v[n]=args[i+1];++n;}
        if(!TryAcquireSRWLockExclusive(&lock_))return;sid_=args[1];n_=n;keys_=k;values_=v;ReleaseSRWLockExclusive(&lock_);
        ++log.captured;log.captureKeys+=n;
    }
    void Fill(Beat& b){AcquireSRWLockShared(&lock_);if(sid_==b.sid){b.keyCount=n_;b.keys=keys_;b.values=values_;}ReleaseSRWLockShared(&lock_);}
};
inline Capture capture;

// r35: this PC's role (Channel::Link). The client also sends its own hit reactions, which the host refuses locally.
inline std::atomic<bool> hostRole{};
// Sender (each PC, its own player): hook side remembers the base layer, its state and frame; the status thread reads the clip.
class Sender {
    SRWLOCK lock_=SRWLOCK_INIT;std::uintptr_t layer_{};std::uint64_t state_{};std::array<float,3> pos_{};std::array<float,4> rot_{0,0,0,1};bool frame_{};Clock at_{},pollAt_{};
    Beat current_{},ending_{};Clock currentAt_{};unsigned endLeft_{};std::uint64_t lastSid_{},phaseSid_{},unlisted_{};float phase_{};Clock phaseAt_{};
    // r35: when the clip stops (movement blends in over it, the state changes, or it froze), its last beat goes out EndBeats
    // times marked ending, so the receiver hands the character back at once (r34: 400 ms of silence, then a snap).
    void End(Clock now){
        lastSid_=0;
        if(!endLeft_){current_={};return;}
        if(endLeft_==EndBeats)notes.Add({now,NoteEnd,KindPlayer,0,ending_.sid,0,{},0,ending_.phase});
        --endLeft_;current_=ending_;currentAt_=now;++log.endSent;
    }
public:
    std::atomic<std::uintptr_t> replicaLayer{};
    std::atomic<std::uint64_t> replicaScriptRequests{}; // r36: script requests on the other player's character (a start took)
    // r35: every non-movement request on a player's base layer (r34: hideout states only, so a stale state could remain).
    void Track(unsigned player,std::uint64_t state,std::uintptr_t layer,std::uint64_t layerName,const std::uint8_t* params,Clock now){
        if(!layer||layerName!=BaseLayer)return;
        if(player==1){if(State(state))replicaScriptRequests.fetch_add(1,std::memory_order_relaxed); // r36: animate_ requests synchronously
            if(replicaLayer.exchange(layer,std::memory_order_relaxed)!=layer)++log.trackedReplica;return;}
        if(player!=0)return;
        std::array<float,3> p{};std::array<float,4> q{0,0,0,1};const bool f=State(state)&&FrameOf(params,p,q);
        AcquireSRWLockExclusive(&lock_);
        layer_=layer;state_=state;at_=now;frame_=f;pos_=f?p:std::array<float,3>{};rot_=f?q:std::array<float,4>{0,0,0,1};
        ReleaseSRWLockExclusive(&lock_);if(State(state)||HitState(state))++log.tracked;
    }
    // Status thread, every loop pass (works every BeatMs).
    void Poll(Clock now){
        if(pollAt_&&now>=pollAt_&&now-pollAt_<BeatMs)return;pollAt_=now;++log.polls;
        AcquireSRWLockShared(&lock_);const auto layer=layer_;const auto state=state_;const auto at=at_;const auto frame=frame_;const auto pos=pos_;const auto rot=rot_;ReleaseSRWLockShared(&lock_);
        const bool host=hostRole.load(std::memory_order_relaxed);
        if(!layer||now<at||now-at>TrackMs||!(State(state)||HitState(state))){End(now);return;} // r36: the host sends its hit reactions too
        segmented::probe::Top t{};if(!segmented::probe::ReadTop(layer,t,segmented::probe::SehRead)){++log.readFailed;End(now);return;}
        // r35: the newest clip blended in (instances are newest first): once movement blends in over the clip, it has ended.
        Beat b{};
        for(unsigned i=0;i<(t.count<4?t.count:4u);++i)if(t.sid[i]&&t.fade[i]>MinFade){b.sid=t.sid[i];b.phase=std::isfinite(t.phase[i])?(std::clamp)(t.phase[i],0.f,1.f):0.f;break;}
        if(!b.sid){End(now);return;}
        if(!PlayerClip(b.sid,state,host)){
            if(State(state)&&b.sid!=unlisted_&&now-at<10000){unlisted_=b.sid;++log.unlisted;notes.Add({now,NoteUnlisted,KindPlayer,0,b.sid,state,{},0,b.phase});}
            End(now);return;}
        // A finished clip can stay on the layer: it plays only while its phase moves. Under the inventory state a clip held at
        // its end is the backpack menu pose (r34), so it keeps beating.
        if(b.sid!=phaseSid_||std::fabs(b.phase-phase_)>1e-5f){phaseSid_=b.sid;phase_=b.phase;phaseAt_=now;}
        else if(now>=phaseAt_&&now-phaseAt_>=FrozenMs){
            if(!(state==InventoryIntro&&b.phase>=0.9f)){++log.frozen;End(now);return;}
            ++log.held;}
        b.kind=KindPlayer;b.state=state;b.hasFrame=frame;if(frame){b.pos=pos;b.rot=rot;}capture.Fill(b);
        if(b.sid!=lastSid_){lastSid_=b.sid;++log.beatChanges;log.lastSentSid=b.sid;if(HitState(state))++log.hitBeats;
            notes.Add({now,NoteSend,KindPlayer,0,b.sid,b.keyCount,b.pos,YawOf(b.rot),b.phase});}
        current_=b;currentAt_=now;++log.beats;ending_=b;ending_.ending=true;endLeft_=EndBeats;
    }
    bool Current(Clock now,Beat& out)const{if(!current_.sid||now<currentAt_||now-currentAt_>3*BeatMs)return false;out=current_;return true;}
};
inline Sender sender;

// Host (P1): its zombies' cover/traversal clips. Hook side tracks the layer and frame of each zombie's request in such a
// state; the status thread reads what that layer plays.
class ZombieSender {
    struct Entry {std::uint64_t spawner{},state{};std::uint16_t occurrence{};std::uintptr_t layer{};std::array<float,3> pos{};std::array<float,4> rot{0,0,0,1};bool frame{},mirror{};Clock at{},seenAt{}; // r42 seenAt: last FeedSender pass that saw this original mapped
        std::uint64_t phaseSid{};float phase{};Clock phaseAt{};Beat current{};Clock currentAt{};};
    SRWLOCK lock_=SRWLOCK_INIT;std::array<Entry,ZombieTracks> tracks_{};Clock pollAt_{};
    std::atomic<bool> urgent_{},urgentSend_{}; // r36: a new cover/traversal request skips the 100 ms beat on both sides
public:
    // r35: every request of a host zombie: a cover/traversal state starts (or refreshes) its track; any other request on that
    // layer ends it (r34 kept the last cover state, which only its short clip list made safe).
    // r41: follow = a request on the zombie's base layer whose caller is not locomotion (RequestAfter): that state is followed.
    // r46: at = the zombie's own position (null: unknown); a frame not near it, or at the world origin, is not sent.
    void Track(std::uint64_t spawner,std::uint16_t occurrence,std::uint64_t state,std::uintptr_t layer,const std::uint8_t* params,Clock now,bool follow=false,
               const std::array<float,3>* at=nullptr){
        if(!layer||!spawner)return;const bool mirror=ZombieMirrorState(state)||follow;
        std::array<float,3> p{};std::array<float,4> q{0,0,0,1};bool f=mirror&&FrameOf(params,p,q);
        if(f&&!NearFrame(p,at)){f=false;++log.zombieFarFrame;}
        AcquireSRWLockExclusive(&lock_);
        Entry* slot=nullptr;
        for(auto& t:tracks_)if(t.spawner==spawner&&t.occurrence==occurrence){slot=&t;break;}
        // r42: another request no longer ends the track (follow is continuous): its state now decides the rules, and a movement
        // clip on top sends nothing (r35-r41 ended it here, so clips started without a request were never seen).
        if(!mirror){if(slot&&slot->layer==layer&&slot->mirror){slot->state=state;slot->frame=false;slot->at=now;}ReleaseSRWLockExclusive(&lock_);return;}
        // r41: every zombie's actions are tracked now: a stale slot, else one whose action ended, else the oldest is reused
        // (r35 kept each for TrackMs, fine for cover only).
        if(!slot){for(auto& t:tracks_)if(!t.spawner||Idle(t,now)){slot=&t;break;}
            if(!slot)for(auto& t:tracks_)if(!t.mirror&&(!slot||t.at<slot->at))slot=&t;
            if(!slot)for(auto& t:tracks_)if(!slot||t.at<slot->at)slot=&t;
            if(slot)*slot={};}
        if(slot){if(!slot->mirror||slot->state!=state)urgent_.store(true,std::memory_order_relaxed); // r36
            slot->spawner=spawner;slot->occurrence=occurrence;slot->state=state;slot->layer=layer;slot->at=now;slot->frame=f;slot->mirror=true;
            slot->pos=f?p:std::array<float,3>{};slot->rot=f?q:std::array<float,4>{0,0,0,1};++log.zombieTracked;}
        ReleaseSRWLockExclusive(&lock_);
    }
    // r42: idle = not seen by FeedSender for SeenMs (a track never seen keeps the r35 TrackMs from its request).
    static bool Idle(const Entry& t,Clock now){if(t.seenAt)return now<t.seenAt||now-t.seenAt>SeenMs;return now<t.at||now-t.at>TrackMs;}
    // r42: every mapped original, each beat (Sync::FeedSender): a track exists for it even without a request, so clips the motion
    // matcher starts (traversal packs, spawn moves) are looked at too. A new track takes an idle slot, else the least recent one.
    __declspec(noinline) void Seen(std::uint64_t spawner,std::uint16_t occurrence,std::uintptr_t layer,Clock now){
        if(!layer||!spawner)return;AcquireSRWLockExclusive(&lock_);Entry* slot=nullptr;
        for(auto& t:tracks_)if(t.spawner==spawner&&t.occurrence==occurrence){slot=&t;break;}
        if(!slot){for(auto& t:tracks_)if(!t.spawner||Idle(t,now)){slot=&t;break;}
            if(slot){*slot={};slot->spawner=spawner;slot->occurrence=occurrence;slot->state=ContinuousState;slot->at=now;++log.zombieContinuous;}
            else ++log.zombieNoTrack;}
        if(slot){if(slot->layer!=layer){slot->layer=layer;slot->phaseSid=0;}slot->mirror=true;slot->seenAt=now;}
        ReleaseSRWLockExclusive(&lock_);
    }
    void Poll(Clock now){
        const bool urgent=urgent_.exchange(false,std::memory_order_relaxed);
        if(!urgent&&pollAt_&&now>=pollAt_&&now-pollAt_<BeatMs)return;pollAt_=now;if(urgent){urgentSend_.store(true,std::memory_order_relaxed);++log.urgent;}
        AcquireSRWLockExclusive(&lock_);
        for(auto& t:tracks_){
            t.current={};if(!t.spawner||!t.layer||!t.mirror||Idle(t,now))continue;
            segmented::probe::Top top{};if(!segmented::probe::ReadTop(t.layer,top,segmented::probe::SehRead))continue;
            Beat b{};float fade{};
            // r37: open states mirror the newest clip blended in, whatever it is; r41: so do followed states, unless that newest
            // clip is movement (the copy then stays on the stream). Cover/traversal states keep their clip lists and hold-only.
            const bool listed=ZombieMirrorState(t.state)&&!ZombieOpenState(t.state);
            for(unsigned i=0;i<(top.count<4?top.count:4u);++i){
                if(listed){if(!ZombieClip(top.sid[i]))continue;}
                else{if(!top.sid[i]||!(top.fade[i]>MinFade))continue;if(MovementClip(top.sid[i]))break;}
                b.sid=top.sid[i];b.phase=std::isfinite(top.phase[i])?(std::clamp)(top.phase[i],0.f,1.f):0.f;fade=top.fade[i];break;}
            b.kind=KindZombie;b.spawner=t.spawner;b.occurrence=t.occurrence;b.state=t.state;b.hasFrame=t.frame;if(t.frame){b.pos=t.pos;b.rot=t.rot;}
            if(!b.sid||!(fade>MinFade)){t.phaseSid=0;
                // r35: P1's zombie asked for cover/traversal and its clip is not on the layer yet: the copy stops following now.
                if(listed&&now-t.at<HoldOnlyMs){b.sid=0;b.phase=0.f;t.current=b;t.currentAt=now;++log.holdOnly;}
                continue;}
            if(b.sid!=t.phaseSid||std::fabs(b.phase-t.phase)>1e-5f){t.phaseSid=b.sid;t.phase=b.phase;t.phaseAt=now;}
            else if(now>=t.phaseAt&&now-t.phaseAt>=FrozenMs)continue;
            t.current=b;t.currentAt=now;++log.zombieBeats;if(!listed)++log.zombieFollow;
        }
        ReleaseSRWLockExclusive(&lock_);
    }
    bool TakeUrgentSend(){return urgentSend_.exchange(false,std::memory_order_relaxed);} // r36
    template<class Fn> void ForEachCurrent(Clock now,Fn&& fn){
        AcquireSRWLockShared(&lock_);std::array<Beat,ZombieTracks> due{};unsigned n{};
        for(const auto& t:tracks_)if(Used(t.current)&&now>=t.currentAt&&now-t.currentAt<=3*BeatMs)due[n++]=t.current;
        ReleaseSRWLockShared(&lock_);for(unsigned i=0;i<n;++i)fn(due[i]);
    }
};
inline ZombieSender zombies;

// Client (P2): while P2 is held, both tracks of the struggle (set by the interaction poll on the game thread).
class GrabSender {
    SRWLOCK lock_=SRWLOCK_INIT;Beat current_{};Clock at_{};std::uint64_t stage_{}; // r38: player stage last noted
public:
    void Set(const Beat& b,Clock now){AcquireSRWLockExclusive(&lock_);current_=b;at_=now;const bool fresh=b.sid2!=stage_;stage_=b.sid2;ReleaseSRWLockExclusive(&lock_);++log.grabBeats;
        if(fresh)notes.Add({now,NoteSend,KindGrab,b.spawner,b.sid2,b.sid,b.pos,YawOf(b.rot),b.phase2});} // r38: first beat of each stage
    bool Current(Clock now,Beat& out){AcquireSRWLockShared(&lock_);const bool ok=current_.sid&&now>=at_&&now-at_<=3*BeatMs;if(ok)out=current_;ReleaseSRWLockShared(&lock_);return ok;}
};
inline GrabSender grabs;

// Network thread: link from the join session (no run or encounter needed); the latest beat per subject, replay-protected.
class Channel {
    struct In {Beat beat{};Clock at{};float rate{};std::uint64_t rateSid{};float ratePhase{};Clock rateAt{};};
    SRWLOCK lock_=SRWLOCK_INIT;std::uint64_t hostBoot_{},joinBoot_{};bool host_{},present_{};std::uint64_t serial_{},top_{};Clock sendAt_{};
    std::array<In,Subjects> in_{};
    static bool Same(const Beat& a,std::uint8_t kind,std::uint64_t spawner,std::uint16_t occurrence){return a.kind==kind&&a.spawner==spawner&&a.occurrence==occurrence;}
public:
    void Link(std::uint64_t hostBoot,std::uint64_t joinBoot,bool host,bool present){
        AcquireSRWLockExclusive(&lock_);if(hostBoot!=hostBoot_||joinBoot!=joinBoot_||host!=host_){top_=0;in_={};}
        hostBoot_=hostBoot;joinBoot_=joinBoot;host_=host;present_=present;ReleaseSRWLockExclusive(&lock_);hostRole.store(host,std::memory_order_relaxed);
    }
    template<class Mac,class Send> void Send(Clock now,Mac&& mac,Send&& send){
        const bool urgent=zombies.TakeUrgentSend(); // r36: a zombie cover/traversal request does not wait for the beat
        if(!urgent&&sendAt_&&now>=sendAt_&&now-sendAt_<BeatMs)return;sendAt_=now;
        std::array<Beat,ZombieTracks+2> due{};unsigned n{};Beat b{};
        if(sender.Current(now,b))due[n++]=b;if(grabs.Current(now,b))due[n++]=b;
        zombies.ForEachCurrent(now,[&](const Beat& z){if(n<due.size())due[n++]=z;});
        if(!n)return;
        AcquireSRWLockShared(&lock_);const bool ok=present_&&hostBoot_&&joinBoot_&&hostBoot_!=joinBoot_;const bool host=host_;const auto hb=hostBoot_,jb=joinBoot_;ReleaseSRWLockShared(&lock_);
        if(!ok){log.sendSkipped+=n;return;}
        for(unsigned i=0;i<n;++i){auto x=due[i];x.host=host;x.hostBoot=hb;x.joinBoot=jb;x.serial=++serial_;if(!Valid(x)){++log.sendSkipped;continue;}
            const auto payload=Encode(x);const auto sig=mac(std::span<const std::uint8_t>(payload));
            std::array<std::uint8_t,WireBytes> wire{};std::copy(payload.begin(),payload.end(),wire.begin());std::copy(sig.begin(),sig.end(),wire.begin()+PayloadBytes);
            if(send(wire))++log.sent;}
    }
    bool Receive(const Beat& b,Clock now){ // r37: true when the beat was stored
        AcquireSRWLockExclusive(&lock_);bool stored=false;
        if(!present_||b.hostBoot!=hostBoot_||b.joinBoot!=joinBoot_||b.host==host_)++log.rejected;
        else if(b.serial<=top_)++log.duplicates;
        else {top_=b.serial;In* slot=nullptr;
            for(auto& x:in_)if(Used(x.beat)&&Same(x.beat,b.kind,b.spawner,b.occurrence)){slot=&x;break;}
            if(!slot)for(auto& x:in_)if(!Used(x.beat)||now<x.at||now-x.at>FreshMs){slot=&x;*slot={};break;}
            if(slot){
                // Rate (phase per second) from two beats of the same clip; a backwards step is a loop wrap and is skipped.
                if(slot->rateSid==b.sid&&slot->rateAt&&now>slot->rateAt&&b.phase>slot->ratePhase){
                    const float r=(b.phase-slot->ratePhase)*1000.f/static_cast<float>(now-slot->rateAt);if(std::isfinite(r)&&r<3.f)slot->rate=r;}
                else if(slot->rateSid!=b.sid)slot->rate=0;
                slot->rateSid=b.sid;slot->ratePhase=b.phase;slot->rateAt=now;slot->beat=b;slot->at=now;++log.received;stored=true;}
            else ++log.stale;}
        ReleaseSRWLockExclusive(&lock_);return stored;
    }
    // r38: a zombie or grab beat waits to be played (lets the script call site run the player outside the 50 ms sample).
    bool AnyFresh(Clock now){
        AcquireSRWLockShared(&lock_);bool any=false;
        if(present_)for(const auto& x:in_)if(Used(x.beat)&&(x.beat.kind==KindZombie||x.beat.kind==KindGrab)&&x.at&&now>=x.at&&now-x.at<=FreshMs){any=true;break;}
        ReleaseSRWLockShared(&lock_);return any;
    }
    bool Latest(std::uint8_t kind,std::uint64_t spawner,std::uint16_t occurrence,Clock now,Beat& out,float& rate,Clock& at){
        AcquireSRWLockShared(&lock_);bool ok=false;
        if(present_)for(const auto& x:in_)if(Used(x.beat)&&Same(x.beat,kind,spawner,occurrence)&&x.at&&now>=x.at&&now-x.at<=FreshMs){out=x.beat;rate=x.rate;at=x.at;ok=true;break;}
        ReleaseSRWLockShared(&lock_);return ok;
    }
    template<class Fn> void ForEachFresh(std::uint8_t kind,Clock now,Fn&& fn){
        std::array<In,Subjects> copy{};AcquireSRWLockShared(&lock_);const bool present=present_;copy=in_;ReleaseSRWLockShared(&lock_);if(!present)return;
        for(const auto& x:copy)if(Used(x.beat)&&x.beat.kind==kind&&x.at&&now>=x.at&&now-x.at<=FreshMs)fn(x.beat,x.rate,x.at);
    }
};
inline Channel channel;

// The join ASI points this at its NoReturnJoinPeerScriptedUntil export (GetTickCount64 ms; 0 = no hold). Two sources hold
// the other player's character: its hideout clip (Player) and, on P1, the struggle replayed on it (grab); the export is the later.
inline volatile LONG64* scriptedUntil{};
inline volatile LONG64* streamedHitUntil{};
inline std::atomic<Clock> hitPlayerUntil{};
inline std::atomic<Clock> holdPlayer{},holdGrab{},holdRevive{};
inline void Publish(){
    const Clock player=holdPlayer.load(),grab=(std::max)(holdGrab.load(),holdRevive.load()),hit=hitPlayerUntil.load();
    if(streamedHitUntil)InterlockedExchange64(streamedHitUntil,static_cast<LONG64>(hit&&hit==player&&grab<=GetTickCount64()?hit:0));
    if(scriptedUntil)InterlockedExchange64(scriptedUntil,static_cast<LONG64>((std::max)(player,grab)));
}
inline void HoldPeer(std::atomic<Clock>& source,Clock until){source.store(until,std::memory_order_relaxed);Publish();}

// r35 host: P2's character here shows P2's own hits and grabs (P2's beats); requests this PC's zombies cause on it are refused
// (Sync::RefusePeer). on: host in a valid world; defendUntil: a zombie's melee move aims at P2 (host send); attackUntil: a P2
// move is being replayed here (ReplayHost), so P2's own melee states stay.
// r36: on both PCs (the other player's character). The client sets no defendUntil, so there it refuses its own hit reactions
// on P1's character always (r35: 29, P1 had none) and melee pairing only while P1's grab is played on it (holdGrab).
struct Ownership {std::atomic<bool> on{};std::atomic<Clock> defendUntil{},attackUntil{};};
inline Ownership owner;
// 0 keep, 1 refuse (this PC's hit reaction), 2 refuse (melee pairing while a zombie attacks P2, or P2 is held here).
inline int PeerRefusal(std::uint64_t state,Clock now,Clock defendUntil,Clock attackUntil,Clock grabUntil){
    if(state==HitReactionState)return 1;
    if(state!=MeleeState&&state!=MeleeStateCustomAlign&&state!=MeleeStateNoAp)return 0;
    if(attackUntil&&now<attackUntil)return 0;
    return (defendUntil&&now<defendUntil)||(grabUntil&&now<grabUntil)?2:0;
}
// r35 client: a replayed attack of P1's zombie lands on this player only within reach on this PC's screen (r34: hits from afar).
inline bool InReach(std::uint64_t move,const std::array<float,3>& attacker,const std::array<float,3>& target,float& distance){
    const float dx=target[0]-attacker[0],dz=target[2]-attacker[2];distance=std::sqrt(dx*dx+dz*dz);
    if(!std::isfinite(distance))return true;
    return distance<=(LongReachMove(move)?MaxReachLong:MaxReach)&&std::fabs(target[1]-attacker[1])<=MaxReachRise;
}

// Receiver state for one played clip: started, seen playing, restarts and the last resync.
struct Played {
    std::uint64_t sid{};Clock startedAt{},resyncAt{},callAt{};unsigned restarts{};bool seen{};
    bool alt{},keysDropped{}; // r36: the grab subject plays the other character's variant (kept across stages); clip retried without settings
    bool dead{}; // r37: this clip made no request even without settings: no restarts until the next clip
    // What to do now for the latest beat of this clip: 0 nothing, 1 start, 2 restart (never took), 3 resync (phase drift).
    int Decide(std::uint64_t beatSid,float playingPhase,float expected,float rate,Clock now,unsigned maxRestarts=2){
        if(beatSid!=sid){sid=beatSid;restarts=0;seen=false;resyncAt=0;keysDropped=false;dead=false;return 1;}
        if(dead)return 0; // r37
        if(callAt&&now>=callAt&&now-callAt<CallGapMs)return 0;
        if(playingPhase>=0.f){seen=true;
            if(now>=startedAt&&now-startedAt>=RestartMs&&(!resyncAt||now-resyncAt>=ResyncMs)&&std::fabs(DriftOf(expected,playingPhase,rate))>DriftSeconds){resyncAt=now;return 3;}
            return 0;}
        // r34: a clip that already played here and ended is left alone (r33 re-played the backpack intro: double kneel).
        if(!seen&&now>=startedAt&&now-startedAt>=RestartMs&&restarts<maxRestarts){++restarts;return 2;}
        return 0;
    }
    void Called(Clock now,int what){callAt=now;if(what!=3)startedAt=now;}
};

// Receiver of the other player's hideout clips, game thread. Native: nr_enemy::Adapter (Animate).
class Player {
    Played played_{};bool active_{};int pin_=-1;std::uint64_t lastSid_{};
public:
    template<class Native> void Frame(std::uintptr_t game,Native& native,std::uint64_t replica,Clock now){
        Beat b{};float rate{};Clock at{};
        if(!channel.Latest(KindPlayer,0,0,now,b,rate,at)){
            if(active_){active_=false;played_={};HoldPeer(holdPlayer,0);++log.released;notes.Add({now,NoteRelease,KindPlayer,0,lastSid_,0,{},0,0});}
            return;}
        if(b.ending){ // r35: the sender's clip ended (movement blends in there): hand the character back now, not 400 ms later
            if(active_){active_=false;played_={};HoldPeer(holdPlayer,0);++log.released;++log.endings;notes.Add({now,NoteRelease,KindPlayer,0,b.sid,1,{},0,0});}
            return;}
        if(pin_<0){pin_=Pinned(game+AnimateRva,AnimatePin,AnimateTail)&&Pinned(game+FrameRva,FramePin,FrameTail)?1:0;log.pinned=pin_>0;log.pinChecked=true;}
        if(pin_<=0){++log.pinRefused;return;}
        if(!replica){++log.noReplica;return;}
        if(!active_){active_=true;++log.holds;}
        const bool streamedHit=HitReaction(b.sid);
        hitPlayerUntil.store(streamedHit?now+HoldMs:0);
        HoldPeer(holdPlayer,now+HoldMs);lastSid_=b.sid;
        const float expected=StartPhase(b.phase,rate,at,now);const auto layer=sender.replicaLayer.load(std::memory_order_relaxed);
        const float playing=layer?PhaseOn(&layer,1,b.sid):-1.f;
        const int what=played_.Decide(b.sid,playing,expected,rate,now);if(!what)return;
        std::uint64_t answer{};const float yaw=YawOf(b.rot);const auto before=sender.replicaScriptRequests.load(std::memory_order_relaxed);
        const int result=native.Animate(replica,b.sid,b.hasFrame&&!streamedHit,b.pos,yaw,expected,b.keys.data(),b.values.data(),played_.keysDropped?0u:b.keyCount,answer);
        played_.Called(now,what);
        // r36: animate_ answered but made no request on the character (r35: workbench disassemble/assemble on P2): noted, and tried
        // once more without the mirrored settings; otherwise the normal restart may still take (r35: the run-start clip did).
        if(result>0&&sender.replicaScriptRequests.load(std::memory_order_relaxed)==before){
            ++log.noRequest;notes.Add({now,NoteNoRequest,KindPlayer,0,b.sid,b.keyCount,b.pos,yaw,expected});
            if(b.keyCount&&!played_.keysDropped){played_.keysDropped=true;const auto again=sender.replicaScriptRequests.load(std::memory_order_relaxed);std::uint64_t retry{};
                if(native.Animate(replica,b.sid,b.hasFrame&&!streamedHit,b.pos,yaw,expected,nullptr,nullptr,0,retry)>0&&sender.replicaScriptRequests.load(std::memory_order_relaxed)!=again){
                    ++log.keysDropped;answer=retry;notes.Add({now,NoteAlt,KindPlayer,0,b.sid,0,b.pos,yaw,expected});}
                else if(WorkbenchGunClip(b.sid)){played_.dead=true;++log.abandoned;}}} // r37: no restarts (r36: the workbench gun clips never took;
                // inferred: they need the gun prop); r38: only those (r37 dropped P2's run-start clip, whose restart took in r35)
        if(result>0){if(what==1)++log.started;else if(what==2)++log.restarts;else ++log.resyncs;log.lastAnswer=answer;log.lastSid=b.sid;
            notes.Add({now,what==1?NoteStart:what==2?NoteRestart:NoteResync,KindPlayer,0,b.sid,answer,b.pos,yaw,expected});}
        else{if(result<0)++log.startNoFrame;++log.startFailed;notes.Add({now,NoteFailed,KindPlayer,0,b.sid,answer,b.pos,yaw,expected});}
    }
};
inline Player player;
}
