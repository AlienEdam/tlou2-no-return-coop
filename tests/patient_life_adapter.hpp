// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Use the real life seal and write guard with a signed channel and synthetic
// memory. Only the physical reads and channel routing differ from the plugin.
namespace grab_replay_checks::adapter {
using namespace standalone::coop_revive_health;
using U=std::uint64_t;
using Ptr=std::uintptr_t;
namespace coop_revive {
using LocalBody=standalone::coop_revive::LocalBody;
struct Route {
    standalone::coop_revive::Channel* target{};
    auto Inspect(U now)const{return target->Inspect(now);}
};
inline Route channel;
}
struct Handle {U slot{};unsigned generation{};bool operator==(const Handle&)const=default;};
inline Handle live{};
inline bool missing{},closing{};
struct Actor {
    Handle handle{};U id{};
    bool Matches(U who)const{return who==12&&handle==live;}
};
struct SeatState {Actor actor{};U body{},component{};};
struct Publication {SeatState physical{};U binding{};Card place{};};
inline Publication pair{};
inline std::atomic<U> ownerComponent=13;
inline U livePrimary=13,secondary=14;
inline Publication Snapshot(){return pair;}
inline U Physical(){return missing?0:12;}
inline bool Closing(unsigned,bool){return closing;}
inline bool SeatCurrent(const SeatState& seat,bool){return !missing&&seat.actor.Matches(Physical());}
inline Card CurrentCard(){return missing?Card{}:pair.place;}
namespace guest_combat {constexpr U HealthVtable=22;}
namespace mem {
constexpr U game=100;
inline Handle Seat(unsigned){return missing?Handle{}:live;}
inline bool Read(U address,U& value){
    if(address==12+0x610)value=livePrimary;
    else if(address==12+0x2010)value=secondary;
    else if(address==13||address==14)value=game+guest_combat::HealthVtable;
    else return false;
    return true;
}
}
#include "../src/patient_life_native.inl"
inline void Bind(r249_revive_transport_tests::Seat& seat,U at){
    live={seat.physical.entry,seat.physical.generation};
    pair={{{live,seat.physical.id},12,13},seat.See(at).binding,{1,2,3,4,7}};
    coop_revive::channel.target=&seat.channel;
}
}
