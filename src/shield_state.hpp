#pragma once
#include "shield_trace.hpp"
#include "tw_player_paired.hpp"
#include "human_state_native.hpp"
#include "retail_pins.hpp"

namespace standalone::shield_trace {
namespace mem=native_join::native;
namespace paired=tw_player_paired;
using Process=paired::detail::Process;
inline bool Method(U table,unsigned slot,U rva){
    return table&&human_state::native::Method(table,slot,mem::game+rva);
}
inline bool Human(U body){
    U table{};
    return body&&mem::Read(body,table)&&(table==mem::game+0x2b9c020||table==mem::game+0x2badd30)&&
        Method(table,0x1760,0x4d22a0)&&Method(table,0xe98,0x4d1cc0)&&Method(table,0x110,0x304790);
}
// A failed resolution of a non-empty handle is inconclusive. Never execute
// either stock resolver (both can mark the process), or refresh a definition.
inline bool ResolveAt(U at,Process& p){
    if(!paired::detail::Resolve(at,p))return false;
    return p.live||(!p.slot&&!p.generation);
}
struct Held {
    Answer state{};U controller{},id{};Process link{},victim{};
    bool operator==(const Held&)const=default;
};
inline Held HolderOnce(U player){
    Held h{};U table{};
    if(!player||!mem::Read(player,table)||table!=mem::game+tw_player_locator::PlayerVtable||
       !mem::Read(player+0x3110,h.controller)||!h.controller||!mem::Read(h.controller,table)||
       table!=mem::game+0x2d1d550||!Method(table,0x68,0xeaa720)||!Method(table,0xa0,0xea9e80)||
       !ResolveAt(h.controller+0x130,h.link))return {};
    if(h.link.live&&!ResolveAt(h.link.live+0x250,h.victim))return {};
    if(!h.victim.live){h.state=No;return h;}
    if(!Human(h.victim.live)||!mem::Read(h.victim.live+0xc0,h.id)||!h.id)return {};
    h.state=Yes;return h;
}
inline Held Holder(U player){
    auto h=HolderOnce(player);
    return h==HolderOnce(player)?h:Held{};
}
struct Status {
    Answer flag{},state{};
    U action{},mask{},ownerAction{},ownerMask{},agent{},data{},controller{},definition{};
    Process current{},target{};
    bool operator==(const Status&)const=default;
};
inline bool Mask(U action,U& name,U& mask,U& definition){
    const auto before=human_state::native::CachedName(action);
    U again{};
    if(!before||!mem::Read(action+0xe90,definition)||!definition||!mem::Read(definition+0x60,mask)||
       !mem::Read(action+0xe90,again)||definition!=again||human_state::native::CachedName(action)!=before)return false;
    name=*before;return true;
}
inline Status NpcOnce(U body,U player){
    Status s{};std::uint8_t bits{},alternate{};U table{},info{};
    if(!Human(body)||!mem::Read(body+0x2aec,bits))return s;
    s.flag=bits&8?Yes:No;
    s.state=s.flag==Yes?Yes:Unknown;
    if(!mem::Read(body+0x1bc8,s.agent)||!s.agent||!mem::Read(s.agent+8,s.data)||!s.data||
       !mem::Read(s.data+0x28,s.controller))return s;
    if(s.controller){
        if(!mem::Read(s.controller,table)||!Method(table,0xe8,0x623810)||!ResolveAt(s.controller+0x18,s.current))return s;
        if(s.current.live){
            if(!Mask(s.current.live,s.action,s.mask,s.definition))return s;
            if(s.mask&((1ULL<<32)|(1ULL<<51)))s.state=Yes;
        }
    }
    if(s.state==Yes)return s;
    // The remaining stock loop inspects seat zero in the ordinary one-player
    // registry. Alternate network lookup and an unknown count stay unknown.
    if(!player||!mem::Read(mem::game+0x4082fbb,alternate)||alternate||
       !mem::Read(mem::game+0x4250bb0,info)||!info||!mem::Read(info,table)||
       table!=mem::game+0x2b35728||!Method(table,0xc8,0x3ab4f0)||
       !mem::Read(player,table)||!Method(table,0xe98,0xec5d60))return s;
    const auto sample=paired::detail::Observe(mem::game,player,true);
    if(sample.state==paired::State::Unverified||sample!=paired::detail::Observe(mem::game,player,true))return s;
    if(!sample.action.live&&(sample.action.slot||sample.action.generation))return s;
    bool self=false;
    for(const auto& row:sample.rows){
        if(!row.process.live&&(row.process.slot||row.process.generation))return s;
        self|=row.process.live==player;
    }
    if(self){
        U def{};
        if(!Mask(sample.action.live,s.ownerAction,s.ownerMask,def))return s;
        if(s.ownerMask&(1ULL<<51)){
            if(!ResolveAt(sample.action.live+0x1118,s.target))return s;
            if(s.target.live==body){s.state=Yes;return s;}
        }
    }
    s.state=No;return s;
}
inline Status Npc(U body,U player){
    const auto s=NpcOnce(body,player);
    return s==NpcOnce(body,player)?s:Status{};
}
inline void Shot(U body,U now,const char* label,unsigned decision){
    if(!enabled.load()||!scope.load()||!verified.load()||!Human(body))return;
    Row r{};r.tick=now;r.flags=decision;
    if(!mem::Read(body+0xc0,r.actor)||!r.actor||!mem::Read(body+0x94,r.generation)||!r.generation){++invalid;return;}
    Put(r,Gun,label);
}
}
