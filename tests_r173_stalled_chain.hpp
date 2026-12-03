#pragma once
#include "tests_r169_signed_flinch.hpp"

namespace stalled_chain_tests {
using namespace provisional_flinch_tests;
struct Row {
    unsigned episode,phase,age;
    Id root,previous,stage,partner,infected,target;
    bool played;
};
constexpr Row archive[]{
    {31, 2, 329, 12666925175148488666ULL, 7376963928221484420ULL, 5450996482219138376ULL, 7376963928221484420ULL, 0ULL, 8419393087952807791ULL, true},
    {36, 2, 328, 12666925175148488666ULL, 7376963928221484420ULL, 5450996482219138376ULL, 9637267175827472014ULL, 0ULL, 8419391988441179580ULL, false},
    {36, 3, 47, 12666925175148488666ULL, 5450996482219138376ULL, 1021524688483558570ULL, 9637267175827472014ULL, 0ULL, 8419391988441179580ULL, false},
    {36, 4, 313, 12666925175148488666ULL, 1021524688483558570ULL, 9637267175827472014ULL, 9637267175827472014ULL, 0ULL, 8419391988441179580ULL, false},
    {36, 5, 297, 12666925175148488666ULL, 9637267175827472014ULL, 5450997581730766587ULL, 9637267175827472014ULL, 0ULL, 8419391988441179580ULL, false},
    {36, 6, 31, 12666925175148488666ULL, 5450997581730766587ULL, 15000190659408695438ULL, 9637267175827472014ULL, 0ULL, 8419391988441179580ULL, false},
    {36, 7, 484, 12666925175148488666ULL, 15000190659408695438ULL, 5992351310535227737ULL, 9637267175827472014ULL, 0ULL, 8419391988441179580ULL, false},
    {59, 5, 328, 795155690897518413ULL, 9637267175827472014ULL, 5450997581730766587ULL, 9637267175827472014ULL, 1021524688483558570ULL, 8419395286976064213ULL, true},
    {59, 6, 46, 795155690897518413ULL, 5450997581730766587ULL, 15000190659408695438ULL, 9637267175827472014ULL, 1021524688483558570ULL, 8419395286976064213ULL, true},
    {59, 7, 297, 795155690897518413ULL, 15000190659408695438ULL, 5992351310535227737ULL, 9637267175827472014ULL, 1021524688483558570ULL, 8419395286976064213ULL, true},
    {59, 8, 391, 795155690897518413ULL, 5992351310535227737ULL, 5451003079288907642ULL, 9637267175827472014ULL, 1021524688483558570ULL, 8419395286976064213ULL, true},
    {59, 9, 16, 795155690897518413ULL, 5451003079288907642ULL, 8874781666149271063ULL, 9637267175827472014ULL, 1021524688483558570ULL, 8419395286976064213ULL, true},
    {11, 9, 359, 5450999780754023009ULL, 5992351310535227737ULL, 5451003079288907642ULL, 5992351310535227737ULL, 15000190659408695438ULL, 8419393087952807791ULL, true},
    {11, 10, 16, 5450999780754023009ULL, 5451003079288907642ULL, 8874781666149271063ULL, 5992351310535227737ULL, 15000190659408695438ULL, 8419393087952807791ULL, true},
    {83, 2, 344, 5450999780754023009ULL, 15041605238545015977ULL, 6718723743053772015ULL, 6718723743053772015ULL, 334924898716899973ULL, 14514635994184636453ULL, false},
    {83, 3, 516, 5450999780754023009ULL, 6718723743053772015ULL, 5450996482219138376ULL, 6718723743053772015ULL, 334924898716899973ULL, 14514635994184636453ULL, false},
    {92, 2, 313, 9777228295998767077ULL, 2947169761259739895ULL, 7376963928221484420ULL, 9777228295998767077ULL, 2947169761259739895ULL, 14514635994184636453ULL, true},
    {92, 9, 391, 9777228295998767077ULL, 5992351310535227737ULL, 5451003079288907642ULL, 5992351310535227737ULL, 15000190659408695438ULL, 14514635994184636453ULL, true},
    {92, 10, 31, 9777228295998767077ULL, 5451003079288907642ULL, 8874781666149271063ULL, 5992351310535227737ULL, 15000190659408695438ULL, 14514635994184636453ULL, true},
};
enum class Control { Observed, Idle, OwnedChild, Reused, Unconfirmed, Late, Foreign, Physical, Windup };

inline void ReplayRow(const Row& row,bool host,Control control){
    Fixture f;
    NativeLease route(f,host);
    const auto enemyBody=Address(f.enemy);
    Put(enemyBody+0xc0,row.target);
    const Id scope=f.scope.load();
    const pd::Pair pair{{route.link.run,route.link.encounter,4,8410816843716098218ULL,row.target,0},row.target,
                        f.proof.player,{f.enemyHandle,row.target},f.actor,enemyBody};
    auto m=Opening(0);m.witnessedPair=true;m.serial=20;m.episode=row.episode;m.name=row.stage;
    m.spawner=pair.enemy.spawner;m.hostId=m.guestId=row.target;m.phase={row.root,row.previous,row.phase};
    pd::Mirror play{scope,m.episode};play.pair=pair;play.last=m;--play.last.serial;
    play.last.name=row.previous;play.last.phase={row.root,row.root,row.phase-1};
    selected_impact_tests::SelectedAction playerStore,victimStore,resultStore,priorStore;
    pd::Action player=playerStore.Set(f,pair,row.partner,3,8,true),enemy{};
    if(row.infected)enemy=victimStore.Set(f,pair,row.infected,2,9,false,true);
    if(row.played)play.root=play.accepted=player;
    if(control==Control::Idle||control==Control::Unconfirmed||control==Control::Late)player={};
    if(control==Control::Reused)++play.accepted.generation;
    if(control==Control::OwnedChild)play.root=play.accepted=priorStore.Set(f,pair,row.root,0,10,true);
    if(control==Control::Windup)enemy=victimStore.Set(f,pair,nr_runner::Sid("runner-melee-attack"),0,9,true);
    const bool reaction=pd::melee::RecordedInfectedReaction(m.name);
    const auto returned=resultStore.Set(f,pair,m.name,0,15,!reaction,reaction);
    standalone::melee_query::FightReadings reads{physicalPlayerId,pair.attacker.id,row.target,
        {player.name,player.instance?pair.attacker.id:0,0,true},
        {enemy.name,control==Control::Windup?row.target:0,enemy.instance&&control!=Control::Windup?row.target:0,true},{0,0,0,true}};
    if(control==Control::Foreign)Put(player.instance+0x1128,mem::Handle{pair.defender.handle.slot,pair.defender.handle.generation+1});
    if(control==Control::Physical)reads.copy.defender=reads.physical;
    pd::FlinchRoot pending{};vr::StageChecks gates{};gates.Common("no confirmed signed predecessor flinch");
    const char* reason{};Id now=100+(control==Control::Observed?row.age:20);unsigned starts=0;
    const auto pump=[&]{
        pd::Replay request{route.link,scope,m,pair};request.receivedAt=100;
        const auto fallback=[&](auto& start){
            return pd::PlayStalledStage(play,request,pending,reason,gates,[&]()->const char*{
                if(now-100>500)return "original stage deadline expired";
                return pd::StalledRoles(play,pair,reads,player,enemy);
            },start,[&](const pd::Action& a){return (reaction?enemy:player)==a;},[&]{return now;});
        };
        return play.PlayerMelee(scope,now,m,pair,[&]{return std::optional(player);},[&]{return pd::FightStatus(reads);},
            [](const auto&){return false;},[&](pd::Action prior){
                Require(request.stalledRoot&&!prior.instance,"Case C uses the guarded fresh root");
                ++starts;request.acceptedAt=now;return vr::Submission{returned,false};
            },[&]{return now;},nullptr,nullptr,&reason,false,
            [&](auto& start)->std::optional<pd::Result>{
                if(pending.returned.instance)return fallback(start);
                return std::nullopt;
            },[&](auto& start,bool){return fallback(start);});
    };
    const auto first=pump();
    const bool negative=(control==Control::Observed&&(!row.played||row.age>500))||
        control==Control::Foreign||control==Control::Physical||control==Control::Reused||control==Control::Windup;
    if(negative){
        Require((first==pd::Result::Wait||first==pd::Result::Occupied)&&!starts,"an unproved stage cannot restart");
        if(control!=Control::Physical)Require(gates.a&&gates.b&&gates.c,"all three pair checks have a reason");
        return;
    }
    Require(first==pd::Result::Wait&&starts==1&&pending.returned==returned,"await the actual signed allocation");
    Require(pump()==pd::Result::Wait&&starts==1,"readback waits cannot issue a second root");
    if(control!=Control::Unconfirmed)(reaction?enemy:player)=returned;
    now=(control==Control::Late||control==Control::Unconfirmed)?601:600;
    const auto done=pump();
    if(now>600){Require(done==pd::Result::Refused&&reason&&starts==1,"deadline preserves the refusal");return;}
    Require(done==(reaction?pd::Result::VictimStarted:pd::Result::FreshPhase)&&
            (reaction?play.lastVictimReaction:play.accepted)==returned&&starts==1,"credit the correct performer's native readback");
    Require(pump()==pd::Result::Ignore,"a duplicate phase cannot restart");
}
inline void Run(){
    for(bool host:{false,true}){
        for(const auto& row:archive)ReplayRow(row,host,Control::Observed);
        for(auto c:{Control::Idle,Control::Unconfirmed,Control::Late})ReplayRow(archive[1],host,c);
        for(auto c:{Control::Reused,Control::Foreign,Control::Physical,Control::Windup})ReplayRow(archive[0],host,c);
        ReplayRow(archive[14],host,Control::OwnedChild);
    }
    std::puts("PASS r173 stalled signed chains, per-case refusals and in-window native readback on both observers");
}
}
