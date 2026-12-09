#pragma once
#include "enemy_clip_checks.hpp"
#include "search_capture.hpp"
#include <intrin.h>

namespace standalone::r24_enemy_leaves {
namespace data=r24_enemy_leaf_data;
namespace prior=r22_enemy_candidates;
namespace clips=r23_enemy_clip_checks;
namespace scopes=r23_enemy_search_scope;
namespace mem=native_join::native;
using Id=std::uint64_t;
using Pin=encounter_start_pin::Target;
inline constexpr std::array Pins{
    Pin{"Find global excluded moves",0xe41fe3,40,0x90543b00a6830cfcULL},
    Pin{"job preparation actor exclusions",0xe4225e,40,0x5f739b6703fa34a2ULL},
    Pin{"serial actor exclusions",0xe4264a,40,0x9475b96c29f0e444ULL},
    Pin{"job preparation typed move",0xe422b3,40,0x56c309dddd9aa2c5ULL},
    Pin{"serial typed move",0xe426a3,40,0x8d554cd594ec6446ULL},
    Pin{"typed move registry source",0xe8ecdf,40,0xd8330aa9206b25f7ULL},
    Pin{"stock excluded move set",0xe94b30,40,0x7fca3a1d2175f802ULL},
    Pin{"stock actor melee settings",0xede220,40,0xf207036117cfac40ULL},
    Pin{"stock typed melee definition",0xe8ecd0,40,0x9967d144365a04cdULL},
    Pin{"stock registered definition",0x1357770,40,0x1ba750b294360d75ULL},
    Pin{"Find aligned frame and original parameter spill",0xe41b6c,40,0x1baf0117ef98d0e1ULL},
    Pin{"gathered group pointer and count",0xe51e66,40,0x6fde6d331a1e4fd4ULL},
    Pin{"typed definition same-name list fallback",0xe8ed50,40,0x73e12ad4ca81fe4bULL}
};
using SetFn=void*(__fastcall*)(Id,std::uint8_t,void*);
using ActorFn=void*(__fastcall*)(void*);
using TypedFn=void*(__fastcall*)(Id,std::uint8_t);
using RawFn=void*(__fastcall*)(Id,void*);
inline SetFn nativeSet{};inline ActorFn nativeActor{};inline TypedFn nativeTyped{};inline RawFn nativeRaw{};
inline std::uintptr_t game{};
inline std::atomic<Id> ownerMismatch{},unlistedId{};
// Find's five original CALLs use one fixed RSP. The pinned prologue sets RBP
// to align_down(RSP + 0xa0,64) and saves its actual parameter pointer at RBP+8.
// Check that physical frame as well as the current fiber. A nested unrelated
// Find can run on the very same fiber and ask for the same move.
inline const void* FindOwner(std::uintptr_t returnSlot,std::uintptr_t expectedReturn){
    std::uintptr_t site{},owner{};
    if(!returnSlot||!mem::Read(returnSlot,site)||site!=expectedReturn)return nullptr;
    const auto frame=(returnSlot+sizeof(std::uintptr_t)+0xa0)&~std::uintptr_t{63};
    return mem::Read(frame+8,owner)?reinterpret_cast<const void*>(owner):nullptr;
}
inline const prior::Attempt* Joined(const void* owner){
    if(!scopes::searches.Any())return nullptr;
    const auto* call=prior::attempts.Current();
    if(!call||!call->leaves.serial)return nullptr;
    if(!owner||owner!=call->params){++ownerMismatch;return nullptr;}
    return scopes::searches.Read(owner).serial==call->leaves.serial&&prior::StillMapped(call->subject)?call:nullptr;
}
inline const void* OwnerAt(const void* slot,unsigned index){
    return scopes::searches.Any()||search_capture::active.load()?FindOwner(reinterpret_cast<std::uintptr_t>(slot),game+Pins[index].rva+5):nullptr;
}
struct TypedCall {
    Id id{};std::uint8_t option{};void* result{};
    mutable bool enteredRaw{},rawNull{},typeRead{};
    mutable Id type{};
};
inline r21_enemy_evaluation::FiberValues<TypedCall> rawFrames;
inline void __fastcall RunTyped(void* context){
    auto& attempt=*static_cast<TypedCall*>(context);
    attempt.result=nativeTyped(attempt.id,attempt.option);
}
inline void* __fastcall Raw(Id sid,void* fallback){
    if(!rawFrames.Any())return nativeRaw(sid,fallback);
    const auto entry=GetLastError();const auto* call=rawFrames.Current();
    const bool record=call&&call->id==sid&&!call->enteredRaw;
    if(record)call->enteredRaw=true;
    SetLastError(entry);void* const value=nativeRaw(sid,fallback);const auto last=GetLastError();
    if(record){
        call->rawNull=!value;
        const auto p=reinterpret_cast<std::uintptr_t>(value);
        call->typeRead=p>=0x10008&&mem::Read(p-8,call->type);
    }
    SetLastError(last);return value;
}
inline void* TypedFor(const void* owner,Id sid,std::uint8_t option,unsigned route){
    if(!scopes::searches.Any()&&!rawFrames.Any())return nativeTyped(sid,option);
    const auto entry=GetLastError();const auto* call=Joined(owner);
    auto* leaf=call?call->leaves.Unique(sid):nullptr;
    if(call&&!leaf)++unlistedId;
    TypedCall attempt{sid,option};SetLastError(entry);
    rawFrames.Within(leaf?&attempt:nullptr,&RunTyped,&attempt);
    const auto last=GetLastError();
    if(leaf&&Joined(owner)==call){
        using enum data::Definition;
        const auto status=attempt.result?Accepted:!attempt.enteredRaw?Unreadable:attempt.rawNull?Missing:
            !attempt.typeRead?Unreadable:attempt.type!=data::AttackType?WrongType:AlsoList;
        leaf->definition=leaf->definition==NoCall||leaf->definition==status?status:Mixed;
        leaf->rawType=attempt.type;leaf->routes|=route;
    }
    SetLastError(last);return attempt.result;
}
template<unsigned Site> void* __fastcall Typed(Id sid,std::uint8_t option){
    if(!scopes::searches.Any()&&!rawFrames.Any()&&!search_capture::active.load())return nativeTyped(sid,option);
    const auto last=GetLastError();const auto owner=OwnerAt(_AddressOfReturnAddress(),Site);SetLastError(last);
    auto* result=TypedFor(owner,sid,option,Site==3?2u:1u);
    const auto after=GetLastError();
    if(search_capture::rescue)search_capture::Note(search_capture::Lookup(reinterpret_cast<Id>(owner)),[&](auto& s){
        if(auto* e=s.Entry(sid))++(result?e->typedPass:e->typedMiss);
    });
    SetLastError(after);return result;
}
inline void* __fastcall Set(Id sid,std::uint8_t mode,void* context){
    void* const result=nativeSet(sid,mode,context);
    if(!scopes::searches.Any()&&!search_capture::active.load())return result;
    const auto last=GetLastError();
    const auto owner=OwnerAt(_AddressOfReturnAddress(),0);
    search_capture::Exclusions(reinterpret_cast<Id>(owner),reinterpret_cast<Id>(result),0x10,0x18,1);
    if(const auto* call=Joined(owner))
        call->leaves.MarkList(&data::Leaf::global,reinterpret_cast<std::uintptr_t>(result),0x10,0x18);
    SetLastError(last);return result;
}
inline void ActorList(const void* owner,const void* actor,void* result){
    const auto* call=Joined(owner);if(!call)return;
    std::uintptr_t source{},list{};
    if(!mem::Read(reinterpret_cast<std::uintptr_t>(owner),source)||source!=reinterpret_cast<std::uintptr_t>(actor))return;
    const auto p=reinterpret_cast<std::uintptr_t>(result);
    if(!p||!mem::Read(p+0xb8,list)){
        for(unsigned i=0;i<call->leaves.count;++i)call->leaves.leaves[i].actor=data::Membership::Unreadable;
        return;
    }
    call->leaves.MarkList(&data::Leaf::actor,list,0,8);
}
template<unsigned Site> void* __fastcall Actor(void* actor){
    void* const result=nativeActor(actor);
    if(!scopes::searches.Any()&&!search_capture::active.load())return result;
    const auto last=GetLastError();
    const auto owner=OwnerAt(_AddressOfReturnAddress(),Site);
    const auto params=reinterpret_cast<Id>(owner);Id source{},list{};
    if(search_capture::rescue&&params&&result&&mem::Read(params,source)&&source==reinterpret_cast<Id>(actor)&&
       mem::Read(reinterpret_cast<Id>(result)+0xb8,list))search_capture::Exclusions(params,list,0,8,2);
    ActorList(owner,actor,result);
    SetLastError(last);return result;
}
inline bool Prepare(std::uintptr_t base){
    if(!base||!rawFrames.Prepare())return false;
    game=base;nativeSet=reinterpret_cast<SetFn>(game+Pins[6].rva);nativeActor=reinterpret_cast<ActorFn>(game+Pins[7].rva);
    nativeTyped=reinterpret_cast<TypedFn>(game+Pins[8].rva);nativeRaw=reinterpret_cast<RawFn>(game+Pins[9].rva);
    const auto hook=[base](unsigned at,auto stock,auto next){
        return MH_CreateCallHook(reinterpret_cast<void*>(base+Pins[at].rva),reinterpret_cast<void*>(stock),reinterpret_cast<void*>(next))==MH_OK;
    };
    if(hook(0,nativeSet,&Set)&&hook(1,nativeActor,&Actor<1>)&&hook(2,nativeActor,&Actor<2>)&&
       hook(3,nativeTyped,&Typed<3>)&&hook(4,nativeTyped,&Typed<4>)&&hook(5,nativeRaw,&Raw))return true;
    rawFrames.Close();return false;
}
inline std::string Stats(){
    std::array<data::Bucket,128> copy{};
    AcquireSRWLockShared(&data::ledgerLock);copy=data::ledger;ReleaseSRWLockShared(&data::ledgerLock);
    std::ostringstream out;
    out<<"{\"sampledSearches\":"<<data::searches<<",\"incompleteGroups\":"<<data::unreadableGroups<<",\"empty\":"<<data::empty
       <<",\"preparedRoleSamples\":"<<data::prepared<<",\"preparedRolesChanged\":"<<data::movedRoles
       <<",\"wrongFindOwner\":"<<ownerMismatch<<",\"unexpectedLeaf\":"<<unlistedId<<",\"unlisted\":"<<data::unlisted
       <<",\"raterWithMatchingParams\":"<<clips::callsWithMatchedParams<<",\"raterStale\":"<<clips::staleAtRater
       <<",\"raterRolesOrSetChanged\":"<<clips::differentPreparedRoles<<",\"raterNull\":"<<clips::nullAtRater<<",\"leaves\":[";
    bool comma=false;
    for(const auto& bucket:copy)if(bucket.count){
        if(comma)out<<',';comma=true;
        const auto& r=bucket.value;const auto& leaf=r.leaf;
        out<<"{\"samples\":"<<bucket.count<<",\"setInternal\":\"0x"<<std::hex<<r.set<<"\",\"externalKeyByLeafSequence\":\"0x"<<r.authoredKey
           <<"\",\"move\":\"0x"<<leaf.id<<"\",\"registeredType\":\"0x"<<leaf.rawType<<std::dec<<"\",\"searchSelected\":"<<(r.searchSelected?"true":"false")
           <<",\"preparedAttacker\":\""<<prior::RoleNames[r.attacker]<<"\",\"preparedDefender\":\""<<prior::RoleNames[r.defender]
           <<"\",\"globalListMembership\":\""<<data::MembershipNames[static_cast<unsigned>(leaf.global)]<<"\",\"actorListMembership\":\""
           <<data::MembershipNames[static_cast<unsigned>(leaf.actor)]<<"\",\"typedLookup\":\""<<data::DefinitionNames[static_cast<unsigned>(leaf.definition)]
           <<"\",\"serialLookup\":"<<((leaf.routes&1)?"true":"false")<<",\"jobPreparationLookup\":"<<((leaf.routes&2)?"true":"false")<<"}";
    }
    out<<"]}";return out.str();
}
} // namespace standalone::r24_enemy_leaves
