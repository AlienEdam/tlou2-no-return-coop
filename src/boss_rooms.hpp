#pragma once
#include "infected_archetype.hpp"
#include <array>
#include <span>

namespace standalone::boss_rooms {
using Id=std::uint64_t;
using encounter_start::Sid;
using Kind=infected_archetype::Kind;
constexpr Id Boss=Sid("t2r-bosses"),Assault=Sid("t2r-assault");
constexpr Id Theater=Sid("t2r-theater-fight"),Resort=Sid("t2r-resort-farm-fight");
constexpr Id Rattler=8783156611744500662ULL,Arcade=Sid("t2r-arcade-fight");
constexpr Id Special=Sid("npc-infected-super-stalker-3"),Captain=Sid("npc-super-slaver-1");
constexpr Id Bloater=Sid("npc-rog-arcade-bloater-1");
constexpr Id Reinforcements=Sid("ss-t2r-flo-arcade-bloater-fight-reinforcements");
constexpr std::array<Id,3> Names{7832596307242700966ULL,7832598506265957388ULL,7832599605777585599ULL};
enum class Identity {InfectedName,HumanName,RestrainedName,Constructor,Returned};
enum class Health {Stock,Setup};
enum class Arrivals {None,Repeat,Original};
enum Phase : unsigned {Opening=1,First=2,Second=4,Third=8};
struct Role {
    const char* name;
    Id source; // Zero is an open set of verified authored names, never a script source.
    Identity identity;
    Health health;
    unsigned phases;
    Kind kind{Kind::Unknown};
};
struct Definition {
    Id node,sub;
    unsigned family;
    std::array<Id,2> owners;
    std::span<const Role> roles;
    Arrivals arrivals;
    constexpr const Role* Setup()const{
        for(const auto& r:roles)if(r.health==Health::Setup)return &r;
        return nullptr;
    }
    constexpr const Role* Find(Id source)const{
        for(const auto& r:roles)if(r.source==source)return &r;
        return nullptr;
    }
};
inline constexpr Role theater[]{
    {"super stalker",Special,Identity::InfectedName,Health::Setup,Opening,Kind::SuperStalker},
    {"runner",0x72869bcb2f45e204ULL,Identity::Returned,Health::Stock,First|Second,Kind::Runner},
    {"stalker",0xd77e65ec54cef8baULL,Identity::Returned,Health::Stock,First|Second,Kind::Stalker},
    {"clicker",0xfe1ee49a9990090dULL,Identity::Returned,Health::Stock,First|Second,Kind::Clicker},
    {"opening clicker",Sid("npc-infected-clicker-2"),Identity::InfectedName,Health::Stock,Opening,Kind::Clicker},
    {"opening shambler",Sid("npc-infected-shambler-2"),Identity::InfectedName,Health::Stock,Opening,Kind::Shambler},
    {"opening stalker",Sid("npc-infected-stalker-2"),Identity::InfectedName,Health::Stock,Opening,Kind::Stalker},
    {"infected",0,Identity::InfectedName,Health::Stock,Opening}
};
inline constexpr Role resort[]{
    {"captain",Captain,Identity::HumanName,Health::Setup,Opening},
    {"guard",0,Identity::HumanName,Health::Stock,Opening}
};
inline constexpr Role rattler[]{
    {"clicker",Names[0],Identity::RestrainedName,Health::Stock,Opening,Kind::Clicker},
    {"clicker",Names[1],Identity::RestrainedName,Health::Stock,Opening,Kind::Clicker},
    {"clicker",Names[2],Identity::RestrainedName,Health::Stock,Opening,Kind::Clicker}
};
inline constexpr Role arcade[]{
    {"bloater",Bloater,Identity::Constructor,Health::Setup,Opening,Kind::Bloater},
    {"runner 1",Sid("npc-rog-arcade-runner-reinf-1"),Identity::Returned,Health::Stock,First|Third,Kind::Runner},
    {"runner 2",Sid("npc-rog-arcade-runner-reinf-2"),Identity::Returned,Health::Stock,First|Second,Kind::Runner},
    {"runner 3",Sid("npc-rog-arcade-runner-reinf-3"),Identity::Returned,Health::Stock,Second,Kind::Runner},
    {"clicker",Sid("npc-rog-arcade-clicker-reinf-1"),Identity::Returned,Health::Stock,Second,Kind::Clicker},
    {"shambler",Sid("npc-rog-arcade-shambler-reinf-1"),Identity::Returned,Health::Stock,Third,Kind::Shambler}
};
inline constexpr Definition rooms[]{
    {Boss,Theater,1,{Sid("ss-theater-infected-fight")},theater,Arrivals::Repeat},
    {Boss,Resort,2,{Sid("ss-super-slaver-fight")},resort,Arrivals::None},
    // No overlay owner. Assault retains its separate attempt, place and release gates.
    {Assault,Rattler,1,{},rattler,Arrivals::None},
    {Boss,Arcade,1,{Sid("ss-t2r-flo-arcade-bloater-fight"),Reinforcements},arcade,Arrivals::Original}
};
constexpr const Definition* Find(Id sub){
    for(const auto& room:rooms)if(room.sub==sub)return &room;
    return nullptr;
}
constexpr Id SetupRoute(Id owner){
    for(const auto& room:rooms)if(owner&&room.owners[0]==owner&&room.Setup())return room.sub;
    return 0;
}
constexpr bool Uses(Id sub,Arrivals policy){
    const auto* room=Find(sub);
    return room&&room->arrivals==policy;
}
constexpr const Role* Actor(Id sub,Id id,Id source=0){
    const auto* room=Find(sub);
    if(!room)return nullptr;
    if(source)if(const auto* role=room->Find(source))return role;
    if(id)if(const auto* role=room->Find(id))return role;
    return room->Find(0);
}
constexpr bool HasNames(Id sub,Identity identity){
    const auto* row=Actor(sub,0);
    return row&&row->identity==identity;
}
}
