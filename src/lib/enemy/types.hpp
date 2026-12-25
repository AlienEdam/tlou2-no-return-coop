#pragma once
#include <array>
#include <cstdint>
#include <cmath>
#include <optional>
#include "../../local_observation_time.hpp"
namespace nr_enemy {
using Clock=std::uint64_t;
struct Key {
    std::uint32_t run{},encounter{},book{};std::uint64_t spawner{},id{};std::uint16_t occurrence{};
    explicit operator bool()const{return run&&encounter&&book&&spawner&&id;}
    bool operator==(const Key&)const=default;
};
struct View {
    Key key{};Clock sampled{};bool following{},paired{},alive{},friendly{},peerAlive{};unsigned slot{};
    float health{};std::uint64_t peerId{};bool killed{},guestDeathReported{},peerKilled{};
    std::uint32_t observedHostGeneration{};std::uint64_t reportedShot{},terminalFinisher{};
    // Local only. An authored name identifies the peer row, never a new occupant.
    std::uintptr_t enrolledHandle{};
    std::uint32_t enrolledGeneration{};
    // Every channel must compare a verified local identity with enrollment.
    // A name pairs peers. Only the same handle and generation may follow it.
    bool AdmitsBody(std::uint64_t id,std::uintptr_t handle,std::uint32_t generation)const{
        return !enrolledHandle||(id==key.id&&handle==enrolledHandle&&generation==enrolledGeneration);
    }
};
struct Pose {std::array<float,3> position{};std::array<float,4> rotation{0,0,0,1};bool operator==(const Pose&)const=default;};
inline bool Valid(const Pose& p){float norm{};for(float f:p.position)if(!std::isfinite(f)||std::fabs(f)>100000)return false;
    for(float f:p.rotation){if(!std::isfinite(f))return false;norm+=f*f;}return norm>.99f&&norm<1.01f;}
struct Binding {
    std::uintptr_t actor{},behaviors{},behavior{},perception{},movement{};
    std::uint64_t id{},look{};std::uint32_t generation{};
    explicit operator bool()const{return actor&&id&&generation&&behaviors&&behavior&&perception&&movement&&look;}
    bool operator==(const Binding&)const=default;
};
struct Reading {Binding binding{};Pose pose{};unsigned mode{},scriptFlags{},priority{},perceptionFlags{};bool valid{};};
// dev6: No Return's own enemies read mode 0 with script byte 5, priority 0 and perception without bit 0 (dev15 test:
// every enemy, every tick). The solo takeover probe (2026-11-09) took three such enemies (readback = Controlled), walked
// them and handed one back with mode 0: it read byte 0 and fought on. Bytes 1, 2, 4 etc. still refuse a takeover.
inline bool Ordinary(const Reading& r){const auto s=r.scriptFlags&7;
    return r.valid&&r.binding&&r.mode==0&&(s==0||s==5)&&!(r.priority&12)&&!(r.perceptionFlags&1);}
inline bool Controlled(const Reading& r){return r.valid&&r.binding&&r.mode==2&&(r.scriptFlags&7)==5&&(r.priority&12)==4&&(r.perceptionFlags&1);}
// 4e16f0 can set no-perception, bit 2 and priority before the behavior
// accepts bit 0. Only a lease whose acquisition has not completed may undo
// this exact known partial state; it never authorizes a movement request.
inline bool PartialAcquisition(const Reading& r){return r.valid&&r.binding&&r.mode==0&&(r.scriptFlags&7)==4&&(r.priority&12)==4&&(r.perceptionFlags&1);}
// dev7: the join ASI's network thread writes its status files about once a second and can then stall for well over
// 150 ms (dev17 test: P2 held its enemies for 63 to 190 ms at a time). These limits ride over such a stall.
inline constexpr Clock LinkFreshMs=500,PeerFreshMs=750,SampleFreshMs=600;
struct Link {
    std::uint64_t hostBoot{},joinBoot{};std::uint32_t run{},encounter{};Clock at{};bool connected{},host{},enabled{};
    bool Same(const Link& b)const{return hostBoot==b.hostBoot&&joinBoot==b.joinBoot&&run==b.run&&encounter==b.encounter;}
    bool Fresh(Clock now)const{return enabled&&connected&&hostBoot&&joinBoot&&run&&encounter&&(now||!at)&&::standalone::LocalObservationAge(now,at)<=LinkFreshMs;}
};
// The evaluated root joint in the physical NPC's frame at the end of an authenticated attack job.
struct AttackRoot {
    std::uint64_t episode{},name{},hostId{},guestId{};
    std::uint32_t generation{},capturedUs{};
    Pose relative{};
    bool operator==(const AttackRoot&)const=default;
};
inline constexpr std::uint32_t AttackCarryUs=80000;
inline bool Valid(const AttackRoot& r){
    if(!r.episode)return r==AttackRoot{};
    if(!r.name||!r.hostId||!r.guestId||!r.generation||!Valid(r.relative))return false;
    const auto& p=r.relative.position;
    return p[0]*p[0]+p[1]*p[1]+p[2]*p[2]<=64.f;
}
enum class HumanStance : std::uint8_t { Unknown, Protected, Free, Cover };
struct Sample {
    std::uint64_t hostBoot{},joinBoot{},sequence{},spawner{},look{};std::uint32_t run{},encounter{},age{};
    std::uint16_t occurrence{};Pose pose{};std::array<float,3> velocity{};bool poseReady{};Clock received{};std::uint32_t capturedUs{};AttackRoot attack{};
    // The optional bound observation includes the two roster IDs and the host lifetime.
    std::uint64_t sourceId{},targetId{};
    std::uint32_t sourceGeneration{},sourceSkeleton{};
    // Receiver-only floor for this continuous host appearance, including body-only updates.
    std::uint64_t lookSinceSequence{};std::uint32_t lookSinceUs{};
    HumanStance humanStance{};
};
inline bool Valid(const Sample& s){
    if(!s.hostBoot||!s.joinBoot||s.hostBoot==s.joinBoot||!s.sequence||!s.run||!s.encounter||!s.spawner||(!s.look&&!(s.sourceId&&s.targetId&&s.sourceGeneration))||!Valid(s.pose))return false;
    if(!Valid(s.attack)||(s.attack.episode&&(!s.poseReady||s.capturedUs-s.attack.capturedUs>AttackCarryUs)))return false;
    float norm{};for(float f:s.velocity){if(!std::isfinite(f))return false;norm+=f*f;}return norm<=400;
}
inline bool Fits(const Sample& s,const Link& l){return s.hostBoot==l.hostBoot&&s.joinBoot==l.joinBoot&&s.run==l.run&&s.encounter==l.encounter;}
// dev8: npc-move-to's third argument is the motion type, 0 walk, 1 run, 2 sprint (the native refuses others: "Npc '%s' told
// to move with an invalid motion type!"). dev7 always sent 0, so P2's copies walked (about 0.7 m/s in the solo probe)
// after enemies that run and sprint, and fell metres behind (dev18 tests). Pick by P1's speed and how far behind we are.
inline constexpr unsigned MotionWalk=0,MotionRun=1,MotionSprint=2;
inline constexpr float RunSpeed=1.8f,SprintSpeed=4.0f,RunGap=1.5f,SprintGap=4.0f,LeadSeconds=.4f;
// dev9: a new move-to is sent only when the goal moved over 1 m, the motion type changed, or a second passed (dev8 sent
// one every 200 ms, which may restart the walk each time before the enemy gets up to speed).
inline constexpr float ResendGap2=1.0f;inline constexpr Clock ResendMs=1000;
inline float Distance2(const std::array<float,3>& a,const std::array<float,3>& b){float n{};for(unsigned i=0;i<3;++i){const float d=a[i]-b[i];n+=d*d;}return n;}
inline float GroundSpeed(const Sample& s){return std::sqrt(s.velocity[0]*s.velocity[0]+s.velocity[2]*s.velocity[2]);}
inline unsigned MotionFor(float speed,float gap){return speed>SprintSpeed||gap>SprintGap?MotionSprint:speed>RunSpeed||gap>RunGap?MotionRun:MotionWalk;}
// Aim a quarter second ahead of a moving enemy, level, so the copy does not trail it.
inline std::array<float,3> Lead(const Sample& s){auto p=s.pose.position;if(GroundSpeed(s)>1.f){p[0]+=s.velocity[0]*LeadSeconds;p[2]+=s.velocity[2]*LeadSeconds;}return p;}
inline bool Fresh(const Sample& s,Clock now){return s.received&&now>=s.received&&s.age<=SampleFreshMs&&now-s.received<=SampleFreshMs-s.age;}
// A copy created after its host original already moved. Its spawn point is out of date.
inline constexpr float LateSpawnMetres=1.f;
inline bool LateSpawn(const Sample& s,const Link& l,Clock now,const std::array<float,3>& at){
    return Fits(s,l)&&s.poseReady&&!s.attack.episode&&s.humanStance!=HumanStance::Protected&&Fresh(s,now)&&Valid(s.pose)&&
        Distance2(s.pose.position,at)>LateSpawnMetres*LateSpawnMetres;
}
inline float Distance2(const Pose& a,const Pose& b){float n{};for(unsigned i=0;i<3;++i){float d=a.position[i]-b.position[i];n+=d*d;}return n;}
// P1 owns the enemy and signs a contact with P2's replica. P2 adjudicates the
// proposed injury against its physical player, the local attacker and the contact time.
enum class HitCause : std::uint8_t { Other, Ordinary, Grab };
struct HitAttack {
    std::uint64_t hostId{},guestId{},episode{},move{};
    std::uint32_t capturedUs{};
    HitCause cause{};
    bool operator==(const HitAttack&)const=default;
};
struct Hit {
    std::uint64_t serial{},spawner{};std::uint16_t occurrence{};float amount{};unsigned age{};
    Clock received{};bool grab{},ranged{};HitAttack attack{};
    Clock contactAt{}; // Local presentation time assigned by P2. Never serialized.
};
inline constexpr float MaxHitAmount=1000;
inline constexpr unsigned HitLifeMs=1000;
inline bool Valid(const Hit& h){
    const auto& a=h.attack;
    if(!h.serial||!h.spawner||!std::isfinite(h.amount)||h.amount<=0||h.amount>MaxHitAmount||h.age>HitLifeMs||
       (h.grab&&h.ranged)||a.cause>HitCause::Grab)return false;
    if(!a.hostId||!a.guestId)return a==HitAttack{};
    if((a.episode!=0)!=(a.move!=0))return false;
    if(a.cause==HitCause::Other)return !a.episode&&!h.grab;
    return !h.ranged&&h.grab==(a.cause==HitCause::Grab);
}
// Each PC's offer says what it allows. P2 takes enemies over only while both allow it.
inline constexpr unsigned CapAuthority=1,CapHits=2,CapKnown=CapAuthority|CapHits;
// Taking over: P1's and P2's copies of an enemy start a few metres apart and drift. dev3 refused beyond 12 m (or 2 m
// vertically) at takeover and stopped a controlled copy that far behind; dev4 takes over within 30 m (4 m vertically) and
// keeps a controlled copy walking however far behind it is. Beyond 12 m, with neither place on P2's screen, it jumps.
inline constexpr float AcquireSeparation2=30.0f*30.0f,AcquireHeight=4.0f,LeashSeparation2=12.0f*12.0f,HeadHeight=1.0f;
inline constexpr Clock LeashEveryMs=3000;
enum class State {Idle,Waiting,Following,Held,Ended,Refused,Lost,Faulted};
inline const char* Name(State s){switch(s){case State::Idle:return "idle";case State::Waiting:return "waiting_for_fresh_pair";
case State::Following:return "following_encounter_group";case State::Held:return "held_no_independent_ai";case State::Ended:return "restored";
case State::Refused:return "native_or_pair_refused";case State::Lost:return "native_script_took_control";default:return "native_fault_restore_pending";}}
}
