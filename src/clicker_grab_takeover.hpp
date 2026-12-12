#pragma once
#include <memory>
#include "bystander_pair.hpp"
#include "tw_player_paired.hpp"
#include "infected_archetype.hpp"
#include <mutex>
#include <sstream>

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

namespace grab_selection {
namespace native=native_join::native;
using Observation=tw_player_paired::detail::Observation;

inline const char* Membership(const Observation& rows,const ActorRow& infected,const ActorRow& physical){
    if(rows.state==tw_player_paired::State::Unverified)return "unreadable";
    if(OnlyRegisteredClicker(rows,infected))return "infected alone";
    const auto has=[&](const ActorRow& actor){
        return std::any_of(rows.rows.begin(),rows.rows.end(),[&](const auto& r){
            return r.address&&actor.body&&actor.id&&r.id==actor.id&&r.process.live==actor.body&&
                r.process.slot==actor.slot&&r.process.generation==actor.generation;
        });
    };
    return has(infected)&&has(physical)?"physical and infected registered":"other or incomplete registration";
}
struct Selection {
    Id scope{},action{},stage{},wire{},tick{},move{};
    Target target{};
    unsigned physicalGeneration{},infectedGeneration{};
    const char* membership{"unreadable"};
};
inline std::mutex mutex;
inline std::array<Selection,16> history{};
inline Id count{};

// The stock selector has returned a named target. Sample its registered rows
// once at the takeover, before a later stage can replace the local controller.
inline void Record(Id scope,const Stage& s,Id wire,Id selected,native::Handle local,const ActorRow& infected){
    if(!selected||!StandingVictimPair(s)||!infected_archetype::Clicker(s.target.spawner))return;
    const auto body=native::Resolve(local);
    ActorRow physical{body,0,local.slot,local.generation};
    Selection rec{scope,s.action,s.stage,wire,GetTickCount64(),0,s.target,physical.generation,infected.generation};
    std::uintptr_t definition{},again{};
    Observation seed{};seed.action.live=selected;
    if(body&&native::Read(body+0xc0,physical.id)&&physical.id&&native::Read(selected+0xe90,definition)&&definition&&
       native::Read(definition,rec.move)&&native::Read(selected+0x94,seed.action.generation)&&seed.action.generation){
        const auto rows=[&]{return tw_player_paired::detail::ObserveRows(native::game,infected.body,seed,true);};
        const auto captured=rows();unsigned generation{};
        if(captured==rows()&&native::Seat(0)==local&&native::Resolve(local)==body&&
           native::Resolve({infected.slot,infected.generation,0})==infected.body&&native::Read(selected+0xe90,again)&&again==definition&&
           native::Read(selected+0x94,generation)&&generation==seed.action.generation)
            rec.membership=Membership(captured,infected,physical);
    }
    std::lock_guard lock(mutex);history[count++%history.size()]=rec;
}
inline std::string Json(){
    struct Snapshot {
        decltype(count) total;
        decltype(history) rows;
    };
    auto snapshot=std::make_unique<Snapshot>();
    {
        std::lock_guard lock(mutex);
        snapshot->total=count;
        snapshot->rows=history;
    }
    const auto first=snapshot->total>snapshot->rows.size()?snapshot->total-snapshot->rows.size():0;
    std::ostringstream out;out<<"{\"total\":"<<snapshot->total<<",\"rows\":[";
    for(auto i=first;i<snapshot->total;++i){
        const auto& r=snapshot->rows[i%snapshot->rows.size()];if(i!=first)out<<',';
        out<<"{\"scope\":"<<r.scope<<",\"action\":"<<r.action<<",\"stage\":"<<r.stage<<",\"signedWire\":"<<r.wire
           <<",\"tick\":"<<r.tick<<",\"selectedMove\":"<<r.move<<",\"spawner\":"<<r.target.spawner
           <<",\"occurrence\":"<<r.target.occurrence<<",\"hostId\":"<<r.target.host<<",\"guestId\":"<<r.target.guest
           <<",\"physicalGeneration\":"<<r.physicalGeneration<<",\"infectedGeneration\":"<<r.infectedGeneration
           <<",\"membership\":\""<<r.membership<<"\"}";
    }
    out<<"]}";return out.str();
}
}
}
