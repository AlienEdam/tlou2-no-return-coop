#pragma once
#include "tests_r131_native_impact_pair.hpp"

namespace signed_flinch_tests {
using namespace provisional_flinch_tests;
using pd::FlinchStage;

struct Row {
    unsigned episode,phase;
    Id root,before,previous,stage,partner,infected,attacker,defender,target;
    FlinchStage outcome;
};
constexpr Row rows[]{
    {17,5,12666925175148488666ULL,5450996482219138376ULL,1021524688483558570ULL,9637267175827472014ULL,9637267175827472014ULL,1021524688483558570ULL,0ULL,8419391988441179580ULL,8419391988441179580ULL,FlinchStage::Playing},
    {17,6,12666925175148488666ULL,1021524688483558570ULL,9637267175827472014ULL,5450997581730766587ULL,9637267175827472014ULL,1021524688483558570ULL,0ULL,8419391988441179580ULL,8419391988441179580ULL,FlinchStage::Unconfirmed},
    {17,7,12666925175148488666ULL,9637267175827472014ULL,5450997581730766587ULL,15000190659408695438ULL,9637267175827472014ULL,1021524688483558570ULL,0ULL,8419391988441179580ULL,8419391988441179580ULL,FlinchStage::Unconfirmed},
    {27,2,795152392362633780ULL,795152392362633780ULL,7342799697451207412ULL,7376963928221484420ULL,795152392362633780ULL,7342799697451207412ULL,0ULL,8419393087952807791ULL,8419393087952807791ULL,FlinchStage::StartRoot},
    {45,5,12666925175148488666ULL,5450996482219138376ULL,1021524688483558570ULL,9637267175827472014ULL,9637267175827472014ULL,1021524688483558570ULL,0ULL,8419395286976064213ULL,8419395286976064213ULL,FlinchStage::Playing},
    {57,1,5450999780754023009ULL,0ULL,5450999780754023009ULL,15000190659408695438ULL,6718723743053772015ULL,3179902780999363454ULL,8419395286976064213ULL,0ULL,8419395286976064213ULL,FlinchStage::Unconfirmed},
};

enum class Control { Recorded, StaleGeneration, ForeignHandle, LocalFight, YieldedFlinch, LateReadback, OldReadback };

inline void ReplayRow(const Row& row,bool host,Control control){
    Fixture f;
    NativeLease route(f,host);
    const auto body=Address(f.enemy),table=f.image.base+guard::InfectedTable,slot=table+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"infected fixture page");
    Put(slot,f.image.base+guard::OffGuardRva);Put(body,table);Put(body+0xc0,row.target);
    const Id scope=f.scope.load();
    const pd::Pair pair{{route.link.run,route.link.encounter,4,8410816843716098218ULL,row.target,0},row.target,
                        f.proof.player,{f.enemyHandle,row.target},f.actor,body};
    selected_impact_tests::SelectedAction partnerStorage,infectedStorage,counterStorage;
    const auto partner=partnerStorage.Set(f,pair,row.partner,1,71,true);
    const auto flinch=infectedStorage.Set(f,pair,row.infected,2,72,false,true);
    const auto counter=counterStorage.Set(f,pair,row.stage,0,73,true);
    pd::Action live=partner,victim=flinch;
    if(control==Control::StaleGeneration)++victim.generation;
    if(control==Control::ForeignHandle)Put(flinch.instance+0x1118,f.physical.handle);
    standalone::melee_query::FightReadings reads{physicalPlayerId,pair.attacker.id,row.target,
        {row.partner,pair.attacker.id,0,true},{row.infected,row.attacker,row.defender,true},{0,0,0,true}};
    if(control==Control::LocalFight)reads.local={row.infected,physicalPlayerId,row.target,true};
    auto m=Opening(0);m.witnessedPair=true;m.episode=row.episode;m.serial=22;m.name=row.stage;
    m.spawner=pair.enemy.spawner;m.ordinal=0;m.hostId=m.guestId=row.target;m.phase={row.root,row.previous,row.phase};
    pd::Mirror play{scope,row.episode};
    play.pair=pair;play.last=m;--play.last.serial;play.last.name=row.previous;
    play.last.phase={row.root,row.before,row.phase-1};play.lastVictimReaction=flinch;
    play.victimReactionSerial=play.last.serial-(control==Control::YieldedFlinch?1u:0u);
    play.root=play.accepted=play.flinchParent=partner;
    pd::FlinchRoot pending{};
    const char* reason{};
    unsigned starts=0;Id now=120;
    const auto step=[&]{
        pd::Replay request{route.link,scope,m,pair};request.receivedAt=100;
        const auto read=[&]{return std::optional(live);};
        const auto submit=[&](const pd::Action& prior){
            Require(!prior.instance&&request.rootPredecessor==partner,"fresh selection has the exact signed player predecessor");
            ++starts;request.acceptedAt=now;
            return vr::Submission{counter,false};
        };
        return play.PlayerMelee(scope,now,m,pair,read,[&]{return pd::FightStatus(reads);},
            [](const pd::Action&){return false;},submit,[&]{return now;},nullptr,nullptr,&reason,false,
            [&](auto& start){return pd::PlayFlinchStage(play,request,pending,reason,[&](pd::Action& selected){
                selected=live;return pd::FlinchStageFromReadings(play,m,pair,scope,live,reads,read,[&]{return victim;});
            },start,[&](const auto& action){return live==action;},[&]{return now;});});
    };
    const auto first=step();
    if(control==Control::LocalFight){Require(first==pd::Result::Occupied&&!starts,"physical fight stays protected");return;}
    if(row.outcome==FlinchStage::Unconfirmed||control==Control::StaleGeneration||control==Control::ForeignHandle||control==Control::YieldedFlinch){
        Require(first==pd::Result::Wait&&!starts&&play.last.serial+1==m.serial,"unconfirmed stage retains the prior wait");
        auto successor=m;++successor.serial;++successor.phase.index;successor.phase.previous=m.name;
        successor.name=nr_runner::Sid("switchblade-light-attack-3-hit-inf");
        Require(pd::MayYieldToSuccessor(m,successor)&&play.ExpireWitnessedPhase(scope,m,pair),"signed successor can take the queue");
        return;
    }
    if(row.outcome==FlinchStage::Playing){
        Require(first==pd::Result::AlreadyPlaying&&!starts&&play.accepted==partner,"already playing impact uses zero starts");
    }else{
        Require(first==pd::Result::Wait&&starts==1&&play.last.serial+1==m.serial,"the opening dodge cannot count as the counter");
        Require(step()==pd::Result::Wait&&starts==1,"pending readback cannot start the root twice");
        if(control!=Control::OldReadback)live=counter;
        now=control==Control::Recorded?600:601;
        if(control!=Control::Recorded){
            Require(step()==pd::Result::Refused&&reason&&starts==1&&play.accepted==partner,"late or missing readback refuses and preserves the old accounting");
            return;
        }
        Require(step()==pd::Result::FreshPhase&&starts==1&&play.accepted==counter,"the signed native counter was read by its original deadline");
    }
    Require(step()==pd::Result::Ignore,"a repeated stage is never replayed");
}
inline void Run(){
    for(bool host:{false,true}){
        for(const auto& row:rows)ReplayRow(row,host,Control::Recorded);
        for(auto control:{Control::StaleGeneration,Control::ForeignHandle,Control::LocalFight,Control::YieldedFlinch})
            for(auto i:{0,3})ReplayRow(rows[i],host,control);
        for(auto control:{Control::LateReadback,Control::OldReadback})ReplayRow(rows[3],host,control);
    }
    std::puts("PASS r169 archived signed flinch successors, guarded counter root and native readback on both observers");
}
}
