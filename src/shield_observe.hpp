#pragma once
#include "shield_state.hpp"

namespace standalone::shield_trace {
template<class Link> inline void Tick(const Link& link,U version,U frame,U tick){
    if(!enabled.load())return;
    if(!version||!link.hostBoot||!link.joinBoot||!link.run||!link.encounter){scope.store(0);return;}
    scope.store(version);
    Row r{};r.scope=version;r.frame=frame;r.tick=tick;
    r.a=link.hostBoot;r.b=link.joinBoot;r.c=link.run;r.d=link.encounter;r.flags=link.host;
    r.e=link.Fresh(tick);r.f=dropped;r.g=invalid;r.peer=gaps;
    Put(r,Room);
    if(!r.e){scope=0;return;}
    static U lastFrame{},lastScope{};
    if(lastScope==version&&lastFrame&&frame>lastFrame+1)gaps+=frame-lastFrame-1;
    lastFrame=frame;lastScope=version;
    const auto h=mem::Seat(0);const auto actor=mem::Resolve(h);
    auto answer=actor?Holder(actor):Held{};
    if(!actor||mem::Resolve(h)!=actor||mem::Seat(0)!=h)answer={};
    r={};r.frame=frame;r.tick=tick;r.scope=version;r.actor=answer.id;r.generation=answer.victim.generation;
    r.a=h.generation;r.b=answer.link.generation;r.flags=answer.state;
    if(!answer.state)++invalid;
    Put(r,Physical);
}
template<class Draw> inline void Enemy(const Draw& draw,U version,U body,U now,unsigned hostGeneration){
    if(!enabled.load())return;
    const auto& life=draw.actor;
    Row r{};r.scope=version;r.tick=now;r.actor=life.host?life.hostId:life.guestId;
    r.peer=life.host?life.guestId:life.hostId;r.generation=life.generation;r.frame=draw.frame;
    r.f=life.spawner;r.g=life.occurrence;
    if(!body||!r.actor){++invalid;return;}
    const auto player=mem::Player(0);
    auto status=Npc(body,player);
    const auto behavior=human_state::native::Behavior(body);
    U entity{};
    if(!mem::Read(body+0xc0,entity)||entity!=r.actor||mem::Resolve({life.handle,life.generation,0})!=body){
        ++invalid;return;
    }
    if(mem::Player(0)!=player)status.state=Unknown;
    if(!status.state||!behavior||!draw.rig||!draw.body)++invalid;
    r.flags=status.flag|(status.state<<2)|(draw.alive?16u:0u)|(draw.visible?32u:0u)|(behavior?64u:0u);
    r.a=behavior.value_or(0);r.b=status.action;r.c=draw.us;r.d=draw.wireAgeMs<0?UINT64_MAX:U(draw.wireAgeMs);
    r.e=hostGeneration;
    if(draw.body)r.PointAt(0,*draw.body);
    if(draw.rig)r.PointAt(1,*draw.rig);
    if(draw.wire&&hostGeneration)r.PointAt(2,*draw.wire);
    if(status.maskKnown)r.flags|=128u|unsigned((status.mask>>32&1)<<9)|unsigned((status.mask>>51&1)<<10);
    if(status.current.live)r.flags|=256;
    if(status.target.live==body)r.flags|=2048;
    Put(r,Victim);
}
inline void StartChecks(U image){
    bool ok=image&&paired::Slots(image,image);
    for(const auto& p:paired::Pins)ok=ok&&pin_match::Strict(image+p.rva,p.length,p.fingerprint);
    for(const auto& p:retail::shield::Pins)ok=ok&&pin_match::Strict(image+p.rva,p.size,p.expected);
    verified.store(ok);
}
}
