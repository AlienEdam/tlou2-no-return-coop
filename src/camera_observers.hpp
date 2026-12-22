// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "impact_trace.hpp"
#include "victim_camera_view.hpp"
#include "retail_pins.hpp"

namespace standalone::camera_history {
namespace mem=native_join::native;
namespace view=victim_camera;
namespace pins=retail::camera_history;
inline constexpr Id lookCommand=0x6fcfdf926f11594eULL;
struct Preserve {DWORD error=GetLastError();~Preserve(){SetLastError(error);}};
inline Id Caller(Id address){return address>=mem::game?address-mem::game:address;}
inline void Context(Event& e,Kind kind,Site site,Id caller){
    e.kind=kind;auto& r=e.row;r.site=site;r.caller=caller;r.scope=enemies::scopeVersion.load();
    r.host=guest_combat::activeHost.load();r.run=impact::routeRun.load();r.room=impact::routeRoom.load();
    // Only a completed projection samples the native clock. A nested setter
    // or input callback can run before an outer decision's last check.
    if(kind==Kind::Shown)r.frame=enemies::WaveFrame();
    r.known=true;
}
// No injected input or new raw-input registration. Inspect only relative
// motion already delivered to this process's foreground window thread.
inline std::atomic<HHOOK> mouseHook{};
inline std::atomic<Id> mouseAttempts{},mouseErrors{};
inline std::atomic<long> mouseX{},mouseY{};
inline std::atomic<unsigned> samples{};
inline LRESULT CALLBACK Motion(int code,WPARAM removed,LPARAM param){
    if(code==HC_ACTION&&removed==PM_REMOVE&&param&&On()&&!queue.closed.load()){
        const Preserve save;
        const auto& m=*reinterpret_cast<const MSG*>(param);
        if(m.message==WM_INPUT&&GET_RAWINPUT_CODE_WPARAM(m.wParam)==RIM_INPUT){
            RAWINPUTHEADER header{};UINT size=sizeof header;
            const auto handle=reinterpret_cast<HRAWINPUT>(m.lParam);
            const bool relativeSource=GetRawInputData(handle,RID_HEADER,&header,&size,sizeof header)==sizeof header&&
                header.dwType==RIM_TYPEMOUSE;
            RAWINPUT motion{};size=sizeof motion;
            if(relativeSource&&GetRawInputData(handle,RID_INPUT,&motion,&size,sizeof(RAWINPUTHEADER))==sizeof motion&&
               motion.header.dwType==RIM_TYPEMOUSE&&!(motion.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)){
                const auto& mouse=motion.data.mouse;
                if(mouse.lLastX||mouse.lLastY){
                    mouseX+=mouse.lLastX;mouseY+=mouse.lLastY;++samples;
                }
            }
        }
    }
    return CallNextHookEx(nullptr,code,removed,param);
}
inline void StopMouse(){
    if(auto hook=mouseHook.exchange(nullptr))UnhookWindowsHookEx(hook);
}
inline void WatchMouse(Id now){
    if(!On()||mouseHook.load()||queue.closed.load()||now<mouseAttempts.load()+1000)return;
    mouseAttempts=now;
    DWORD pid{};const auto thread=GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    if(!thread||pid!=GetCurrentProcessId())return;
    auto hook=SetWindowsHookExW(WH_GETMESSAGE,&Motion,nullptr,thread);
    if(!hook){++mouseErrors;return;}
    HHOOK empty{};
    if(!mouseHook.compare_exchange_strong(empty,hook))UnhookWindowsHookEx(hook);
    if(queue.closed.load())StopMouse();
}
using LookFn=bool(__fastcall*)(void*,Id);
using BlockFn=bool(__fastcall*)(void*);
using SteerFn=float(__fastcall*)(void*,int);
using MouseFn=void*(__fastcall*)(void*,void*,bool);
inline LookFn stockLook{};inline BlockFn stockBlock{};inline SteerFn stockSteer{};inline MouseFn stockMouse{};
inline bool __fastcall Look(void* pad,Id command){
    const auto locked=stockLook(pad,command);
    if(command==lookCommand&&On()){
        const Preserve save;
        Event e{};Context(e,Kind::Look,Site::Input,Caller(reinterpret_cast<Id>(_ReturnAddress())));
        e.extra.pad=reinterpret_cast<Id>(pad);e.row.result=locked;e.row.cue=command;
        // Only this consumer sets cameraInput+0x30. Other consumers remain separate.
        e.extra.flags=e.row.caller==0x1fc4c83?1:0;
        Publish(e);
    }
    return locked;
}
inline bool __fastcall Block(void* camera){
    const auto blocked=stockBlock(camera);
    if(On()){
        const Preserve save;
        Event e{};Context(e,Kind::Block,Site::Input,Caller(reinterpret_cast<Id>(_ReturnAddress())));
        e.row.controller=reinterpret_cast<Id>(camera);e.row.result=blocked;
        Publish(e);
    }
    return blocked;
}
inline float __fastcall Steer(void* input,int index){
    const auto turn=stockSteer(input,index);
    if(On()){
        const Preserve save;
        Event e{};Context(e,Kind::Steer,Site::Input,Caller(reinterpret_cast<Id>(_ReturnAddress())));
        e.extra.input=reinterpret_cast<Id>(input);e.row.index=unsigned(index);e.row.scale=turn;
        e.extra.flags=e.row.caller==0x8213ff?1:0;
        Publish(e);
    }
    return turn;
}
inline void* __fastcall Mouse(void* parameters,void* out,bool scope){
    auto* result=stockMouse(parameters,out,scope);
    if(On()){
        const Preserve save;
        Event e{};Context(e,Kind::Mouse,Site::Input,Caller(reinterpret_cast<Id>(_ReturnAddress())));
        e.extra.flags=scope?6:2;
        std::array<float,2> axes{};
        e.row.known=out&&out==result&&mem::Read(reinterpret_cast<Id>(out),axes);
        if(e.row.known)e.extra.axes={axes[0],axes[1]};
        Publish(e);
    }
    return result;
}
inline void Assist(Id player,unsigned index,void* camera,void* joy,bool skipped){
    if(!On())return;
    const Preserve save;
    Event e{};Context(e,Kind::Assist,Site::Input,0x81f2b8);
    e.row.index=index;e.row.target=player;e.row.controller=reinterpret_cast<Id>(camera);
    e.extra.input=reinterpret_cast<Id>(joy);e.row.skipped=skipped;e.row.seat=skipped?2:1;
    Publish(e);
}
// The six known call sites use the original trampoline. Every other caller
// enters here, including setters nested in an animated director.
inline void* __fastcall Setter(void* camera,const char* file,unsigned line,const char* caller,
                               const void* selector,const void* blend,const void* start){
    auto* result=r26_melee_camera::nativeSet(camera,file,line,caller,selector,blend,start);
    const Preserve save;
    Event e{};Context(e,Kind::Setter,Site::Set,Caller(reinterpret_cast<Id>(_ReturnAddress())));
    melee_camera_events::Decision d{};d.Request(camera,caller,line,selector,blend,start);
    e.extra=d.detail;e.row.manager=d.manager;e.extra.returned=e.row.result=reinterpret_cast<Id>(result);
    Publish(e);return result;
}
// A slot can be reused before the next contribution. Sample both banks
// after projection. Only the two identity words used in Apply are persisted.
struct SlotIdentity {
    Id anchor{},cue{};
    bool operator==(const SlotIdentity&)const=default;
};
inline void Slots(const Row& shownRow){
    struct NativeSlot {Id unused;SlotIdentity key;std::array<std::byte,0x60> rest;};
    static_assert(sizeof(NativeSlot)==0x78);
    static std::array<SlotIdentity,100> prior{};
    static std::array<Id,100> revision{};
    static std::atomic_flag reading{};
    if(reading.test_and_set(std::memory_order_acquire)){++queue.drops;return;}
    struct Done {~Done(){reading.clear(std::memory_order_release);}} done;
    std::array<NativeSlot,100> values;
    if(!mem::Read(mem::game+0x955ae10,values)){++queue.drops;return;}
    for(unsigned i=0;i<values.size();++i){
        const auto item=mem::game+0x955ae10+i*0x78;
        const auto& current=values[i].key;
        if(prior[i]==current)continue;
        SlotIdentity again{};
        if(!mem::Read(item+8,again)||again!=current){++queue.drops;continue;}
        Event e{};e.kind=Kind::Slot;auto& r=e.row;r.site=Site::Contribution;
        r.tick=shownRow.tick;r.scope=shownRow.scope;r.frame=shownRow.frame;r.host=shownRow.host;
        r.run=shownRow.run;r.room=shownRow.room;r.index=i/50;r.target=item;
        r.cue=current.cue;r.anchor=current.anchor;r.known=true;
        e.extra.slot=i+1;e.extra.revision=++revision[i];
        e.extra.source=prior[i].cue;e.extra.start=prior[i].anchor;prior[i]=current;
        Publish(e);
    }
}
// Only the completed primary projection performs additional body and stack
// walks. Do not refresh these pointers in a combat or ownership decision.
inline void Shown(Id destination,unsigned mode,bool copied){
    const Preserve save;
    const auto body=mem::Player(0);
    const auto viewport=view::Viewport(body);
    if(!body||!viewport.manager||viewport.manager+0x130!=destination)return;
    Event e{};Context(e,Kind::Shown,Site::Render,coop_death_camera::BuildA);
    auto& r=e.row;auto& d=e.extra;
    r.tick=GetTickCount64();r.manager=viewport.manager;r.index=viewport.index;r.after=impact::ReadPose(destination,0x30);
    d.managerLife=viewport.handle.generation;d.overrideView=mode;d.flags=copied?1:0;
    r.known=r.after.valid&&r.after.lens&&player_math::Unit(r.after.rotation)&&std::isfinite(r.after.fov);
    if(r.known){
        const auto f=player_math::Rotate(r.after.rotation,{0,0,1,0});std::copy_n(f.begin(),3,d.forward.begin());
    }
    view::View v{};v.position=r.after.position;v.rotation=r.after.rotation;v.valid=r.known;
    view::Manager(r.manager,v);view::Stack(r.manager,v);
    d.sourceFunction=v.function;d.sourceLine=v.line;d.pending=v.pending;d.table=v.head.table;
    d.controllerLife=v.head.generation;r.stack=v.stack;r.matches=v.head.matches;r.selector=v.head.selector;
    r.next=v.next.selector;r.blend=v.head.blend;r.phase=v.head.phase;
    if(v.stack){
        Id sentinel{},node{};mem::Handle h{};
        if(mem::Read(r.manager+0x108,sentinel)&&sentinel&&mem::Read(sentinel+8,node)&&node&&node!=sentinel&&
           mem::Read(node+0x10,h)&&h.generation==d.controllerLife){
            const auto control=mem::Resolve(h);Id table{};
            if(control&&mem::Read(control,table)&&view::Rva(table)==v.head.table&&mem::Resolve(h)==control){
                r.controller=control;r.before=impact::ReadPose(control+0x2f0,0x34);
            }
        }
    }
    Id inputManager{};
    if(mem::Read(mem::game+0x4250bb8,inputManager)&&inputManager){
        for(unsigned i=0;i<2;++i){
            const Id pad=inputManager+0x520+0x2570*i;
            std::array<float,2> raw{};
            if(mem::Read(pad+8,raw)){
                d.flags|=Id{8}<<i;d.axes[2*i]=raw[0];d.axes[2*i+1]=raw[1];
            }
        }
        d.pad=inputManager+0x520;
    }
    for(unsigned i=0;i<2;++i){
        const auto h=mem::Seat(i);const auto actor=mem::Resolve(h);
        if(!actor)continue;
        auto& position=i?d.partner:d.local;
        const bool located=enemies::PlayerPosition(actor,position);
        unsigned index{};Id director{};
        const bool indexed=mem::Read(actor+0x5528,index);
        const bool directed=mem::Read(actor+0x4878,director);
        if(mem::Seat(i)!=h||mem::Resolve(h)!=actor)continue;
        if(located)d.flags|=Id{2}<<i;
        if(indexed)r.indices[i]=index;
        if(directed){if(i)d.director=director;else r.context=director;}
        r.cast.seats[i]=h.slot;r.cast.lives[i]=h.generation;
    }
    if(mem::Player(0)!=body||view::Viewport(body)!=viewport){r.known=false;r.stack=false;r.matches=false;d.flags|=32;}
    if(mouseHook.load()){
        d.flags|=64;
        Event raw{};Context(raw,Kind::Mouse,Site::Input,0);
        raw.extra.flags=1;raw.extra.axes={float(mouseX.exchange(0)),float(mouseY.exchange(0))};
        raw.row.result=samples.exchange(0);raw.row.tick=r.tick;raw.row.frame=r.frame;
        Publish(raw);
    }
    Slots(r);Publish(e);
}
inline bool Prepare(Id base){
    if(!On())return true;
    for(auto pin:pins::Pins)if(!pin_match::Matches(base,pin))return false;
    const auto hook=[base](Id address,auto entry,auto& stock){
        return MH_CreateHook(reinterpret_cast<void*>(base+address),reinterpret_cast<void*>(entry),
                             reinterpret_cast<void**>(&stock))==MH_OK;
    };
    if(!hook(pins::Look.rva,&Look,stockLook)||!hook(pins::Block.rva,&Block,stockBlock)||
       !hook(pins::Steer.rva,&Steer,stockSteer)||!hook(pins::Mouse.rva,&Mouse,stockMouse)||
       !hook(r26_melee_camera::CameraSet,&Setter,r26_melee_camera::nativeSet))return false;
    shown=&Shown;return true;
}
}
