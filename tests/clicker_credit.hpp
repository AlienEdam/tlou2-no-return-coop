#pragma once
#include "assault_deaths.hpp"
#include "../src/clicker_outcome.hpp"
#include <type_traits>

namespace r236_tests {
namespace wave=standalone::assault_waves;
namespace outcome=standalone::clicker_outcome;
using Event=r64_assault_tests::ScriptEvent;
using Id=wave::Id;
using Box=encounter_start::Box;

inline void Run(){
    const std::array<Id,2> players{encounter_start::Sid("player"),encounter_start::Sid("player-2")};
    const Id other=encounter_start::Sid("other-npc");
    const Id victim=31386,heldVictim=27976;
    auto read=[](Id at,auto& v){return native_join::native::Read(at,v);};
    Event e(victim,heldVictim);
    Event::Put(e.local,0x38,Box{players[1],0,7,0});
    Event::Put(e.process,0x138,Box{players[0],0,7,0});
    const auto guest=wave::CurrentDeath(e.Address(),read,true);
    Check(guest.victim==victim&&guest.killer==players[1]&&outcome::KillerSeat(guest.killer,players)==1u,
          "current death identifies a guest kill without a wound or a paired animation");
    e.Held(9);
    const auto host=wave::CurrentDeath(e.Address(),read,true);
    Check(host.victim==heldVictim&&host.killer==players[0]&&outcome::KillerSeat(host.killer,players)==0u,
          "active script process identifies host credit, without borrowing the inline killer");
    e.Held(8);
    Check(wave::CurrentDeath(e.Address(),read,true).killer==players[1],"expired process falls back to the inline death");

    Event::Put(e.local,0x38,Box{other,0,7,0});
    Check(wave::CurrentDeath(e.Address(),read,true).killer==other&&!outcome::KillerSeat(other,players),
          "a nonplayer killer remains identifiable without acquiring a player seat");
    Check(!outcome::KillerSeat(0,players)&&!outcome::KillerSeat(players[0],{players[0],0})&&
          !outcome::KillerSeat(players[0],{players[0],players[0]}),"require distinct current player identities");
    Event::Put(e.local,0x128,std::int16_t{1});
    auto death=wave::CurrentDeath(e.Address(),read,true);
    Check(death.victim==victim&&!death.killer,"an absent second argument keeps the original victim event");
    Event::Put(e.local,0x128,std::int16_t{2});
    for(auto box:{Box{players[1],0,2,0},Box{0,0,7,0}}){
        Event::Put(e.local,0x38,box);death=wave::CurrentDeath(e.Address(),read,true);
        Check(death.victim==victim&&!death.killer,"a mistyped or empty killer has no attribution");
    }
    unsigned extendedReads=0;
    auto denyExtended=[&](Id at,auto& v){
        if constexpr(std::is_same_v<std::remove_cvref_t<decltype(v)>,std::array<Box,2>>){
            ++extendedReads;return false;
        }else{
            return read(at,v);
        }
    };
    Check(wave::DeathVictim(e.Address(),denyExtended)==victim&&extendedReads==0,"victim-only readers retain their read footprint");
    death=wave::CurrentDeath(e.Address(),denyExtended,true);
    Check(death.victim==victim&&!death.killer&&extendedReads==1,"unreadable credit cannot drop population bookkeeping");
    Event::Put(e.local,0x38,Box{players[1],0,7,0});
    auto swappedVictim=[&](Id at,auto& v){
        if constexpr(std::is_same_v<std::remove_cvref_t<decltype(v)>,std::array<Box,2>>)
            Event::Put(e.local,0x28,Box{heldVictim,0,7,0});
        return read(at,v);
    };
    death=wave::CurrentDeath(e.Address(),swappedVictim,true);
    Check(death.victim==victim&&!death.killer,"changed subject cannot donate another death's credit");
    unsigned depthReads=0;
    auto changedFrame=[&](Id at,auto& v){
        if(at==e.Address()+0x380&&++depthReads==2)Event::Put(e.fiber,0x380,-1);
        return read(at,v);
    };
    death=wave::CurrentDeath(e.Address(),changedFrame,true);
    Check(!death.victim&&!death.killer,"both identities belong to the same active event frame");

    outcome::History history;
    outcome::Death row{};row.host=13;row.guest=24;row.run=31;row.encounter=8;row.book=3;
    row.victim=victim;row.generation=4;row.at=100;row.orderedAttacker=players[0];row.seat=0;
    row.nativeKiller=guest.killer;row.nativeKillerSeat=outcome::KillerSeat(guest.killer,players);
    history.Put(row);
    const auto first=history.Json();
    Check(first.find("\"orderedAttackerSeat\":0,\"nativeKiller\":"+std::to_string(players[1])+",\"nativeKillerSeat\":1}")!=std::string::npos,
          "death record distinguishes credited player from ordered attacker");
    row.nativeKiller=host.killer;row.nativeKillerSeat=0;row.at++;
    history.Put(row);Check(history.Json()==first,"a duplicate death cannot change credit");
    row.victim=heldVictim;history.Put(row);
    Check(history.Json().find("\"nativeKiller\":"+std::to_string(players[0])+",\"nativeKillerSeat\":0}")!=std::string::npos,
          "host seat zero remains present in status");
    row.victim++;row.nativeKiller=other;row.nativeKillerSeat.reset();history.Put(row);
    Check(history.Json().find("\"nativeKiller\":"+std::to_string(other)+",\"nativeKillerSeat\":null}")!=std::string::npos,
          "raw nonplayer attribution survives serialization");
    row.victim++;row.nativeKiller=0;history.Put(row);
    Check(history.Json().find("\"nativeKiller\":null,\"nativeKillerSeat\":null}")!=std::string::npos,
          "missing native credit stays unknown even with an ordered attacker");
    std::cout<<"PASS r236 clicker death event credit for either player independent of wound and finisher roles\n";
}
}
