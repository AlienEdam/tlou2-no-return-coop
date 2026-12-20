#pragma once
#include "rescue_turn.hpp"
#include "ordinary_frame.hpp"
#include "lib/join-run/native_memory.hpp"

// The guest normally sends offers without executing the host's fit. Keep the
// two histories independent, including when several searches use one offer.
namespace standalone::rescue_reference {
using W=std::uint64_t;
using Value=std::optional<W>;
namespace mem=native_join::native;
using Bound=std::optional<rescue_turn::Frame>;
inline Bound FrameAt(W address){
    rescue_turn::Frame f{};
    if(address&&mem::Read(address,f)&&f.tags==0x7fcccccc7fccccccULL)return f;
    return {};
}
struct Row;
struct Seed {
    W scope{},run{},encounter{},press{},token{},episode{},spawner{},occurrence{},hostId{},guestId{};
    bool host{},wall{},signedPath{};
    std::array<W,3> ids{};
    std::array<mem::Handle,3> handles{};
    void (*sample)(Row&){};
    bool victimHost{};
    unsigned Physical()const{return host==victimHost?1u:0u;}
    const char* Role(W id)const{
        if(!id)return "none";
        if(id==ids[2])return host?"host enemy":"guest enemy";
        if(id==ids[Physical()])return "player";
        if(id==ids[1-Physical()])return "partner copy";
        return "other";
    }
};
struct Action {
    W controller{},slot{},generation{},instance{},definition{},move{},type{};
    Value resident,roles,registered;
    const char* state{"unreadable"};
    bool operator==(const Action&)const=default;
};
struct Lookup {
    Value argument,resolved,id,generation,instance,definition,result;
    bool reached{};
};
struct Row {
    Seed seed{};
    W ticket{},move{},frame{},tick{},pc{},line{},offerUsed{};
    bool worker{},ownerFallback{},matchedRoot{};
    Value event,nativeEvent,returnedEvent,mode,type,required,comparison,reference;
    Value offer,offerMatches,ownerEvent,fresh,families,lease,wire,roles,victim,returning,leaseMatches;
    std::array<W,3> bodies{};
    std::array<Action,3> actions{};
    Value bound,nativeGrab,shared;
    Lookup first,second;
    Value player,playerId,playerGeneration,ap,cacheInput,cacheReturn;
    bool apReached{},cacheReached{};
    Bound ownerFrame,apFrame,cacheFrame;
    void Sample(unsigned step){
        if(!seed.sample)return;
        pc=step;tick=GetTickCount64();frame=ordinary_transition::Frame();
        seed.sample(*this);
    }
};
inline void Write(std::ostream& out,const Row& r){
    const auto& k=r.seed;
    out<<"{\"host\":"<<k.host<<",\"scope\":"<<k.scope<<",\"run\":"<<k.run<<",\"encounter\":"<<k.encounter
       <<",\"spawner\":"<<k.spawner<<",\"occurrence\":"<<k.occurrence<<",\"hostEnemy\":"<<k.hostId
       <<",\"guestEnemy\":"<<k.guestId<<",\"grab\":"<<k.token<<",\"episode\":"<<k.episode
       <<",\"victimHost\":"<<k.victimHost<<",\"wall\":"<<k.wall<<",\"press\":"<<k.press<<",\"ticket\":"<<r.ticket<<",\"move\":"<<r.move
       <<",\"worker\":"<<r.worker<<",\"frame\":"<<r.frame<<",\"tick\":"<<r.tick<<",\"sampleStep\":"<<r.pc
       <<",\"signedPath\":"<<k.signedPath;
    const auto field=[&](const char* key,Value v){
        out<<",\""<<key<<"\":";if(v)out<<*v;else out<<"null";
    };
    field("offer",r.offer);field("matchingHold",r.offerMatches);field("fresh",r.fresh);
    field("ownerEvent",r.ownerEvent);field("families",r.families);field("leaseAction",r.lease);
    field("leaseWire",r.wire);field("leaseRoles",r.roles);field("leaseVictim",r.victim);
    field("returning",r.returning);field("leaseMatches",r.leaseMatches);
    field("castBound",r.bound);field("nativeGrab",r.nativeGrab);field("sharedAllocation",r.shared);
    out<<",\"actors\":[";
    for(unsigned i=0;i<3;++i){
        const auto& a=r.actions[i];if(i)out<<',';
        out<<"{\"role\":\""<<k.Role(k.ids[i])<<"\",\"id\":"<<k.ids[i]<<",\"body\":"<<r.bodies[i]
           <<",\"generation\":"<<k.handles[i].generation<<",\"state\":\""<<a.state
           <<"\",\"controller\":"<<a.controller<<",\"slot\":"<<a.slot<<",\"actionGeneration\":"<<a.generation
           <<",\"action\":"<<a.instance<<",\"definition\":"<<a.definition<<",\"move\":"<<a.move<<",\"type\":"<<a.type;
        field("resident",a.resident);field("grabRoles",a.roles);field("registeredPair",a.registered);out<<'}';
    }
    out<<"],\"victimFrame\":";rescue_turn::Write(out,r.ownerFrame);
    if(r.ticket){
        out<<",\"rootMatched\":"<<r.matchedRoot<<",\"line\":"<<r.line<<",\"offerAtBind\":"<<r.offerUsed
           <<",\"ownerFallback\":"<<r.ownerFallback;
        field("event",r.event);field("stockEvent",r.nativeEvent);field("eventReturned",r.returnedEvent);
        field("mode",r.mode);
        const auto call=[&](const char* name,const Lookup& l){
            out<<",\""<<name<<"\":{\"reached\":"<<l.reached;
            field("argument",l.argument);out<<",\"argumentRole\":\""<<k.Role(l.argument.value_or(0))<<'"';
            field("resolved",l.resolved);field("id",l.id);field("generation",l.generation);
            out<<",\"resolvedRole\":\""<<k.Role(l.id.value_or(0))<<'"';
            field("action",l.instance);field("definition",l.definition);field("returned",l.result);out<<'}';
        };
        call("step401",r.first);call("step406",r.second);
        field("attackType",r.type);field("requiredType",r.required);field("comparison412",r.comparison);
        out<<",\"reached416\":"<<r.apReached<<",\"contextRole\":\""<<k.Role(r.playerId.value_or(0))<<'"';
        field("contextPlayer",r.player);field("contextId",r.playerId);field("contextGeneration",r.playerGeneration);
        field("playerApRef",r.ap);out<<",\"apFrame\":";rescue_turn::Write(out,r.apFrame);
        out<<",\"reached421\":"<<r.cacheReached;field("cacheInput",r.cacheInput);field("cacheReturn",r.cacheReturn);
        out<<",\"cacheFrame\":";rescue_turn::Write(out,r.cacheFrame);field("referenceResult",r.reference);
    }
    out<<'}';
}
inline rescue_turn::Ring<Row,128> searches;
inline rescue_turn::Ring<Row,512> offers;
inline void Json(std::ostream& s){
    s<<"{\"searches\":";searches.Json(s);s<<",\"guestOffers\":";offers.Json(s);s<<'}';
}
}
