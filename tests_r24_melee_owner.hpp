#pragma once
#include "src/r22_enemy_candidates.hpp"
#include "tests_r21_enemy_evaluation.hpp"

namespace r24_melee_owner_fixture {
namespace owner=standalone::r24_melee_owner;
namespace find=standalone::r22_enemy_candidates;
namespace eval=standalone::r21_enemy_evaluation;
namespace old=r21_enemy_evaluation_fixture;
namespace trace=standalone::runner_trace;

struct Fixture {
    std::array<std::uint8_t,0x4a60> params{},foreign{};
    old::State* actors{};
    std::array<std::uintptr_t,52> table{};
    std::array<std::uintptr_t,2> hostComponent{},partnerComponent{};
    std::uintptr_t stock{},expected{},explicitPlayer{},nestedResult{};
    void* homeFiber{};void* alternateFiber{};
    unsigned finds{},prepares{},getters{};
    bool slot{},fiberReady{true},foreignPrep{},recursiveSame{},nested{},retarget{},swapGeneration{},skipDefault{};
    std::uint8_t stockByte{0x9d},returned{};unsigned output{};
    std::uintptr_t List(){return reinterpret_cast<std::uintptr_t>(params.data())+0x40;}
    void Rows(old::Body& attacker,old::Body& defender,unsigned count=2){
        const auto list=List();old::Store(list+0x49c0,count);
        old::Store(list+0x140,attacker.Target());old::Store(list+0x1260,std::uint8_t{1});
        old::Store(list+0x1270+0x140,defender.Target());old::Store(list+0x1270+0x1260,std::uint8_t{2});
    }
};
inline Fixture* active{};
inline bool __fastcall FiberReady(){return active->fiberReady;}
inline bool __fastcall HasSlot(unsigned tag){Check(tag==14,"owner reads the same context tag as the game");return active->slot;}
inline void __fastcall ReadSlot(unsigned tag,std::uintptr_t* value){Check(tag==14&&value,"owner reads the actual active player");*value=active->explicitPlayer;}
inline std::uintptr_t __fastcall Current(){
    ++active->getters;Check(GetLastError()==81,"the genuine player accessor receives the original error state");
    SetLastError(82);return active->stock;
}
inline void WINAPI OnOtherFiber(void*){
    SetLastError(81);active->nestedResult=owner::DefaultPlayer();
    Check(GetLastError()==82,"the other fiber sees its stock getter result and error");
    SwitchToFiber(active->homeFiber);
}
inline void __fastcall Preparing(void* list,std::uint32_t mode){
    auto& f=*active;
    Check(mode==0x35&&GetLastError()==71,"participant preparation keeps its stock mode and error state");
    ++f.prepares;
    if(f.alternateFiber&&!f.nested)SwitchToFiber(f.alternateFiber);
    if((f.foreignPrep||f.recursiveSame)&&!f.nested){
        f.nested=true;
        void* nestedList=f.foreignPrep?static_cast<void*>(f.foreign.data()+0x40):list;
        SetLastError(71);owner::PrepareRows(nestedList,mode);
        Check(GetLastError()==83,"foreign nested preparation preserves the original completion");
        f.nested=false;
    }
    if(!f.skipDefault){
        auto& a=*f.actors;
        if(f.retarget)a.target=a.host.Target();
        if(f.swapGeneration)old::Store(a.partner.address+0x94,a.partner.gen+1);
        SetLastError(81);const auto got=owner::DefaultPlayer();
        Check(GetLastError()==82,"the fallback preserves the engine getter's last error");
        if(f.nested)f.nestedResult=got;
        else Check(got==f.expected,"only the authenticated encounter defender can replace an implicit physical default");
    }
    SetLastError(83);
}
inline std::uint8_t __fastcall StockFind(void* params,void* output){
    auto& f=*active;
    Check(params==f.params.data()&&output==&f.output&&GetLastError()==61,"the actual finder receives both unchanged arguments");
    ++f.finds;SetLastError(71);owner::PrepareRows(f.params.data()+0x40,0x35);
    Check(GetLastError()==83,"native preparation's return state survives the scope");
    SetLastError(84);return f.stockByte;
}
inline void __fastcall Evaluate(void* actor){
    auto& f=*active;Check(reinterpret_cast<std::uintptr_t>(actor)==f.actors->npc.address,"the host evaluates this living NPC");
    SetLastError(61);f.returned=find::Find(f.params.data(),&f.output);
    Check(GetLastError()==84&&f.returned==f.stockByte,"the finder preserves failure, success and the exact original byte");
}
inline void Exercise(old::State& a){
    alignas(16) Fixture f;f.actors=&a;active=&f;
    const auto beforeEval=eval::originalEvaluate;const auto beforeFind=find::originalFind;
    const auto beforePrepare=owner::originalPrepare;const auto beforeCurrent=owner::originalCurrent;
    const auto beforeFiber=owner::fiberReady;const auto beforeHas=owner::hasSlot;const auto beforeRead=owner::readSlot;
    const auto oldConfigured=trace::configured.load();trace::configured=false;
    const auto practiceFinds=find::entered.load();
    Check(owner::searches.Prepare()&&owner::preparations.Prepare(),"directed search and participant frames are fiber-local");
    eval::originalEvaluate=&Evaluate;find::originalFind=&StockFind;owner::originalPrepare=&Preparing;owner::originalCurrent=&Current;
    owner::fiberReady=&FiberReady;owner::hasSlot=&HasSlot;owner::readSlot=&ReadSlot;
    f.table[0x190/sizeof(std::uintptr_t)]=reinterpret_cast<std::uintptr_t>(&Current);
    f.hostComponent[0]=f.partnerComponent[0]=reinterpret_cast<std::uintptr_t>(f.table.data());
    old::Store(a.host.address+0x3108,reinterpret_cast<std::uintptr_t>(f.hostComponent.data()));
    old::Store(a.partner.address+0x3108,reinterpret_cast<std::uintptr_t>(f.partnerComponent.data()));
    auto run=[&](std::uintptr_t want){
        f.expected=want;const auto findBefore=f.finds,prepBefore=f.prepares,getBefore=f.getters;
        eval::Evaluate(reinterpret_cast<void*>(a.npc.address));
        const unsigned n=1u+unsigned(f.foreignPrep||f.recursiveSame);
        Check(f.finds==findBefore+1&&f.prepares==prepBefore+n&&f.getters==getBefore+(f.skipDefault?0u:n)+unsigned(f.alternateFiber!=nullptr),
              "stock find, preparation, and any naturally requested getter each run exactly once");
        Check(!owner::preparations.Any()&&!owner::searches.Any(),"owner proofs expire when stock returns");
    };
    const auto host=a.host.address,partner=a.partner.address;
    a.target=a.partner.Target();f.Rows(a.npc,a.partner);f.stock=host;
    const auto used=owner::usedPartner.load();run(partner);
    Check(owner::usedPartner==used+1&&find::entered==practiceFinds,"production host fallback works with practice recording disabled");
    f.stockByte=0;run(partner);f.stockByte=0xfc;
    f.slot=true;f.explicitPlayer=host;run(host);
    f.explicitPlayer=0;run(partner);f.slot=false;
    f.fiberReady=false;run(partner);f.fiberReady=true;
    f.stock=partner;run(partner);f.stock=a.other.address;run(a.other.address);f.stock=0;run(0);f.stock=host;
    f.skipDefault=true;run(host);f.skipDefault=false;
    f.foreignPrep=true;run(partner);
    Check(f.nestedResult==host,"a nested search with different input storage retains its actual player");f.foreignPrep=false;
    f.recursiveSame=true;run(partner);
    Check(f.nestedResult==host,"recursive same-list preparation cannot reuse an outer permit");f.recursiveSame=false;
    const bool wasFiber=IsThreadAFiber()!=FALSE;
    f.homeFiber=wasFiber?GetCurrentFiber():ConvertThreadToFiber(nullptr);
    Check(f.homeFiber!=nullptr,"the owner test obtains a Windows fiber");
    f.alternateFiber=CreateFiber(0,&OnOtherFiber,nullptr);Check(f.alternateFiber!=nullptr,"the owner test creates an unrelated fiber");
    run(partner);Check(f.nestedResult==host,"a fresh fiber cannot see a suspended search or preparation");
    DeleteFiber(f.alternateFiber);f.alternateFiber=nullptr;
    if(!wasFiber)Check(ConvertFiberToThread()!=FALSE,"the owner test restores the current thread");
    f.Rows(a.partner,a.npc);run(host);f.Rows(a.npc,a.host);run(host);f.Rows(a.npc,a.other);run(host);
    f.Rows(a.npc,a.partner,3);run(host);f.Rows(a.npc,a.partner);old::Store(f.List()+0x1270+0x1260,std::uint8_t{1});run(host);
    f.Rows(a.npc,a.partner);a.target=a.host.Target();run(host);a.target=a.partner.Target();
    f.retarget=true;run(host);f.retarget=false;a.target=a.partner.Target();
    f.swapGeneration=true;run(host);f.swapGeneration=false;old::Store(a.partner.address+0x94,a.partner.gen);
    old::Store(a.partner.address+0x3108,std::uintptr_t{});run(host);
    old::Store(a.partner.address+0x3108,reinterpret_cast<std::uintptr_t>(f.hostComponent.data()));run(host);
    old::Store(a.partner.address+0x3108,reinterpret_cast<std::uintptr_t>(f.partnerComponent.data()));run(partner);
    old::g::activeHost=false;run(host);old::g::activeHost=true;
    SetLastError(81);Check(owner::DefaultPlayer()==host&&GetLastError()==82,"outside the directed search the getter stays stock");
    eval::originalEvaluate=beforeEval;find::originalFind=beforeFind;
    owner::originalPrepare=beforePrepare;owner::originalCurrent=beforeCurrent;owner::fiberReady=beforeFiber;
    owner::hasSlot=beforeHas;owner::readSlot=beforeRead;trace::configured=oldConfigured;
    old::Store(a.host.address+0x3108,std::uintptr_t{});old::Store(a.partner.address+0x3108,std::uintptr_t{});
    owner::searches.Close();owner::preparations.Close();active=nullptr;
}
}
inline void R24MeleeOwnerTests(){r21_enemy_evaluation_fixture::NativeBoundary(&r24_melee_owner_fixture::Exercise);}

