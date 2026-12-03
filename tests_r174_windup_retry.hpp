#pragma once
#include "tests_r170_signed_occupancy.hpp"
namespace windup_retry_tests {
using namespace provisional_flinch_tests;
using pd::Occupancy;
struct Row {unsigned episode,stage;Id enemy,windup,partner;};
constexpr Row archive[]{
    {59,10,8419395286976064213ULL,0x0677e62a24430d69ULL,9637267175827472014ULL},
    {11,11,8419393087952807791ULL,0x0677e62a24430d69ULL,5992351310535227737ULL},
    {92,11,14514635994184636453ULL,0x314cfeff650b5efcULL,5992351310535227737ULL},
};
inline void Windup(const Row& row,bool host){
    const Id actor=host?2390881404679526655ULL:5008278420455340480ULL;
    const Id physical=host?5008278420455340480ULL:2390881404679526655ULL;
    const Reading idle{0,0,0,true};
    standalone::melee_query::FightReadings reads{physical,actor,row.enemy,{row.partner,actor,0,true},
        {row.windup,row.enemy,0,true},idle};
    auto m=Opening(0);m.witnessedPair=true;m.episode=row.episode;m.serial=60;m.name=nr_runner::Sid("switchblade-light-attack-4-hit-inf");
    m.hostId=m.guestId=row.enemy;m.phase={nr_runner::Sid("switchblade-light-attack-1"),nr_runner::Sid("infected-hr-right-shoulder-from-right-a"),row.stage};
    pd::Pair pair{};pair.attacker.id=actor;pair.defender.id=row.enemy;
    pd::Mirror mirror{1,m.episode};mirror.pair=pair;mirror.last=m;--mirror.last.serial;mirror.last.name=m.phase.previous;--mirror.last.phase.index;
    bool rechecking=false,windup=false;Occupancy native=Occupancy::AwaitRelease;
    Id now=100;unsigned starts=0;
    const auto fight=[&]{return pd::SignedStageFight(reads,true,rechecking,windup,false,[&]{return native;});};
    const auto pump=[&]{return mirror.PlayerMelee(1,now,m,pair,[]{return std::optional(pd::Action{});},fight,[](const auto&){return false;},
        [&](auto){++starts;return vr::Submission{{122,m.name,{},9},false};},[&]{return now;});};
    Require(pump()==pd::Result::Wait&&windup&&!starts,"attacker-only windup holds the signed stage");
    reads.enemy.move=nr_runner::Sid("fixture-strike");
    Require(pump()==pd::Result::Wait&&!starts,"its strike still owns the actor");
    reads.enemy=idle;reads.local={row.windup,physical,row.enemy,true};
    Require(fight()==Occupancy::OtherFight,"the physical player's fight is preserved");
    reads.local=idle;
    Require(pump()==pd::Result::Wait&&!starts,"cleared script cannot free the native controller");
    auto expired=mirror;
    Require(expired.ExpireWitnessedPhase(1,m,pair)&&!starts,"unreleased archive row expires");
    native=Occupancy::Ready;now=600;
    Require(pump()==pd::Result::FreshPhase&&starts==1,"in-window release starts once");
}
inline void Retry(){
    pd::Pair pair{};pd::Replay base{};
    base.move=Opening(0);base.move.witnessedPair=true;base.move.episode=52;base.move.serial=52;
    base.move.name=5450999780754023009ULL;base.receivedAt=100;
    const Reading idle{0,0,0,true};standalone::melee_query::FightReadings reads{1,2,3,idle,idle,idle};
    Require(pd::ClearForRetry(reads,pd::Action{},pd::Action{}),"both fresh native and script reads prove idle");
    Require(!pd::ClearForRetry(reads,std::nullopt,pd::Action{}),"missing controller cannot authorize a retry");
    reads.enemy={34,3,0,true};
    Require(!pd::ClearForRetry(reads,pd::Action{},pd::Action{}),"an active infected keeps its move");
    for(int scenario=0;scenario<6;++scenario){
        auto r=base;bool used=false;unsigned calls=0,notes=0;
        const auto submit=[&]{
            ++calls;r.entered=r.decided=r.scriptCalled=true;r.startEvidence.constructorCalled=true;
            if(scenario==5)r.startEvidence.constructorReturned=true;
            if(calls==2&&scenario==0)r.result={9,r.move.name,{},1};
        };
        const auto guard=[&]()->const char*{
            if(scenario==1)return "signed stage has been superseded";
            if(scenario==2)return "both actors did not read clear";
            if(scenario==3)return "original stage deadline expired";
            return nullptr;
        };
        pd::GuardedRootStart(r,used,submit,guard,[&](const char* why){Require(why!=nullptr,"each guarded call has an outcome");++notes;});
        const bool retry=scenario==0||scenario==4;
        Require(calls==(retry?2u:1u)&&used==retry&&notes==calls,"only a current clear root gets its second submission");
        Require(bool(r.result.instance)==(scenario==0)&&r.decided,"final result settles the stage");
        if(used){pd::GuardedRootStart(r,used,submit,guard,[&](const char*){});Require(calls==2,"a third call is impossible");}
    }
    vr::History journal{true};vr::SwingPositions evidence{};evidence.occupancy=reads;evidence.guardedStart.emplace();
    journal.Note(base.move,"copy-guarded-start-no-action",{},0,"both actors did not read clear",0,evidence);
    const auto text=journal.Json();Require(text.find("guardedStart")!=std::string::npos&&text.find("constructorCalled")!=std::string::npos&&
        text.find("infectedGeneration")!=std::string::npos&&text.find("fightOccupancy")!=std::string::npos,"both actors and the two call results are journaled");
}
inline void Run(){
    for(const auto& row:archive)for(bool host:{false,true})Windup(row,host);
    Retry();std::puts("PASS r174 infected windup release, guarded start evidence and one current-stage retry");
}
}
