#pragma once
#include "melee_owner.hpp"
#include "body_read.hpp"
#include <sstream>

namespace standalone::r25_defender_snapshot {
namespace owner=r24_melee_owner;
namespace eval=r21_enemy_evaluation;
namespace mem=native_join::native;
using Pin=encounter_start_pin::Target;
using Id=std::uint64_t;
inline constexpr std::array Pins{
    Pin{"stock participant snapshot copy call",0xe52718,40,0xd9dd404ad5c0f454ULL},
    Pin{"stock character snapshot copy",0xe36eb0,40,0xab99c2cb46a6b06bULL},
    Pin{"copy actor locator and owner identity",0xe36f8b,49,0x3656b35406466286ULL},
    Pin{"stock locator copy",0x133da80,35,0x47bd957bd9faa244ULL},
    Pin{"character snapshot returns its destination",0xe378dc,30,0x928b813b73c5610cULL},
    Pin{"player controller self snapshot getter",0xec6c40,14,0x58fae66a08403889ULL},
    Pin{"probe manager self snapshot getter",0xe618b0,14,0x45f99d7010be2943ULL},
    Pin{"dedicated self probe resolves current character",0xe5edf8,81,0xc8e526196304f5d6ULL},
    Pin{"self probe returns cached snapshot",0xe5f5a3,19,0x6c0eb7be5976ab81ULL},
    Pin{"compose native locator pose",0x133db30,32,0x409a6291ccc05f06ULL}
};
using CopyFn=void*(__fastcall*)(void*,const void*);
using PoseFn=native_join::Body*(__fastcall*)(void*,native_join::Body*);
inline CopyFn originalCopy{};
inline PoseFn worldPose{};
inline std::uintptr_t game{};
inline std::atomic<Id> stockP2{},foreignRows{},emptyRows{},staleRows{},removedForeign{},repaired{},identityRefused{},poseRefused{},changed{};
constexpr std::uintptr_t RowBytes=0x1260,RowStride=0x1270,HandleOffset=0x140,LocatorOffset=0xf0;
using Locator=std::array<std::byte,0x50>;

// Retail's melee resolver retains a matching object even when its low lifecycle
// bit is set. Both original co-op self getters then compare that object with P2.
enum class OwnerState {Empty,Retired,Removed,Live,Unreadable};
struct Source {
    mem::Handle handle{};
    std::uintptr_t body{};
    std::uint32_t bodyGeneration{};
    std::uint8_t flags{};
    OwnerState state{OwnerState::Unreadable};
};
inline Source ReadSource(std::uintptr_t row){
    Source source{};
    if(!mem::Read(row+HandleOffset,source.handle))return source;
    const auto h=source.handle;
    if(!h.slot&&!h.generation){source.state=OwnerState::Empty;return source;}
    if(!h.slot||!h.generation||(h.slot&7)||!mem::Read(h.slot+8,source.body))return source;
    if(!source.body){source.state=OwnerState::Retired;return source;}
    if(!mem::Read(source.body+0x94,source.bodyGeneration)||!mem::Read(source.body+0x0c,source.flags))return source;
    if(source.bodyGeneration!=h.generation)source.state=OwnerState::Retired;
    else source.state=(source.flags&1)?OwnerState::Removed:OwnerState::Live;
    return source;
}
inline bool SelfSource(std::uintptr_t physical,std::uintptr_t partner,std::uintptr_t source){
    std::uintptr_t controller{},hostController{},controllerOwner{},manager{},hostManager{},table{},getter{};
    return mem::Read(partner+0x3108,controller)&&controller&&
           mem::Read(physical+0x3108,hostController)&&hostController&&controller!=hostController&&
           mem::Read(controller+0x118,controllerOwner)&&controllerOwner==partner&&
           mem::Read(controller,table)&&table&&mem::Read(table+0x1d0,getter)&&getter==game+Pins[5].rva&&
           mem::Read(controller+0x150,manager)&&manager&&mem::Read(hostController+0x150,hostManager)&&
           hostManager&&manager!=hostManager&&mem::Read(manager,table)&&table&&mem::Read(table+0x68,getter)&&
           getter==game+Pins[6].rva&&source>=0x8960&&source-0x8960==manager;
}
inline bool SelfSource(const eval::Subject& subject,std::uintptr_t source){
    return SelfSource(subject.host.body,subject.partner.body,source);
}
inline void StoreOwner(std::uintptr_t row,const Locator& locator,std::uintptr_t slot,std::uint32_t generation){
    std::array<std::byte,0x5c> fields;
    std::memcpy(fields.data(),locator.data(),locator.size());
    std::memcpy(fields.data()+0x50,&slot,sizeof(slot));
    std::memcpy(fields.data()+0x58,&generation,sizeof(generation));
    std::memcpy(reinterpret_cast<void*>(row+LocatorOffset),fields.data(),fields.size());
}
inline bool IsDefender(const owner::Search& s,std::uintptr_t row){
    std::uint8_t role{};
    return (row==s.list||row==s.list+RowStride)&&mem::Read(row+RowBytes,role)&&role==2;
}
inline bool Active(const owner::Search* s){
    const auto* subject=eval::frames.Current();
    return s&&s==owner::searches.Current()&&s==owner::preparations.Current()&&subject&&*subject==s->subject;
}
inline bool UsableLocator(const Locator& raw){
    // The stock reader may fill a cached parent transform. Resolve it on a private copy.
    alignas(16) Locator copy=raw;
    alignas(16) native_join::Body pose{};
    __try {
        if(!worldPose||worldPose(copy.data(),&pose)!=&pose)return false;
    }__except(NR_FREEZE_FILTER(164, GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR
              ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH)){return false;}
    body_read::FixLane(pose);
    return native_join::ValidBody(pose);
}
inline bool SameOwner(mem::Handle a,mem::Handle b){
    return a.slot==b.slot&&a.generation==b.generation;
}
inline bool SameSource(const Source& a,const Source& b){
    return SameOwner(a.handle,b.handle)&&a.body==b.body&&a.state==b.state&&
           a.bodyGeneration==b.bodyGeneration&&((a.flags^b.flags)&1)==0;
}
inline const owner::Search* Qualify(std::uintptr_t row,std::uintptr_t source,Source& initial){
    const auto* search=owner::preparations.Current();
    if(!Active(search)||!IsDefender(*search,row)||!owner::DirectedRows(search->list,search->subject))return nullptr;
    if(!source||(row>source?row-source:source-row)<RowBytes||!SelfSource(search->subject,source)){++identityRefused;return nullptr;}
    initial=ReadSource(source);
    if(initial.state==OwnerState::Live){
        if(initial.body==search->subject.partner.body&&initial.handle.generation==search->subject.partner.generation)++stockP2;
        else ++foreignRows;
        return nullptr;
    }
    if(initial.state==OwnerState::Unreadable||
       (initial.state==OwnerState::Removed&&initial.body==search->subject.partner.body)){++identityRefused;return nullptr;}
    if(initial.state==OwnerState::Removed)++removedForeign;
    if(initial.state==OwnerState::Empty)++emptyRows;else ++staleRows;
    return search;
}
inline void Repair(const owner::Search& search,std::uintptr_t row,std::uintptr_t source,const Source& initial){
    const auto& subject=search.subject;
    const auto peer=subject.partner.body;
    alignas(16) Locator locator{};
    if(!mem::Read(peer+0x100,locator)||!UsableLocator(locator)){++poseRefused;return;}
    eval::Recheck recheck{subject};
    eval::frames.Within(nullptr,&eval::ReadCurrentTarget,&recheck);
    unsigned count{};std::uint8_t attackRole{};mem::Handle attacker{};
    const auto attackRow=row==search.list?search.list+RowStride:search.list;
    alignas(16) Locator current{};
    if(recheck.current!=subject||recheck.seat!=2||!Active(&search)||!IsDefender(search,row)||
       !mem::Read(search.list+0x49c0,count)||count!=2||!mem::Read(attackRow+RowBytes,attackRole)||attackRole!=1||
       !mem::Read(attackRow+HandleOffset,attacker)||attacker.generation!=subject.enemy.generation||mem::Resolve(attacker)!=subject.enemy.body||
       !SelfSource(subject,source)||!SameSource(initial,ReadSource(source))||!SameSource(initial,ReadSource(row))||
       !mem::Read(peer+0x100,current)||locator!=current){++changed;return;}

    // Retail and both known-working co-op versions agree on these adjacent fields.
    // All 0x1260 stock source bytes were presented to the original copier. Its locator
    // assignment copies 0x50 bytes verbatim. The destination is private to this Find
    // until this call returns, before worker jobs receive it. Preserve row+0x14c.
    StoreOwner(row,locator,subject.partner.handle,subject.partner.generation);
    ++repaired;
}
inline void* CopyDirected(void* destination,const void* from){
    if(!owner::preparations.Any())return originalCopy(destination,from);
    const auto entryError=GetLastError();
    const auto row=reinterpret_cast<std::uintptr_t>(destination),source=reinterpret_cast<std::uintptr_t>(from);
    Source initial{};
    const auto* search=Qualify(row,source,initial);
    SetLastError(entryError);
    void* const result=originalCopy(destination,from);
    if(search&&result==destination){
        const auto stockError=GetLastError();
        Repair(*search,row,source,initial);
        SetLastError(stockError);
    }
    return result;
}
using CopiedRow=void(*)(std::uintptr_t,std::uintptr_t);
inline CopiedRow observeCopyInput{},observeCopy{};
inline void* __fastcall Copy(void* destination,const void* from){
    if(observeCopyInput){
        melee_trace::ErrorState preserve;
        observeCopyInput(reinterpret_cast<std::uintptr_t>(destination),reinterpret_cast<std::uintptr_t>(from));
    }
    auto* result=CopyDirected(destination,from);
    if(observeCopy&&result==destination){
        const auto error=GetLastError();
        observeCopy(reinterpret_cast<std::uintptr_t>(destination),reinterpret_cast<std::uintptr_t>(from));
        SetLastError(error);
    }
    return result;
}
inline bool Prepare(std::uintptr_t base){
    if(!base)return false;
    game=base;
    originalCopy=reinterpret_cast<CopyFn>(base+Pins[1].rva);
    worldPose=reinterpret_cast<PoseFn>(base+Pins[9].rva);
    return MH_CreateCallHook(reinterpret_cast<void*>(base+Pins[0].rva),reinterpret_cast<void*>(originalCopy),
                             reinterpret_cast<void*>(&Copy))==MH_OK;
}
inline std::string Stats(){
    std::ostringstream out;
    out<<"{\"stockP2Rows\":"<<stockP2<<",\"liveForeignRows\":"<<foreignRows<<",\"emptySources\":"<<emptyRows
       <<",\"staleSources\":"<<staleRows<<",\"removedForeignSources\":"<<removedForeign
       <<",\"repairedP2Rows\":"<<repaired<<",\"identityRefused\":"<<identityRefused
       <<",\"geometryRefused\":"<<poseRefused<<",\"changedDuringCopy\":"<<changed<<"}";
    return out.str();
}
} // namespace standalone::r25_defender_snapshot
