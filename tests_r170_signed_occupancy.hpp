#pragma once
#include "tests_r131_native_impact_pair.hpp"

namespace signed_occupancy_tests {
using namespace provisional_flinch_tests;
using pd::Occupancy;
struct Row { unsigned episode,phase;Id root,previous,move,target,foreign,partnerMove,infectedMove;bool partnerDefends; };
constexpr Id knifeRoot=12666925175148488666ULL,impact=9637267175827472014ULL,hip=1021524688483558570ULL;
constexpr Id runnerA=8419391988441179580ULL,runnerB=8419393087952807791ULL;
constexpr Id breaker=8111108642796512353ULL,oldFinisher=493658760041231124ULL,runnerAttack=922270215696195359ULL;
constexpr Row rows[]{
    {10,5,knifeRoot,hip,impact,runnerB,runnerA,12325717313003338844ULL,hip,true},
    {17,8,knifeRoot,15000190659408695438ULL,5992351310535227737ULL,runnerA,runnerB,2250216648153331687ULL,hip,true},
    {36,0,breaker,0,breaker,runnerB,runnerA,oldFinisher,runnerAttack,false},
    {36,1,breaker,breaker,10182908451025498873ULL,runnerB,runnerA,oldFinisher,runnerAttack,false},
};
enum class Outcome { Release, Deadline, PhysicalJoins, Unreadable, Reentry };

inline void Replay(const Row& row,bool host,Outcome outcome){
    const Id physical=host?5008278420455340480ULL:2390881404679526655ULL;
    const Id partner=host?2390881404679526655ULL:5008278420455340480ULL;
    const Reading idle{0,0,0,true};
    standalone::melee_query::FightReadings reads{physical,partner,row.target,
        {row.partnerMove,row.partnerDefends?row.foreign:partner,row.partnerDefends?partner:row.foreign,true},
        {row.infectedMove,row.partnerDefends?0:row.target,row.partnerDefends?row.target:0,true},idle};
    auto m=Opening(0);m.serial=55;m.episode=row.episode;m.witnessedPair=true;m.name=row.move;
    m.hostId=m.guestId=row.target;m.spawner=8410816843716098218ULL;
    if(row.phase)m.phase={row.root,row.previous,row.phase};
    pd::Pair pair{};pair.attacker.id=partner;pair.defender.id=row.target;pair.peer=row.target;
    pd::Mirror play{1,row.episode};play.pair=pair;
    if(row.phase){
        play.last=m;--play.last.serial;play.last.name=row.previous;
        play.last.phase={row.root,row.phase>1?row.root:0,row.phase-1};
    }
    if(outcome==Outcome::Reentry){
        if(!row.phase)return;
        play.closed=play.bindingInterrupted=true;
    }
    bool rechecking=false;Occupancy native=Occupancy::AwaitRelease;
    Id tick=100;unsigned starts=0;
    const auto step=[&]{
        if(standalone::LocalObservationAge(tick,100)>500){
            if(!play.ExpireWitnessedPhase(1,m,pair))play.SkipInterrupted(1,m,pair);
            return pd::Result::Refused;
        }
        const auto fight=[&]{return pd::VerifiedStageFight(reads,true,rechecking,outcome==Outcome::Reentry,[&]{return native;});};
        if(play.closed){
            const auto occupied=fight();
            if(occupied==Occupancy::AwaitRelease||occupied==Occupancy::Unknown)return pd::Result::Wait;
            if(!play.Reopen(1,m,pair,true,occupied))return pd::Result::Occupied;
        }
        return play.PlayerMelee(1,tick,m,pair,[]{return std::optional(pd::Action{});},fight,[](const auto&){return false;},
            [&](const auto&){++starts;return vr::Submission{{23,m.name,{},4},false};},[&]{return tick;});
    };
    for(tick=100;tick<=550;tick+=50)
        Require(step()==pd::Result::Wait&&rechecking&&!starts,"a foreign native pair remains intact across frames");
    if(outcome==Outcome::PhysicalJoins){
        reads.copy={row.partnerMove,physical,partner,true};
        Require(step()==pd::Result::Occupied&&!starts,"P1 entering either action ends the wait");return;
    }
    reads.copy=idle;
    Require(step()==pd::Result::Wait&&!starts,"a cleared script still waits for the native pair to release");
    if(outcome==Outcome::Unreadable){native=Occupancy::Unknown;Require(step()==pd::Result::Wait&&!starts,"unreadable native allocation never proves release");}
    native=Occupancy::Ready;
    if(outcome==Outcome::Deadline){tick=601;Require(step()==pd::Result::Refused&&!starts,"release at 501 ms cannot start");return;}
    const auto result=step();
    Require((result==pd::Result::FreshPhase||result==pd::Result::Started)&&starts==1,"release at 500 ms starts the stage once");
    Require(step()==pd::Result::Ignore&&starts==1,"duplicate release does not start a second action");
}
inline void Run(){
    for(const auto& row:rows)for(bool host:{false,true})
        for(auto outcome:{Outcome::Release,Outcome::Deadline,Outcome::PhysicalJoins,Outcome::Unreadable,Outcome::Reentry})
            Replay(row,host,outcome);
    Fixture f;NativeLease route(f,true);
    pd::Pair pair{};pair.attacker=f.proof.player;pair.defender={f.enemyHandle,runnerB};
    selected_impact_tests::SelectedAction stock;
    const auto action=stock.Set(f,pair,oldFinisher,1,7,true);
    const auto address=action.instance+0x1118;
    Require(pd::NativeStageRoles(action,pair,f.physical.handle)==Occupancy::Ready,"the mapped handles are safe after release");
    Put(address,mem::Handle{pair.defender.handle.slot,pair.defender.handle.generation+1});
    Require(pd::NativeStageRoles(action,pair,f.physical.handle)==Occupancy::AwaitRelease,"a different handle generation remains occupied");
    Put(action.instance+0x1138,f.physical.handle);
    Require(pd::NativeStageRoles(action,pair,f.physical.handle)==Occupancy::OtherFight,"P1 in an auxiliary native role is an immediate refusal");
    std::puts("PASS r170 signed infected stages wait for verified native release inside their original deadline");
}
}
