// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "victim_camera_status.hpp"
#include "paired_kill_trace.hpp"
#include "coop_death_camera.hpp"

namespace standalone::victim_camera {
namespace mem=native_join::native;
inline Pair (*details)(Id,bool){};
#include "victim_camera_pins.inl"
inline bool layout{};
struct ErrorScope {
    DWORD saved=GetLastError();
    ~ErrorScope(){SetLastError(saved);}
};
inline Id Rva(Id address){
    return mem::game&&address>mem::game&&address-mem::game<0x4000000?address-mem::game:0;
}
inline void Stamp(Row& row){
    const ErrorScope preserve;
    row.us=enemy_motion::Micros(tw_movement::NowMs());row.frame=enemies::WaveFrame();
}
inline Seat Physical(Id& body){
    const auto h=mem::Seat(0);
    body=mem::Resolve(h);
    const auto who=guest_combat::Identify(body);
    if(!body||!who.id||who.handle.generation!=h.generation||mem::Seat(0)!=h||mem::Resolve(h)!=body||!who.Matches(body))return {};
    return {who.id,who.handle.slot,h.generation};
}
struct Camera {
    mem::Handle handle{};
    Id manager{};
    unsigned index{};
    bool operator==(const Camera&)const=default;
};
inline Camera Viewport(Id body){
    Camera c{};
    if(!body||!mem::Read(body+0x5528,c.index)||c.index>1||
       !mem::Read(mem::game+melee_camera_events::CameraHandles+c.index*sizeof(c.handle),c.handle))return {};
    c.manager=mem::Resolve(c.handle);return c;
}
// The manager retains the latest setter's source separately from the active
// stack. Neither that descriptor nor a non-null setter result proves a win.
inline void Manager(Id manager,View& v){
    if(!layout||!manager)return;
    struct Source {
        Id selector{},file{},function{};unsigned line{};
        bool operator==(const Source&)const=default;
    };
    const auto read=[&](Source& tag){
        return mem::Read(manager+0xb80,tag.selector)&&mem::Read(manager+0xf10,tag.file)&&
            mem::Read(manager+0xf18,tag.line)&&mem::Read(manager+0xf20,tag.function);
    };
    Source a{},b{};
    if(read(a)&&read(b)&&a==b&&Rva(a.selector)){
        v.pending=Rva(a.selector);v.source=Rva(a.file);v.function=Rva(a.function);v.line=a.line;v.request=true;
    }
}
// Observe a retained source before a hooked set can replace it. This can
// witness a death request even if it never reaches a primary projection.
inline void BeforeSet(Id manager){
    const ErrorScope preserve;
    const Id now=GetTickCount64();
    if(!layout||!journal.Live(now))return;
    Id body{};Row r{};r.seat=Physical(body);
    if(!r.seat||!manager||Viewport(body).manager!=manager)return;
    r.kind=Kind::Manager;r.tick=now;Manager(manager,r.view);Stamp(r);
    if(Viewport(body).manager==manager)journal.Put(r);
}
inline bool Node(Id node,Control& control,const View& v){
    mem::Handle h{},again{};
    if(!node||!mem::Read(node+0x10,h))return false;
    const Id body=mem::Resolve(h);
    Id table{},selector{};
    if(!body||!mem::Read(body,table)||!Rva(table))return false;
    control.table=Rva(table);control.generation=h.generation;
    if(mem::Read(body+0x100,selector)&&Rva(selector)&&*Selector(Rva(selector))!='u')
        control.selector=Rva(selector);
    float sample{};
    if(mem::Read(body+0x1b8,sample)&&std::isfinite(sample))control.blend=sample;
    if(mem::Read(body+0x1bc,sample)&&std::isfinite(sample))control.phase=sample;
    Vec xyz{};std::array<float,4> q{};
    control.matches=v.valid&&mem::Read(body+0x2f0,xyz)&&mem::Read(body+0x300,q)&&xyz==v.position&&q==v.rotation;
    return mem::Read(node+0x10,again)&&again==h&&mem::Resolve(h)==body;
}
inline void Stack(Id manager,View& v){
    if(!layout||!manager)return;
    Id sentinel{},first{},second{},a{},b{},c{};
    Control head{},next{};
    if(!mem::Read(manager+0x108,sentinel)||!sentinel||!mem::Read(sentinel+8,first)||!first||first==sentinel||
       !Node(first,head,v)||!mem::Read(first+8,second)||!second||second==first||
       (second!=sentinel&&!Node(second,next,v))||!mem::Read(manager+0x108,a)||a!=sentinel||
       !mem::Read(sentinel+8,b)||b!=first||!mem::Read(first+8,c)||c!=second)return;
    v.stack=true;v.head=head;v.next=next;
}
inline void Render(Id destination){
    const ErrorScope preserve;
    const Id now=GetTickCount64();
    if(!journal.Live(now))return;
    Id body{};Row r{};r.seat=Physical(body);if(!r.seat)return;
    const auto camera=Viewport(body);
    if(!camera.manager||camera.manager+0x130!=destination)return;
    r.tick=now;r.kind=Kind::Render;Stamp(r);
    View& v=r.view;v.index=camera.index;v.managerGeneration=camera.handle.generation;
    coop_death::Shot shot{};
    if(mem::Read(destination,shot.camera.position)&&mem::Read(destination+0x10,shot.camera.rotation)&&
       mem::Read(destination+0x30,shot.fov)&&shot.Valid()&&player_math::Unit(shot.camera.rotation)){
        const auto f=player_math::Rotate(shot.camera.rotation,{0,0,1,0});
        std::copy_n(shot.camera.position.begin(),3,v.position.begin());
        std::copy_n(f.begin(),3,v.forward.begin());v.rotation=shot.camera.rotation;v.fov=shot.fov;v.valid=true;
    }
    Manager(camera.manager,v);Stack(camera.manager,v);
    Id again{};
    if(Viewport(body)==camera&&Physical(again)==r.seat&&again==body)journal.Put(r);
}
inline Id Tap(Kind kind,Id who,Id generation,Id caller,Id function,Id line,const void* selector,
                const void* blend,const void* start,bool returned,bool known,Id begin){
    const ErrorScope preserve;
    Row r{};Id body{};r.seat=Physical(body);if(!r.seat)return 0;
    if(kind==Kind::Command){
        if(!journal.Live(GetTickCount64()))return 0;
    }else if(kind==Kind::Animated){
        Id director{};
        if(!who||!mem::Read(body+0x4878,director)||director!=who)return 0;
        r.clip=generation;caller=Rva(caller);known=false;
    }else if(r.seat.actor!=who||r.seat.generation!=generation)return 0;
    r.tick=GetTickCount64();Stamp(r);
    if(details&&kind!=Kind::Command){
        r.pair=details(body,false);
        if(r.pair.finisher){r.kind=Kind::Detected;journal.Put(r);}
    }
    r.kind=kind;r.begin=begin;r.caller=caller;r.source=Rva(function);r.line=line;r.passed=true;r.known=known;r.returned=returned;
    Id desc{};
    if(selector&&mem::Read(reinterpret_cast<Id>(selector),desc))r.selector=Rva(desc);
    if(blend&&layout){
        const auto at=reinterpret_cast<Id>(blend);
        r.hasBlend=at>=0x10000&&at<=UINTPTR_MAX-0x40&&mem::Read(at+0x30,r.blend);
    }
    if(start&&layout){
        r.startAddress=reinterpret_cast<Id>(start);r.hasStart=mem::Read(r.startAddress,r.start);
    }
    if(layout)Manager(Viewport(body).manager,r.view);
    Id check{};if(Physical(check)!=r.seat||check!=body)return 0;
    journal.Put(r);
    return r.selector;
}
inline void Health(const paired_kill::Row& event,paired_kill::Match match,Id serial){
    using K=paired_kill::Kind;
    if(!journal.enabled)return;
    Row r{};
    switch(event.kind){
    case K::Zero:r.kind=Kind::Zero;break;
    case K::Readback:r.kind=Kind::Readback;break;
    case K::Fact:r.kind=Kind::Killed;break;
    case K::KillQuiet:r.kind=Kind::Quiet;break;
    case K::Kill:r.kind=Kind::Kill;break;
    default:return;
    }
    const ErrorScope preserve;
    Id body{};r.seat=Physical(body);if(!r.seat)return;
    if(match==paired_kill::Match::Pool){
        Id pool{};
        if(event.extra!=1||!mem::Read(body+0x610,pool)||pool!=event.subject)return;
    }else if(match==paired_kill::Match::Entity){
        if(event.subject!=r.seat.actor)return;
    }else if(match!=paired_kill::Match::Physical)return;
    r.tick=GetTickCount64();r.us=event.us;r.frame=event.frame;r.subject=serial;
    r.caller=event.caller;r.value=event.value;
    if(layout)Manager(Viewport(body).manager,r.view);
    journal.Put(r);
}
}
