#pragma once
#include "shield_state.hpp"

namespace standalone::shield_trace {
// Sample continuously. The observer may have neither a stage nor a paired
// action. Only the offline join can decide which local history to retain.
template<class Link> inline void Tick(const Link& link,U version,U frame,U tick){
    if(!enabled.load())return;
    if(!version||!link.hostBoot||!link.joinBoot||!link.run||!link.encounter){scope.store(0);return;}
    scope.store(version);
    Row r{};r.scope=version;r.frame=frame;r.tick=tick;
    r.a=link.hostBoot;r.b=link.joinBoot;r.c=link.run;r.d=link.encounter;r.flags=link.host;
    r.e=link.Fresh(tick);
    Put(r,Room);
    static U lastFrame{},lastScope{};
    if(lastScope==version&&lastFrame&&frame>lastFrame+1)gaps+=frame-lastFrame-1;
    lastFrame=frame;lastScope=version;
    const auto h=mem::Seat(0);const auto actor=mem::Resolve(h);
    Held answer{};
    if(verified.load()&&actor)answer=Holder(actor);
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
    if(!body||!r.actor){++invalid;Put(r,Failure,"missing human draw");return;}
    const auto player=mem::Player(0);
    auto status=verified.load()?Npc(body,player):Status{};
    const auto behavior=human_state::native::Behavior(body);
    U entity{};
    if(!mem::Read(body+0xc0,entity)||entity!=r.actor||mem::Resolve({life.handle,life.generation,0})!=body){
        ++invalid;Put(r,Failure,"human life changed");return;
    }
    if(mem::Player(0)!=player)status.state=Unknown;
    if(!status.state||!behavior||!draw.rig||!draw.body)++invalid;
    r.flags=status.flag|(status.state<<2)|(draw.alive?16u:0u)|(draw.visible?32u:0u)|(behavior?64u:0u);
    r.a=behavior.value_or(0);r.b=status.action;r.c=draw.us;r.d=draw.wireAgeMs<0?UINT64_MAX:U(draw.wireAgeMs);
    r.e=hostGeneration;
    if(draw.body)r.PointAt(0,*draw.body);
    if(draw.rig)r.PointAt(1,*draw.rig);
    if(draw.wire&&hostGeneration)r.PointAt(2,*draw.wire);
    if(draw.hostRoot.haveSubmission){r.PointAt(3,draw.hostRoot.submitted);r.flags|=128;}
    if(draw.hostRoot.haveProposal&&!draw.hostRoot.haveSubmission)r.PointAt(3,draw.hostRoot.proposed);
    if(status.current.live)r.flags|=256;
    if(status.state==No&&!status.current.live)r.flags|=4096;
    if(status.mask&(1ULL<<32))r.flags|=512;
    if(status.mask&(1ULL<<51))r.flags|=1024;
    if(status.target.live==body)r.flags|=2048;
    Put(r,Victim,draw.hostRoot.owner,draw.hostRoot.writer);
}
template<class Call> inline void Movement(const Call& w,U version,bool local){
    if(!enabled.load()||(!local&&w.before==w.after))return;
    const auto& life=w.actor;Row r{};
    r.scope=version;r.frame=w.lastFrame;r.actor=life.host?life.hostId:life.guestId;
    r.peer=life.host?life.guestId:life.hostId;r.generation=life.generation;
    r.a=w.beginUs;r.b=w.endUs;r.c=w.callerRva;r.d=w.firstFrame;r.f=life.spawner;r.g=life.occurrence;
    r.flags=(w.matrix?1u:0u)|(w.replaced?2u:0u)|(w.submittedInWorld?4u:0u)|(local?8u:0u);
    r.PointAt(0,w.before);r.PointAt(1,w.after);
    if(w.stockProposal)r.PointAt(2,*w.stockProposal);
    else if(w.submitted)r.PointAt(2,*w.submitted);
    if(w.submitted)r.PointAt(3,*w.submitted);
    if(local&&w.navigationResult&&!w.stockProposal){r.PointAt(3,*w.navigationResult);r.flags|=16;}
    Put(r,Writer,w.site,w.replaced?w.disposition:w.humanOrigin);
}
inline void StartChecks(U image){
    bool ok=paired::Verify(image);
    for(const auto& p:retail::shield::Pins)if(!pin_match::Matches(image,p))ok=false;
    verified.store(ok);
}
}
