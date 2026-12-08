#pragma once
#include "../src/clicker_strike_search.hpp"
#include "../src/enemy_stun.hpp"
#include "enemy_evaluation.hpp"

namespace clicker_continuation_tests {
namespace search=standalone::clicker_strike_search;
namespace fixture=r21_enemy_evaluation_fixture;
using search::Id;
inline Id expectedParams{},expectedEnemy{};
inline void __fastcall Gather(Id params,Id,Id owner,Id pos,Id state){
    Check(params==expectedParams&&owner==params&&pos==71&&state==72,"stock gather receives its original arguments");
    SetLastError(871);
}
inline unsigned char __fastcall Fit(Id definition,Id scratch,unsigned char mode,Id params,Id a,Id b,Id c,Id d,
                                    unsigned char e,unsigned index,unsigned char flags){
    Check(params==expectedParams&&scratch==11&&mode==12&&a==14&&b==15&&c==16&&d==17&&e==18&&index==19&&flags==20,
          "all eleven retail candidate arguments reach the original checker");
    const auto move=*reinterpret_cast<const Id*>(definition);
    const std::array<Id,2> predicate{0,search::mem::game+0x640210};
    const Id wrong=expectedEnemy+1,answer=0;
    search::VmResult(reinterpret_cast<Id>(predicate.data()),&wrong,1,&answer,true);
    if(move==search::Sync){
        search::VmResult(reinterpret_cast<Id>(predicate.data()),&expectedEnemy,1,&answer,true);
        const std::array<Id,2> diagnostic{0,search::mem::game+0xe68170};
        const std::array<Id,3> reason{reinterpret_cast<Id>("fixture victim predicate"),reinterpret_cast<Id>("fixture script"),102};
        search::VmResult(reinterpret_cast<Id>(diagnostic.data()),reason.data(),3,nullptr,true);
    }
    SetLastError(872);
    return move==search::Chest?1:0;
}
inline void Run(fixture::State& actors){
    namespace stun=standalone::enemy_stun;
    alignas(16) std::array<std::byte,0x1160> parent{};
    alignas(16) std::array<std::byte,0x310> groups{};
    const Id parentAddress=reinterpret_cast<Id>(parent.data()),list=reinterpret_cast<Id>(groups.data());
    auto parameters=std::make_unique<std::array<std::byte,0x4a60>>();
    const Id params=reinterpret_cast<Id>(parameters->data());
    fixture::Store(params,parentAddress);
    Check(search::activeFits.Prepare(),"the native fixture prepares its fiber-scoped observations");
    Id intro=search::Intro,sync=search::Sync,chest=search::Chest,selected=reinterpret_cast<Id>(&chest);
    const std::array<search::mem::Handle,2> roles{actors.host.Target(),actors.npc.Target()};
    fixture::Store(parentAddress+0xe90,reinterpret_cast<Id>(&intro));
    fixture::Store(parentAddress+0x1108,roles);
    const std::array<Id,2> candidates{sync,chest};
    fixture::Store(list,reinterpret_cast<Id>(candidates.data()));
    fixture::Store(list+0x200,2);fixture::Store(list+0x300,1);fixture::Store(list+0x304,2);
    const auto priorGather=search::stockGather;const auto priorFit=search::stockFit;
    search::stockGather=&Gather;search::stockFit=&Fit;
    expectedParams=params;expectedEnemy=actors.npc.id;
    search::Press press{19,111,222,333,444,expectedEnemy,GetTickCount64(),1,2,0,roles[0],roles[1]};
    auto stale=press;++stale.enemy.generation;search::Arm(stale);
    Check(!search::Begin(params,19),"a recycled clicker cannot acquire a continuation search");
    search::Arm(press);
    Check(!search::Begin(params,20),"another room cannot acquire a continuation search");
    const auto token=search::Begin(params,19);
    Check(token!=0,"physical player's bound head-stab parent starts the observation");
    search::Gather(params,list,params,71,72);
    Check(GetLastError()==871,"observing candidates preserves stock gather status");
    const auto attempt=[&](Id& candidate){
        return search::Fit(reinterpret_cast<Id>(&candidate),11,12,params,14,15,16,17,18,19,20);
    };
    Check(attempt(sync)==0&&GetLastError()==872&&attempt(chest)==1&&GetLastError()==872,"both original candidate decisions and status survive observation");
    search::End(token,true,reinterpret_cast<Id>(&selected),19);
    const auto& row=search::rows[(token-1)%search::rows.size()];
    Check(!row.params&&row.boundAtReturn&&row.gathered&&row.groupsRead&&row.listed[0]&&row.listed[1]&&row.selected==chest,
          "signed identity, complete stock list and actual returned move remain distinct observations");
    Check(row.fit[0].examined==1&&!row.fit[0].accepted&&row.fit[0].stunReads==1&&row.fit[0].lastStun==0&&
          row.fit[0].failedLine==102&&row.fit[1].accepted==1&&!row.fit[1].stunReads&&
          search::Json().find("fixture victim predicate")!=std::string::npos,"the rejected candidate owns its target read and the script's reason");
    const auto incomplete=search::Begin(params,19);
    fixture::Store(list+0x304,3);search::Gather(params,list,params,71,72);
    search::End(incomplete,false,0,19);
    Check(incomplete&&!search::rows[(incomplete-1)%search::rows.size()].groupsRead&&search::Json().find("\"listed\":null")!=std::string::npos,
          "truncated native output has an unknown candidate list");
    fixture::Store(params,Id{0});fixture::Store(params+0x4a00,2u);
    for(unsigned i=0;i<2;++i){
        const auto at=params+0x40+i*0x1270;
        fixture::Store(at+0x140,roles[i]);fixture::Store(at+0x1260,static_cast<std::uint8_t>(i+1));
    }
    const auto priorFind=search::stockFind;const auto priorScope=search::currentScope;
    search::currentScope=[]()->Id{return 19;};
    search::stockFind=[](void* p,void*)->unsigned char{
        Check(search::ByParams(reinterpret_cast<Id>(p))!=nullptr,"the common stock search includes a separately initiated physical pair");
        SetLastError(873);return 1;
    };
    Check(search::Find(parameters->data(),&selected)==1&&GetLastError()==873,"script-initiated searches retain their actual result and last error");
    const auto& scriptRow=search::rows[(search::serial-1)%search::rows.size()];
    Check(!scriptRow.parentMove&&scriptRow.snapshotPair&&scriptRow.selected==chest,"a separate stock search records its selected move and both actor bindings");
    fixture::Store(params+0x40+0x1270+0x140,roles[0]);
    Check(!search::Begin(params,19),"an unrelated physical stock search is excluded");
    search::stockFind=priorFind;search::currentScope=priorScope;
    search::through=0;search::stockFit=priorFit;search::stockGather=priorGather;
    stun::Journal observations;stun::Subject who{};who.generation=81;
    observations.Put(who,"host-cleared");const auto clear=observations.LastHostClear(who);
    auto recycled=who;++recycled.generation;
    using std::string_view;
    Check(clear&&!observations.LastHostClear(recycled)&&string_view(stun::StrikeWindow(stun::Stun::Active,425324281,0,5))=="active at native read"&&
          string_view(stun::StrikeWindow(stun::Stun::Clear,clear+505,clear,5))=="inside post-stun window"&&
          string_view(stun::StrikeWindow(stun::Stun::Clear,clear+506,clear,5))=="outside post-stun window"&&
          string_view(stun::StrikeWindow(stun::Stun::Unknown,clear,0,5))=="stun window unmeasured","host timing uses its own generation, measured one-way delay and the Twelve Weeks grace boundary");
    observations.Put(who,"host-stunned");
    Check(!observations.LastHostClear(who),"new host stun invalidates the old clear");
    std::puts("PASS r332 bound clicker continuation records stock candidate decisions, victim predicates and signed arrival timing");
}
}
