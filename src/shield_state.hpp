#pragma once
#include "shield_trace.hpp"
#include "guest_hit_owners.hpp"
#include "tw_player_root_commit.hpp"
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
enum Part : unsigned { Unread,Empty,Live,Vacant,Reused,Retired,Partial,Changed,Invalid,SeatChanged };
inline bool Gone(Part part){return part==Vacant||part==Reused;}
inline Part Inspect(U at,Process& p){
    if(!paired::detail::Resolve(at,p))return Unread;
    if(p.live)return Live;
    if(!p.slot||!p.generation)return p.slot||p.generation?Partial:Empty;
    U body{};unsigned generation{};std::uint8_t flags{};
    if(!mem::Read(p.slot+8,body))return Unread;
    if(!body)return Vacant;
    if(!mem::Read(body+0x94,generation)||!mem::Read(body+12,flags))return Unread;
    return generation!=p.generation?Reused:flags&1?Retired:Changed;
}
struct Held {
    Answer state{};U controller{},id{};Process link{},victim{};
    Part outer{},inner{};unsigned family{};Answer zero{};
    bool operator==(const Held&)const=default;
};
inline Held HolderOnce(U player){
    Held h{};U table{};
    if(!player||!mem::Read(player,table)||table!=mem::game+tw_player_locator::PlayerVtable||
       !mem::Read(player+0x3110,h.controller)||!h.controller||!mem::Read(h.controller,table)||
       table!=mem::game+0x2d1d550||!Method(table,0x68,0xeaa720)||!Method(table,0xa0,0xea9e80))return h;
    h.outer=Inspect(h.controller+0x130,h.link);
    if(h.outer==Live)h.inner=Inspect(h.link.live+0x250,h.victim);
    if(h.outer==Empty||h.inner==Empty)h.state=No;
    if(h.inner!=Live)return h;
    const auto body=h.victim.live;
    h.family=guest_combat::InfectedHealthTarget(mem::game,body)?1:Human(body)?2:0;
    const auto who=guest_combat::Identify(body);
    if(!h.family||!who.id||who.handle.slot!=h.victim.slot||who.handle.generation!=h.victim.generation){
        h.inner=Invalid;return h;
    }
    U component{};float hp{};
    if(guest_combat::ReadHealth(mem::game,who,body,0,component,hp))h.zero=hp==0?Yes:No;
    h.id=who.id;h.state=Yes;return h;
}
inline Held Holder(U player){
    auto h=HolderOnce(player);
    if(h!=HolderOnce(player)){h={};h.outer=Changed;}
    return h;
}
struct Status {
    Answer flag{},state{};
    U action{},mask{},ownerAction{},ownerMask{},agent{},data{},controller{},definition{};
    Process current{},target{};bool maskKnown{};
    bool operator==(const Status&)const=default;
};
inline bool Mask(U action,U& name,U& mask,U& definition){
    const auto before=human_state::native::CachedName(action);
    U again{};
    if(!before||!mem::Read(action+0xe90,definition)||!definition||!mem::Read(definition+0x60,mask)||
       !mem::Read(action+0xe90,again)||definition!=again||human_state::native::CachedName(action)!=before)return false;
    name=*before;return true;
}
template<bool knee=false> inline Status NpcOnce(U body,U player){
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
            s.maskKnown=true;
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
    if constexpr(knee){
        if(!sample.controller)return s;
        Process check{};
        if(!sample.action.live&&Gone(Inspect(sample.controller+0x130,check))&&check==sample.action)s.state=No;
    }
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
template<bool knee=false> inline Status Npc(U body,U player){
    const auto s=NpcOnce<knee>(body,player);
    return s==NpcOnce<knee>(body,player)?s:Status{};
}
inline std::atomic<U> number{};
inline thread_local U ordinaryBody{};
struct Ordinary {
    U previous=ordinaryBody;
    explicit Ordinary(U body){ordinaryBody=body;}
    ~Ordinary(){ordinaryBody=previous;}
};
// Sample only at the actual call. The return record carries no inferred outcome.
struct Call {
    Row r{};
    guest_combat::Actor life{};
    U body{};
    Call(U actor,unsigned setter,const void* input=nullptr,const char* attempt=nullptr,U serial=0):body(actor){
        if(!body||!enabled||!scope)return;
        const auto error=GetLastError();
        if(Human(body)){
            life=guest_combat::Identify(body);
            r.scope=scope;r.actor=life.id;r.generation=life.handle.generation;r.a=++number;r.b=serial;r.c=attempt!=nullptr;
            r.flags=setter|(ordinaryBody==body&&!attempt?16:0);
            if(!attempt){
                ordinaryBody=0;
                const unsigned count=setter<=2||setter==8?8:setter<=4?4:3;
                const auto at=reinterpret_cast<U>(input);
                if(at&&mem::ReadBytes(at+(setter?0:0x30),r.positions.data(),count*sizeof(float)))r.present=count;
                if(!setter||setter==2||setter==6){tw_player_root_commit::Parent parent{};
                    if(at&&mem::Read(setter?actor+0x100:at,parent)&&tw_player_root_commit::Unparented(parent))r.flags|=32;}
            }
            if(life.id&&life.Matches(body)&&scope==r.scope)Put(r,attempt?Gun:Writer,attempt);
            else {++invalid;r.a=0;}
        }
        SetLastError(error);
    }
    void End(unsigned status=1,U serial=0){
        if(!r.a)return;
        const auto error=GetLastError();
        if(life.Matches(body)&&scope==r.scope){r.tick=0;r.flags=status;r.b=serial;r.present=0;Put(r,Returned);}
        else ++invalid;
        SetLastError(error);
    }
};
}
