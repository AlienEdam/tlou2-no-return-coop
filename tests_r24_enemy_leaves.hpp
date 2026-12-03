#pragma once
#include "src/r24_enemy_leaves.hpp"
#include "tests_r21_enemy_evaluation.hpp"

namespace r24_enemy_leaf_fixture {
namespace leaf=standalone::r24_enemy_leaves;
namespace data=standalone::r24_enemy_leaf_data;
namespace old=r21_enemy_evaluation_fixture;
namespace search=standalone::r22_enemy_candidates;
namespace scope=standalone::r23_enemy_search_scope;
namespace trace=standalone::runner_trace;
struct State {
    old::State* actors{};
    std::array<unsigned char,0x4a70> params{};
    std::array<unsigned char,0x310> gathered{};
    std::array<unsigned char,0x30> set{},global{};
    std::array<unsigned char,0xd0> controller{};
    std::array<unsigned char,0x20> excludes{};
    std::array<data::Id,6> ids=data::Authored[0].leaves;
    std::array<data::Id,3> rawItem{};
    unsigned out{},typed{},registry{};
    bool nested{};
};
inline State* fixture{};
inline std::uintptr_t At(const void* p){return reinterpret_cast<std::uintptr_t>(p);}
inline void* __fastcall StockRaw(data::Id id,void* fallback){
    auto& g=*fixture;++g.registry;
    Check(!fallback&&GetLastError()==580,"registered definition receives the stock lookup arguments and native last error");
    SetLastError(801);
    if(id==g.ids[0])return nullptr;
    g.rawItem[0]=id==g.ids[1]?0x955b3a2d4f3d5185ULL:data::AttackType;
    g.rawItem[1]=id;
    return g.rawItem.data()+1;
}
inline void* __fastcall StockTyped(data::Id id,std::uint8_t option){
    auto& g=*fixture;++g.typed;
    Check(option==7&&GetLastError()==406,"typed stock routine receives the exact SID, option and entering error");
    if(id==g.ids[3]&&!g.nested){
        g.nested=true;SetLastError(406);
        const auto sameSidForeign=leaf::TypedFor(&g.out,id,option,2);
        Check(sameSidForeign==g.rawItem.data()+1&&GetLastError()==900,
            "nested unrelated native Find on the same fiber keeps its output and cannot own the outer leaf");
        g.nested=false;
    }
    SetLastError(580);auto* returned=leaf::Raw(id,nullptr);
    Check(GetLastError()==801,"the stock typed wrapper sees the original registry last error");
    SetLastError(900);return id==g.ids[3]?returned:nullptr;
}
inline void __fastcall StockGather(void*,void* output,void*,void*,void*){
    auto& g=*fixture;
    old::Store(At(output),At(g.ids.data()));old::Store(At(output)+0x200,std::uint32_t{6});
    old::Store(At(output)+0x300,1);old::Store(At(output)+0x304,6);
    SetLastError(726);
}
inline std::uint8_t __fastcall StockFind(void* params,void* output){
    auto& g=*fixture;const auto p=At(params);
    // The original participant-copy routine can replace a handle between
    // finder entry and gathering without changing the bound physical actors.
    old::Store(p+0x40+0x1270+0x140,g.actors->host.Target());
    search::Gather(params,g.gathered.data(),params,nullptr,nullptr);
    Check(GetLastError()==726,"the leaf observer forwards the original gather last error");
    const auto* active=leaf::Joined(params);
    Check(active&&active->leaves.complete&&active->leaves.authoredKey==data::Authored[0].key&&
          active->leaves.beforeDefender==search::P2&&active->leaves.afterDefender==search::P1,
          "the stock group and changed, physically resolved defender are recorded on the same search");
    old::Store(At(g.global.data())+0x10,1u);old::Store(At(g.global.data())+0x18,At(&g.ids[4]));
    active->leaves.MarkList(&data::Leaf::global,At(g.global.data()),0x10,0x18);
    old::Store(At(g.controller.data())+0xb8,At(g.excludes.data()));
    old::Store(At(g.excludes.data()),1u);old::Store(At(g.excludes.data())+8,At(&g.ids[5]));
    leaf::ActorList(params,reinterpret_cast<void*>(g.actors->npc.address),g.controller.data());
    for(unsigned i=0;i<4;++i){
        SetLastError(406);const auto result=leaf::TypedFor(params,g.ids[i],7,i%2?1u:2u);
        Check(result==(i==3?g.rawItem.data()+1:nullptr)&&GetLastError()==900,"stock leaf definition and complete last error survive both paths");
    }
    auto& rows=active->leaves.leaves;
    Check(rows[0].definition==data::Definition::Missing&&rows[1].definition==data::Definition::WrongType&&
        rows[2].definition==data::Definition::AlsoList&&rows[3].definition==data::Definition::Accepted&&
        rows[0].routes==2&&rows[3].routes==1&&rows[4].global==data::Membership::Included&&
        rows[5].actor==data::Membership::Included&&rows[4].definition==data::Definition::NoCall,
        "missing data, wrong registered type, a list alias, loaded leaf and two different exclusion lists stay distinct");
    old::Store(p+0x40+0x1270+0x140,g.actors->partner.Target());
    *static_cast<unsigned*>(output)=774;SetLastError(844);return 0;
}
inline void __fastcall RunFind(void*){
    auto& g=*fixture;
    const auto result=search::Find(g.params.data(),&g.out);
    Check(!result&&g.out==774&&GetLastError()==844,"the scoped stock search result and output remain native");
}
inline void Test(old::State& actors){
    State g;fixture=&g;g.actors=&actors;
    auto params=At(g.params.data()),list=params+0x40;
    old::Store(params,actors.npc.address);old::Store(list+0x49c0,2u);
    old::Store(list+0x1260,std::uint8_t{1});old::Store(list+0x140,actors.npc.Target());
    old::Store(list+0x1270+0x1260,std::uint8_t{2});old::Store(list+0x1270+0x140,actors.partner.Target());
    old::Store(params+0x4a30,At(g.set.data()));old::Store(At(g.set.data()),data::Id{0x93a7aa3589e95703ULL});
    old::Store(At(g.set.data())+0x10,6);
    const auto oldFind=search::originalFind;const auto oldGather=search::originalGather;
    const auto oldEval=old::e::originalEvaluate;const auto oldRaw=leaf::nativeRaw;const auto oldTyped=leaf::nativeTyped;
    const auto enabled=scope::searches.enabled.exchange(true),configured=trace::configured.exchange(true),room=trace::inRoom.exchange(true);
    const auto runner=trace::subject.exchange(actors.npc.id),considered=scope::searches.considered.exchange(0);
    Check(leaf::rawFrames.Prepare()&&search::attempts.Prepare(),"native leaf fixture owns both real fiber-local scopes");
    search::originalFind=StockFind;search::originalGather=StockGather;old::e::originalEvaluate=RunFind;
    leaf::nativeRaw=StockRaw;leaf::nativeTyped=StockTyped;actors.target=actors.partner.Target();
    const auto oldChanges=data::movedRoles.load();
    old::e::Evaluate(reinterpret_cast<void*>(actors.npc.address));
    Check(g.typed==5&&g.registry==5&&data::movedRoles==oldChanges+1&&leaf::Stats().find("alsoResolvesAsList")!=std::string::npos,
        "the complete production path emits the moved-role evidence once and calls each native lookup exactly once");
    alignas(64) std::array<unsigned char,384> stack{};
    for(unsigned bias=0;bias<64;bias+=8){
        const auto slot=At(stack.data())+bias;
        old::Store(slot,std::uintptr_t{551});
        old::Store(((slot+8+0xa0)&~std::uintptr_t{63})+8,params);
        Check(leaf::FindOwner(slot,551)==g.params.data()&&!leaf::FindOwner(slot,552),
            "all native stack alignments verify enclosing Find parameters and their exact call site");
    }
    data::Search local;auto out=At(g.gathered.data());
    for(const auto& row:data::Authored){
        old::Store(out,At(row.leaves.data()));local.ReadGroups(out,1,6);
        Check(local.complete&&local.authoredKey==row.key,"external keys with identical internal resource labels are distinguished by all six leaves");
    }
    local.ended=true;data::Record(local,true);
    const auto json=leaf::Stats();
    Check(json.find("\"searchSelected\":true")!=std::string::npos&&json.find("\"selected\":true")==std::string::npos,
        "a successful six-leaf search reports its enclosing result without declaring any particular move selected");
    g.ids[3]=g.ids[0];old::Store(out,At(g.ids.data()));local.ReadGroups(out,1,6);
    Check(!local.authoredKey&&!local.Unique(g.ids[0]),"duplicate IDs and nonmatching stock arrays never borrow a known disposition");
    local.ReadGroups(out,1,3);Check(!local.complete,"inconsistent native totals remain unreadable");
    leaf::rawFrames.Close();search::attempts.Close();leaf::nativeRaw=oldRaw;leaf::nativeTyped=oldTyped;
    old::e::originalEvaluate=oldEval;search::originalFind=oldFind;search::originalGather=oldGather;
    scope::searches.enabled=enabled;scope::searches.considered=considered;trace::configured=configured;trace::inRoom=room;trace::subject=runner;fixture=nullptr;
}
}
inline void R24EnemyLeafUnits(){r21_enemy_evaluation_fixture::NativeBoundary(&r24_enemy_leaf_fixture::Test);}
