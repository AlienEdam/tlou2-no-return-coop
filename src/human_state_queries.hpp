#pragma once
#include "coop_profile.hpp"
#include "awareness.hpp"
#include "enemy_motion_journal.hpp"
#include "human_state_native.hpp"
#include "melee_query.hpp"
#include "retail_pins.hpp"

namespace standalone::human_state {
using Id=std::uint64_t;
using Target=encounter_start_pin::Target;
inline constexpr Id IntervalMs=100;


inline bool FromIni(const wchar_t* path){
    return GetPrivateProfileIntW(coop_profile::Section(path),L"TraceHumanState",1,path)==1;
}

// Only the serialized awareness poll owns a slot's clock. Rebinding or a failed read
// cannot grant a second attempt inside the same 100 ms window.
struct SlotGate {
    Id next{};
    template<class Human,class Sample>
    void Poll(bool on,Id tick,Human isHuman,Sample sample){
        if(!on||tick<next||!isHuman())return;
        next=tick+IntervalMs;
        sample(tick);
    }
};

constexpr Target Getter(pin_match::Pin p){return {p.name,p.rva,p.size,p.expected};}
inline constexpr auto Behavior=Getter(retail::human_observation::Behavior);
inline constexpr auto Cover=Getter(retail::human_observation::Cover);
inline constexpr auto Combat=r15_awareness::Pins[1];
inline constexpr auto Stun=enemy_stun::HostStunned;
inline constexpr auto Move=melee_query::ActionName;
inline bool Verified(std::uintptr_t base){
    for(const auto& p:{Behavior,Cover,Combat,Stun,Move})
        if(!pin_match::Matches(base,{p.name,p.rva,p.length,p.fingerprint}))return false;
    for(const auto& p:{native::MovementMode,native::CoverRecord,native::CombatRecord,native::ContactClock,
                       native::StunPredicate,retail::human_replication::CoverParent,retail::human_replication::CoverPosition,retail::human_replication::CoverLocator})if(!pin_match::Matches(base,p))return false;
    return true;
}

struct Subject {
    native::Ptr base,body,agent{},data{};
    Subject(native::Ptr image,native::Ptr actor):base(image),body(actor){
        if(native::mem::Read(body+0x1bc8,agent)&&agent)native::mem::Read(agent+8,data);
    }
    auto Behavior()const{return native::Behavior(body);}
    mutable native::Anchor anchor{};
    auto Cover()const{return native::Cover(base,body,&anchor);}
    auto Combat()const{return native::SelectedCombat(base,body);}
    auto Stun()const{return native::Stun(base,agent,data);}
    auto Melee()const{return native::Melee(base,body,data);}
};
template<class Probe>
enemy_motion::HumanSample Read(Probe& probe,Id scope,Id actor,unsigned generation,Id tick,
                              const r15_awareness::Observation& awareness){
    const auto behavior=probe.Behavior();
    const auto cover=probe.Cover();
    const auto combat=awareness.mask?probe.Combat():std::optional<bool>{awareness.combat};
    const auto stun=probe.Stun();
    const auto move=probe.Melee();
    const bool incomplete=!behavior||!cover||!combat||!stun||!move;
    const unsigned flags=(awareness.mask?enemy_motion::Aware:0)|(combat.value_or(false)?enemy_motion::Combat:0)|
        (cover.value_or(false)?enemy_motion::Cover:0)|(stun.value_or(false)?enemy_motion::Stun:0)|
        (move.value_or(0)?enemy_motion::Melee:0)|(incomplete?enemy_motion::Incomplete:0);
    return {scope,actor,tick,behavior.value_or(0),move.value_or(0),generation,flags};
}
}
