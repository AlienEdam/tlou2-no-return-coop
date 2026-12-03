#pragma once
#include "tests_provisional_infected_flinch.hpp"

namespace selected_impact_tests {
using namespace provisional_flinch_tests;
struct Sequence {
    Id enemy;
    const char *opening,*flinch,*hit,*following;
};
constexpr Sequence jacksonKnife{58866,"switchblade-dodge-back-attack-1","infected-hr-chest-front-downward-b",
    "switchblade-dodge-back-attack-1-hit-inf","switchblade-low-cover-attack-left-enter"};
constexpr Sequence episode14{14514635994184636453ULL,"switchblade-light-attack-1","infected-hr-hip-front-left-from-right-b",
    "switchblade-light-attack-1-hit-inf","switchblade-light-attack-2"};

struct SelectedAction {
    alignas(16) std::array<std::byte,0x1150> storage{};
    alignas(16) std::array<std::byte,0x130> definition{};
    pd::Action Set(Fixture& f,const pd::Pair& pair,Id name,unsigned step,unsigned generation,bool hit,bool reaction=false){
        const auto instance=Address(storage),def=Address(definition);
        const pd::Action action{instance,name,{501,step,9},generation};
        Put(instance+0x94,action.generation);Put(instance+0xd18,action.lineage);
        Put(instance+0xe90,def);Put(instance+0xe98,Address(f.resource));Put(instance+0xea0,Id{112});Put(instance+0xeb0,17u);
        Put(def,name);Put(def+0x10,hit?nr_runner::Sid("melee-player-synced-hit"):Id{});
        Put(def+0x68,Id{reaction?0u:1u});Put(def+0x70,Id{hit||reaction?1u:0u});
        Put(instance+0x1108,reaction?mem::Handle{}:pair.attacker.handle);Put(instance+0x1118,pair.defender.handle);
        return action;
    }
};
enum class Case { EarlyShared, EarlySplit, AfterFlinch, OtherEnemy, ExtraActor, WrongLineage,
                  StaleDefinition, ReplacedEnemy, ChangedDuringRead, LocalFight, RepeatedImpact,
                  ReleasedScript, ReleasedOtherAction, ReleasedExtraActor, ReleasedStaleId };

template<class PairCheck,class Exchange>
void Play(Fixture& f,NativeLease& route,const Sequence& seq,Case mode,bool expectNew,PairCheck stagePair,Exchange exchange){
    const auto enemy=Address(f.enemy);
    const auto table=f.image.base+guard::InfectedTable;
    const auto slot=table+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"runner identity page");
    Put(slot,f.image.base+guard::OffGuardRva);Put(enemy,table);Put(enemy+0xc0,seq.enemy);
    const Id scope=f.scope.load(),remote=seq.enemy+3000;
    const pd::Pair pair{{route.link.run,route.link.encounter,4,8410816843716098218ULL,seq.enemy,0},remote,
                        f.proof.player,{f.enemyHandle,seq.enemy},f.actor,enemy};
    SelectedAction swingStore,hitStore,localFlinchStore,flinchStore,followingStore;
    const auto opener=swingStore.Set(f,pair,nr_runner::Sid(seq.opening),0,51,false);
    const auto impact=hitStore.Set(f,pair,nr_runner::Sid(seq.hit),mode==Case::WrongLineage?5:1,52,true);
    const auto localFlinch=localFlinchStore.Set(f,pair,nr_runner::Sid("infected-hr-hip-back-left-from-right-a"),1,53,false,true);
    const bool late=mode==Case::AfterFlinch;
    const bool released=mode==Case::ReleasedScript||mode==Case::ReleasedOtherAction||
                        mode==Case::ReleasedExtraActor||mode==Case::ReleasedStaleId;
    if(mode==Case::ReleasedExtraActor)Put(impact.instance+0x1138,f.physical.handle);
    const auto flinch=flinchStore.Set(f,pair,nr_runner::Sid(seq.flinch),late?1:2,54,false,true);
    const auto following=followingStore.Set(f,pair,nr_runner::Sid(seq.following),2,55,false);
    if(mode==Case::OtherEnemy)Put(impact.instance+0x1118,f.physical.handle);
    if(mode==Case::ExtraActor)Put(impact.instance+0x1128,f.physical.handle);
    if(mode==Case::StaleDefinition)Put(impact.instance+0xeb0,16u);
    if(mode==Case::ReplacedEnemy)Put(localFlinch.instance+0x1118,mem::Handle{pair.defender.handle.slot,pair.defender.handle.generation+1});

    pd::Mirror play;
    pd::Action player{},infected{};
    unsigned flinchStarts{},impactStarts{},followStarts{};
    auto msg=Opening(0);msg.witnessedPair=true;msg.spawner=pair.enemy.spawner;msg.ordinal=pair.enemy.occurrence;
    msg.hostId=route.link.host?seq.enemy:remote;msg.guestId=route.link.host?remote:seq.enemy;
    const std::array names{opener.name,flinch.name,impact.name,following.name};
    for(unsigned i=0;i<names.size();++i){
        if(i==1&&!late){player=impact;infected=mode==Case::EarlyShared?impact:localFlinch;}
        if(released&&(i==1||i==3)&&mode!=Case::ReleasedOtherAction)infected=impact;
        if(i==2&&late)player=impact;
        msg.name=names[i];
        if(i)msg.phase={opener.name,names[i-1],i};
        msg=exchange(msg);
        const bool scriptPair=late&&i==1;
        const Reading first{player.name,player.instance?pair.attacker.id:0,scriptPair?seq.enemy:0,true};
        Reading second{infected.name,scriptPair?pair.attacker.id:0,infected.instance?seq.enemy:0,true};
        if(released&&(i==1||i==3))second={0,0,mode==Case::ReleasedStaleId?seq.enemy:0,true};
        const Reading physical=i==1&&mode==Case::LocalFight?Reading{opener.name,physicalPlayerId,seq.enemy,true}:Reading{0,0,0,true};
        const auto read=[&]{return std::optional(player);};
        unsigned observedEnemy{};
        const auto npc=[&]{
            auto value=infected;
            if(mode==Case::ChangedDuringRead&&i==1&&++observedEnemy>=3)++value.generation;
            return value;
        };
        const auto stock=[&](const pd::Action& parent){
            if(!i){player=infected=opener;return vr::Submission{opener,false};}
            if(i==1){
                Require(parent==(late?opener:impact),"the signed flinch uses the actual native parent");
                ++flinchStarts;infected=flinch;return vr::Submission{flinch,false};
            }
            if(i==2){++impactStarts;return vr::Submission{impact,false};}
            Require(parent==impact,"the next signed windup continues the existing impact");
            ++followStarts;player=infected=following;return vr::Submission{following,false};
        };
        const auto deliver=[&]{return play.PlayerMelee(scope,GetTickCount64(),msg,pair,read,
            [&]{return pd::PlayerFight(physicalPlayerId,pair.attacker.id,seq.enemy,first,second,physical);},
            [&](const auto& current){return stagePair(play,pair,current,&msg,physicalPlayerId,first,second,read,npc);},
            stock,GetTickCount64,nullptr,[&]{return infected.name==msg.name?infected:pd::Action{};});};
        const auto result=deliver();
        if(!i)Require(result==pd::Result::Started,"received opening starts once");
        const bool positive=mode==Case::EarlySplit||mode==Case::EarlyShared||late||mode==Case::RepeatedImpact||mode==Case::ReleasedScript;
        if(i==(late?2u:1u)&&(!positive||!expectNew)){
            Require(result==(mode==Case::LocalFight?pd::Result::Occupied:pd::Result::Wait)&&
                    flinchStarts==(late?1u:0u)&&!impactStarts&&!followStarts,"unverified native pair cannot advance");
            return;
        }
        if(i==1)Require(result==pd::Result::VictimStarted&&flinchStarts==1,"signed reaction started exactly once on the infected");
        if(i==2)Require(result==pd::Result::AlreadyPlaying&&play.accepted==impact&&!impactStarts,
                        "existing impact is acknowledged without a second native start");
        Require(deliver()==pd::Result::Ignore,"retransmission cannot advance the action");
        if(i==2&&mode==Case::RepeatedImpact){
            msg.phase={opener.name,impact.name,3};msg=exchange(msg);
            Require(deliver()==pd::Result::Wait&&impactStarts==0,"one allocation cannot stand in for another numbered impact");
            return;
        }
        if(i==3)Require(result==pd::Result::Advanced&&followStarts==1&&!impactStarts,"the following stock swing started once");
    }
}

template<class PairCheck> void Cases(bool modern,PairCheck check){
    for(bool ownerHost:{false,true})for(const auto& seq:{jacksonKnife,episode14})
        for(auto c:{Case::EarlyShared,Case::EarlySplit,Case::AfterFlinch,Case::OtherEnemy,Case::ExtraActor,Case::WrongLineage,
                    Case::StaleDefinition,Case::ReplacedEnemy,Case::ChangedDuringRead,Case::LocalFight,Case::RepeatedImpact}){
            Fixture f;NativeLease route(f,!ownerHost);
            SignedMoves(route.link,f.scope.load(),ownerHost,[&](const auto& exchange,const auto&){
                Play(f,route,seq,c,modern,check,exchange);
            });
        }
}
inline void ReleasedScriptCases(){
    constexpr Sequence shortKnife{8419393087952807791ULL,"switchblade-light-attack-1","infected-hr-left-horizontal-d",
        "switchblade-light-attack-1-hit-inf","switchblade-light-attack-2"};
    constexpr Sequence previousImpact{8419393087952807791ULL,"player-contextual-dodge-back-downward-left-a",
        "infected-hr-left-horizontal-d","switchblade-dodge-back-attack-1-hit-inf","switchblade-light-attack-2"};
    for(bool ownerHost:{false,true})for(const auto& sequence:{shortKnife,previousImpact})
        for(auto mode:{Case::ReleasedScript,Case::ReleasedOtherAction,Case::ReleasedExtraActor,Case::ReleasedStaleId}){
            Fixture f;NativeLease route(f,!ownerHost);
            SignedMoves(route.link,f.scope.load(),ownerHost,[&](const auto& exchange,const auto&){
                Play(f,route,sequence,mode,true,[](const auto&... args){return pd::StagePair(args...);},exchange);
            });
        }
    std::puts("PASS r144 signed knife stages on a shared native impact after the infected script clears, both roles");
}
inline void Run(){
    Cases(true,[](const auto&... args){return pd::StagePair(args...);});
    std::puts("PASS r131 existing native infected impact, Jackson and episode 14, both receivers and scope controls");
}
}
