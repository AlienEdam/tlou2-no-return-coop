#pragma once
#include "tests_r131_native_impact_pair.hpp"
#include "tests_paired_infected_impact.hpp"

namespace contextual_impact_tests {
using namespace selected_impact_tests;
constexpr Id retailHitKind=0x28b55e5402d2c47cULL;
constexpr Id retailOpeningKind=nr_runner::Sid("melee-player-swing-free-contextual");
constexpr const char* coverName="switchblade-low-cover-attack-left-enter-hit";
enum class Timing { Existing, BothScriptRoles, Fresh, OtherEnemy, ChangedAsset };
inline auto JacksonNames(){
    return std::array{nr_runner::Sid(jacksonKnife.opening),nr_runner::Sid(jacksonKnife.flinch),
        nr_runner::Sid(jacksonKnife.hit),nr_runner::Sid(jacksonKnife.following),nr_runner::Sid(coverName)};
}

template<class Exchange>
void Jackson(Fixture& f,NativeLease& route,Timing timing,bool current,Exchange exchange){
    const Id localRunnerId=route.link.host?58866:54788,peer=route.link.host?54788:58866;
    const auto body=Address(f.enemy),table=f.image.base+guard::InfectedTable,slot=table+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"infected type fixture");
    Put(slot,f.image.base+guard::OffGuardRva);Put(body,table);Put(body+0xc0,localRunnerId);
    const pd::Pair actors{{route.link.run,route.link.encounter,4,8410816843716098218ULL,localRunnerId,0},peer,
                          f.proof.player,{f.enemyHandle,localRunnerId},f.actor,body};
    const auto names=JacksonNames();
    std::array<SelectedAction,5> storage{};
    const std::array moves{storage[0].Set(f,actors,names[0],0,51,false),
                           storage[1].Set(f,actors,names[1],2,52,false,true),
                           storage[2].Set(f,actors,names[2],1,53,true),
                           storage[3].Set(f,actors,names[3],2,54,false),
                           storage[4].Set(f,actors,names[4],3,55,true)};
    Put(Address(storage[3].definition)+0x10,retailOpeningKind);
    Put(Address(storage[4].definition)+0x10,retailHitKind);
    if(timing==Timing::OtherEnemy)Put(moves[4].instance+0x1118,f.physical.handle);
    if(timing==Timing::ChangedAsset)Put(moves[4].instance+0xeb0,16u);
    const auto scope=f.scope.load();
    pd::Mirror mirror;
    pd::Action player{},victim{};
    auto msg=Opening(0);msg.witnessedPair=true;msg.spawner=actors.enemy.spawner;msg.ordinal=0;msg.hostId=58866;msg.guestId=54788;
    std::array<unsigned,5> starts{};
    for(unsigned i=0;i<moves.size();++i){
        if(i==1)player=victim=moves[2];
        if(i==4&&timing!=Timing::Fresh)player=victim=moves[4];
        msg.name=names[i];
        if(i)msg.phase={names[0],names[i-1],i};
        msg=exchange(msg);
        const bool full=i==4&&(timing==Timing::BothScriptRoles||timing==Timing::Fresh);
        const Reading a{player.name,player.instance?actors.attacker.id:0,full?localRunnerId:0,true};
        const Reading b{victim.name,full?actors.attacker.id:0,victim.instance?localRunnerId:0,true};
        const auto read=[&]{return std::optional(player);};
        const auto stock=[&](const pd::Action& parent){
            Require((!i&&!parent.instance)||(i==1&&parent==moves[2])||(i==3&&parent==moves[2])||
                    (i==4&&timing==Timing::Fresh&&parent==moves[3]),"contact continues the selected local animation");
            ++starts[i];
            if(i==1)victim=moves[i];else player=victim=moves[i];
            return vr::Submission{moves[i],false};
        };
        const auto deliver=[&]{return mirror.PlayerMelee(scope,GetTickCount64(),msg,actors,read,[&]{
                return pd::PlayerFight(physicalPlayerId,actors.attacker.id,localRunnerId,a,b,{0,0,0,true});},
            [&](const auto& selected){return pd::StagePair(mirror,actors,selected,&msg,physicalPlayerId,a,b,read,[&]{return victim;});},
            stock,GetTickCount64,nullptr,[&]{return victim.name==msg.name?victim:pd::Action{};});};
        const auto result=deliver();
        if(i==4&&(timing==Timing::OtherEnemy||timing==Timing::ChangedAsset||(!current&&timing==Timing::Existing))){
            Require(result==pd::Result::Wait&&!starts[i],"unconfirmed contextual hit waits without a native restart");return;
        }
        const std::array expected{pd::Result::Started,pd::Result::VictimStarted,pd::Result::AlreadyPlaying,
                                  pd::Result::Advanced,timing==Timing::Fresh?pd::Result::Advanced:pd::Result::AlreadyPlaying};
        Require(result==expected[i]&&deliver()==pd::Result::Ignore,"signed action advances exactly once");
    }
    Require(starts==std::array<unsigned,5>{1,1,0,1,unsigned(timing==Timing::Fresh)}&&mirror.accepted==moves[4],
            "the full Jackson attack reaches the second distinct contact");
}
inline void Run(){
    for(bool host:{false,true}){
        for(auto mode:{Timing::Existing,Timing::BothScriptRoles,Timing::Fresh,Timing::OtherEnemy,Timing::ChangedAsset}){
            Fixture fixture;NativeLease route(fixture,host);
            SignedMoves(route.link,fixture.scope.load(),!host,[&](const auto& exchange,const auto&){Jackson(fixture,route,mode,true,exchange);});
        }
        for(unsigned seat:{0u,1u}){
            paired_infected_impact_tests::Replay(coverName,seat,host,retailHitKind);
            paired_infected_impact_tests::Replay(coverName,seat,host,retailHitKind,true);
        }
    }
    std::puts("PASS r132 Jackson low-cover contact and retained placement on both observers");
}
}
