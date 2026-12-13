#pragma once
#include "lib/run-join/encounter-start/pins.hpp"
#include "lib/enemy/native.hpp"
#include <sstream>
#include "lib/method6/enemy/runner_combat.hpp"
#include "lib/method6/enemy/process_lock.hpp"

namespace standalone::r17_perception {
using Id=std::uint64_t;
using Vec=nr_runner::Vec;
using Key=nr_runner::Key;
using Pin=encounter_start_pin::Target;
inline constexpr Pin CanSee{"npc-can-see?",0x633000,40,0x3b280a95d2a9e9abULL};
inline constexpr Pin Prefer{"npc-set-preferred-target",0x644c10,40,0x8ce83c0b5a20307bULL};
inline constexpr Pin ClearPreference{"preferred-target component setter",0x6d27e0,40,0x63a505f4b0af2a9eULL};
inline constexpr Pin InFinisher{"melee finisher active",0xe6b780,40,0xfbad9ba259c8d891ULL};
inline constexpr Pin UnsyncedAttack{"unsynced melee attack",0xe6bd70,40,0x22c28126c9aab38bULL};
inline constexpr Pin JointLocator{"joint locator",0xd430f0,40,0x239de0103acf09cfULL};
inline constexpr Pin LocatorPosition{"locator position",0xd44c80,40,0x3b574139d047aee6ULL};
inline constexpr Pin RayKick{"submit collision ray",0x2042c80,40,0x48face8ebe41510bULL};
inline constexpr Pin RayEmpty{"ray hit nothing",0x2048610,40,0xb1a76c0a6c84f2b8ULL};
inline constexpr Pin RayObject{"ray hit object",0x2047fb0,40,0xb1bdb52e5b050de7ULL};
inline constexpr Pin ImpactJoint{"melee impact joint",0xe6fe90,40,0xe06b147dd6dfa5cULL};
inline constexpr std::array ProcessPins={
    Pin{"singleton lookup",0x1270a80,40,0x532f87bf621b4c7eULL},
    Pin{"current thread is a game job",0x1237ac0,40,0xaa5aad9aeaf9c843ULL},
    Pin{"current game job identity",0x1235a20,40,0xea555b96fc5da704ULL},
    Pin{"process lock",0x124f0e0,40,0x2b8eeb5213f46f0dULL},
    Pin{"process lookup lock site",0x1449f5f,40,0x77d4275583638074ULL}};

inline bool CanUseProcessManager(std::uintptr_t base){
    if(!base||!r15_context::OwnsIdleFrame())return false;
    namespace p=nr_enemy::plock;
    std::uintptr_t manager{};Id owner{};
    const bool readable=nr_enemy::Read(base+p::SingletonTableRva+p::ProcessMgrSlot*8,manager)&&manager&&nr_enemy::Read(manager+p::LockOffset,owner);
    return readable&&p::MayStart(p::Classify(true,owner,p::SelfId(base)));
}

template<class Game> bool Query(Game& game,const Pin& pin,std::initializer_list<Id> args,Id& result){
    if(game.Faulted())return false;
    result=game.Call(pin,args.size(),args.begin());
    return !game.Faulted();
}
template<class Game> bool Joint(Game& game,Id actor,Id name,Vec& out){
    Id locator{},position{};
    return actor&&name&&Query(game,JointLocator,{actor,name},locator)&&locator&&
        Query(game,LocatorPosition,{locator},position)&&position&&nr_enemy::Read(static_cast<std::uintptr_t>(position),out)&&nr_runner::Valid(out);
}
struct Ray {
    Key key{};Id target{},ticket{},posted{},answered{};
    unsigned targetGeneration{},frame{};
    Vec from{},to{};bool pending{},clear{};
};
inline constexpr std::uintptr_t RayFrame=0x958a050,RayFirst=0x958a040,RayCount=0x958a048;
template<class Game> bool KickRay(Game& game,std::uintptr_t base,Ray& ray,Key key,Id origin,Id target,unsigned generation,
                                  Vec from,Vec to,Id now){
    if(!key||!origin||!target||origin==target||!generation||ray.pending||!nr_runner::Valid(from)||!nr_runner::Valid(to))return false;
    unsigned frame{};
    Id a{},b{},ticket{};
    constexpr Id neck=nr_runner::Sid("neck");
    if(!nr_enemy::Read(base+RayFrame,frame)||frame>1||!Query(game,JointLocator,{origin,neck},a)||!a||
       !Query(game,JointLocator,{target,neck},b)||!b||a==b||
       !Query(game,RayKick,{a,b,origin,6919},ticket)||ticket>=0x7fffffff)return false;
    ray={key,target,ticket,now,0,generation,frame,from,to,true,false};
    return true;
}
// Read only the previous retail ray buffer, while its recorded ticket is still in range.
template<class Game> void PollRay(Game& game,std::uintptr_t base,Ray& ray,Id now){
    if(!ray.pending)return;
    if(now<ray.posted||now-ray.posted>220){ray.pending=false;return;}
    unsigned frame{},first{},count{};
    if(!nr_enemy::Read(base+RayFrame,frame)||frame>1||frame==ray.frame)return;
    const unsigned previous=frame^1u;
    if(!nr_enemy::Read(base+RayFirst+previous*4,first)||!nr_enemy::Read(base+RayCount+previous*4,count))return;
    ray.pending=false;
    if(!nr_runner::RayInPreviousFrame(ray.frame,frame,ray.ticket,first,count))return;
    Id empty{},hit{};
    if(Query(game,RayEmpty,{ray.ticket},empty)&&(empty==1||Query(game,RayObject,{ray.ticket},hit))){
        ray.answered=now;ray.clear=empty==1||hit==ray.target;
    }
}
inline bool CurrentRay(const Ray& ray,Key key,Id target,unsigned generation,Vec from,Vec to,Id now,Id maxAgeMs,float maxDriftSquared){
    return ray.answered&&ray.key==key&&ray.target==target&&ray.targetGeneration==generation&&
        now>=ray.answered&&now-ray.answered<=maxAgeMs&&
        nr_runner::Norm2(nr_runner::Sub(from,ray.from))<=maxDriftSquared&&nr_runner::Norm2(nr_runner::Sub(to,ray.to))<=maxDriftSquared;
}
inline bool ClearRay(const Ray& ray,Key key,Id target,unsigned generation,Vec from,Vec to,Id now,Id maxAgeMs,float maxDriftSquared){
    return ray.clear&&CurrentRay(ray,key,target,generation,from,to,now,maxAgeMs,maxDriftSquared);
}

struct Noise {
    Id id{},at{},heard{};unsigned generation{};Vec point{};
    bool Sample(Id actor,unsigned gen,Vec next,Id now){
        if(!actor||!gen||!nr_runner::Valid(next)){*this={};return false;}
        if(id!=actor||generation!=gen||now<at||now-at>650){*this={actor,now,0,gen,next};return false;}
        if(now-at>=80){
            const auto delta=nr_runner::Sub(next,point);const float d=std::hypot(delta.x,delta.z);
            const float sec=static_cast<float>(now-at)*.001f;
            if(sec<=.6f&&d>=3.5f*sec&&d<=8.f*sec&&std::fabs(delta.y)<.8f)heard=now;
            point=next;at=now;
        }
        return heard&&now>=heard&&now-heard<=400;
    }
};
inline bool Perceived(bool visible,bool clear,bool loud,bool aware,float distance){
    return visible||clear||(loud&&distance<=6.f)||(aware&&distance<=2.5f);
}
inline unsigned IndependentAwareness(unsigned observed,unsigned relayedMask){return (observed&3u)&~relayedMask;}
enum class CloseDecision : unsigned { Original, PreferGuest, Release };
inline CloseDecision CloseTarget(bool owned,bool eligibleTarget,bool seen,bool clear,bool obstructed,bool facingReach,
                                 float hostDistance,float guestDistance){
    const bool exposed=eligibleTarget&&facingReach&&(seen||clear)&&!obstructed&&std::isfinite(hostDistance)&&std::isfinite(guestDistance);
    if(owned)return exposed&&guestDistance<=2.1f&&guestDistance<=hostDistance+.20f?CloseDecision::PreferGuest:CloseDecision::Release;
    return exposed&&guestDistance<=1.85f&&guestDistance+.35f<=hostDistance?CloseDecision::PreferGuest:CloseDecision::Original;
}
enum class HostApproach { Original, Prefer, HoldMove, Release };

// Use the game's direct sight check. A stock melee move owns its victim until it ends.
inline bool HostApproachEnabled(bool ordinary,bool runner,unsigned family){
    return ordinary&&(runner||family==2);
}
inline HostApproach CloseHostApproach(bool eligible,bool ownsHost,int targetSeat,bool seesHost,
                                       Id move,float hostDistance,float guestDistance){
    if(!eligible)return HostApproach::Original;
    if(move)return ownsHost?HostApproach::HoldMove:HostApproach::Original;
    if(seesHost&&std::isfinite(hostDistance)&&std::isfinite(guestDistance)){
        if(ownsHost&&(targetSeat==1||targetSeat==2)&&hostDistance<=2.3f&&guestDistance-hostDistance>=.35f)
            return HostApproach::Prefer;
        if(targetSeat==2&&hostDistance<=2.f&&guestDistance-hostDistance>=1.25f)
            return HostApproach::Prefer;
    }
    return ownsHost?HostApproach::Release:HostApproach::Original;
}

enum class PreferenceResult { Acquired, Renewed, Stock, Refused };
template<class Actor> struct Preference {
    Actor enemy{},prior{},selectedPlayer{};
    std::uintptr_t component{};Id until{};
    bool Tracks(const Actor& actor)const{return component&&selectedPlayer==actor;}
    template<class Native> bool Release(Native& n){
        if(!component)return true;
        if(!n.Live(enemy)){*this={};return true;}
        std::uintptr_t currentComponent{};Id current{};
        if(!n.ReadPreference(enemy,currentComponent,current))return false;
        if(currentComponent!=component||current!=selectedPlayer.id){*this={};return true;}
        const Actor restore=n.Live(prior)?prior:Actor{};
        if(!n.RestorePreference(enemy,component,current,restore))return false;
        if(!n.ReadPreference(enemy,currentComponent,current))return false;
        if(currentComponent==component&&current==selectedPlayer.id)return false;
        *this={};return true;
    }
    template<class Native> PreferenceResult Select(Native& n,const Actor& npc,const Actor& other,const Actor& desired,Id now){
        if(component&&(enemy!=npc||selectedPlayer!=desired)&&!Release(n))return PreferenceResult::Refused;
        std::uintptr_t at{};Id current{};
        if(!n.Live(npc)||!n.Live(other)||!n.Live(desired)||!n.ReadPreference(npc,at,current)||!at)return PreferenceResult::Refused;
        if(component){
            if(component==at&&current==desired.id){until=now+800;return PreferenceResult::Renewed;}
            *this={}; // The game changed the preference since our previous readback.
        }
        if(current&&current!=other.id)return PreferenceResult::Stock;
        const auto previous=current?other:Actor{};
        if(!n.PreferPlayer(npc,desired,at,current))return PreferenceResult::Refused;
        // The native performed its write. If readback is momentarily unavailable,
        // retain only a conditional release for this exact component and generation.
        enemy=npc;prior=previous;selectedPlayer=desired;component=at;until=now+800;
        std::uintptr_t after{};Id selected{};
        if(!n.ReadPreference(npc,after,selected))return PreferenceResult::Refused;
        if(after!=at||selected!=desired.id){*this={};return PreferenceResult::Refused;}
        return PreferenceResult::Acquired;
    }
};
inline std::atomic<Id> samples{},sawGuest{},alerts{},requested{},confirmed{},restored{},raySubmitted{},rayAnswered{},rayClear{},
    sampledP1{},sampledP2{},sampledOther{},sampledNone{},heldAction{},externalPreference{},refused{},lockWait{};
inline std::atomic<Id> closeAcquired{},closeReleased{},closeOccluded{};
inline std::atomic<Id> humanHostWrites{},humanHostVerified{},humanHostReadbacks{};
inline std::atomic<Id> hostWrites{},hostVerified{},hostTargetReadbacks{};
inline std::string Status(){
    std::ostringstream o;
    o<<"{\"samples\":"<<samples<<",\"perceivedP2\":"<<sawGuest<<",\"alerts\":"<<alerts
     <<",\"preferenceRequests\":"<<requested<<",\"preferencesVerified\":"<<confirmed<<",\"restores\":"<<restored
     <<",\"raysSubmitted\":"<<raySubmitted<<",\"raysAnswered\":"<<rayAnswered<<",\"clearRays\":"<<rayClear
     <<",\"actualTargetP1\":"<<sampledP1<<",\"actualTargetP2\":"<<sampledP2<<",\"actualTargetOther\":"<<sampledOther
     <<",\"actualTargetNone\":"<<sampledNone<<",\"nativeActionHolds\":"<<heldAction<<",\"stockPreferences\":"<<externalPreference
     <<",\"nativeRefusals\":"<<refused<<",\"processLockWaits\":"<<lockWait
     <<",\"closeP2Preferences\":"<<closeAcquired<<",\"closeP2Releases\":"<<closeReleased<<",\"closeOcclusions\":"<<closeOccluded
     <<",\"runnerP1Writes\":"<<hostWrites<<",\"runnerP1Verified\":"<<hostVerified<<",\"runnerP1TargetReadbacks\":"<<hostTargetReadbacks
     <<",\"humanP1Writes\":"<<humanHostWrites<<",\"humanP1Verified\":"<<humanHostVerified<<",\"humanP1TargetReadbacks\":"<<humanHostReadbacks<<"}";
    return o.str();
}
}
