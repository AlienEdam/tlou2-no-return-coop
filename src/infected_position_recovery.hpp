#pragma once
#include "runner_guest_position.hpp"
#include "stalker_swings.hpp"

namespace standalone::infected_recovery {
using namespace runner_guest_position;
inline constexpr Clock IntervalMs=250, MaxAgeMs=400;
inline constexpr float MinimumGap=2.f;

inline bool Supported(Clock spawner){return infected_archetype::Runner(spawner)||infected_archetype::Stalker(spawner);}

// One sweep for the guest roster. A new session or a resumed game starts its own clock.
struct Sweep {
    Clock scope{},at{};
    nr_enemy::Link link{};
    bool Due(bool active,const nr_enemy::Link& next,Clock version,Clock now){
        if(!active||next.host||!version||!now||!next.Fresh(now)){*this={};return false;}
        if(scope!=version||!link.Same(next)||now<at){scope=version;at=now;link=next;return false;}
        if(now-at<=IntervalMs)return false;
        at=now;return true;
    }
};
struct BindingHistory {
    nr_enemy::Key key{};
    nr_enemy::Binding body{};
    Clock scope{},peer{},hostBoot{},joinBoot{},frame{},since{},sequence{},look{};
    std::uint32_t sourceUs{};
    bool leased{};
    Clock observedAt{},elapsed{};
    bool closing{};
    void Observe(const nr_enemy::View& view,const nr_enemy::Binding& b,const nr_enemy::Link& link,
                 Clock version,Clock cycle,Clock now,bool controlled){
        if(cycle!=frame+1||scope!=version||key!=view.key||body!=b||peer!=view.peerId||
           hostBoot!=link.hostBoot||joinBoot!=link.joinBoot||leased!=controlled||now<since){
            key=view.key;body=b;scope=version;peer=view.peerId;hostBoot=link.hostBoot;joinBoot=link.joinBoot;
            since=now;sequence=look=sourceUs=0;leased=controlled;observedAt=0;closing=false;
        }
        elapsed=observedAt&&now>=observedAt?now-observedAt:16;
        observedAt=now;frame=cycle;
    }
    bool Accept(const nr_enemy::Sample& sample,Clock now){
        if(!since||sample.received<since||sample.age>sample.received-since||sample.sequence<sequence||
           (sequence&&(sample.sequence==sequence?sourceUs!=sample.capturedUs:
                         static_cast<std::int32_t>(sample.capturedUs-sourceUs)<0)))return false;
        const bool replaced=look&&look!=sample.look;
        sequence=sample.sequence;sourceUs=sample.capturedUs;look=sample.look;
        if(replaced){since=now;return false;}
        return true;
    }
};
enum class Origin { Body, EvaluatedRig };
enum class Decision { NoSource, Protected, Unreadable, Near, Changed, Recovered };
struct Result {
    Pose before{},host{},after{};
    Clock age{};
    Decision decision{Decision::NoSource};
    Action stage{Action::Unreadable};
};
template<class Read,class Latest,class Write,class Uptime>
Result Check(BindingHistory& history,const MotionRead& motion,const nr_enemy::Link& link,const nr_enemy::Key& key,
             Read read,Latest latest,Write write,Uptime uptime,Origin origin=Origin::Body){
    Result r{};
    const bool continuing=std::exchange(history.closing,false);
    if(!Supported(key.spawner)||history.key!=key||!history.body||!motion.CurrentInEncounter(link,key,motion.at,MaxAgeMs)||
       !history.Accept(*motion.sample,motion.at))return r;
    r.host=ToPose(motion.sample->pose);
    r.stage=read(r.before);
    // The reference stalkers were all out of melee. Leave their active actions in native control.
    if(r.stage==Action::Engaged||(infected_archetype::Stalker(key.spawner)&&r.stage==Action::Swing)){
        r.decision=Decision::Protected;return r;
    }
    if(r.stage==Action::Unreadable||!nr_enemy::pose::Finite(r.before)){r.decision=Decision::Unreadable;return r;}
    const bool stalker=infected_archetype::Stalker(key.spawner);
    const auto gap=enemy_roots::Distance(r.before,r.host);
    const float tolerance=stalker&&continuing ? .01f : MinimumGap;
    if(gap<tolerance){r.decision=Decision::Near;return r;}
    r.decision=Decision::Changed;
    Pose current{};
    if(read(current)!=r.stage||current.position!=r.before.position||current.rotation!=r.before.rotation||
       !latest(*motion.sample))return r;
    const auto now=uptime();
    if(!motion.CurrentInEncounter(link,key,now,MaxAgeMs))return r;
    r.age=motion.sample->age+now-motion.sample->received;
    // A leased writer limits displacement from the evaluated rig. Limiting
    // its endpoint from a parked stock body first would hold it at that body.
    const bool limitFromBody=stalker&&(!history.leased||origin==Origin::Body);
    const auto destination=limitFromBody?enemy_roots::Approach(r.before,r.host,history.elapsed):r.host;
    if(write(destination,r.after)){
        r.decision=Decision::Recovered;
        history.closing=stalker&&enemy_roots::Distance(r.after,r.host)>=.01f;
    }
    return r;
}
} // namespace standalone::infected_recovery
