#pragma once
#include "enemy_root_follow.hpp"
#include "runner_swing_names.hpp"

namespace standalone::runner_guest_position {
using Clock=nr_enemy::Clock;
using Pose=enemy_roots::Pose;
enum class Action { Unreadable, Chase, Swing, Engaged };
using ReadAction=Action(*)(std::uintptr_t,std::uint64_t,std::uint32_t);
inline constexpr bool SoloSwing(Clock name){
    return name&&(runner_swing::RunnerStrikeFor(name)||runner_swing::FollowThroughFor(name));
}
inline bool ScopedSource(const nr_enemy::Sample& sample,const nr_enemy::Link& link,const nr_enemy::Key& key,Clock now,Clock maximumAge){
    return key&&key.run==link.run&&key.encounter==link.encounter&&
        !link.host&&link.Fresh(now)&&sample.spawner==key.spawner&&sample.occurrence==key.occurrence&&
        sample.sequence&&sample.look&&sample.poseReady&&nr_enemy::Fits(sample,link)&&nr_enemy::Fresh(sample,now)&&
        sample.age+now-sample.received<=maximumAge&&nr_enemy::Valid(sample.pose);
}
inline bool Source(const nr_enemy::Sample& sample,const nr_enemy::Link& link,const nr_enemy::Key& key,Clock now){
    return infected_archetype::Runner(key.spawner)&&ScopedSource(sample,link,key,now,150);
}
// Local uptime immediately before and after the network read distinguishes a
// new pose from a sample that predates this binding or the current game frame.
struct MotionRead {
    std::optional<nr_enemy::Sample> sample;
    Clock bindingAt{},at{};
    bool CurrentInEncounter(const nr_enemy::Link& link,const nr_enemy::Key& key,Clock now,Clock maximumAge)const{
        return sample&&at>=bindingAt&&now>=at&&ScopedSource(*sample,link,key,now,maximumAge);
    }
    bool Current(const nr_enemy::Link& link,const nr_enemy::Key& key,Clock now)const{
        return infected_archetype::Runner(key.spawner)&&CurrentInEncounter(link,key,now,150);
    }
};
inline Pose ToPose(const nr_enemy::Pose& p){return {{p.position[0],p.position[1],p.position[2],1},p.rotation};}
enum class Outcome { Waiting, Protected, UnknownAction, Outside, Following, Corrected, Refused };
struct Step {
    Outcome outcome{Outcome::Waiting};
    Action action{Action::Unreadable};
    float before{},after{};
    Clock motionSequence{},frameToReadMs{},arrivalAfterFrameMs{};
};
inline const char* Name(Outcome value){
    switch(value){
    case Outcome::Protected:return "native melee";
    case Outcome::UnknownAction:return "unreadable action";
    case Outcome::Outside:return "outside correction range";
    case Outcome::Following:return "following";
    case Outcome::Corrected:return "corrected";
    case Outcome::Refused:return "write declined";
    default:return "awaiting host sample";
    }
}
struct NavigationAtContact {
    Clock at{},sequence{};
    Action action{Action::Unreadable};
    std::array<float,3> stock{},host{},output{};
};
struct AtSwing {
    Clock sequence{},age{},checkAge{};
    std::array<float,3> host{};
    bool checked{};
    Step last{};
    std::optional<NavigationAtContact> navigation{};
};
// Script-thread state for one roster slot. Each pass starts from the unleased
// body's current native position since its own navigation and root motion are live.
struct Follow {
    template<class Stream,class Uptime>
    static MotionRead ReadForPlacement(Stream& stream,const nr_enemy::Key& key,Uptime uptime){
        const auto bindingAt=uptime();
        const auto sample=stream.IncomingFor(key.spawner,key.occurrence);
        return {sample,bindingAt,uptime()};
    }
    nr_enemy::Key key{};
    nr_enemy::Binding body{};
    Clock scope{},peer{},hostBoot{},joinBoot{},look{},floor{},sequence{},cycle{},last{};
    std::uint32_t sourceUs{};
    template<class Observe,class Write>
    Step Apply(const nr_enemy::Link& link,const nr_enemy::View& v,const nr_enemy::Binding& b,
               Clock version,Clock frame,Clock now,const std::optional<nr_enemy::Sample>& sample,
               Observe observe,Write write,Clock frameStart=0,Clock bindingAt=0){
        Step result{};
        if(!version||link.host||!link.Fresh(now)||!v.key||!infected_archetype::Runner(v.key.spawner)||
           v.key.run!=link.run||v.key.encounter!=link.encounter||!v.paired||!v.alive||!v.peerAlive||
           v.friendly||!v.peerId||!b||b.id!=v.key.id||!frame||!now)return result;
        const bool changed=scope!=version||key!=v.key||body!=b||peer!=v.peerId||
            hostBoot!=link.hostBoot||joinBoot!=link.joinBoot;
        if(changed){
            *this={};key=v.key;body=b;scope=version;peer=v.peerId;
            hostBoot=link.hostBoot;joinBoot=link.joinBoot;
            // A fresh pose can arrive after identity was checked and before the read completes.
            // A sample from before the new binding still belongs to the old lifetime.
            floor=bindingAt&&bindingAt<=now?bindingAt:now;
        }
        // After a pause, missing read, physical action or skipped roster pass,
        // take one fresh baseline before allowing a correction from native AI.
        const auto elapsed=frame==cycle+1&&last&&now>=last&&now-last<=150?now-last:0;
        cycle=frame;last=0;
        if(!sample||!Source(*sample,link,key,now)||sample->received<floor||
           sample->age>sample->received-floor||sample->sequence<sequence)return result;
        if(sequence&&(sample->sequence==sequence?sample->capturedUs!=sourceUs:
                      static_cast<std::int32_t>(sample->capturedUs-sourceUs)<0))return result;
        const bool continuity=!look||look==sample->look;
        sequence=sample->sequence;sourceUs=sample->capturedUs;look=sample->look;
        if(frameStart&&now>=frameStart){
            result.motionSequence=sample->sequence;
            result.frameToReadMs=now-frameStart;
            result.arrivalAfterFrameMs=sample->received>frameStart?sample->received-frameStart:0;
        }
        Pose actual{};
        result.action=observe(actual);
        if(result.action==Action::Engaged){result.outcome=Outcome::Protected;return result;}
        if(result.action==Action::Unreadable||!nr_enemy::pose::Finite(actual)){result.outcome=Outcome::UnknownAction;return result;}
        const auto target=ToPose(sample->pose);
        result.before=result.after=enemy_roots::Distance(actual,target);
        // The ordinary interpolation path treats six metres as a discontinuity.
        // A close-range guest attack may not carry a native actor across levels.
        if(result.before>6.f||std::fabs(actual.position[1]-target.position[1])>nr_enemy::HeadHeight){
            result.outcome=Outcome::Outside;return result;
        }
        last=now;result.outcome=Outcome::Following;
        if(!elapsed||!continuity)return result;
        const auto desired=enemy_roots::Approach(actual,target,elapsed);
        if(desired.position==actual.position&&desired.rotation==actual.rotation)return result;
        if(!write(actual,desired,result.action)){last=0;result.outcome=Outcome::Refused;return result;}
        result.outcome=Outcome::Corrected;result.after=enemy_roots::Distance(desired,target);return result;
    }
};
} // namespace standalone::runner_guest_position
