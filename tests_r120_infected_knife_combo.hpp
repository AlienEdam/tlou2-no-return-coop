#pragma once
#include "tests_provisional_infected_flinch.hpp"

namespace infected_knife_combo_tests {
using namespace provisional_flinch_tests;
enum class Control { OriginalGate, SplitActors, SharedAction, OtherTarget, ReplacedVictim, ChangedBetweenReads, PhysicalFight };
constexpr std::array<const char*,13> recorded{
    "player-contextual-dodge-right-contextual-DEBUG-ALL","infected-hr-hip-back-left-from-right-a",
    "switchblade-dodge-back-attack-1-hit-inf","switchblade-light-attack-2","infected-hr-hip-front-right-from-left-a",
    "switchblade-light-attack-2-hit-inf","switchblade-light-attack-3","infected-hr-left-horizontal-d",
    "switchblade-light-attack-3-hit-inf","switchblade-stun-breaker-left-slash","switchblade-stun-breaker-left-slash-hit",
    "switchblade-stun-breaker-bash","switchblade-stun-breaker-bash-hit"
};

void ReplayChain(bool ownerHost,Control mode){
    Fixture f;
    NativeLease session(f,!ownerHost);
    constexpr Id target=8419391988441179580ULL,remote=target+900;
    const auto body=Address(f.enemy),table=f.image.base+guard::InfectedTable,slot=table+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"infected type fixture");
    Put(slot,f.image.base+guard::OffGuardRva);Put(body,table);Put(body+0xc0,target);
    const Id scope=f.scope.load(),spawner=8410816843716098218ULL;
    const pd::Pair pair{{session.link.run,session.link.encounter,4,spawner,target,1},remote,
                        f.proof.player,{f.enemyHandle,target},f.actor,body};
    pd::Mirror mirror;
    pd::Action player{},victim{};
    auto otherDefinition=f.definition;
    unsigned started{},corroborated{};
    SignedMoves(session.link,scope,ownerHost,[&](const auto& exchange,const auto&){
        auto msg=Opening(0);msg.witnessedPair=true;msg.spawner=spawner;msg.ordinal=1;
        msg.hostId=session.link.host?target:remote;msg.guestId=session.link.host?remote:target;
        const Id root=nr_runner::Sid(recorded.front());
        for(unsigned i=0;i<recorded.size();++i){
            msg.name=nr_runner::Sid(recorded[i]);
            if(i)msg.phase={root,nr_runner::Sid(recorded[i-1]),i};
            msg=exchange(msg);
            const bool reaction=i==1||i==4||i==7,afterFlinch=i==5||i==8;
            const Reading first{player.name,player.instance?pair.attacker.id:0,player.instance&&!afterFlinch?target:0,true};
            const Reading second{victim.name,victim.instance&&!afterFlinch?pair.attacker.id:0,victim.instance?target:0,true};
            const Reading physical=mode==Control::PhysicalFight&&i==5?Reading{root,physicalPlayerId,target,true}:Reading{0,0,0,true};
            const auto read=[&]{return std::optional(player);};
            unsigned infectedReads{};
            const auto readInfected=[&]{
                auto live=victim;
                if(i==5&&(mode==Control::ReplacedVictim||(mode==Control::ChangedBetweenReads&&++infectedReads>1)))++live.generation;
                return live;
            };
            const auto paired=[&](const pd::Action& current){
                if(mode==Control::OriginalGate)
                    return pd::PlayerPairFromReadings(mirror,pair,current,&msg,physicalPlayerId,first,second,read);
                bool used{};
                const bool yes=pd::StagePair(mirror,pair,current,&msg,physicalPlayerId,first,second,read,readInfected,nullptr,&used);
                if(used)++corroborated;
                return yes;
            };
            const auto stock=[&](const pd::Action& prior){
                if(!i)return vr::Submission{{},false}; // the observed opening refusal
                const auto instance=reaction?Address(f.childAction):Address(f.action);
                const auto definition=reaction?Address(otherDefinition):Address(f.definition);
                const Lineage sequence{501,prior.instance?prior.lineage.step+1:0u,9};
                const pd::Action action{instance,msg.name,sequence,static_cast<unsigned>(70+i)};
                Put(instance+0x94,action.generation);Put(instance+0xd18,sequence);
                Put(instance+0xe90,definition);Put(instance+0xe98,Address(f.resource));Put(instance+0xea0,Id{112});Put(instance+0xeb0,17u);
                Put(definition,msg.name);Put(definition+0x68,Id{reaction?0u:1u});Put(definition+0x70,Id{reaction?1u:0u});
                Put(instance+0x1108,pair.attacker.handle);Put(instance+0x1118,pair.defender.handle);
                if(reaction){
                    victim=action;
                    if(player.instance){
                        Put(player.instance+0x1118,mem::Handle{});
                        Put(player.instance+0x1128,mode==Control::OtherTarget&&i==4?f.physical.handle:mem::Handle{});
                    }
                    if(mode==Control::SharedAction&&i!=1)player=action;
                }else{player=victim=action;}
                ++started;return vr::Submission{action,false};
            };
            const auto deliver=[&]{return mirror.PlayerMelee(scope,GetTickCount64(),msg,pair,read,
                [&]{return pd::PlayerFight(physicalPlayerId,pair.attacker.id,target,first,second,physical);},paired,stock,GetTickCount64,
                nullptr,[&]{return victim.name==msg.name?victim:pd::Action{};});};
            const auto observed=deliver();
            if(!i){Require(observed==pd::Result::Refused,"refused evasion keeps signed order");continue;}
            const bool good=mode==Control::SplitActors||mode==Control::SharedAction;
            if(i==5&&!good){
                Require(observed==(mode==Control::PhysicalFight?pd::Result::Occupied:pd::Result::Wait)&&started==4&&!corroborated,
                        "unverified flinch or different fight cannot consume the signed impact");return;
            }
            Require(observed==pd::Result::Advanced||observed==pd::Result::VictimStarted||observed==pd::Result::FreshPhase,
                    "recorded knife phase reaches the stock constructor");
            Require(deliver()==pd::Result::Ignore&&started==i,"duplicate delivery never starts another reaction or impact");
        }
        Require(started==12&&corroborated==2,"both detached impacts and the six later stages complete");
        msg.ended=true;msg.playedMs=4438;msg=exchange(msg);
        Require(mirror.End(scope,msg,pair)&&mirror.terminal.ended,"the matched recorded end closes the complete combo");
    });
}
void Run(){
    for(bool ownerHost:{false,true})
        for(auto control:{Control::OriginalGate,Control::SplitActors,Control::SharedAction,Control::OtherTarget,
                          Control::ReplacedVictim,Control::ChangedBetweenReads,Control::PhysicalFight})ReplayChain(ownerHost,control);
    std::puts("PASS r120 recorded switchblade combo after two infected flinches on both observers");
}
}
