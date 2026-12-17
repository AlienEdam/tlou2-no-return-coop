#pragma once
#include "lib/join-run/body.hpp"
#include "equipment_inventory.hpp"
#include "bench_eligibility.hpp"
#include <atomic>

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
// A receipt belongs to a single authenticated pair of hideout visits.
enum class Desk : std::uint8_t { None, Waiting, Ready, Placed, UsingExtra, Failed };
struct Table {
    Id visit{},echo{},until{};
    Desk phase{};
    bool Present()const{return phase==Desk::Placed||phase==Desk::UsingExtra;}
    bool Current(Id now)const{return visit&&now<until;}
};
struct Sample {State state{};Id at{};};
struct Counters {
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
// Only an object returned by this renderer's own spawn may be moved or retired.
// The local menu always wins, including intervals with no visible local weapon.
template<class Handle> struct Display {
    Handle handle{};
    Scope bound{};
    bool retiring{};
    State shown{};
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
            bound=scope;shown.weapon=remote.weapon;Count(counts.spawned);
        }
        // Failed lookup, movement and deferred visibility are all retryable.
        // Neither a missing address nor a failed presentation ends ownership.
        if(!Complete(game.Show(handle,remote)))return;
        if(trace.load(std::memory_order_relaxed)){counts.weapon=remote.weapon;counts.mask=remote.upgrades;}
        if(shown.upgrades!=remote.upgrades||shown.pose.v!=remote.pose.v)Count(counts.updated);
        shown=remote;
    }
};
}
