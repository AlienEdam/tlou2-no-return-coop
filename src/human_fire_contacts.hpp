#pragma once
#include "human_fire.hpp"
#include "human_state_native.hpp"

namespace standalone::human_fire {
namespace mem=native_join::native;
namespace hs=human_state::native;
using Key=hs::Contact;
struct Record {Ptr node{};Key key{};mem::Handle actor{};};
struct Contacts {
    Ptr component{};Key selected{};
    std::array<Record,2> player{};
    bool complete{},scripted{};
};
inline int SeatAt(const ev::Subject& who,Ptr body){
    if(!body)return 0;
    return body==who.host.body?1:body==who.partner.body?2:3;
}
inline bool EntityTable(Ptr base,Ptr table){
    return (table==base+0x2bd9a70||table==base+0x2bdc410||table==base+0x2bdca10)&&
        hs::Method(table,0,base+0x6b9cd0)&&hs::Method(table,0x10,base+0x6bd8f0)&&
        hs::Method(table,0x18,base+0x6bd930)&&hs::Method(table,0x70,base+0x6b6300);
}
inline bool SameRecord(Ptr base,const Record& record,Ptr expected){
    Ptr table{};Key key{};mem::Handle actor{};std::uint8_t flags{},type{};
    const auto n=record.node;
    return n&&mem::Read(n,table)&&EntityTable(base,table)&&hs::Method(table,0x80,base+0x6ba1d0)&&
        hs::Method(table,0x2a8,base+0x6b6470)&&mem::Read(n+0x75c,flags)&&(flags&0x80)&&
        mem::Read(n+0x760,key)&&key.Valid()&&key.Same(record.key)&&mem::Read(n+0xd0,type)&&(type&2)&&
        mem::Read(n+0xb0,actor)&&actor.slot==record.actor.slot&&actor.generation==record.actor.generation&&
        expected&&mem::Resolve(actor)==expected;
}
inline void Stimuli(Ptr base,Ptr node,Ptr table,Candidate& c){
    int level{};std::uint8_t bits{};
    if(mem::Read(node+12,level)&&level>=0&&level<=4)c.level=level;
    if(mem::Read(node+0x75d,bits))c.forceMiss=(bits>>5)&1;
    std::array<Tick,2> sight{};
    if(hs::Method(table,0x320,base+0x6b80e0)&&mem::Read(node+0x620,sight))
        c.los=int(sight[1]!=Never&&sight[0]>=sight[1]);
    // The registered seen-or-heard query uses type -1 on both leaves. These
    // are stock clock ticks, not wall time and not proof of what caused a shot.
    std::array<Tick,5> heard{};std::array<Tick,2> seen{};
    if(hs::Method(table,0x3a0,base+0x6b66c0)&&hs::Method(table,0x3a8,base+0x6b6540)&&
       mem::Read(node+0x598,heard)&&mem::Read(node+0x5c8,seen)){
        c.heard=(std::max)(Never,*std::max_element(heard.begin(),heard.end()));
        c.seen=(std::max)(Never,*std::max_element(seen.begin(),seen.end()));c.clocks=true;
    }
}
inline bool Walk(Ptr base,const ev::Subject& who,Contacts& c,Decision& d){
    Ptr table{},node{};const auto npc=who.enemy.body;
    if(!mem::Read(npc+0x3038,c.component)||!c.component||!mem::Read(c.component,table)||table!=base+0x2b7bbd0||
       !hs::Method(table,0x90,base+0x6c4c50)||!mem::Read(c.component+0xc8,c.selected)||
       !mem::Read(c.component+0x280,node))return false;
    const auto end=c.component+0x260;
    bool matched=false;
    for(unsigned n=0;node!=end&&n<32;++n){
        std::uint8_t flags{};
        if(!node||!mem::Read(node,table)||!hs::Method(table,0x80,base+0x6ba1d0)||
           !hs::Method(table,0x2a8,base+0x6b6470)||!mem::Read(node+0x75c,flags))return false;
        if(flags&0x80){
            Record r{node};std::uint8_t type{};
            if(!mem::Read(node+0x760,r.key)||!EntityTable(base,table)||!mem::Read(node+0xd0,type))return false;
            const bool selected=c.selected.Valid()&&c.selected.Same(r.key);
            if(selected&&matched)return false;
            if(selected)matched=true;
            if(type&2){
                if(!mem::Read(node+0xb0,r.actor))return false;
                const Ptr body=mem::Resolve(r.actor);
                const auto seat=ev::TargetSeat(who,body,r.actor.generation);
                if(selected){
                    if(!body||!mem::Read(body+0xc0,d.target)||!d.target)return false;
                    d.contactTarget=seat?int(seat):3;
                }
                if(seat){
                    auto& record=c.player[seat-1];
                    auto& candidate=seat==1?d.p1:d.p2;
                    if(record.node||!r.key.Valid()||!SameRecord(base,r,body))return false;
                    record=r;candidate.contact=1;Stimuli(base,node,table,candidate);
                }
            }
        }
        if(!mem::Read(node+0x20,node))return false;
    }
    Ptr component{};Key selected{};
    if(node!=end||!mem::Read(npc+0x3038,component)||component!=c.component||
       !mem::Read(component+0xc8,selected)||!selected.Same(c.selected))return false;
    if(d.p1.contact<0)d.p1.contact=0;
    if(d.p2.contact<0)d.p2.contact=0;
    if(d.contactTarget<0)d.contactTarget=0;
    // No resolved contact can still mean an ID fallback. Do not call the VM
    // or promote a cached user ID to a selected body.
    if(d.contactTarget)d.selected=d.contactTarget;
    return true;
}
inline Contacts Snapshot(Ptr base,const ev::Subject& who,Decision& d){
    Contacts c{};const auto npc=who.enemy.body;
    d.p1={who.host.id,who.host.generation};d.p2={who.partner.id,who.partner.generation};
    Ptr appraiser{};
    if(mem::Read(npc+0x3060,appraiser)&&appraiser&&mem::Read(appraiser+0x30,d.preferred))d.preference=d.Seat(d.preferred);
    c.complete=Walk(base,who,c,d);
    if(!c.complete){
        d.p1={who.host.id,who.host.generation};d.p2={who.partner.id,who.partner.generation};
        d.selected=d.contactTarget=-1;d.target=0;
    }
    std::uint16_t mode{};
    c.scripted=!mem::Read(npc+0x3fd0,mode)||mode!=0;
    if(c.scripted){
        mem::Handle h{};Ptr body{};d.selected=-1;d.target=0;
        if(mode&&mem::Read(npc+0x4040,h)&&(body=mem::Resolve(h))&&mem::Read(body+0xc0,d.target)&&d.target)
            d.selected=SeatAt(who,body);
    }
    return c;
}
inline bool StillSelected(Ptr base,const ev::Subject& who,const Contacts& c){
    Ptr component{},table{};Key key{};std::uint16_t mode{};
    const auto npc=who.enemy.body;
    return c.complete&&!c.scripted&&c.selected.Valid()&&c.selected.Same(c.player[1].key)&&
        mem::Read(npc,table)&&hs::Method(table,0x1480,base+0x4894d0)&&hs::Method(table,0x1490,base+0x489510)&&
        mem::Read(npc+0x3fd0,mode)&&!mode&&mem::Read(npc+0x3038,component)&&component==c.component&&
        mem::Read(component,table)&&table==base+0x2b7bbd0&&hs::Method(table,0x90,base+0x6c4c50)&&
        SameRecord(base,c.player[1],who.partner.body)&&mem::Read(component+0xc8,key)&&key.Same(c.selected);
}
inline void Aimed(const ev::Subject& who,mem::Handle handle,Decision& d){
    const auto body=mem::Resolve(handle);
    d.aimGeneration=handle.generation;
    d.finalSeat=handle.slot||handle.generation?-1:0;
    if(!body||!mem::Read(body+0xc0,d.aimed)||!d.aimed||mem::Resolve(handle)!=body){d.aimed=0;return;}
    d.finalSeat=SeatAt(who,body);
    if(d.finalSeat==1||d.finalSeat==2){
        const auto& player=d.finalSeat==1?who.host:who.partner;
        if(d.aimed!=player.id||handle.generation!=player.generation){d.finalSeat=-1;return;}
        d.canonical=int(handle.slot==player.handle);
    }
}
}
