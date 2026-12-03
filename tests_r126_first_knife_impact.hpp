#pragma once
#include "tests_provisional_infected_flinch.hpp"

namespace first_knife_impact_tests {
using namespace provisional_flinch_tests;

enum class Case { Submitted, AlreadyReacting, ChangedParent, ChangedVictim, OtherTarget, DifferentWindup, PhysicalFight };

void Replay(bool ownerHost,bool farOpening,Case scenario){
    Fixture f;
    NativeLease session(f,!ownerHost);
    const Id enemy=farOpening?339103:28504;
    const Id scope=f.scope.load(),remote=enemy+900,spawner=8410816843716098218ULL;
    const Id swing=scenario==Case::DifferentWindup?nr_runner::Sid("switchblade-light-attack-2"):
        farOpening?nr_runner::Sid("switchblade-light-attack-1-far"):nr_runner::Sid("switchblade-light-attack-1");
    const Id reaction=farOpening?nr_runner::Sid("infected-hr-back-center-c"):nr_runner::Sid("infected-hr-hip-back-right-from-right-a");
    const Id impact=nr_runner::Sid("switchblade-light-attack-1-hit-inf");
    const auto body=Address(f.enemy),table=f.image.base+guard::InfectedTable,slot=table+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
            "mapped runner type for the first knife impact");
    Put(slot,f.image.base+guard::OffGuardRva);Put(body,table);Put(body+0xc0,enemy);
    const pd::Pair pair{{session.link.run,session.link.encounter,4,spawner,enemy,1},remote,
                        f.proof.player,{f.enemyHandle,enemy},f.actor,body};
    const pd::Action opening{Address(f.action),swing,{501,0,9},70};
    const pd::Action flinch{Address(f.childAction),reaction,{501,1,9},71};
    auto flinchDefinition=f.definition;
    const auto installAction=[&](const pd::Action& action,std::uintptr_t definition,bool playerTrack){
        Put(action.instance+0x94,action.generation);Put(action.instance+0xd18,action.lineage);
        Put(action.instance+0xe90,definition);Put(action.instance+0xe98,Address(f.resource));
        Put(action.instance+0xea0,Id{112});Put(action.instance+0xeb0,17u);
        Put(definition,action.name);Put(definition+0x68,Id{playerTrack?1u:0u});
        Put(definition+0x70,Id{playerTrack?0u:1u});
        Put(action.instance+0x1108,pair.attacker.handle);Put(action.instance+0x1118,pair.defender.handle);
    };
    pd::Mirror mirror;
    pd::Action player{},infected{};
    const auto startFlinch=[&]{
        installAction(flinch,Address(flinchDefinition),false);infected=flinch;
        Put(opening.instance+0x1118,mem::Handle{});
        Put(opening.instance+0x1128,scenario==Case::OtherTarget?f.physical.handle:mem::Handle{});
    };
    unsigned nativeFlinches{},nativeImpacts{},usedReleasedPair{};
    SignedMoves(session.link,scope,ownerHost,[&](const auto& exchange,const auto&){
        auto msg=Opening(0);msg.witnessedPair=true;msg.spawner=spawner;msg.ordinal=1;
        msg.hostId=session.link.host?enemy:remote;msg.guestId=session.link.host?remote:enemy;
        const std::array<Id,3> names{swing,reaction,impact};
        for(unsigned i=0;i<names.size();++i){
            msg.name=names[i];
            if(i)msg.phase={swing,names[i-1],i};
            msg=exchange(msg);
            const bool adopted=scenario==Case::AlreadyReacting||scenario==Case::ChangedParent;
            if(i==1&&adopted)startFlinch();
            const bool released=i==2||(i==1&&adopted);
            const Reading first{player.name,player.instance?pair.attacker.id:0,player.instance&&!released?enemy:0,true};
            const Reading second{infected.name,infected.instance&&!released?pair.attacker.id:0,infected.instance?enemy:0,true};
            const Reading physical=i==2&&scenario==Case::PhysicalFight?Reading{swing,physicalPlayerId,enemy,true}:Reading{0,0,0,true};
            const auto read=[&]{
                auto live=player;
                if(i==1&&scenario==Case::ChangedParent)++live.generation;
                return std::optional(live);
            };
            const auto readInfected=[&]{
                auto live=infected;
                if(i==2&&scenario==Case::ChangedVictim)++live.generation;
                return live;
            };
            const auto paired=[&](const pd::Action& current){
                bool used{};
                const bool ok=pd::StagePair(mirror,pair,current,&msg,physicalPlayerId,first,second,read,readInfected,nullptr,&used);
                if(used)++usedReleasedPair;
                return ok;
            };
            const auto stock=[&](const pd::Action& parent){
                if(!i){
                    installAction(opening,Address(f.definition),true);player=infected=opening;
                    return vr::Submission{opening,false};
                }
                Require(parent==opening,"the flinch and paired impact both branch from the original attacker swing");
                if(i==1){++nativeFlinches;startFlinch();return vr::Submission{flinch,false};}
                ++nativeImpacts;
                const pd::Action result{opening.instance,impact,{501,1,9},72};
                player=infected=result;
                return vr::Submission{result,false};
            };
            const auto reactionOnRunner=[&]{
                const auto live=readInfected();
                if(i!=1||live.name!=reaction)return pd::Action{};
                // An independent flinch must still report both actors. After our stock
                // submission the defender alone suffices for that exact allocation.
                const Reading active{live.name,adopted?pair.attacker.id:0,enemy,true};
                return pd::ReactionRoles(active,pair,live,adopted?pd::Action{}:flinch)?live:pd::Action{};
            };
            const auto deliver=[&]{return mirror.PlayerMelee(scope,GetTickCount64(),msg,pair,read,
                [&]{return pd::PlayerFight(physicalPlayerId,pair.attacker.id,enemy,first,second,physical);},
                paired,stock,GetTickCount64,nullptr,reactionOnRunner);};
            const auto result=deliver();
            if(i==0)Require(result==pd::Result::Started,"the first signed near or far knife swing starts");
            if(i==1)Require(result==(adopted?pd::Result::VictimReacting:pd::Result::VictimStarted),"exact defender flinch acknowledged once");
            if(i==2){
                const bool valid=scenario==Case::Submitted||scenario==Case::AlreadyReacting;
                const auto expected=valid?pd::Result::Advanced:scenario==Case::PhysicalFight?pd::Result::Occupied:pd::Result::Wait;
                Require(result==expected&&nativeImpacts==(valid?1u:0u)&&usedReleasedPair==(valid?1u:0u),
                        "only the recorded opening and its same-runner flinch may start this released impact");
                if(!valid)return;
            }
            Require(deliver()==pd::Result::Ignore,"duplicate signed stage cannot repeat the stock start");
        }
        Require(nativeFlinches==(scenario==Case::AlreadyReacting?0u:1u)&&nativeImpacts==1,
                "one paired hit with exactly one runner reaction");
    });
}
// At Ski Restaurant, the observer's own hit reaction and paired impact ran before
// the two messages from the host. Stock branched the signed flinch from that
// paired impact, then acknowledged the impact that was still on the partner.
void AlreadyAtImpact(bool ownerHost){
    Fixture f;
    NativeLease session(f,!ownerHost);
    constexpr Id enemy=458097,remote=enemy+900,spawner=8410816843716098218ULL;
    const Id scope=f.scope.load();
    const pd::Pair pair{{session.link.run,session.link.encounter,4,spawner,enemy,1},remote,
                        f.proof.player,{f.enemyHandle,enemy},f.actor,Address(f.enemy)};
    const Id first=nr_runner::Sid("switchblade-light-attack-1"),hit=nr_runner::Sid("switchblade-light-attack-1-hit-inf");
    const pd::Action swing{Address(f.action),first,{871,0,4},11};
    const pd::Action impact{Address(f.action),hit,{871,1,4},12};
    const pd::Action localFlinch{Address(f.childAction),nr_runner::Sid("infected-hr-right-shoulder-from-right-a"),{871,1,4},16};
    const pd::Action signedFlinch{Address(f.childAction),nr_runner::Sid("infected-hr-left-horizontal-d"),{871,2,4},17};
    pd::Action player{},victim{},submitted{};
    pd::Mirror mirror;
    unsigned calls{};
    SignedMoves(session.link,scope,ownerHost,[&](const auto& exchange,const auto&){
        auto msg=Opening(0);msg.witnessedPair=true;msg.spawner=spawner;msg.ordinal=1;
        msg.hostId=session.link.host?enemy:remote;msg.guestId=session.link.host?remote:enemy;
        const auto read=[&]{return std::optional(player);};
        const auto query=[&](const pd::Action& live){
            return Reading{live.name,live.instance?pair.attacker.id:0,live.instance?enemy:0,true};
        };
        const auto stock=[&](const pd::Action& previous){
            ++calls;
            if(msg.name==first){
                Require(!previous.instance,"the received host opener starts once");player=victim=submitted=swing;
            }else{
                Require(msg.name==signedFlinch.name&&previous==impact,"the owner's flinch branches from the live local impact");
                victim=submitted=signedFlinch;
            }
            return vr::Submission{submitted,false};
        };
        const auto deliver=[&]{
            return mirror.PlayerMelee(scope,GetTickCount64(),msg,pair,read,[&]{
                return pd::PlayerFight(physicalPlayerId,pair.attacker.id,enemy,query(player),query(victim),Reading{0,0,0,true});
            },[&](const pd::Action& current){
                return pd::StagePair(mirror,pair,current,&msg,physicalPlayerId,query(player),query(victim),read,[&]{return victim;});
            },stock,GetTickCount64,nullptr,[&]{
                return victim.name==msg.name&&pd::ReactionRoles(query(victim),pair,victim,submitted)?victim:pd::Action{};
            });
        };
        msg.name=first;msg=exchange(msg);
        Require(deliver()==pd::Result::Started&&deliver()==pd::Result::Ignore,"one signed opener");
        player=impact;victim=localFlinch;
        msg.name=signedFlinch.name;msg.phase={first,first,1};msg=exchange(msg);
        Require(deliver()==pd::Result::VictimStarted&&player==impact&&victim==signedFlinch,
                "the new signed runner or stalker reaction keeps the existing partner impact");
        Require(deliver()==pd::Result::Ignore,"the owner's flinch cannot be replayed twice");
        msg.name=hit;msg.phase={first,signedFlinch.name,2};msg=exchange(msg);
        Require(deliver()==pd::Result::AlreadyPlaying&&deliver()==pd::Result::Ignore&&calls==2&&mirror.accepted==impact,
                "the observed impact needs no second native start");
    });
}
void Run(){
    for(bool ownerHost:{false,true})
        for(bool farOpening:{false,true})
            for(auto scenario:{Case::Submitted,Case::AlreadyReacting,Case::ChangedParent,Case::ChangedVictim,
                               Case::OtherTarget,Case::DifferentWindup,Case::PhysicalFight})Replay(ownerHost,farOpening,scenario);
    std::puts("PASS r126 Brewery and Overlook first knife impacts from near and far openings on both observers");
    for(bool ownerHost:{false,true})AlreadyAtImpact(ownerHost);
    std::puts("PASS r126 Ski Restaurant local impact before signed flinch and hit, one observer impact");
}
}
