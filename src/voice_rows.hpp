#pragma once
#include "lib/method6/enemy/runner_combat.hpp"

namespace standalone::voice_rows {
using Id=std::uint64_t;
using nr_runner::Sid;
inline constexpr Id Grab=Sid("vox-event-friendly-grabbed"),Help=Sid("vox-event-friendly-grabbed-need-help"),
    HelpAbby=Sid("vox-event-friendly-grabbed-need-help-abby"),Desperate=Sid("vox-event-friendly-grabbed-desperate"),
    PlayerGrab=Sid("vox-event-player-meatshield-grabbed-spj"),Struggle=Sid("vox-event-player-meatshield-struggle-spj");
inline constexpr Id Players[]{Sid("ellie"),Sid("abby"),Sid("dina"),Sid("joel"),Sid("lev"),Sid("tommy"),
    Sid("yara"),Sid("jesse"),Sid("manny"),Sid("mel"),Sid("marlene"),Sid("bill")};
inline bool Player(Id voice){
    for(auto id:Players)if(voice==id)return true;
    return false;
}
inline bool Effort(Id event){
    constexpr Id efforts[]{Sid("vox-eff-gen-infected-struggle-start"),Sid("vox-eff-gen-infected-struggle"),
        Sid("vox-eff-gen-infected-struggle-escape"),Sid("vox-eff-gen-infected-shambler-struggle-start"),
        Sid("vox-eff-gen-infected-shambler-struggle"),Sid("vox-eff-gen-infected-shambler-struggle-escape"),
        Sid("vox-eff-gen-infected-shambler-struggle-burst"),Sid("vox-eff-gen-infected-shambler-struggle-gasmask")};
    for(auto id:efforts)if(event==id)return true;
    return false;
}
inline bool Infected(Id voice){
    constexpr Id banks[]{
        Sid("inf-runner-male-a"),Sid("inf-runner-male-b"),Sid("inf-runner-male-c"),Sid("inf-runner-male-d"),
        Sid("inf-runner-female-a"),Sid("inf-runner-female-b"),Sid("inf-runner-female-c"),Sid("inf-runner-female-d"),
        Sid("inf-stalker-male-a"),Sid("inf-stalker-male-b"),Sid("inf-stalker-male-c"),Sid("inf-stalker-male-d"),
        Sid("inf-stalker-female-a"),Sid("inf-stalker-female-b"),Sid("inf-stalker-female-c"),Sid("inf-stalker-female-d")};
    for(auto id:banks)if(voice==id)return true;
    return false;
}
struct Choice {
    Id voice{},event{},take{};
    unsigned takes{};
    bool found{};
    explicit operator bool()const{return voice&&event&&found&&takes&&take;}
};
// The exact-stream branch compares the first identifier of each 48-byte take.
// Do not substitute a different row when an existing row is unreadable.
template<class Read> Choice Pick(Id voice,Id event,Id row,Id seed,Read read){
    Choice c{voice,event,0,0,row!=0};
    Id entries{};
    if(!row||!read(row+24,c.takes)||!c.takes||c.takes>4096||!read(row+32,entries)||!entries)return c;
    Id take{};
    if(read(entries+48*(seed%c.takes),take))c.take=take;
    return c;
}
template<class Lookup> Choice Rescue(Id voice,Id listener,unsigned stage,Id seed,Lookup lookup){
    if(!Player(voice)||!Player(listener)||!stage||stage>4)return {};
    const Id companion=stage==1?Grab:stage==3?Desperate:listener==Sid("abby")?HelpAbby:Help;
    auto c=lookup(voice,companion,seed);
    if(!c.found||!c.takes)c=lookup(voice,stage==1?PlayerGrab:Struggle,seed);
    if(c.voice!=voice||(c.event!=companion&&c.event!=(stage==1?PlayerGrab:Struggle)))return {};
    return c;
}
}
