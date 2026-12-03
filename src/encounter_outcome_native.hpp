#pragma once
#include "encounter_outcome.hpp"
#include "guest_hit_owners.hpp"
#include "tw_player_root_owner.hpp"

namespace standalone::encounter_outcome {
namespace mem=native_join::native;
inline Seat ReadSeat(unsigned seat,mem::Handle h){
    Seat s{};s.handle=h.slot;s.generation=h.generation;
    if(!h.slot||!h.generation||mem::Seat(seat)!=h)return s;
    const auto body=mem::Resolve(h);
    const auto who=guest_combat::Identify(body);
    std::uintptr_t table{},component{},otherHealth{};
    Id look{};float hp{};
    if(!who.id||who.handle!=h||!mem::Read(body,table)||table!=mem::game+tw_player_locator::PlayerVtable||
       !mem::Read(body+0x180,look)||!who.Matches(body)||mem::Seat(seat)!=h)return s;
    s.id=who.id;s.look=look;
    // Retail player predicate 0xb0dde0 tests both health components. A zero
    // primary can only prove death here when its alternate (+0x2010) is absent.
    if(guest_combat::ReadHealth(mem::game,who,body,0,component,hp)&&mem::Read(body+0x2010,otherHealth)&&
       who.Matches(body)&&mem::Seat(seat)==h){
        s.hp=hp;
        if(static_cast<int>(hp)>=1)s.dead=0;
        else if(!otherHealth)s.dead=1;
        else{
            std::uintptr_t otherTable{},again{};int value{};std::array<int,3> maximum{};
            if(mem::Read(otherHealth,otherTable)&&otherTable==mem::game+tw_player_root_owner::HealthTable&&
               mem::Read(otherHealth+0x40,value)&&mem::Read(otherHealth+0x4c,maximum)&&
               mem::Read(body+0x2010,again)&&again==otherHealth&&who.Matches(body)&&mem::Seat(seat)==h){
                const auto cap=std::int64_t(maximum[0])+maximum[1]+maximum[2];
                if(cap>=0&&cap<=INT32_MAX)s.dead=value<=0||cap==0;
            }
        }
    }
    return s;
}
inline Sample Snapshot(Id sequence,Id symbol=0,Id argument=0,Id vmEvent=0){
    Sample s{};s.tick=GetTickCount64();s.liveSequence=sequence;s.symbol=symbol;s.argument=argument;s.vmEvent=vmEvent;
    s.scene=static_cast<unsigned>(mem::CurrentScene());
    s.player=ReadSeat(0,mem::Seat(0));s.partner=ReadSeat(1,mem::Seat(1));
    return s;
}
inline void Observe(Event event,Id seq,Id symbol=0,Id argument=0,Id vmEvent=0){
    const auto token=journal.Active();
    if(token&&event!=Event::Count)journal.Note(token,event,Snapshot(seq,symbol,argument,vmEvent));
}
}
