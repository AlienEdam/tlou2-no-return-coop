#pragma once
#include <array>
#include <cstdint>
#include <cmath>
#include <optional>
namespace nr_enemy {
using Clock=std::uint64_t;
struct Key {
    std::uint32_t run{},encounter{},book{};std::uint64_t spawner{},id{};std::uint16_t occurrence{};
    explicit operator bool()const{return run&&encounter&&book&&spawner&&id;}
    bool operator==(const Key&)const=default;
};
struct View {Key key{};Clock sampled{};bool following{},paired{},alive{},friendly{},peerAlive{};unsigned slot{};float health{};};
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
inline bool Ordinary(const Reading& r){return r.valid&&r.binding&&r.mode==0&&!(r.scriptFlags&7)&&!(r.priority&12)&&!(r.perceptionFlags&1);}
inline bool Controlled(const Reading& r){return r.valid&&r.binding&&r.mode==2&&(r.scriptFlags&7)==5&&(r.priority&12)==4&&(r.perceptionFlags&1);}
// 4e16f0 can set no-perception, bit 2 and priority before the behavior
// accepts bit 0. Only a lease whose acquisition has not completed may undo
// this exact known partial state; it never authorizes a movement request.
inline bool PartialAcquisition(const Reading& r){return r.valid&&r.binding&&r.mode==0&&(r.scriptFlags&7)==4&&(r.priority&12)==4&&(r.perceptionFlags&1);}
struct Link {
    std::uint64_t hostBoot{},joinBoot{};std::uint32_t run{},encounter{};Clock at{};bool connected{},host{},enabled{};
    bool Same(const Link& b)const{return hostBoot==b.hostBoot&&joinBoot==b.joinBoot&&run==b.run&&encounter==b.encounter;}
    bool Fresh(Clock now)const{return enabled&&connected&&hostBoot&&joinBoot&&run&&encounter&&now>=at&&now-at<=150;}
};
struct Sample {
    std::uint64_t hostBoot{},joinBoot{},sequence{},spawner{},look{};std::uint32_t run{},encounter{},age{};
    std::uint16_t occurrence{};Pose pose{};std::array<float,3> velocity{};bool poseReady{};Clock received{};
};
inline bool Valid(const Sample& s){
    if(!s.hostBoot||!s.joinBoot||s.hostBoot==s.joinBoot||!s.sequence||!s.run||!s.encounter||!s.spawner||!s.look||!Valid(s.pose))return false;
    float norm{};for(float f:s.velocity){if(!std::isfinite(f))return false;norm+=f*f;}return norm<=400;
}
inline bool Fits(const Sample& s,const Link& l){return s.hostBoot==l.hostBoot&&s.joinBoot==l.joinBoot&&s.run==l.run&&s.encounter==l.encounter;}
inline bool Fresh(const Sample& s,Clock now){return s.received&&now>=s.received&&s.age<=300&&now-s.received<=300-s.age;}
inline float Distance2(const Pose& a,const Pose& b){float n{};for(unsigned i=0;i<3;++i){float d=a.position[i]-b.position[i];n+=d*d;}return n;}
enum class State {Idle,Waiting,Following,Held,Ended,Refused,Lost,Faulted};
inline const char* Name(State s){switch(s){case State::Idle:return "idle";case State::Waiting:return "waiting_for_fresh_pair";
case State::Following:return "following_encounter_group";case State::Held:return "held_no_independent_ai";case State::Ended:return "restored";
case State::Refused:return "native_or_pair_refused";case State::Lost:return "native_script_took_control";default:return "native_fault_restore_pending";}}
}
