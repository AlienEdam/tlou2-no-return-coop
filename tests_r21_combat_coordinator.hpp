#pragma once
#include <windows.h>
#include <intrin.h>
#include <map>
#include <type_traits>
#include "src/r21_combat_coordinator.hpp"

extern "C" { extern void* R21CoordinatorStockSettings; }
namespace r21_coordinator_fixture {
namespace coordinator=standalone::r21_combat_coordinator;
using coordinator::Tick;
struct Observation {
    const void* settings{};
    std::uint32_t alternative{},comparison{};
    std::uint8_t* changeMode{};
    std::uint8_t nextMode{};
    std::uint32_t selected{};
    std::uint64_t recordBytes{},playerBytes{};
};
static_assert(offsetof(Observation,changeMode)==16&&offsetof(Observation,nextMode)==24&&
              offsetof(Observation,selected)==28&&offsetof(Observation,recordBytes)==32&&offsetof(Observation,playerBytes)==40);
extern "C" unsigned R21TestCoordinatorBranch(Observation*);
inline std::array<std::uint8_t,coordinator::ModeOffset+1> settings{};
inline unsigned getterCalls{};
inline bool correctArguments{},raiseInGetter{};
inline DWORD getterError{};
inline constexpr DWORD FixtureException=0xe2413901;
inline void* __fastcall Singleton(std::uint32_t index,std::uint64_t second){
    ++getterCalls;correctArguments=index==0&&second==0;getterError=GetLastError();
    if(raiseInGetter)RaiseException(FixtureException,0,0,nullptr);
    return settings.data();
}
inline bool UnwindGetter(Observation* row){
    __try {R21TestCoordinatorBranch(row);}
    __except(GetExceptionCode()==FixtureException?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return true;}
    return false;
}
extern "C" unsigned R22TestNativeCount(const void*);
inline unsigned __fastcall OriginalOne(const void*,unsigned flag){return flag?99u:1u;}
struct FrameFixture;
using FrameStage=const void*(__fastcall*)(FrameFixture*,unsigned);
using FrameActor=std::uintptr_t(__fastcall*)(FrameFixture*,unsigned,bool);
struct FrameTable {
    std::array<std::uintptr_t,25> beforeCount{};decltype(&OriginalOne) count{};
    std::array<std::uintptr_t,3> beforeActor{};FrameActor actor{};
};
struct FrameFixture {
    const FrameTable* table{};FrameStage nestedStage{};
    coordinator::Seats seats{{0x1100,0x1010,10},{0x2200,0x2020,20}};
    coordinator::NextRow pending{};coordinator::Grant active{};
    std::array<std::uintptr_t,3> frames{},fibers{};
    Tick now{1020};bool wrongFiber{};unsigned actorCalls{},index{};bool activeFlag{};
};
static_assert(offsetof(FrameTable,count)==0xc8&&offsetof(FrameTable,actor)==0xe8&&offsetof(FrameFixture,nestedStage)==8);
extern "C" std::uintptr_t R22TestIndexedFrame(FrameFixture*,unsigned,FrameStage,FrameStage);
extern "C" const void* R22TestNestedStage(FrameFixture*,unsigned);
__declspec(noinline) inline const void* __fastcall FrameIssue(FrameFixture* f,unsigned index){
    f->frames[0]=reinterpret_cast<std::uintptr_t>(_AddressOfReturnAddress());
    f->fibers[0]=reinterpret_cast<std::uintptr_t>(GetCurrentFiber());
    if(index!=1)return coordinator::CountObject(coordinator::Cursor::Stock,f);
    const coordinator::Invocation invocation{0x9000,f->frames[0],f->fibers[0]^(f->wrongFiber?1u:0u),1};
    f->pending.Issue({invocation,f->seats,reinterpret_cast<std::uintptr_t>(f),10,1000,7});
    return coordinator::CountObject(coordinator::Cursor::Two,f);
}
__declspec(noinline) inline const void* __fastcall FrameStageActor(FrameFixture* f,unsigned index){
    f->frames[1]=reinterpret_cast<std::uintptr_t>(_AddressOfReturnAddress());
    f->fibers[1]=reinterpret_cast<std::uintptr_t>(GetCurrentFiber());
    if(index==1)f->active=f->pending.Take({0x9000,f->frames[1],f->fibers[1],1});
    return f;
}
__declspec(noinline) inline std::uintptr_t __fastcall FrameLookup(FrameFixture* f,unsigned index,bool active){
    f->frames[2]=reinterpret_cast<std::uintptr_t>(_AddressOfReturnAddress());
    f->fibers[2]=reinterpret_cast<std::uintptr_t>(GetCurrentFiber());f->index=index;f->activeFlag=active;
    if(!active||index>1)return 0;
    if(!index){++f->actorCalls;return f->seats.owner.actor;}
    const auto grant=f->active;f->active={};
    return coordinator::CheckedActor(grant,[&]{++f->actorCalls;return f->seats.partner.actor;},[&]{
        return grant.invocation.frame==f->frames[2]&&grant.invocation.fiber==f->fibers[2]&&
               coordinator::GrantCurrent(grant,{coordinator::Phase::Host,true,7},10,f->seats,true,f->now);
    });
}
inline void IndexedFrames(){
    const FrameTable table{{},&OriginalOne,{},&FrameLookup};
    auto run=[&](FrameFixture& f,unsigned index,FrameStage stage){
        f.table=&table;f.nestedStage=&FrameStageActor;return R22TestIndexedFrame(&f,index,&FrameIssue,stage);
    };
    FrameFixture first,second,nested,foreign,expired;
    Check(run(first,0,&FrameStageActor)==first.seats.owner.actor&&first.actorCalls==1&&first.index==0&&first.activeFlag,
          "the stock index-zero +0xe8 call returns its own actor with the native active argument");
    Check(run(second,1,&FrameStageActor)==second.seats.partner.actor&&second.actorCalls==1&&second.index==1&&second.activeFlag&&
          second.frames[0]!=0&&second.frames[0]==second.frames[1]&&second.frames[1]==second.frames[2]&&
          second.fibers[0]==second.fibers[1]&&second.fibers[1]==second.fibers[2],
          "the count, index and actual +0xe8 calls see one native caller stack slot and fiber and resolve the granted partner once");
    Check(!run(nested,1,&R22TestNestedStage)&&nested.actorCalls==0&&nested.frames[0]!=nested.frames[1]&&nested.frames[0]==nested.frames[2],
          "a real nested settings call cannot transfer its index grant to the surrounding virtual dispatch");
    foreign.wrongFiber=true;expired.now=1100;
    Check(!run(foreign,1,&FrameStageActor)&&!foreign.actorCalls&&!run(expired,1,&FrameStageActor)&&!expired.actorCalls,
          "wrong-fiber and expired grants return an empty additional +0xe8 actor");
}
inline void StartupChecks(){
    using namespace coordinator;
    constexpr std::uintptr_t base=0x100000,manager=0x210000,list=0x301000,first=0x410000,second=0x510000;
    std::map<std::uintptr_t,std::uint64_t> cells;
    auto read=[&](std::uintptr_t at,auto& value){
        const auto found=cells.find(at);if(found==cells.end())return false;
        value=static_cast<std::remove_reference_t<decltype(value)>>(found->second);return true;
    };
    Check(!ReadStartup(base,read).readable,"an unavailable pre-hook registry is distinct from observed capacity");
    cells[base+ManagerGlobal]=0;
    auto result=ReadStartup(base,read);
    Check(result.readable&&!result.managerPresent&&!result.inspected,"a stable null pre-hook manager does not prove what may be constructed later");
    cells[base+ManagerGlobal]=manager;cells[manager+0x10]=list;cells[manager+0x18]=2;
    for(const auto object:{first,second}){
        cells[object]=base+ConcreteTable;cells[object+0x11780]=0x601000;cells[object+0x11798]=0x701000;
    }
    cells[list]=first;cells[list+8]=second;cells[first+WidthOffset]=1;cells[second+WidthOffset]=64;
    result=ReadStartup(base,read);
    Check(result.readable&&result.managerPresent&&result.declared==2&&result.inspected==2&&result.one==1&&
          result.extended==1&&result.unresolved==0,"pre-hook observations require the actual typed objects and both stock arrays within the declared manager bounds");
    cells[second+0x11798]=0;
    result=ReadStartup(base,read);
    Check(result.one==1&&result.inspected==1&&result.unresolved==1,"a partially built coordinator does not become a confirmed width");
    unsigned reads{};
    auto replace=[&](std::uintptr_t at,auto& value){
        if(at==base+ManagerGlobal&&++reads==2){value=0;return true;}
        return read(at,value);
    };
    result=ReadStartup(base,replace);
    Check(!result.readable&&!result.one&&!result.inspected,"a replaced manager invalidates earlier pre-hook observations");
}
inline void CursorChecks(){
    using namespace coordinator;
    const Seats players{{0x1100,0x1010,10},{0x2200,0x2020,20}};
    const State host{Phase::Host,true,7};
    auto decide=[&](State room,unsigned width,const Seats& seats,std::uintptr_t returned,bool same,bool owned=true){
        return DecideCursor(room,width,seats,owned,[&]{return returned;},[&]{return same;});
    };
    for(const auto room:{State{},State{Phase::Host,false},State{Phase::Guest,true},State{Phase::AfterPair,false}})
        Check(decide(room,2,players,players.partner.actor,true)==Cursor::Stock,"a physical partner alone cannot widen solo, lobby, guest, or disconnected AI iteration");
    Check(decide(host,1,players,players.partner.actor,true)==Cursor::Width&&decide(host,0,players,players.partner.actor,true)==Cursor::Width&&
          decide(host,5,players,players.partner.actor,true)==Cursor::Width,"an unseen, pre-hook one-seat, or unexpected coordinator keeps its stock player bound");
    Check(decide(host,AllocatedWidth(2,0,0x7010),players,players.partner.actor,true)==Cursor::Width&&
          decide(host,AllocatedWidth(2,0x6010,0),players,players.partner.actor,true)==Cursor::Width&&
          decide(host,AllocatedWidth(2,0x6010,0x7010),players,players.partner.actor,true)==Cursor::Two,
          "a prewritten two-seat width cannot expose a row until both genuine game arrays exist");
    auto absent=players;absent.partner={};
    Check(decide(host,2,absent,players.partner.actor,true)==Cursor::Missing,"capacity alone never makes a missing second actor eligible");
    absent=players;absent.partner.handle=absent.owner.handle;
    Check(decide(host,2,absent,players.partner.actor,true)==Cursor::Missing,"repeated physical handles cannot present two people to AI");
    Check(decide(host,2,players,players.partner.actor,true,false)==Cursor::Ownership,
          "a real physical actor unbound to this signed encounter cannot widen the AI cursor");
    Check(decide(host,2,players,0,true)==Cursor::Accessor&&decide(host,2,players,players.owner.actor,true)==Cursor::Accessor,
          "a native missing or aliased second indexed actor leaves AI on its stock bound");
    Check(decide(host,2,players,players.partner.actor,false)==Cursor::Changed,"a different current generation or room during the native lookup cancels the second row");
    Check(decide(host,2,players,players.partner.actor,true)==Cursor::Two&&decide(host,64,players,players.partner.actor,true)==Cursor::Two,
          "both physically checked players fit a completed two-seat or original special-capacity coordinator");
    struct Table {std::array<std::uintptr_t,25> preceding{};decltype(&OriginalOne) count{};};
    const Table table{{},&OriginalOne};
    const Table* source=&table;
    Check(CountObject(Cursor::Stock,&source)==&source&&R22TestNativeCount(CountObject(Cursor::Stock,&source))==1&&
          R22TestNativeCount(CountObject(Cursor::Two,&source))==2,"the exact stock virtual slot sees one or two and the original count table stays unchanged");
    const auto first=IdentifyRow(players,0,players.owner,true,true);
    const auto refused=IdentifyRow(players,1,players.partner,true,false);
    auto alias=players.partner;alias.handle=0x3030;
    const auto accepted=IdentifyRow(players,1,alias,true,true);
    auto stale=alias;++stale.generation;
    Check(first.firstWithPartner&&refused.secondIsPartner&&!refused.secondEligible&&accepted.secondEligible&&
          !IdentifyRow(players,1,stale,true,true).secondIsPartner&&!IdentifyRow(players,1,players.owner,true,true).secondEligible&&
          !IdentifyRow(players,1,alias,false,true).secondEligible,
          "independently resolved aliases count only for the correct member, generation, immutable room binding and native result");
    const Invocation invocation{0x9000,0x8000,0x7000,1};
    const Grant grant{invocation,players,0x6010,10,1000,7};
    NextRow pending;pending.Issue(grant);
    auto different=invocation;different.fiber++;
    Check(!pending.Take(different).invocation.frame,"a different fiber cannot consume the exact newly added index");
    different=invocation;different.frame++;
    Check(!pending.Take(different).invocation.frame,"a nested loop on the same fiber cannot borrow its parent's return slot");
    different=invocation;different.loop++;
    Check(!pending.Take(different).invocation.frame,"another native enumeration route cannot reuse a granted row");
    Check(pending.Take(invocation).start==7&&!pending.Take(invocation).start,"the actual loop consumes its second-row proof exactly once");
    auto changed=players;changed.partner.generation++;
    Check(!GrantCurrent(grant,host,10,changed,true,1030),"a recycled physical actor at the same address fails its generation check");
    changed=players;changed.partner.actor++;
    Check(!GrantCurrent(grant,host,10,changed,true,1030)&&!GrantCurrent(grant,{Phase::Host,true,8},10,players,true,1030)&&
          !GrantCurrent(grant,{Phase::AfterPair,false},11,players,true,1030)&&!GrantCurrent(grant,host,10,players,false,1030)&&
          !GrantCurrent(grant,host,10,players,true,1100),"replacement, room change, disconnect, lost ownership and a 100 ms delay invalidate an issued row");
    unsigned nativeCalls{},checks{};
    const auto native=[&]{++nativeCalls;return players.partner.actor;};
    const auto current=[&]{++checks;return GrantCurrent(grant,host,10,players,true,1030);};
    Check(CheckedActor(grant,native,current)==players.partner.actor&&nativeCalls==1&&checks==2,
          "the ordinary indexed getter runs once and its returned body is validated again afterward");
    checks=0;nativeCalls=0;
    Check(!CheckedActor(grant,native,[&]{return ++checks==1;})&&nativeCalls==1&&checks==2,
          "a nested native lookup that changes ownership cannot publish the former row");
    Check(!CheckedActor(grant,[&]{return players.owner.actor;},current),"a changed indexed getter cannot give P1 to the mod-added second row");
}
inline void Run(){
    using coordinator::Phase;
    coordinator::Admission gate;
    gate.Clear();
    Check(gate.At(100).phase==Phase::BeforePair,"an initial network clear keeps the startup allocation phase");
    gate.Observe(true,true,100,200,1000,1000);
    Check(gate.At(998).phase==Phase::AfterPair&&gate.At(999).phase==Phase::Host&&!gate.At(1000).encounter&&
          gate.At(5999).phase==Phase::Host&&gate.At(6000).phase==Phase::AfterPair,"the signed lobby and actual heartbeat deadline fence active AI enumeration");
    const auto menuRevision=gate.Revision();
    gate.Observe(true,true,100,200,1000,5900,7);
    Check(gate.At(5900).start==7&&gate.Revision()!=menuRevision&&gate.At(6000).phase==Phase::AfterPair,"entering the encounter advances its generation without extending an old heartbeat");
    const auto roomRevision=gate.Revision();
    gate.Observe(true,true,100,200,5999,6000,7);
    Check(gate.At(10998).encounter&&gate.Revision()==roomRevision,"a renewed signed heartbeat keeps the same native encounter");
    gate.Observe(true,true,100,200,5999,6000,8);
    Check(gate.Revision()!=roomRevision&&gate.At(6000).start==8,"an immediate signed encounter sequence change invalidates a former cursor decision");
    gate.Clear();
    Check(gate.At(6000).phase==Phase::AfterPair&&!gate.At(6000).encounter&&gate.Revision()!=roomRevision,"leaving immediately restores the native player iteration");
    gate.Observe(false,true,100,200,6500,6500,true);
    Check(gate.At(6500).phase==Phase::Guest,"guest readbacks remain attributable to the guest's physical seats");
    gate.Observe(true,false,100,200,6600,6600,true);
    Check(!gate.At(6600).encounter,"an unsigned peer cannot widen the native player iteration");
    gate.Observe(true,true,200,200,6700,6700,true);
    Check(!gate.At(6700).encounter,"two distinct authenticated boots are required");
    gate.Observe(true,true,100,200,6900,6800,true);
    Check(!gate.At(6800).encounter,"a future heartbeat cannot publish an encounter");
    CursorChecks();
    StartupChecks();
    IndexedFrames();

    auto* const previous=R21CoordinatorStockSettings;
    R21CoordinatorStockSettings=reinterpret_cast<void*>(&Singleton);
    const auto initial=coordinator::Counts();
    auto branch=[&](std::uint8_t mode,unsigned seats,int change=-1){
        settings.back()=mode;getterCalls=0;correctArguments=false;
        Observation row{};
        if(change>=0){row.changeMode=&settings.back();row.nextMode=static_cast<std::uint8_t>(change);}
        SetLastError(0x3295);
        const auto selected=R21TestCoordinatorBranch(&row);
        Check(getterCalls==1&&correctArguments&&getterError==0x3295,"the genuine settings getter runs once with the stock arguments and error state");
        Check(selected==seats&&row.selected==seats&&row.recordBytes==seats*19*0x8c&&row.playerBytes==seats*8,
              "the shipped constructor sizes both arrays from the same native count through the real comparison");
        Check(row.comparison==0&&row.alternative==(mode?64u:2u)&&row.settings!=settings.data(),
              "the existing native comparison retains the regular or special capacity sampled before allocation");
    };
    // The r21 capture saw four constructions before it could admit a second
    // participant in a host encounter. Reserve them all from profile startup.
    for(unsigned i=0;i<4;++i)branch(0,2);
    branch(1,64,0);
    const auto now=GetTickCount64();
    coordinator::admission.Observe(true,true,100,200,now,now,true);
    branch(0,2,1);
    coordinator::admission.Observe(false,true,100,200,now,now,true);
    branch(0,2);
    coordinator::admission.Clear();
    branch(0,2);
    const auto final=coordinator::Counts();
    Check(final.beforePairTwo-initial.beforePairTwo==4&&final.hostTwo-initial.hostTwo==1&&final.guestTwo-initial.guestTwo==1&&
          final.afterPairTwo-initial.afterPairTwo==1&&final.stockAlternate-initial.stockAlternate==1,
          "four startup reservations, signed host and guest, leave and native special mode have distinct counters");
    Observation after{};raiseInGetter=true;
    Check(UnwindGetter(&after),"Windows unwinds a real getter exception through the shipped constructor wrapper");
    raiseInGetter=false;
    R21CoordinatorStockSettings=previous;
}
}
