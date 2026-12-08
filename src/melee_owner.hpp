#pragma once
#include "melee_trace_calls.hpp"
#include "enemy_evaluation.hpp"
#include "third_party/minhook/include/MinHook.h"

// Stock participant preparation uses GetCurrentPlayer only after its own row scan
// found no owner. During a directed host NPC search, the sole participating
// player can be the authenticated remote defender.
namespace standalone::r24_melee_owner {
namespace eval=r21_enemy_evaluation;
namespace mem=native_join::native;
using Pin=encounter_start_pin::Target;
using FindFn=std::uint8_t(__fastcall*)(void*,void*);
using PrepareFn=void(__fastcall*)(void*,std::uint32_t);
using CurrentFn=std::uintptr_t(__fastcall*)();
using FiberReadyFn=bool(__fastcall*)();
using HasSlotFn=bool(__fastcall*)(unsigned);
using ReadSlotFn=void(__fastcall*)(unsigned,std::uintptr_t*);

inline constexpr std::array Pins{
    Pin{"NPC call to FindMeleeMove",0x6e36f0,40,0x7ee1b468b0868726ULL},
    Pin{"FindMeleeMove",0xe41b10,40,0x05a479974efebfc7ULL},
    Pin{"FindMeleeMove participant preparation call",0xe41c11,40,0x267e38ea23714694ULL},
    Pin{"stock participant preparation and owner scan",0xe52590,0x1c3,0xa3cfc59c995df5fdULL},
    Pin{"participant preparation default player call",0xe5265e,40,0x335f88fb65ee6380ULL},
    Pin{"stock context player or physical default",0xdabea0,0x87,0x5987fea7657ee89fULL},
    Pin{"current-player context availability",0x1237ac0,0x15,0x216268ad62304bc9ULL},
    Pin{"current-player context slot presence",0x1235360,0x1b,0x3b0b19e1b101babcULL},
    Pin{"current-player context slot value",0x1235bb0,0x1b,0x0d604a333a343ab4ULL}
};
inline PrepareFn originalPrepare{};
inline CurrentFn originalCurrent{};
inline FiberReadyFn fiberReady{};
inline HasSlotFn hasSlot{};
inline ReadSlotFn readSlot{};

struct Search {
    eval::Subject subject{};
    std::uintptr_t list{};
    mutable bool prepared{};
};
inline eval::FiberValues<Search> searches,preparations;
inline std::atomic<std::uint64_t> pairedPreparations{},pairedFallbacks{},usedPartner{},explicitContexts{},identityRefusals{};

inline bool DirectedRows(std::uintptr_t list,const eval::Subject& subject){
    unsigned count{};
    if(!list||!mem::Read(list+0x49c0,count)||count!=2)return false;
    bool npc{},partner{};
    for(unsigned i=0;i<count;++i){
        const auto row=list+std::uintptr_t{i}*0x1270;
        std::uint8_t role{};mem::Handle h{};
        if(!mem::Read(row+0x1260,role)||!mem::Read(row+0x140,h))return false;
        const auto actor=mem::Resolve(h);
        if(role==1&&!npc&&actor==subject.enemy.body&&h.generation==subject.enemy.generation)npc=true;
        else if(role==2&&!partner&&actor==subject.partner.body&&h.generation==subject.partner.generation)partner=true;
        else return false;
    }
    return npc&&partner;
}
inline bool DefaultContext(){
    // GetCurrentPlayer first checks engine execution/context slot 14. Preserve
    // an explicit host context even when it returns the same actor as the default.
    if(!fiberReady||!hasSlot||!readSlot)return false;
    __try{
        if(!fiberReady()||!hasSlot(14))return true;
        std::uintptr_t value{};readSlot(14,&value);return !value;
    }__except(NR_FREEZE_FILTER(163, GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR
              ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH)){return false;}
}
struct Component {std::uintptr_t instance{},readPose{};};
inline Component PlayerComponent(std::uintptr_t actor){
    Component result{};std::uintptr_t table{};
    if(!mem::Read(actor+0x3108,result.instance)||!result.instance||
       !mem::Read(result.instance,table)||!table||!mem::Read(table+0x190,result.readPose)||!result.readPose)return {};
    return result;
}
inline bool Owned(const Search& search){
    const auto* active=eval::frames.Current();
    if(!active||*active!=search.subject||!DirectedRows(search.list,search.subject))return false;
    eval::Recheck check{search.subject};
    eval::frames.Within(nullptr,&eval::ReadCurrentTarget,&check);
    if(check.current!=search.subject||check.seat!=2)return false;
    // The native immediately asks the chosen owner's melee component for its
    // own participant data. A partial or aliased remote component is ineligible.
    const auto local=PlayerComponent(search.subject.host.body),remote=PlayerComponent(search.subject.partner.body);
    return local.instance&&remote.instance&&local.instance!=remote.instance&&local.readPose==remote.readPose&&
           eval::CurrentSubject(search.subject.enemy.body,GetTickCount64())==search.subject;
}
inline std::uintptr_t __fastcall DefaultPlayer(){
    const auto stock=originalCurrent();
    if(!preparations.Any())return stock;
    const auto error=GetLastError();const auto* search=preparations.Current();auto result=stock;
    if(search&&searches.Current()==search){
        pairedFallbacks.fetch_add(1,std::memory_order_relaxed);
        if(stock!=search->subject.host.body||!DefaultContext())explicitContexts.fetch_add(1,std::memory_order_relaxed);
        else if(Owned(*search)){result=search->subject.partner.body;usedPartner.fetch_add(1,std::memory_order_relaxed);}
        else identityRefusals.fetch_add(1,std::memory_order_relaxed);
    }
    if(search)melee_trace::CurrentData(melee_trace::PrepareRows,melee_trace::Inputs,28,
        {stock,result,search->subject.host.generation,search->subject.partner.generation,stock!=result});
    SetLastError(error);return result;
}

struct Preparation {void* list{};std::uint32_t mode{};};
inline void __fastcall RunPreparation(void* data){
    const auto& job=*static_cast<Preparation*>(data);originalPrepare(job.list,job.mode);
}
inline void PrepareRowsImplementation(void* list,std::uint32_t mode){
    if(!searches.Any()&&!preparations.Any()){originalPrepare(list,mode);return;}
    const auto error=GetLastError();const auto* search=searches.Current();const Search* next=nullptr;
    if(search&&!search->prepared&&search->list==reinterpret_cast<std::uintptr_t>(list)){
        // Find calls this routine once. A nested or later reuse of the same
        // list cannot consume the outer invocation's authority a second time.
        search->prepared=true;
        if(DirectedRows(search->list,search->subject)){
            next=search;pairedPreparations.fetch_add(1,std::memory_order_relaxed);
        }
    }
    Preparation job{list,mode};SetLastError(error);preparations.Within(next,&RunPreparation,&job);
}
using PreparationObserver=void(*)(void*,std::uint32_t,PrepareFn);
inline PreparationObserver observePreparation{};
inline void __fastcall PrepareRows(void* list,std::uint32_t mode){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::PrepareRows,mt::Word(list),mode,0,0,_ReturnAddress(),-1);
    if(observePreparation)observePreparation(list,mode,&PrepareRowsImplementation);
    else PrepareRowsImplementation(list,mode);
}
struct Finding {FindFn call{};void* params{};void* output{};std::uint8_t result{};};
inline void __fastcall RunFinding(void* data){
    auto& job=*static_cast<Finding*>(data);job.result=job.call(job.params,job.output);
}
inline std::uint8_t Find(FindFn original,void* params,void* output){
    if(!eval::frames.Any()&&!searches.Any())return original(params,output);
    const auto error=GetLastError();const auto* subject=eval::frames.Current();
    const auto list=params?reinterpret_cast<std::uintptr_t>(params)+0x40:0;
    const auto* outer=searches.Current();Search proof{};
    if(outer&&outer->list==list)outer->prepared=true;
    else if(subject&&list)proof={*subject,list,false};
    Finding job{original,params,output};
    SetLastError(error);searches.Within(proof.list?&proof:nullptr,&RunFinding,&job);
    return job.result;
}
inline bool Prepare(std::uintptr_t base){
    if(!base||!searches.Prepare()||!preparations.Prepare())return false;
    originalPrepare=reinterpret_cast<PrepareFn>(base+Pins[3].rva);originalCurrent=reinterpret_cast<CurrentFn>(base+Pins[5].rva);
    fiberReady=reinterpret_cast<FiberReadyFn>(base+Pins[6].rva);hasSlot=reinterpret_cast<HasSlotFn>(base+Pins[7].rva);
    readSlot=reinterpret_cast<ReadSlotFn>(base+Pins[8].rva);
    return MH_CreateCallHook(reinterpret_cast<void*>(base+Pins[2].rva),reinterpret_cast<void*>(originalPrepare),reinterpret_cast<void*>(&PrepareRows))==MH_OK&&
           MH_CreateCallHook(reinterpret_cast<void*>(base+Pins[4].rva),reinterpret_cast<void*>(originalCurrent),reinterpret_cast<void*>(&DefaultPlayer))==MH_OK;
}
}

