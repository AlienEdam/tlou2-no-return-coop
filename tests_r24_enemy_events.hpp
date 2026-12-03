#pragma once
#include "src/r24_enemy_events.hpp"
#include "tests_r21_enemy_evaluation.hpp"

namespace r24_event_fixture {
namespace events=standalone::r24_enemy_events;
namespace eval=standalone::r21_enemy_evaluation;
namespace prior=r21_enemy_evaluation_fixture;
using mem_handle=native_join::native::Handle;

struct Run {
    prior::State* actors{};
    mem_handle component{},nested{},deep{},secondTarget{};
    std::uintptr_t current{},seen{},named{},after{},nestedSeen{},nestedNamed{};
    unsigned calls{},enters{},leaves{};
    bool engineFiber{true};
    std::uintptr_t afterA{},afterB{},deepPlayer{};
    bool ignoreEnter{},switchOnEnter{},switchInNested{},recursive{},inNested{},raise{};
};
inline Run* run{};
inline std::uintptr_t __fastcall Player(){return run->current?run->current:run->actors->host.address;}
inline bool __fastcall EngineFiber(){return run->engineFiber;}
inline bool Change(void* saved,std::uintptr_t next,bool enter){
    auto& value=*static_cast<std::uintptr_t*>(saved);
    if(enter){
        ++run->enters;value=run->current;
        if(!run->ignoreEnter)run->current=next;
        if(run->switchOnEnter)run->actors->target=run->actors->host.Target();
    }else{++run->leaves;run->current=value;}
    SetLastError(621);return true;
}
inline void __fastcall Original(void* component){
    auto& r=*run;
    Check(GetLastError()==319,"native melee event receives the caller's last error");
    ++r.calls;
    if(r.inNested){
        Check(component==&r.nested,"nested event keeps its own component pointer");
        r.nestedSeen=Player();r.nestedNamed=eval::Lookup(eval::PlayerId);
        if(r.switchInNested)r.actors->target=r.actors->host.Target();
    }else{
        Check(component==&r.component,"native melee event receives the exact stock component");
        r.seen=Player();r.named=eval::Lookup(eval::PlayerId);
        if(r.recursive){
            r.inNested=true;SetLastError(319);events::Events(&r.nested);r.inNested=false;
            r.after=Player();
        }
        if(r.raise)RaiseException(0xe1602401,0,0,nullptr);
    }
    SetLastError(823);
}
inline bool CallWithException(void* component){
    __try{events::Events(component);}
    __except(GetExceptionCode()==0xe1602401?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return true;}
    return false;
}
inline mem_handle* __fastcall TwoTargets(void* npc,mem_handle* out){
    const auto& r=*run;
    *out=reinterpret_cast<std::uintptr_t>(npc)==r.actors->other.address?r.secondTarget:r.actors->target;
    return out;
}
inline void __fastcall ThreeEvents(void* component){
    auto& r=*run;
    if(component==&r.component){events::Events(&r.nested);r.afterA=Player();}
    else if(component==&r.nested){events::Events(&r.deep);r.afterB=Player();}
    else{r.deepPlayer=Player();r.secondTarget=r.actors->host.Target();}
}
inline void ThreeLevels(prior::State& a){
    auto& r=*run;const auto version=standalone::enemies::scopeVersion.load();
    const auto who=[](const prior::Body& b){return eval::Who(standalone::guest_combat::Identify(b.address),b.address);};
    const auto now=GetTickCount64();
    Check(eval::roster.Publish(4,{version,41,82,2,5},{82,a.other.id,74,3,0},who(a.other),who(a.host),who(a.partner),now,now+420),
          "a second hostile has its own authenticated mapping");
    const auto read=eval::readTarget;eval::readTarget=&TwoTargets;events::nativeEvent=&ThreeEvents;
    a.target=a.partner.Target();r.secondTarget=a.partner.Target();r.deep=a.host.Target();
    events::Events(&r.component);
    Check(!r.current&&r.afterA==a.partner.address&&r.afterB==a.host.address&&r.deepPlayer==a.host.address,
          "two P2-targeted NPCs can nest and only the one whose target changed loses its scope");
    eval::Forget(4);eval::readTarget=read;events::nativeEvent=&Original;
}
inline void Exercise(prior::State& a){
    const auto previousEvent=events::nativeEvent;const auto previousPlayer=events::nativePlayer;
    const auto previousChange=events::changePlayer;
    const auto oldFiber=standalone::r24_melee_owner::fiberReady;standalone::r24_melee_owner::fiberReady=&EngineFiber;
    Check(events::overrides.Prepare(),"event fixture obtains its fiber slot");
    Run r{};run=&r;r.actors=&a;r.component=a.npc.Target();r.nested=a.other.Target();
    events::nativeEvent=&Original;events::nativePlayer=&Player;events::changePlayer=&Change;
    const auto invoke=[&](std::uintptr_t player,std::uintptr_t canonical){
        const auto before=r.calls;const auto inherited=r.current;
        SetLastError(319);events::Events(&r.component);const auto resultError=GetLastError();
        Check(r.calls==before+(r.recursive?2u:1u)&&r.seen==player&&r.named==canonical&&
              resultError==823&&r.current==inherited&&r.enters==r.leaves,
              "stock event runs exactly once per component with the right player and restores native state");
        Check(!events::overrides.Any()&&!eval::frames.Any(),"native and lookup event scopes have unwound");
    };
    a.target=a.partner.Target();invoke(a.partner.address,a.partner.address);
    a.target=a.host.Target();invoke(a.host.address,a.host.address);
    a.target=a.other.Target();invoke(a.host.address,a.host.address);
    a.target=a.partner.Target();++a.target.generation;invoke(a.host.address,a.host.address);
    a.target=a.partner.Target();++r.component.generation;invoke(a.host.address,a.host.address);
    r.component=a.npc.Target();r.engineFiber=false;const auto outside=r.enters;
    invoke(a.host.address,a.host.address);Check(r.enters==outside,"a non-engine thread never changes a native context slot");
    r.engineFiber=true;r.ignoreEnter=true;invoke(a.host.address,a.host.address);r.ignoreEnter=false;
    r.switchOnEnter=true;invoke(a.host.address,a.host.address);r.switchOnEnter=false;
    a.target=a.partner.Target();r.current=a.partner.address;const auto before=r.enters;
    invoke(a.partner.address,a.partner.address);Check(r.enters==before,"the game already owns P2 and needs no new native scope");
    r.current=a.other.address;r.recursive=true;invoke(a.partner.address,a.partner.address);
    Check(r.nestedSeen==a.other.address&&r.nestedNamed==a.host.address&&r.after==a.partner.address,
          "an unrelated nested event sees the caller's original third-actor scope and the outer event resumes on P2");
    r.current=0;invoke(a.partner.address,a.partner.address);
    Check(r.nestedSeen==a.host.address&&r.nestedNamed==a.host.address&&r.after==a.partner.address&&!r.current,
          "nested work also restores an originally empty game-fiber slot");
    r.switchInNested=true;invoke(a.partner.address,a.partner.address);
    Check(r.after==a.host.address,"a nested target change cannot restore the outer event to the former defender");
    r.switchInNested=false;a.target=a.partner.Target();r.recursive=false;r.raise=true;SetLastError(319);
    Check(CallWithException(&r.component)&&!r.current&&!events::overrides.Any()&&!eval::frames.Any(),
          "a stock exception propagates after both event scopes restore the original player");
    r.raise=false;ThreeLevels(a);
    standalone::r24_melee_owner::fiberReady=oldFiber;
    events::overrides.Close();events::nativeEvent=previousEvent;events::nativePlayer=previousPlayer;
    events::changePlayer=previousChange;run=nullptr;
}
}
inline void R24EnemyEventTests(){r21_enemy_evaluation_fixture::NativeBoundary(&r24_event_fixture::Exercise);}
