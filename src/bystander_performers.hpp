#pragma once
#include "bystander_pair.hpp"
#include "tw_player_paired.hpp"

namespace standalone::bystander {
struct ActorRow {Id body{},id{},slot{};unsigned generation{};};
// Only one registered performer may own the NPC action. A declared defender
// slot is a target until the physical player's body actually joins the action.
inline bool OnlyRegisteredClicker(const tw_player_paired::detail::Observation& seen,const ActorRow& actor){
    if(seen.state!=tw_player_paired::State::Ordinary||!seen.action.live||!actor.body||!actor.generation)return false;
    unsigned self{};
    for(const auto& row:seen.rows){
        if(!row.address)continue;
        if(row.process.live!=actor.body||row.id!=actor.id||row.process.slot!=actor.slot||
           row.process.generation!=actor.generation)return false;
        ++self;
    }
    return self==1;
}
// Read zero as a genuinely empty authored slot only after a successful pointer read.
inline TrackState DefinitionTrack(std::uintptr_t def,unsigned role,Id& clip){
    clip=0;std::uintptr_t track{};
    if(!def||role>1||!native_join::native::Read(def+0x68+role*8,track))return TrackState::Unreadable;
    if(!track)return TrackState::Empty;
    return native_join::native::Read(track+0x20,clip)&&clip?TrackState::Authored:TrackState::Unreadable;
}
// A native registration can finish before both mirrored handle slots are populated.
inline bool CompatibleSlots(const std::array<native_join::native::Handle,4>& slots,const std::array<ActorRow,2>& order){
    for(unsigned i=0;i<2;++i)
        if(!victim_roots::NoActor(slots[i])&&(slots[i].slot!=order[i].slot||slots[i].generation!=order[i].generation))return false;
    return victim_roots::NoActor(slots[2])&&victim_roots::NoActor(slots[3]);
}
inline bool RegisteredPair(const tw_player_paired::detail::Observation& seen,const victim_roots::Action& move,
                           const std::array<ActorRow,2>& order){
    if(!move.instance||!move.generation||seen.state!=tw_player_paired::State::Paired||
       seen.action.live!=move.instance||seen.action.generation!=move.generation||
       seen.rows[2].address||seen.rows[3].address||order[0].body==order[1].body)return false;
    for(unsigned i=0;i<2;++i){
        const auto& row=seen.rows[i];const auto& actor=order[i];
        if(!actor.body||!actor.id||!actor.slot||!actor.generation||!row.address||row.id!=actor.id||
           row.process.live!=actor.body||row.process.slot!=actor.slot||row.process.generation!=actor.generation)return false;
    }
    return true;
}
}
