#pragma once
#include "encounter_outcome.hpp"

namespace standalone::coop_revive_outcome {
using encounter_outcome::Id;
using encounter_outcome::Seat;
using encounter_start::Sid;
inline constexpr Id PlayerDied=Sid("player-died"), NpcDied=Sid("npc-died");
inline bool EndsEncounter(Id kind){
    return kind==Sid("player-encounter-failed")||kind==Sid("rogue-run-failed")||kind==Sid("rogue-run-abandoned")||
           kind==Sid("defense-buddy-died")||kind==Sid("encounter-complete")||kind==Sid("rogue-encounter-complete")||
           kind==Sid("post-flow-complete");
}
struct Message {
    Id kind{},sender{};
    std::uint32_t generation{};
    Id victim{};
};
enum class Suppress { None, Patient, Partner, Anonymous };

template<class Copy> bool CopyDeath(const Message& m,const Copy& actor){
    if(m.kind==NpcDied)return m.victim&&m.victim==actor.id;
    return m.kind==PlayerDied&&m.sender&&m.generation&&m.sender==actor.handle.slot&&m.generation==actor.handle.generation;
}
// A named NPC death identifies its victim in argument zero. Its sender can be
// the player who killed it. The global player death instead carries a sender
// handle, and some retail publishers have no current entity to put there.
inline Suppress Decide(const Message& m,const Seat& local,const Seat& partner,
                       bool permitted,bool localDown,bool remoteDown){
    if(!permitted||!local.id||!partner.id||local.id==partner.id||local.dead!=0)return Suppress::None;
    if(m.kind==NpcDied){
        if(m.victim==partner.id)return Suppress::Partner;
        if(m.victim==local.id&&localDown)return Suppress::Patient;
        return Suppress::None;
    }
    if(m.kind!=PlayerDied)return Suppress::None;
    if(m.sender&&m.generation){
        if(m.sender==partner.handle&&m.generation==partner.generation)return Suppress::Partner;
        if(m.sender==local.handle&&m.generation==local.generation&&localDown)return Suppress::Patient;
    }else if(!m.sender&&!m.generation&&(localDown||remoteDown)&&partner.dead==0){
        return Suppress::Anonymous;
    }
    return Suppress::None;
}
}
