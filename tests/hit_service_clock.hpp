#pragma once
#include <iostream>
#include <memory>
#include <stdexcept>
#include "../src/host_hits.hpp"
#include "../src/host_wounds.hpp"

namespace hit_service_clock_tests {
namespace h=standalone::hits;
namespace wounds=standalone::host_wounds;

inline constexpr h::Scope Room{8331374251476105048ULL,5840533558739599560ULL,1,1};
inline constexpr h::Target Runner{8410816843716098218ULL,4,8419388689906294947ULL,8419388689906294947ULL};
inline constexpr std::uint64_t Knife=0xc7774a1b137f27cdULL;
inline constexpr h::Time GuestStart=66177359,HostStart=710000,Gap=1016;
inline void Require(bool value,const char* why){if(!value)throw std::runtime_error(why);}

// The same driver is also compiled privately against the published r121 and r128
// headers. Their game-thread entry passed the timestamp sampled at frame start.
template<class Channel,class Apply>
void Gameplay(Channel& receiver,h::Time frameStart,h::Time serviceAt,Apply&& apply){
    const auto uptime=[&]{return serviceAt;};
    if constexpr(requires{receiver.DrainCurrent(uptime,apply);})receiver.DrainCurrent(uptime,apply);
    else receiver.Drain(frameStart,apply);
}
template<class Cause>
Cause KnifeCause(bool raw){
    if constexpr(requires{Cause::SwitchbladeFinishHealth;})if(raw)return Cause::SwitchbladeFinishHealth;
    return Cause::MeasuredMelee;
}

struct Game {
    h::HostResolver resolver;
    h::Stamp victim{19,22,71,72};
    float hp=34.f;
    unsigned writes{},checks{};
    bool available=true;
    h::Observation Inspect(const h::Event&,const h::Progress&){
        if(!available)return {};
        return {h::Health::Alive,victim,0,hp,0,writes};
    }
    bool Issue(const h::Event& e,const h::Observation&,unsigned amount){
        Require(e.target==Runner&&e.scope==Room,"hit must resolve the scoped runner");
        hp=(std::max)(0.f,hp-amount);++writes;return true;
    }
    bool Confirm(const h::Event&,const h::Observation&){return false;}
    wounds::Reading Read(const h::Event& e,h::Stamp,bool=false){
        return {available?wounds::State::Alive:wounds::State::Unavailable,victim,hp,e.health.after==0,false};
    }
    bool Lower(const h::Event& hit,const wounds::Reading&){hp=hit.health.after;++writes;return true;}
    h::Result Apply(const h::Event& hit,h::Progress& progress){
        ++checks;
        return hit.hostContact?wounds::Settle(hit,progress,*this):resolver.Step(hit,progress,*this);
    }
};
struct Replay {
    unsigned queued{},checks{},writes{},applied{},acknowledged{},ownerExpired{},receiverExpired{};
    float hp{};
    std::string receiverRows;
};

inline Replay Pair(bool hostOrigin,bool raw,bool crossed,bool holdFirst=false){
    const auto origin=hostOrigin?h::Origin::Host:h::Origin::Guest;
    auto sender=std::make_unique<h::Channel>(origin),receiver=std::make_unique<h::Channel>(origin);
    encounter_join::Digest key{};key[0]=129;sender->Pair(key);receiver->Pair(key);
    Game game;
    for(h::Time elapsed=0;elapsed<=7160;elapsed+=8){
        const auto sent=GuestStart+elapsed,received=HostStart+elapsed;
        sender->Link(Room,hostOrigin,sent);receiver->Link(Room,!hostOrigin,received);
        if(elapsed==0||elapsed==Gap){
            const auto change=elapsed?h::HealthChange{10.f,0.f}:h::HealthChange{22.f,10.f};
            if(hostOrigin)sender->QueueHostWound(Room,Runner,h::Cause::MeasuredMelee,change,{Knife,elapsed?15000.f:12.f},sent);
            else sender->QueueMeasured(Room,Runner,KnifeCause<h::Cause>(raw&&elapsed),change,sent);
        }
        // Start the first delivery 32 ms after the guest's observation.
        if(elapsed>=32)sender->Flush(sent,[&](h::Bytes wire){receiver->Receive(wire,received);receiver->Receive(wire,received);});
        game.available=!holdFirst||elapsed>=Gap+64;
        auto apply=[&](const h::Event& hit,h::Progress& p){return game.Apply(hit,p);};
        Gameplay(*receiver,crossed?received-1:received,received+1,apply);
        receiver->Flush(received+1,[&](h::Bytes wire){sender->Receive(wire,sent+1);});
    }
    return {static_cast<unsigned>(sender->queued.load()),game.checks,game.writes,static_cast<unsigned>(receiver->applied.load()),
            static_cast<unsigned>(sender->acknowledged.load()),static_cast<unsigned>(sender->expired.load()),
            static_cast<unsigned>(receiver->expired.load()),game.hp,receiver->ReceiptsJson(h::Cause::MeasuredMelee)};
}

inline std::uint64_t CrossedSource(h::Time elapsed){
    auto sender=std::make_unique<h::Channel>();
    encounter_join::Digest key{};key[0]=129;sender->Pair(key);
    sender->Link(Room,false,GuestStart+elapsed);
    return sender->QueueMeasured(Room,Runner,h::Cause::MeasuredMelee,{22.f,10.f},GuestStart);
}

inline void Defences(){
    auto sender=std::make_unique<h::Channel>(),receiver=std::make_unique<h::Channel>();
    encounter_join::Digest key{};key[0]=129;sender->Pair(key);receiver->Pair(key);
    sender->Link(Room,false,GuestStart);receiver->Link(Room,true,HostStart);
    Require(sender->QueueMeasured(Room,Runner,h::Cause::MeasuredMelee,{22.f,10.f},GuestStart)!=0,"positive control queued");
    std::vector<std::uint8_t> packet;
    sender->Flush(GuestStart,[&](h::Bytes wire){packet.assign(wire.begin(),wire.end());});
    receiver->Receive(packet,HostStart);
    unsigned calls{};
    const auto apply=[&](const h::Event&,h::Progress&){++calls;return h::Result::Applied;};
    receiver->Link(Room,true,HostStart+10,false);
    Gameplay(*receiver,HostStart,HostStart+11,apply);
    receiver->Link(Room,true,HostStart+12);
    Gameplay(*receiver,HostStart+12,HostStart+513,apply);
    receiver->Link(Room,true,HostStart+3000);
    Gameplay(*receiver,HostStart+10,HostStart+3000,apply);
    receiver->Flush(HostStart+3000,[](h::Bytes){});
    Require(!calls&&receiver->expired==1,"disconnected, stale link and genuinely late hit stay closed");
    auto next=Room;++next.encounter;
    receiver->Link(next,true,HostStart+3001);receiver->Receive(packet,HostStart+3001);
    Gameplay(*receiver,HostStart+3000,HostStart+3002,apply);
    Require(!calls,"an earlier encounter cannot spend a hit in the new one");
    Require(!CrossedSource(h::LifeMs),"a network refresh cannot make an old native hit new");
}
inline void Run(){
    const auto ordinary=Pair(false,false,false),crossed=Pair(false,false,true),raw=Pair(false,true,true,true),reverse=Pair(true,false,true);
    Require(CrossedSource(16)!=0,"a refresh during the guest weapon callback preserves the original contact");
    for(const auto* r:{&ordinary,&crossed,&raw,&reverse})
        Require(r->queued==2&&r->applied==2&&r->acknowledged==2&&!r->ownerExpired&&!r->receiverExpired,"both scoped hits confirmed");
    Require(ordinary.hp==12&&crossed.hp==12&&crossed.writes==2,"original measured amounts applied after a newer receiver refresh");
    Require(raw.hp==0&&raw.writes==2&&reverse.hp==10&&reverse.writes==1,"raw knife and reverse host wound keep their separate death rules");
    Require(crossed.receiverRows.find("\"senderAgeMs\":32,\"checks\":1,\"firstCheckTick\":710033")!=std::string::npos,
            "receiver recorded the first delivery and gameplay check on its own clock");
    Require(raw.receiverRows.find("\"waitedForSerial\":1,\"issueAttempted\":true")!=std::string::npos,
            "receipt identifies the earlier same-enemy wound while it was pending");
    Defences();
    std::cout<<"PASS r129 receiver clock after a network refresh, both hit directions, native event age and timing receipts\n";
}
}
