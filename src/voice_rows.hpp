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
    Id take{};
    if(read(entries+48*(seed%c.takes),take))c.take=take;
    else c.unreadable=true;
    return c;
}
template<class Lookup> Choice Rescue(Id voice,Id listener,unsigned stage,Id seed,Lookup lookup){
    if(!Player(voice)||!Player(listener)||!stage||stage>4)return {};
    const Id companion=stage==1?Grab:stage==3?Desperate:listener==Sid("abby")?HelpAbby:Help;
    auto c=lookup(voice,companion,seed);
    if(c.unreadable||c.voice!=voice||c.event!=companion)return {};
    if(!c.found||!c.takes)c=lookup(voice,stage==1?PlayerGrab:Struggle,seed);
    if(c.voice!=voice||(c.event!=companion&&c.event!=(stage==1?PlayerGrab:Struggle)))return {};
    return c;
}

// Plan in stage order, including skipped stages. Only IDs survive the lookup.
// Local readiness and playback callbacks must never advance the shared choice.
struct TakePlan {
    struct History {
        Id event{};
        std::array<Id,3> recent{};
        Id issued{};
    };
    std::array<History,6> rows{};
    std::array<Choice,4> lines{};
    std::array<Id,4> seeds{};
    Id grab{},listener{};
    History& Row(Id event){
        for(auto& row:rows)if(!row.event||row.event==event){row.event=event;return row;}
        return rows[0]; // Only the six rescue events can enter the plan.
    }
    template<class Lookup> Choice Select(Id voice,Id partner,unsigned stage,Id token,Id salt,Lookup lookup){
        if(!token||!Player(voice)||!Player(partner)||!stage||stage>4)return {};
        if(token!=grab||partner!=listener){
            grab=token;listener=partner;lines={};
            for(unsigned i=1;i<=4;++i){
                const Id seed=(token^(token>>32)^salt)*0x9e3779b97f4a7c15ULL+i;
                auto c=Rescue(voice,partner,i,seed,lookup);
                if(!c)continue;
                auto& row=Row(c.event);
                // Prefer a take outside the last three planned beats, then the
                // least recent available. Never use an unreadable alternative.
                unsigned best{};
                for(unsigned j=0;j<c.takes;++j){
                    const auto pick=j?lookup(voice,c.event,seed+j):c;
                    if(!pick||pick.event!=c.event||pick.voice!=voice||pick.takes!=c.takes){best=0;break;}
                    unsigned rank=0;
                    while(rank<row.recent.size()&&row.recent[rank]!=pick.take)++rank;
                    if((rank&&rank+1>best)||c.takes==1){best=rank+1;lines[i-1]=pick;seeds[i-1]=seed+j;}
                    if(rank==row.recent.size()||c.takes==1)break;
                }
                if(!best){lines[i-1]={};continue;}
                row.recent={lines[i-1].take,row.recent[0],row.recent[1]};
            }
        }
        auto c=lines[stage-1];
        if(!c||(c.takes>1&&Row(c.event).issued==c.take))return {};
        const auto live=Rescue(voice,partner,stage,seeds[stage-1],lookup);
        return live&&live.event==c.event&&live.takes==c.takes&&live.take==c.take?live:Choice{};
    }
};
}
