#pragma once
#include "tests_r169_signed_flinch.hpp"
namespace prior_release_tests {
using namespace provisional_flinch_tests;
enum class Mode { End,Newer,Changed,Foreign,Physical,Reused,Unknown,Expired,Failed };
inline void Replay(bool host,unsigned phase,Mode mode){
    Fixture f;NativeLease route(f,host);
    constexpr Id oldId=8419393087952807791ULL,newId=8419391988441179580ULL,impact=9637267175827472014ULL;
    const auto body=Address(f.enemy);Put(body+0xc0,oldId);
    const Id scope=f.scope.load();
    const pd::Pair old{{route.link.run,route.link.encounter,4,8410816843716098218ULL,oldId,0},oldId,
                       f.proof.player,{f.enemyHandle,oldId},f.actor,body};
    pd::Pair next=old;next.peer=next.enemy.id=next.defender.id=newId;next.enemy.occurrence=1;
    selected_impact_tests::SelectedAction held,opening,other;
    const auto action=held.Set(f,old,impact,0,47,true);
    auto oldMove=Opening(0);oldMove.witnessedPair=true;oldMove.episode=31;oldMove.serial=34;oldMove.name=impact;
    oldMove.spawner=old.enemy.spawner;oldMove.hostId=oldMove.guestId=oldId;
    oldMove.phase={795152392362633780ULL,5450996482219138376ULL,3};
    auto m=Opening(0);m.witnessedPair=true;m.episode=36;m.serial=36;m.spawner=next.enemy.spawner;m.ordinal=1;
    m.hostId=m.guestId=newId;m.name=795152392362633780ULL;
    pd::Mirror mirror{scope,31};mirror.pair=old;mirror.accepted=mirror.root=action;mirror.last=oldMove;
    mirror.endRoot=opening.Set(f,old,oldMove.phase.root,0,30,true);mirror.endRoot.lineage.id=244;
    if(mode!=Mode::Newer){
        auto end=oldMove;end.ended=true;++end.serial;end.playedMs=900;
        Require(mirror.End(scope,end,old),"archived signed END reaches the older mirror");
        Require(mirror.Finish(1400,[&]{return std::optional(action);},[](auto){return false;})==pd::Result::Newer,
                "original END preserves a fresh root outside its opening lineage");
    }
    auto prior=pd::PriorForOpening(mirror,scope,m,next);
    Require(prior.action==action&&prior.last.episode==31,"keep the exact accepted action before switching episodes");
    auto common=m;common.episode=30;Require(!pd::PriorForOpening(mirror,scope,common,next).action.instance,"older packets grant no release");
    auto wrong=prior;wrong.scope=0;
    if(phase){m.phase={m.name,m.name,1};m.name=7376963928221484420ULL;++m.serial;}
    const Reading idle{0,0,0,true};
    standalone::melee_query::FightReadings block{physicalPlayerId,old.attacker.id,newId,
        {impact,old.attacker.id,oldId,true},phase?idle:Reading{922270215696195359ULL,newId,0,true},idle};
    auto oldReads=block;oldReads.infected=oldId;oldReads.enemy=idle;
    if(mode==Mode::Foreign)block.copy.defender=33;
    if(mode==Mode::Physical)block.local={impact,physicalPlayerId,newId,true};
    if(mode==Mode::Unknown)oldReads.enemy.valid=false;
    auto current=action;
    if(mode==Mode::Reused)++current.generation;
    unsigned checks=0,calls=0;
    const auto verify=[&]{
        ++checks;
        if(mode==Mode::Changed&&checks==2)return false;
        return pd::PriorController(prior,oldReads,current,{});
    };
    const auto release=[&](const pd::Pair& actors,const pd::Action& exact){
        Require(actors==old&&exact==action,"release uses the previous actors and exact allocation");
        ++calls;return mode!=Mode::Failed;
    };
    const auto pump=[&]{return pd::ReleasePrior(prior,scope,m,next,100,mode==Mode::Expired?601:600,block,verify,release);};
    Require(pd::ReleasePrior(wrong,scope,m,next,100,150,block,verify,release)==pd::PriorRelease::Unproved,"scope change revokes the release");
    const auto result=pump();const bool accepted=mode==Mode::End||mode==Mode::Newer||mode==Mode::Failed;
    Require(calls==(accepted?1u:0u),"only a still-owned action may be released");
    Require(result==(mode==Mode::Failed?pd::PriorRelease::Declined:accepted?pd::PriorRelease::Released:pd::PriorRelease::Unproved),
            "record the precise native release outcome");
    if(accepted){
        Require(pump()==pd::PriorRelease::Unproved&&calls==1,"one END per accepted allocation");
        bool rechecking=true,windup=!phase;
        auto gate=[&](pd::Occupancy native){return pd::SignedStageFight(block,true,rechecking,windup,false,[&]{return native;});};
        Require(gate(pd::Occupancy::AwaitRelease)==pd::Occupancy::AwaitRelease,"submitting END alone cannot start the next stage");
        block.copy=idle;block.enemy=idle;
        Require(gate(pd::Occupancy::Ready)==pd::Occupancy::Ready,"fresh clear readbacks release the new target gate");
    }
}
inline void Run(){
    for(bool host:{false,true})for(unsigned phase:{0u,1u})
        for(auto mode:{Mode::End,Mode::Newer,Mode::Changed,Mode::Foreign,Mode::Physical,Mode::Reused,Mode::Unknown,Mode::Expired,Mode::Failed})
            Replay(host,phase,mode);
    std::puts("PASS r175 exact prior signed END release, both Shipyard waits and protected native fights");
}
}
