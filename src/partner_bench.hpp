#pragma once
#include "lib/join-run/body.hpp"
#include "equipment_inventory.hpp"
#include "bench_eligibility.hpp"
#include <atomic>
#include "player_pose_math.hpp"

namespace standalone::bench {
using Id=std::uint64_t;
inline constexpr Id Capability=0x3148434e4542524eULL; // NRBENCH1
inline constexpr Id Lifetime=400;
struct State {
    Id weapon{},upgrades{};
    native_join::Body pose{};
    bool Valid(const native_join::Body& player)const{
        if(!weapon)return !upgrades&&pose.v==native_join::Body{}.v;
        if(!Eligible(weapon)||!equipment::OwnedWeapon{weapon,upgrades,true}.Sane()||!native_join::ValidBody(player)||
           pose.v[3]!=1.f||!native_join::ValidBody(pose))return false;
        float distance=0;
        for(unsigned i=0;i<3;++i){const float d=pose.v[i]-player.v[i];distance+=d*d;}
        return distance<=9.f;
    }
};
inline constexpr unsigned LampCapability=0x31504d4c; // LMP1 in the authenticated hello
enum class Lamp : unsigned char { Unknown, Off, On };
struct Sample {State state{};Id at{};Lamp lamp{};};
struct Counters {
    std::atomic<Id> interpolated{},toolsSpawned{},toolsLinked{},lampOn{},lampOff{},lampWait{};
    std::atomic<Id> visits{},selected{},samples{},sent{},received{},spawned{},updated{},removed{},suppressed{},visibilityReadFailed{},waiting{},refused{},weapon{},mask{};
};
inline Counters counts;
inline std::atomic<bool> trace{true};
inline void Count(std::atomic<Id>& counter){if(trace.load(std::memory_order_relaxed))counter.fetch_add(1,std::memory_order_relaxed);}

enum class Existence { Unknown, Present, Absent };
enum class Outcome { Done, Waiting, Refused };
inline bool Complete(Outcome result){
    if(result==Outcome::Done)return true;
    Count(result==Outcome::Waiting?counts.waiting:counts.refused);
    return false;
}

struct Scope {
    Id attempt{},sub{},incarnation{};
    unsigned local{},partner{};
    bool operator==(const Scope&)const=default;
};
// Pages arrive with a heartbeat. Continue from the pose already on screen
// when a new page arrives early. Never predict beyond the signed endpoint.
struct Motion {
    native_join::Body from{},goal{};
    Id started{},span{},expiry{},mask{};
    native_join::Body At(Id now)const{
        if(!span||now<started||now-started>=span)return goal;
        const float t=float(now-started)/float(span);
        auto result=from;
        player_math::Quaternion a{},b{};
        for(unsigned i=0;i<3;++i)result.v[i]+=(goal.v[i]-from.v[i])*t;
        for(unsigned i=0;i<4;++i){a[i]=from.v[4+i];b[i]=goal.v[4+i];}
        const auto q=player_math::BlendRotation(a,b,t);
        for(unsigned i=0;i<4;++i)result.v[4+i]=q[i];
        return result;
    }
    State Frame(State value,Id until,Id now){
        if(until!=expiry||value.pose.v!=goal.v||mask!=value.upgrades){
            const auto current=At(now);
            float distance2{};
            for(unsigned i=0;i<3;++i){const float d=value.pose.v[i]-current.v[i];distance2+=d*d;}
            const bool continuous=now<expiry&&now>=started&&now-started<=150&&
                value.upgrades==mask&&distance2<.5f*.5f&&native_join::ValidBody(current);
            from=current;goal=value.pose;mask=value.upgrades;
            span=continuous&&from.v!=goal.v?50:0;
            expiry=until;started=now;
        }
        value.pose=At(now);
        if(value.pose.v!=goal.v)Count(counts.interpolated);
        return value;
    }
};
// Only an object returned by this renderer's own spawn may be moved or retired.
// The local menu always wins, including intervals with no visible local weapon.
template<class Handle> struct Display {
    Handle handle{};
    Scope bound{};
    bool retiring{};
    State shown{};
    Motion motion{};
    template<class Game> void Step(Scope scope,bool local,const State& remote,Id until,Id now,Game& game){
        const bool wanted=scope.attempt&&scope.sub&&scope.local&&scope.partner&&!local&&remote.weapon&&now<until;
        // Each tick supplies the latest authenticated selection. Never queue
        // an earlier switch or replay it after expiry or local entry.
        if(handle){
            retiring=retiring||!wanted||scope!=bound||shown.weapon!=remote.weapon;
            if(retiring){
                if(!Complete(game.Retire(handle,shown.weapon)))return;
            }else{
                const auto status=game.Probe(handle);
                if(status==Existence::Unknown){Count(counts.waiting);return;}
                if(status==Existence::Absent)retiring=true;
            }
            if(retiring){Count(counts.removed);handle={};shown={};retiring=false;}
        }
        if(!wanted){
            if(local&&remote.weapon&&now<until)Count(counts.suppressed);
            return;
        }
        if(!handle){
            if(!Complete(game.Spawn(remote,handle)))return;
            motion={};bound=scope;shown.weapon=remote.weapon;Count(counts.spawned);
        }
        // Failed lookup, movement and deferred visibility are all retryable.
        // Neither a missing address nor a failed presentation ends ownership.
        const auto frame=motion.Frame(remote,until,now);
        if(!Complete(game.Show(handle,frame)))return;
        if(trace.load(std::memory_order_relaxed)){counts.weapon=remote.weapon;counts.mask=remote.upgrades;}
        if(shown.upgrades!=frame.upgrades||shown.pose.v!=frame.pose.v)Count(counts.updated);
        shown=frame;
    }
};
}
