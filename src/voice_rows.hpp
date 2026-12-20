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
struct Choice {
    Id voice{},event{},take{};
    unsigned takes{};
    bool found{},unreadable{};
    explicit operator bool()const{return voice&&event&&found&&takes&&take;}
};
// The exact-stream branch compares the first identifier of each 48-byte take.
// Do not substitute a different row when an existing row is unreadable.
template<class Read> Choice Pick(Id voice,Id event,Id row,Id seed,Read read){
    Choice c{voice,event,0,0,row!=0};
    Id entries{};
    if(!row)return c;
    if(!read(row+24,c.takes)){c.unreadable=true;return c;}
    if(!c.takes)return c;
    if(c.takes>4096||!read(row+32,entries)||!entries){c.unreadable=true;return c;}
    if(!read(entries+48*(seed%c.takes),c.take)){c.take=0;c.unreadable=true;}
    return c;
}
// Witness and visible controllers share the paired enemy life and victim seat.
inline Id EnemySeed(Id run,Id encounter,Id spawner,unsigned occurrence,bool host){
    Id x=(run<<32)|encounter;
    for(Id field:{spawner,Id(occurrence)*2+host})x=(x^field)*1099511628211ULL;
    return x?x:1;
}
// Help can recur at 2 and 4. The fallback struggle can also occur at 3.
inline Id TakeSeed(Id seed,Id event,unsigned stage){
    Id x=seed^event;
    x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
    x=(x^(x>>27))*0x94d049bb133111ebULL;
    const auto offset=event==Struggle?stage-2:stage==4?1u:0u;
    return ((x^(x>>31))>>1)+offset;
}
inline constexpr Id FemaleSave=Sid("vox-event-player-rescue-buddy-fem-spj"),MaleSave=Sid("vox-event-player-rescue-buddy-mal-spj"),
    GenericSave=Sid("vox-event-player-rescue-buddy-gen-spj");
template<class Lookup> Choice HelperLine(Id voice,Id listener,Id press,Lookup lookup){
    if(!press||!Player(voice)||!Player(listener))return {};
    const bool female=listener==Sid("ellie")||listener==Sid("abby")||listener==Sid("dina")||
        listener==Sid("yara")||listener==Sid("mel")||listener==Sid("marlene");
    const Id event=female?FemaleSave:MaleSave;
    return lookup(voice,event,TakeSeed(press,event,5));
}
template<class Lookup> Choice Rescue(Id voice,Id listener,unsigned stage,Id seed,Lookup lookup){
    if(!seed||!Player(voice)||!Player(listener)||!stage||stage>4)return {};
    const Id companion=stage==1?Grab:stage==3?Desperate:listener==Sid("abby")?HelpAbby:Help;
    auto pick=[&](Id event){return lookup(voice,event,TakeSeed(seed,event,stage));};
    auto c=pick(companion);
    if(c.unreadable||c.voice!=voice||c.event!=companion)return {};
    if(!c.found||!c.takes)c=pick(stage==1?PlayerGrab:Struggle);
    if(c.voice!=voice||(c.event!=companion&&c.event!=(stage==1?PlayerGrab:Struggle)))return {};
    return c;
}
}
