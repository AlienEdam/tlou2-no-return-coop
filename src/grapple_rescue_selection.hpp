#pragma once
#include "grapple_rescue_trace.hpp"
#include "lib/join-run/native_memory.hpp"

namespace standalone::grapple_rescue {
namespace mem=native_join::native;
struct Selection {
    Attempt attempt{};Id scope{};
    std::array<Id,3> actors{};
    std::array<mem::Handle,3> handles{};
    const Id* args{};
    void* fiber{};
    void* selected{};
    Id passedPredicate{},accepted{};
    bool entered{},committing{};
    const void* binding{};
    bool (*current)(const void*){};
    void (*armSync)(const void*,const Attempt&){};
    Family family{Family::Knife};
};
inline thread_local Selection* selecting{};
inline Selection* ThisSelection(){return selecting&&selecting->fiber==GetCurrentFiber()?selecting:nullptr;}
inline bool SameActor(mem::Handle a,mem::Handle b){
    if(!a.slot||!b.slot||!a.generation||a.generation!=b.generation)return false;
    const auto actor=mem::Resolve(a);return actor&&(a.slot==b.slot||actor==mem::Resolve(b));
}
using Evaluate=Id*(__fastcall*)(Id*,Id,unsigned,const Id*);
inline Evaluate evaluate{};
inline Id* __fastcall EvaluateFit(Id* out,Id fn,unsigned count,const Id* args){
    const auto result=evaluate(out,fn,count,args);
    if(auto* s=ThisSelection();s&&s->entered&&count==16&&result==out&&args){
        melee_trace::ErrorState preserve;
        Id helper{},enemy{},answer{};
        if(mem::Read(reinterpret_cast<Id>(args+1),helper)&&mem::Read(reinterpret_cast<Id>(args+2),enemy)&&
           helper==s->actors[0]&&enemy==s->actors[2]&&mem::Read(reinterpret_cast<Id>(out),answer)){
            s->passedPredicate=static_cast<std::uint32_t>(answer)?fn:0;
            journal.Note(s->passedPredicate?"stock fit passed":"stock fit declined",s->scope,s->attempt);
        }
    }
    return result;
}
inline bool Selected(Selection& s,void* out){
    Id def{},name{},module{},list{},array{},predicate{},track{},clip{};unsigned count{};
    std::array<mem::Handle,4> slots{};
    if(!out||!s.passedPredicate||!mem::Read(reinterpret_cast<Id>(out),def)||!mem::Read(def,name)||
       name!=s.attempt.grab.Stock(s.family).entry||!mem::Read(def+8,module)||module!=Symbol("buddy-melee-struggle-saves")||
       !mem::Read(def+0x80,list)||!mem::Read(list,count)||count!=1||!mem::Read(list+8,array)||
       !mem::Read(array,predicate)||predicate!=s.passedPredicate||!mem::Read(def+0x68,track)||
       !mem::Read(track+0x20,clip)||clip!=s.attempt.grab.Stock(s.family).intro||
       !mem::Read(reinterpret_cast<Id>(out)+8,slots)||!SameActor(slots[0],s.handles[0])||!SameActor(slots[1],s.handles[2])||
       slots[2].slot||slots[2].generation||slots[3].slot||slots[3].generation||!s.current||!s.current(s.binding))return false;
    return true;
}
inline void (*observePhysicalCommit)(void*,Id){};
inline bool (*ownerSync)(void*,Id){};
}
