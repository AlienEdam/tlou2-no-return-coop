#pragma once
#include "melee_owner.hpp"
#include "third_party/minhook/include/MinHook.h"

namespace standalone::r24_enemy_events {
namespace eval=r21_enemy_evaluation;
namespace mem=native_join::native;
using Id=std::uint64_t;
using Pin=encounter_start_pin::Target;
inline constexpr std::array Pins{
    Pin{"NPC update dispatches its melee events",0x6e259e,40,0xffcb488abf5356b8ULL},
    Pin{"native NPC melee event processing",0x6e0f10,40,0xda07f45f7c75b22fULL},
    equipment::ContextPlayer,
    encounter_join_pin::ContextEnter,encounter_join_pin::ContextLeave
};
using Event=void(__fastcall*)(void*);
using Player=std::uintptr_t(__fastcall*)();
using Change=bool(*)(void*,std::uintptr_t,bool);
inline Event nativeEvent{};
inline Player nativePlayer{};
inline Change changePlayer=&enemies::ChangePlayerContext;
struct Scope {
    alignas(16) mutable std::array<Id,8> saved{};
    eval::Subject subject{};
    void* component{};
    mutable bool installed{};
};
inline eval::FiberValues<Scope> overrides;
inline std::atomic<Id> p2Events{},alreadyP2{},enteredP2{},contextRefused{},changedBeforeDispatch{},maskedNested{};
struct Call {void* component{};DWORD entryError{};const eval::Subject* proof{};};

inline std::uintptr_t CurrentPlayer(){
    __try{return nativePlayer();}
    __except(NR_FREEZE_FILTER(161, r15_context::NativeException(GetExceptionCode()))){return 0;}
}
inline bool OnEngineFiber(){
    __try{return r24_melee_owner::fiberReady&&r24_melee_owner::fiberReady();}
    __except(NR_FREEZE_FILTER(162, r15_context::NativeException(GetExceptionCode()))){return false;}
}
inline mem::Handle Owner(void* component){
    mem::Handle handle{};
    if(component&&mem::Read(reinterpret_cast<std::uintptr_t>(component),handle))return handle;
    return {};
}
inline bool SameTarget(const eval::Subject& subject,void* component){
    const auto owner=Owner(component);
    if(!subject||owner.generation!=subject.enemy.generation||mem::Resolve(owner)!=subject.enemy.body||
       eval::IntrinsicSeat(subject)!=2)return false;
    return eval::CurrentSubject(subject.enemy.body,GetTickCount64())==subject;
}
inline void __fastcall Stock(void* raw){
    const auto& call=*static_cast<Call*>(raw);
    SetLastError(call.entryError);
    nativeEvent(call.component);
}
inline void __fastcall WithProof(void* raw){
    const auto& call=*static_cast<Call*>(raw);
    eval::frames.Within(call.proof,&Stock,raw);
}
inline void __fastcall DispatchOne(void* raw){
    auto& call=*static_cast<Call*>(raw);
    const auto owner=Owner(call.component);
    const auto subject=eval::CurrentSubject(mem::Resolve(owner),GetTickCount64());
    if(!SameTarget(subject,call.component)){Stock(raw);return;}
    ++p2Events;
    call.proof=&subject;
    if(CurrentPlayer()==subject.partner.body){
        if(SameTarget(subject,call.component)){++alreadyP2;WithProof(raw);}
        else{++changedBeforeDispatch;Stock(raw);}
        return;
    }
    if(!OnEngineFiber()){++contextRefused;Stock(raw);return;}
    Scope scope{};scope.subject=subject;scope.component=call.component;
    if(!changePlayer(scope.saved.data(),subject.partner.body,true)){
        ++contextRefused;Stock(raw);return;
    }
    scope.installed=true;
    bool ran=false;
    __try{
        if(CurrentPlayer()!=subject.partner.body)++contextRefused;
        else if(!SameTarget(subject,call.component))++changedBeforeDispatch;
        else{
            ++enteredP2;ran=true;
            overrides.Within(&scope,&WithProof,raw);
        }
    }__finally{
        const auto error=GetLastError();
        if(scope.installed)changePlayer(scope.saved.data(),0,false);
        SetLastError(error);
    }
    if(!ran)Stock(raw);
}
// A recursive stock event starts in the native scope that preceded our
// override. Each nested NPC qualifies against its own target and component.
inline void __fastcall Dispatch(void* raw){
    const auto* outer=overrides.Current();
    if(!outer){DispatchOne(raw);return;}
    if(!outer->installed||CurrentPlayer()!=outer->subject.partner.body){
        overrides.Within(nullptr,&DispatchOne,raw);return;
    }
    if(!changePlayer(outer->saved.data(),0,false)){Stock(raw);return;}
    outer->installed=false;++maskedNested;
    __try{overrides.Within(nullptr,&DispatchOne,raw);}
    __finally{
        const auto error=GetLastError();
        alignas(16) std::array<Id,8> scratch{};
        if(SameTarget(outer->subject,outer->component)&&OnEngineFiber())
            outer->installed=changePlayer(scratch.data(),outer->subject.partner.body,true);
        SetLastError(error);
    }
}
inline void __fastcall Events(void* component){
    if(!eval::roster.Version()&&!overrides.Any()&&!eval::frames.Any()){nativeEvent(component);return;}
    Call call{component,GetLastError()};
    eval::frames.Within(nullptr,&Dispatch,&call);
}
inline bool Prepare(std::uintptr_t base){
    if(!base||!overrides.Prepare())return false;
    nativeEvent=reinterpret_cast<Event>(base+Pins[1].rva);
    nativePlayer=reinterpret_cast<Player>(base+Pins[2].rva);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+Pins[0].rva),reinterpret_cast<void*>(nativeEvent),
                         reinterpret_cast<void*>(&Events))==MH_OK)return true;
    overrides.Close();return false;
}
inline std::string Stats(){
    std::ostringstream out;
    out<<"{\"matchedP2Target\":"<<p2Events<<",\"alreadyP2\":"<<alreadyP2<<",\"enteredAndReadBackP2\":"<<enteredP2
       <<",\"nativeContextRefused\":"<<contextRefused<<",\"targetChanged\":"<<changedBeforeDispatch<<",\"maskedNested\":"<<maskedNested<<"}";
    return out.str();
}
}
