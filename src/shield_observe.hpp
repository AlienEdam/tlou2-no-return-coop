#pragma once
#include "shield_state.hpp"
#include "native_melee_action.hpp"

namespace standalone::shield_trace {
// Store only generations, IDs and the stock lineage step, never native addresses.
inline void Controller(Row& r,U player){
    const auto read=[&]{return paired::detail::Observe(mem::game,player,true);};
    const auto a=read();const auto action=a.action.live;
    victim_roots::Lineage phase{};
    const auto name=action?human_state::native::CachedName(action):std::nullopt;
    const bool known=action&&mem::Read(action+0xd18,phase)&&phase.Valid();
    victim_roots::Lineage check{};
    if(!a.controller||(!action&&a.state==paired::State::Unverified)||a!=read()||(!action&&(a.action.slot||a.action.generation))||
       (action&&human_state::native::CachedName(action)!=name)||
       (known&&(!mem::Read(action+0xd18,check)||check!=phase)))return;
    r.d=name.value_or(0);r.e=a.action.generation;r.f=known?phase.id:0;
    r.g=action?2:1;
    if(a.state==paired::State::Unverified)r.g|=8;
    if(known){r.e|=U(phase.step)<<32;r.g|=4|(U(phase.context)<<32);}
    U ids[4]{};unsigned gens[4]{};
    for(unsigned i=0;i<4;++i){
        const auto& role=a.rows[i];
        if(!role.process.live&&(role.process.slot||role.process.generation))r.g|=8;
        if(role.process.live&&role.id){ids[i]=role.id;gens[i]=role.process.generation;}
        if(role.process.live==player)r.g|=16u<<i;
    }
    auto dst=reinterpret_cast<char*>(&r.positions);
    std::memcpy(dst,ids,sizeof ids);std::memcpy(dst+sizeof ids,gens,sizeof gens);
}
inline std::atomic<U> watched{};
template<class Link> inline void Tick(const Link& link,U version,U frame,U tick){
    if(!enabled.load())return;
    struct Guard { DWORD saved=GetLastError();~Guard(){SetLastError(saved);} } guard;
    if(!version||!link.hostBoot||!link.joinBoot||!link.run||!link.encounter){scope.store(0);return;}
    scope.store(version);
    Row r{};r.scope=version;r.frame=frame;r.tick=tick;
    r.a=link.hostBoot;r.b=link.joinBoot;r.c=link.run;r.d=link.encounter;r.flags=link.host;
    r.e=link.Fresh(tick);r.f=dropped+overflow;r.g=invalid;r.peer=gaps;
    Put(r,Room);
    if(!r.e){scope=0;return;}
    static U lastFrame{},lastScope{};
    if(lastScope==version&&lastFrame&&frame>lastFrame+1)gaps+=frame-lastFrame-1;
    lastFrame=frame;lastScope=version;
    const auto h=mem::Seat(0);const auto actor=mem::Resolve(h);
    auto answer=actor?Holder(actor):Held{};
    r={};
    if(actor)Controller(r,actor);
    if(!actor||mem::Resolve(h)!=actor||mem::Seat(0)!=h||published.load()!=version){
        answer={};answer.outer=SeatChanged;r={};
    }
    watched=answer.id;
    r.frame=frame;r.tick=tick;r.scope=version;r.actor=answer.id;r.generation=answer.victim.generation;
    r.a=h.generation;r.b=answer.link.generation;r.flags=answer.state|(answer.family<<2);
    r.c=0x10000u|answer.outer|(answer.inner<<4)|(answer.zero<<8);
    if(!answer.state)++invalid;
    Put(r,Physical);
}
template<class Draw> inline void Enemy(const Draw& draw,U version,U body,U now,unsigned hostGeneration,bool human=true){
    if(!enabled.load())return;
    struct Restore { DWORD saved=GetLastError();~Restore(){SetLastError(saved);} } restore;
    const auto& life=draw.actor;
    Row r{};r.scope=version;r.tick=now;r.actor=life.host?life.hostId:life.guestId;
    r.peer=life.host?life.guestId:life.hostId;r.generation=life.generation;r.frame=draw.frame;
    r.f=life.spawner;r.g=life.occurrence;
    if(!body||!r.actor){++invalid;return;}
    if(!human&&((watched.load()!=r.actor&&(marked!=r.actor||markedUntil<now))||scope!=version||!guest_combat::InfectedHealthTarget(mem::game,body)))return;
    const auto player=human?mem::Player(0):0;
    auto status=human?Npc(body,player):Status{};
    const auto behavior=human?human_state::native::Behavior(body):std::nullopt;
    U entity{};
    if(!mem::Read(body+0xc0,entity)||entity!=r.actor||mem::Resolve({life.handle,life.generation,0})!=body){
        ++invalid;return;
    }
    if(human&&mem::Player(0)!=player)status.state=Unknown;
    if((human&&(!status.state||!behavior))||!draw.rig||!draw.body)++invalid;
    r.flags=(human?0u:4096u)|status.flag|(status.state<<2)|(draw.alive?16u:0u)|(draw.visible?32u:0u)|(behavior?64u:0u);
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
