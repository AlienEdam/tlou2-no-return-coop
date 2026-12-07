// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tw_player_locator.hpp"

namespace standalone::tw_player_paired {
namespace mem=native_join::native;
using tw_player_locator::Pin;
inline constexpr std::uintptr_t ControllerTable=0x2d20ff8,PlayerRow=0x2d1f8e0,CharacterRow=0x2d1bc98,NetCharacterRow=0x2d1b728;
inline constexpr Pin Pins[]{
    {"playable current named action",0xec5d40,0x19,0x74196571168d4e99ULL},
    {"playable current participant action",0xec5d60,0x19,0x74196571168d4e99ULL},
    {"component resolves the current action and requires the physical participant",0xec5d80,0x58,0xc1b2e88cd457fd29ULL},
    {"find the owner's physical participant in the four action slots",0xedcb90,0x65,0xe957e7654ec1161fULL},
    {"create one of the three retail participant types",0xe2f080,0x92,0x51c65803c6001763ULL},
    {"register Npc subtype of GameCharacter for this factory's type bit",0x9a840,0x50,0x2c1ac2b81f3ec51bULL},
    {"registered Npc class name",0x2b25b80,4,0x6d257ec6460c6970ULL},
    {"initialize participant action, slot and captured actor identity",0xe2f93f,0x2c,0x0b84ee186884d46dULL},
    {"register physical participant with its action",0xeeec46,0x1b,0x309e1f3ed312a9b9ULL},
    {"register first physical participant",0xeef160,0x18,0xc9456b424731fc42ULL},
    {"resolve player participant handle",0xeb40b0,0x31,0x9204cd9fd1c9b5c0ULL},
    {"resolve character participant handle",0xe9c7e0,0x31,0xa1038aa3f14aba12ULL},
    {"resolve NetCharacter participant handle",0xe97df0,0x31,0x9204cd9fd1c9b5c0ULL},
    {"initialize playable participant type",0xeb2068,10,0xe9c7892534124d4fULL},
    {"initialize character participant type",0xe9ae5d,10,0xbc7f4afcbf53817cULL},
    {"initialize NetCharacter participant type",0xe97c44,10,0xf0da0afa4ea7e0ebULL}
};
inline bool Slots(std::uintptr_t mapped,std::uintptr_t pointerBase){
    constexpr std::array<std::array<std::uintptr_t,2>,6> entries{{
        {tw_player_locator::PlayerVtable+0xe90,0xec5d40},{tw_player_locator::PlayerVtable+0xe98,0xec5d60},
        {ControllerTable+0xa8,0xec5d80},{PlayerRow+0xa0,0xeb40b0},
        {CharacterRow+0xa0,0xe9c7e0},{NetCharacterRow+0xa0,0xe97df0}
    }};
    for(const auto& [slot,target]:entries){
        std::uintptr_t value{};
        if(!mem::Read(mapped+slot,value)||value!=pointerBase+target)return false;
    }
    return true;
}
inline bool Verify(std::uintptr_t base){
    if(!base)return false;
    for(const auto& p:Pins)if(!tw_player_inputs::detail::Matches(base,p))return false;
    return tw_player_locator::MatchImagePointers(base,[base](auto pointers){return Slots(base,pointers);});
}
enum class State {Ordinary,Paired,Unverified};
namespace detail {
struct Process {std::uintptr_t slot{};std::uint32_t generation{};std::uintptr_t live{};bool operator==(const Process&)const=default;};
// The native getters touch the process's +0x32 marker. Only reproduce their identity
// test, without side effects. A readable stale slot is an empty native handle.
inline bool Resolve(std::uintptr_t where,Process& out){
    if(!mem::Read(where,out.slot)||!mem::Read(where+8,out.generation))return false;
    if(!out.slot||!out.generation)return true;
    std::uintptr_t candidate{};std::uint32_t actual{};std::uint8_t flags{};
    if((out.slot&7)||!mem::Read(out.slot+8,candidate))return false;
    if(!candidate)return true;
    if(!mem::Read(candidate+0x94,actual)||!mem::Read(candidate+0xc,flags))return false;
    if(actual==out.generation&&!(flags&1))out.live=candidate;
    return true;
}
struct Row {
    std::uintptr_t address{},table{};
    Process process{};
    std::uint64_t id{};
    bool operator==(const Row&)const=default;
};
struct Observation {
    State state{State::Unverified};
    std::uintptr_t controller{};
    Process action{};
    std::array<Row,4> rows{};
    bool operator==(const Observation&)const=default;
};
inline Observation ObserveRows(std::uintptr_t base,std::uintptr_t actor,Observation sample,bool matchPhysicalRow);
inline Observation Observe(std::uintptr_t base,std::uintptr_t actor,bool matchPhysicalRow=false){
    Observation sample{};
    std::uintptr_t vtable{},owner{};
    if(!base||!actor||!mem::Read(actor,vtable)||vtable!=base+tw_player_locator::PlayerVtable||
       !mem::Read(actor+0x3108,sample.controller))return sample;
    if(!sample.controller){sample.state=State::Ordinary;return sample;}
    if(!mem::Read(sample.controller,vtable)||vtable!=base+ControllerTable||
       !mem::Read(sample.controller+0x118,owner)||owner!=actor||
       !Resolve(sample.controller+0x130,sample.action))return sample;
    if(!sample.action.live){sample.state=State::Ordinary;return sample;}
    return ObserveRows(base,actor,sample,matchPhysicalRow);
}
inline Observation ObserveRows(std::uintptr_t base,std::uintptr_t actor,Observation sample,bool matchPhysicalRow){
    bool self=false,otherCharacter=false;
    for(unsigned i=0;i<sample.rows.size();++i){
        auto& row=sample.rows[i];
        if(!mem::Read(sample.action.live+0x10e8+i*8,row.address))return sample;
        if(!row.address)continue;
        std::uintptr_t action{};
        if(!mem::Read(row.address,row.table)||!mem::Read(row.address+0x10,action)||action!=sample.action.live)return sample;
        const bool character=row.table==base+CharacterRow;
        if(!character&&row.table!=base+PlayerRow&&row.table!=base+NetCharacterRow)return sample;
        if(!Resolve(row.address+(character?0x1c0:0xd0),row.process))return sample;
        if(!row.process.live)continue;
        std::uint64_t captured{};
        if(!mem::Read(row.address+0x40,captured)||!captured||
           !mem::Read(row.process.live+0xc0,row.id)||captured!=row.id)return sample;
        if(row.process.live==actor){
            // The retail physical-participant query compares the result of
            // each row's +A0 getter with the actor. All three getters above
            // are pinned. The locator-only reader accepts that exact identity.
            if(!matchPhysicalRow&&row.table!=base+PlayerRow)return sample;
            self=true;
        }else otherCharacter=true;
    }
    // A potential target, a separate action, a prop, or a solo melee/dodge does
    // not enroll two real characters in this physical actor's current action.
    sample.state=self&&otherCharacter?State::Paired:State::Ordinary;
    return sample;
}
} // namespace detail
inline State Classify(std::uintptr_t base,std::uintptr_t actor,bool matchPhysicalRow=false){
    const auto a=detail::Observe(base,actor,matchPhysicalRow);
    return a.state!=State::Unverified&&a==detail::Observe(base,actor,matchPhysicalRow)?a.state:State::Unverified;
}
inline bool Ordinary(std::uintptr_t actor){return Classify(mem::game,actor)==State::Ordinary;}
} // namespace standalone::tw_player_paired
