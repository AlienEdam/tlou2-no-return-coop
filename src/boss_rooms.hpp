#pragma once
#include "infected_archetype.hpp"
#include <algorithm>
#include <array>
#include <span>

namespace standalone::boss_rooms {
using Id=std::uint64_t;
using encounter_start::Sid;
using Kind=infected_archetype::Kind;
constexpr Id Boss=Sid("t2r-bosses"),Assault=Sid("t2r-assault");
constexpr Id Theater=Sid("t2r-theater-fight"),Resort=Sid("t2r-resort-farm-fight");
constexpr Id Rattler=8783156611744500662ULL,Arcade=Sid("t2r-arcade-fight");
constexpr Id Court=Sid("t2r-courthouse-carpark"),Rat=Sid("t2r-ratking-fight"),Duo=Sid("t2r-brute-archer-fight");
constexpr Id King=Sid("npc-infected-bloater-king-carpark-1"),Main=Sid("npc-ratking-bloater-1"),
             Carried=Sid("npc-superstalker-3"),Detached=Sid("npc-superstalker-2");
constexpr Id CourtWaves=Sid("ss-bloater-king-infected-waves"),SplitOwner=Sid("ss-t2r-med-ratking-split");
constexpr Id Special=Sid("npc-infected-super-stalker-3"),Captain=Sid("npc-super-slaver-1");
constexpr Id Bloater=Sid("npc-rog-arcade-bloater-1");
constexpr Id Reinforcements=Sid("ss-t2r-flo-arcade-bloater-fight-reinforcements");
// Rattler maps place chained infected by name: "chained-inf-npc-<n>", with a map
// prefix in some. They are the same map actors on both PCs and never come from a wave.
constexpr Id Numbered(Id name,unsigned n){
    Id hash=(name^'-')*1099511628211ULL;
    if(n>=10)hash=(hash^('0'+n/10))*1099511628211ULL;
    return (hash^('0'+n%10))*1099511628211ULL;
}
constexpr auto ChainedNames(){
    std::array<Id,99+2+4*9+20> out{};
    unsigned i=0;
    for(unsigned n=1;n<=99;++n)out[i++]=Numbered(Sid("chained-inf-npc"),n);
    out[i++]=Sid("chained-inf-npc-01");out[i++]=Sid("chained-inf-npc-02");
    for(const auto map:{Sid("hardware-chained-inf-npc"),Sid("capitol-hill-chained-inf-npc"),
                        Sid("farm-fight-chained-inf-npc"),Sid("street-patrol-chained-inf-npc")})
        for(unsigned n=1;n<=9;++n)out[i++]=Numbered(map,n);
    for(unsigned n=1;n<=20;++n)out[i++]=Numbered(Sid("npc-chained-infected"),n);
    std::sort(out.begin(),out.end());
    return out;
}
inline constexpr auto Names=ChainedNames();
static_assert(Numbered(Sid("chained-inf-npc"),4)==7832596307242700966ULL&&Numbered(Sid("chained-inf-npc"),13)==17365435427286474850ULL&&
              Sid("hardware-chained-inf-npc-1")==17865662473773340954ULL);
enum class Identity {InfectedName,HumanName,RestrainedName,Constructor,Returned};
enum class Health {Stock,Setup};
enum class Arrivals {None,Repeat,Original,Host};
enum Phase : unsigned {Opening=1,First=2,Second=4,Third=8,Fourth=16,Fifth=32};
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
    {"chained infected",0,Identity::RestrainedName,Health::Stock,Opening}
};
inline constexpr Role arcade[]{
    {"bloater",Bloater,Identity::Constructor,Health::Setup,Opening,Kind::Bloater},
    {"runner 1",Sid("npc-rog-arcade-runner-reinf-1"),Identity::Returned,Health::Stock,First|Third,Kind::Runner},
    {"runner 2",Sid("npc-rog-arcade-runner-reinf-2"),Identity::Returned,Health::Stock,First|Second,Kind::Runner},
    {"runner 3",Sid("npc-rog-arcade-runner-reinf-3"),Identity::Returned,Health::Stock,Second,Kind::Runner},
    {"clicker",Sid("npc-rog-arcade-clicker-reinf-1"),Identity::Returned,Health::Stock,Second,Kind::Clicker},
    {"shambler",Sid("npc-rog-arcade-shambler-reinf-1"),Identity::Returned,Health::Stock,Third,Kind::Shambler}
};
inline constexpr Role court[]{
    {"King",King,Identity::InfectedName,Health::Setup,Opening,Kind::Bloater},
    {"shambler 1",Sid("npc-infected-shambler-courthouse-carpark-1"),Identity::InfectedName,Health::Stock,Opening,Kind::Shambler},
    {"shambler 2",Sid("npc-infected-shambler-courthouse-carpark-2"),Identity::InfectedName,Health::Stock,Opening,Kind::Shambler},
    {"runner 1",Sid("npc-infected-runner-courthouse-carpark-1"),Identity::Returned,Health::Stock,First|Second,Kind::Runner},
    {"runner 2",Sid("npc-infected-runner-courthouse-carpark-2"),Identity::Returned,Health::Stock,First|Second,Kind::Runner},
    {"runner 3",Sid("npc-infected-runner-courthouse-carpark-3"),Identity::Returned,Health::Stock,Second,Kind::Runner},
    {"runner 4",Sid("npc-infected-runner-courthouse-carpark-4"),Identity::Returned,Health::Stock,Third,Kind::Runner},
    {"stalker 1",Sid("npc-infected-stalker-courthouse-carpark-1"),Identity::Returned,Health::Stock,Third|Fourth|Fifth,Kind::Stalker},
    {"stalker 2",Sid("npc-infected-stalker-courthouse-carpark-2"),Identity::Returned,Health::Stock,Fourth,Kind::Stalker},
    {"clicker 1",Sid("npc-infected-clicker-courthouse-carpark-1"),Identity::Returned,Health::Stock,Fifth,Kind::Clicker}
};
inline constexpr Role rat[]{
    {"Rat King",Main,Identity::InfectedName,Health::Setup,Opening,Kind::Bloater},
    {"carried",Carried,Identity::InfectedName,Health::Stock,Opening,Kind::SuperStalker},
    {"detached",Detached,Identity::InfectedName,Health::Stock,Second,Kind::SuperStalker}
};
inline constexpr Role duo[]{
    {"Archer",Sid("npc-scar-bow-boss-1"),Identity::HumanName,Health::Setup,Opening},
    {"Brute",Sid("npc-scar-brute-boss-1"),Identity::HumanName,Health::Setup,Opening},
    {"club",Sid("npc-scar-1h-club-1"),Identity::HumanName,Health::Stock,Opening},
    {"machete",Sid("npc-scar-revolver-machete-1"),Identity::HumanName,Health::Stock,Opening},
    {"rifle",Sid("npc-scar-rifle-1"),Identity::HumanName,Health::Stock,First},
    {"Molotov",Sid("npc-scar-pistol-molotov-1"),Identity::HumanName,Health::Stock,Second},
    {"revolver",Sid("npc-scar-revolver-1"),Identity::HumanName,Health::Stock,Second}
};
inline constexpr Definition rooms[]{
    {Boss,Theater,1,{Sid("ss-theater-infected-fight")},theater,Arrivals::Repeat},
    {Boss,Resort,2,{Sid("ss-super-slaver-fight")},resort,Arrivals::None},
    // No overlay owner. Assault retains its separate attempt, place and release gates.
    {Assault,Rattler,1,{},rattler,Arrivals::None},
    {Boss,Arcade,1,{Sid("ss-t2r-flo-arcade-bloater-fight"),Reinforcements},arcade,Arrivals::Original},
    {Boss,Court,1,{Sid("ss-bloater-king"),CourtWaves},court,Arrivals::Host},
    {Boss,Rat,1,{Sid("ss-t2r-med-ratking-fight-lower-phase"),SplitOwner},rat,Arrivals::Host},
    {Boss,Duo,2,{Sid("ss-archer-brute-fight")},duo,Arrivals::Host}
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
    if(const auto* room=Find(sub))for(const auto& role:room->roles)if(role.identity==identity)return true;
    return false;
}
}
