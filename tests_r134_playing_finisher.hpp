#pragma once
#include "tests_r131_native_impact_pair.hpp"

namespace playing_finisher_tests {
using namespace selected_impact_tests;
struct Fight {
    Id hostEnemy;
    const char *opening,*approach,*finish;
    Id approachKind;
};
constexpr Fight lowCover{58845,"fist-low-cover-neck-attack-enter-close","fist-low-cover-head-smash-finisher",
    "fist-low-cover-head-smash-finisher-sync",0xb6d73fb92e9916a3ULL};
constexpr Fight stunThrow{423213,"fist-light-attack-1","fist-stun-throw-finisher",
    "fist-stun-throw-finisher-sync",nr_runner::Sid("melee-player-finisher-with-intro")};
constexpr Fight knife{58866,"switchblade-light-attack-1","switchblade-chest-finisher",
    "switchblade-chest-finisher-sync",nr_runner::Sid("melee-player-finisher-with-intro")};
enum class Schedule { Sparse, Full, Fresh, AcceptedOpening, WrongTarget, ExtraActor, StaleAsset,
    StaleAction, WrongKind, MissingVictim, ChangingVictim, LocalFight, Repeated, NewAllocation, WrongScope };

template<class Exchange,class Stage>
void Replay(Fixture& f,NativeLease& route,const Fight& fight,Schedule mode,bool modern,Exchange exchange,Stage stage){
    const Id peerId=fight.hostEnemy+1000; // The signed test session has distinct IDs for the same enemy.
    const Id local=route.link.host?fight.hostEnemy:peerId,peer=route.link.host?peerId:fight.hostEnemy;
    const auto npcBody=Address(f.enemy),table=f.image.base+guard::InfectedTable,slot=table+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"infected type page");
    Put(slot,f.image.base+guard::OffGuardRva);Put(npcBody,table);Put(npcBody+0xc0,local);
    const pd::Pair pair{{route.link.run,route.link.encounter,4,8410816843716098218ULL,local,0},peer,
                         f.proof.player,{f.enemyHandle,local},f.actor,npcBody};
    const auto scope=f.scope.load();
    const std::array names{nr_runner::Sid(fight.opening),nr_runner::Sid(fight.approach),nr_runner::Sid(fight.finish)};
    std::array<SelectedAction,4> slots{};
    std::array<pd::Action,4> actions{};
    for(unsigned i=0;i<4;++i){
        actions[i]=slots[i].Set(f,pair,names[std::min(i,2u)],i,52+i,i>=2);
        if(i)Put(Address(slots[i].definition)+0x10,i==1?fight.approachKind:Id{0x48ffce15e363641bULL});
    }
    pd::Mirror play;
    pd::Action player{},victim{};
    auto msg=Opening(0);msg.witnessedPair=true;msg.spawner=pair.enemy.spawner;msg.ordinal=0;msg.hostId=fight.hostEnemy;msg.guestId=peerId;
    const auto iterations=mode==Schedule::Repeated||mode==Schedule::NewAllocation?4u:3u;
    unsigned approvals{},stockStarts{};
    for(unsigned i=0;i<iterations;++i){
        const auto live=i==3&&mode==Schedule::Repeated?actions[2]:actions[i];
        const bool fresh=mode==Schedule::Fresh;
        if(i&&!fresh){player=live;victim=i>=2?live:pd::Action{};}
        if(i==2)switch(mode){
            case Schedule::WrongTarget:Put(live.instance+0x1118,f.physical.handle);break;
            case Schedule::ExtraActor:Put(live.instance+0x1128,f.physical.handle);break;
            case Schedule::StaleAsset:Put(live.instance+0xeb0,16u);break;
            case Schedule::StaleAction:Put(live.instance+0x94,live.generation+1);break;
            case Schedule::WrongKind:Put(Address(slots[i].definition)+0x10,Id{});break;
            case Schedule::MissingVictim:victim={};break;
            default:break;
        }
        msg.name=live.name;if(i)msg.phase={names[0],actions[i-1].name,i};
        msg=exchange(msg);
        // Full script roles on the approach isolate the finishing stage in the negative controls.
        const bool full=mode==Schedule::Full||fresh||(i==1&&mode>=Schedule::WrongTarget&&mode!=Schedule::WrongScope);
        const Reading first{player.name,player.instance?pair.attacker.id:0,player.instance&&full?local:0,true};
        const Reading second{victim.name,victim.instance&&full?pair.attacker.id:0,victim.instance?local:0,true};
        const Reading physical=i==2&&mode==Schedule::LocalFight?Reading{live.name,physicalPlayerId,local,true}:Reading{0,0,0,true};
        unsigned reads{};
        const auto current=[&]{return std::optional(player);};
        const auto infected=[&]{
            auto seen=victim;
            if(i==2&&mode==Schedule::ChangingVictim&&++reads>=2)++seen.generation;
            return seen;
        };
        const auto stock=[&](pd::Action){
            if(!i&&mode!=Schedule::AcceptedOpening)return vr::Submission{{},false};
            Require(fresh||!i,"an existing finisher must never be submitted again");
            ++stockStarts;player=actions[i];victim=i>=2?player:pd::Action{};
            return vr::Submission{player,false};
        };
        const auto deliver=[&]{
            return play.PlayerMelee(scope,GetTickCount64(),msg,pair,current,
                [&]{return pd::PlayerFight(physicalPlayerId,pair.attacker.id,local,first,second,physical);},
                [&](const auto& action){return stage(play,pair,action,&msg,physicalPlayerId,first,second,current,infected);},
                stock,GetTickCount64);
        };
        if(i==1&&mode==Schedule::WrongScope)standalone::enemies::scopeVersion.store(scope+1);
        const auto result=deliver();
        if(i==1&&mode==Schedule::WrongScope)standalone::enemies::scopeVersion.store(scope);
        if(!i){
            Require(result==(mode==Schedule::AcceptedOpening?pd::Result::Started:pd::Result::Refused),"signed opening decision");
        }else if(fresh){
            Require(result==(i==1?pd::Result::FreshPhase:pd::Result::Advanced),"a fresh finisher can start through stock");
        }else{
            const bool invalid=i==2&&mode>=Schedule::WrongTarget&&mode<=Schedule::LocalFight;
            const bool repeats=i==3&&mode==Schedule::Repeated;
            if(invalid||repeats||mode==Schedule::WrongScope||(!full&&!modern)){
                const auto expected=i==2&&mode==Schedule::LocalFight?pd::Result::Occupied:pd::Result::Wait;
                if(result!=expected)throw std::runtime_error("unexpected finisher decision for "+std::string(fight.finish)+
                    ", schedule "+std::to_string(int(mode))+", phase "+std::to_string(i)+", result "+std::to_string(int(result)));
                Require(stockStarts==(mode==Schedule::AcceptedOpening?1u:0u),"no extra constructors on refusal");
                return;
            }
            Require(result==pd::Result::AlreadyPlaying&&play.accepted==live,"observer retains the original native allocation");
            ++approvals;
        }
        Require(deliver()==pd::Result::Ignore,"duplicate signed stage does not restart the finisher");
    }
    Require(stockStarts==(mode==Schedule::Fresh?2u:mode==Schedule::AcceptedOpening?1u:0u),"exact number of native starts");
    Require(approvals==(mode==Schedule::Fresh?0u:iterations-1),"all existing phases confirmed");
}
inline void Run(){
    for(bool host:{false,true})for(const auto& sequence:{lowCover,stunThrow,knife})
        for(auto mode:{Schedule::Sparse,Schedule::Full,Schedule::Fresh,Schedule::AcceptedOpening,Schedule::WrongTarget,Schedule::ExtraActor,
                      Schedule::StaleAsset,Schedule::StaleAction,Schedule::WrongKind,Schedule::MissingVictim,Schedule::ChangingVictim,
                      Schedule::LocalFight,Schedule::Repeated,Schedule::NewAllocation,Schedule::WrongScope}){
            Fixture f;NativeLease route(f,host);
            SignedMoves(route.link,f.scope.load(),!host,[&](const auto& exchange,const auto&){
                Replay(f,route,sequence,mode,true,exchange,[](const auto&... args){return pd::StagePair(args...);});
            });
        }
    std::puts("PASS r134 in-progress infected finishers after refused or accepted openings, both observers");
}
}
