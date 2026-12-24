#pragma once
#include "enemy_weapons.hpp"
#include "enemy_shots.hpp"
#include "guest_combat.hpp"
#include "awareness.hpp"

namespace standalone::enemy_weapons {
namespace mem=native_join::native;
using Ptr=std::uintptr_t;
using Actor=guest_combat::Actor;
using GetObject=Ptr(__fastcall*)(Ptr);
using Switch=bool(__fastcall*)(Ptr,Id);
using Pin=encounter_start_pin::Target;
inline constexpr Pin HeldMethod{"NPC weapon in hands",0x4f29b0,64,0xa1d7cc8a10f46008ULL};
inline constexpr Pin SwitchMethod{"AI request inventory weapon",0x6810f0,313,0x15b9325e3c56ee81ULL};
inline constexpr Pin ControllerCall{"NPC gets its own weapon controller",0x4f1a6a,40,0xb37327732c19cbc9ULL};
inline constexpr Pin OwnerMethod{"AI controller owner",0x1d62620,9,0x24b5d642f21ab109ULL};
inline constexpr Pin OwnerType{"AI controller owner type check",0x1d505f0,45,0x2fd447a450c1f0bULL};
inline Switch stockSwitch{};
inline bool Supported(Ptr body){
    Ptr table{};
    return mem::game&&mem::Read(body,table)&&(table==mem::game+0x2badd30||table==mem::game+0x2b9e658);
}
inline Ptr CallObject(GetObject get,Ptr object){
    __try{return get(object);}
    __except(NR_FREEZE_FILTER(64, r15_context::NativeException(GetExceptionCode()))){return 0;}
}
inline bool TryObject(GetObject get,Ptr object,Ptr& result){
    __try{result=get(object);return true;}
    __except(NR_FREEZE_FILTER(65, r15_context::NativeException(GetExceptionCode()))){return false;}
}
inline std::optional<Id> Hands(const Actor& actor,Ptr body){
    if(!Supported(body))return {};
    // The NPC's equipped-item method covers its melee inventory and its firearms.
    const auto method=reinterpret_cast<GetObject>(mem::game+HeldMethod.rva);
    return StableHands([&](Ptr& object){return TryObject(method,body,object);},
        [](Ptr item,Id& sid){return mem::Read(item+0x840,sid);},[&]{return actor.Matches(body);});
}
inline Ptr Controller(const Actor& actor,Ptr body){
    Ptr agent{},table{},get{},controllerTable{};
    if(!Supported(body)||!actor.Matches(body)||!mem::Read(body+0x1bc8,agent)||!agent||
       !mem::Read(agent,table)||table<mem::game+0x2a8c000||table>mem::game+0x35407d4-0x50||
       !mem::Read(table+0x48,get)||get<mem::game+0x1000||get>=mem::game+0x2a8bc2c)return 0;
    const auto c=CallObject(reinterpret_cast<GetObject>(get),agent);
    if(!c||!mem::Read(c,controllerTable)||controllerTable!=mem::game+0x2bd3050||
       CallObject(reinterpret_cast<GetObject>(mem::game+OwnerMethod.rva),c)!=body||!actor.Matches(body))return 0;
    return c;
}
inline bool OutOfFight(const enemy_animation::Map& map,Id now,enemy_shots::Gate* failure){
    const auto fail=[&](enemy_shots::Gate reason){if(failure)*failure=reason;return false;};
    if(enemy_animation::localMeleeOwnsRoot&&enemy_animation::localMeleeOwnsRoot(map,now))return fail(enemy_shots::Gate::LocalAction);
    return !paired_melee::channel.Protect(map,now)||fail(enemy_shots::Gate::PairedAction);
}
inline bool Eligible(const Actor& actor,Ptr body,const nr_enemy::View& view,Id scope,Id now,enemy_shots::Gate* failure=nullptr){
    unsigned index{};enemy_animation::Map map{};
    using enum enemy_shots::Gate;
    const auto fail=[&](enemy_shots::Gate reason){if(failure)*failure=reason;return false;};
    const bool found=enemy_animation::Find(body,0,0,index,map);
    const auto reason=enemy_shots::MapGate(found?&map:nullptr,view,scope,actor.handle.generation,false);
    if(reason!=None)return fail(reason);
    return OutOfFight(map,now,failure);
}
// The handoff list is prepared before the frame's melee. A fight can start after it.
inline bool HandoffClear(const Actor& actor,Ptr body,const nr_enemy::View& view,Id scope,Id now,enemy_shots::Gate* failure=nullptr){
    enemy_animation::Map map{};
    map.actor=body;map.id=view.key.id;map.peerId=view.peerId;map.spawner=view.key.spawner;map.scope=scope;
    map.occurrence=view.key.occurrence;map.generation=actor.handle.generation;
    return OutOfFight(map,now,failure);
}
inline bool Ordered(Ptr controller,Id requested){
    if(native_join::practiceProfile||!enemies::worldActive||!native_join::shared.actorAllowed)return false;
    const auto now=GetTickCount64(),scope=enemies::scopeVersion.load();
    const auto link=enemies::CurrentLink();if(link.host||!link.Fresh(now))return false;
    const auto body=CallObject(reinterpret_cast<GetObject>(mem::game+OwnerMethod.rva),controller);
    if(!Supported(body))return false;
    const auto actor=guest_combat::Identify(body);
    const auto v=enemies::FindActor(actor);const auto target=r15_awareness::Paired(v,link);
    if(!target||!Eligible(actor,body,v,scope,now))return false;
    const auto first=guest_combat::Identify(mem::Player(0)),second=guest_combat::Identify(mem::Player(1));
    const r20_awareness::Binding binding{target,v.key.book,r20_awareness::Identity(actor),r20_awareness::Identity(first),r20_awareness::Identity(second)};
    const auto expected=r15_awareness::channel.authority.GuestWeapon(link,scope,binding,now);
    if(!Competes(expected,requested)||!actor.Matches(body)||!enemies::worldActive||scope!=enemies::scopeVersion.load())return false;
    journal.Put(link,target,expected,requested,now,0,"guest-choice-refused");return true;
}
inline bool __fastcall Select(Ptr controller,Id requested){
    const auto incoming=GetLastError();
    const bool held=Ordered(controller,requested);SetLastError(incoming);
    return held?false:stockSwitch(controller,requested);
}
inline std::optional<bool> Request(Ptr controller,Id weapon){
    if(!controller||!stockSwitch)return {};
    __try{return stockSwitch(controller,weapon);}
    __except(NR_FREEZE_FILTER(66, r15_context::NativeException(GetExceptionCode()))){return {};}
}
template<class Current> void Follow(Draw& draw,const r20_awareness::State& state,const nr_enemy::Link& link,Target target,
                                    const Actor& actor,Ptr body,Id now,Current current){
    const auto held=Hands(actor,body);
    if(!current()){draw={};return;}
    FollowHands(draw,state.origin,state.weapon,held,now,[&]() -> std::optional<bool>{
        const auto c=Controller(actor,body);
        return current()?Request(c,state.weapon):std::nullopt;
    },[&](const char* event,Id wait){journal.Put(link,target,state.weapon,*held,now,wait,event);});
}
inline bool Verify(Ptr image){
    for(const auto& p:{HeldMethod,SwitchMethod,ControllerCall,OwnerMethod,OwnerType})if(!enemies::Matches(image,p))return false;
    return tw_player_locator::MatchImagePointers(image,[image](Ptr code){
        for(const auto table:{0x2badd30,0x2b9e658}){
            Ptr f{};if(!mem::Read(image+table+0xd38,f)||f!=code+HeldMethod.rva)return false;
        }
        Ptr f{};return mem::Read(image+0x2bd3050+0x1b0,f)&&f==code+SwitchMethod.rva;
    });
}
}
