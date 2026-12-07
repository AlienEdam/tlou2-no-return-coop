#pragma once
#include "../../start_report.hpp"
#include "control.hpp"
#include "../../host_frame_cost.hpp"
#include "pins.hpp"
#include <windows.h>
#include <cstring>
#include <cmath>

namespace native_join::native {
inline std::uintptr_t game{};
inline bool ReadBytes(std::uintptr_t at,void* out,std::size_t size) {
    if(at<0x10000||!out||!size||size>65536)return false;
    __try {std::memcpy(out,reinterpret_cast<const void*>(at),size);return true;}
    __except(NR_FREEZE_FILTER(87, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
template<class T> bool Read(std::uintptr_t at,T& out){return ReadBytes(at,&out,sizeof(out));}
template<class T> bool Write(std::uintptr_t at,const T& in){
    __try{std::memcpy(reinterpret_cast<void*>(at),&in,sizeof(in));return true;}
    __except(NR_FREEZE_FILTER(88, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Match(const pin::Pin& p) {
    std::array<std::uint8_t,32> b{};if(p.size!=b.size()||!ReadBytes(game+p.rva,b.data(),b.size()))return false;
    std::uint64_t h=0xcbf29ce484222325ULL;for(auto v:b)h=(h^v)*0x100000001b3ULL;
    if(h!=p.hash)::standalone::start_report::Note(p.rva,b.size());
    return h==p.hash;
}
struct Handle {
    std::uintptr_t slot{};
    std::uint32_t generation{}, reserved{};
    bool operator==(const Handle&) const = default;
};
struct Resolution {std::uintptr_t body{};std::uint32_t generation{};const char* predicate{};};
inline std::uintptr_t ResolveObserved(Handle h,Resolution& observation) {
    standalone::host_frame::Timer cost(standalone::host_frame::Part::Resolve);
    std::uintptr_t object{}; std::uint32_t generation{}; std::uint8_t flags{};
    const auto failed=[&](const char* why){observation={object,generation,why};return std::uintptr_t{};};
    if(!h.slot)return failed("missing handle slot");
    if(!h.generation)return failed("missing handle generation");
    if(h.slot&7)return failed("unaligned handle slot");
    if(!Read(h.slot+8,object))return failed("unreadable handle slot");
    if(!object)return failed("empty handle slot");
    if(!Read(object+0x94,generation))return failed("unreadable object generation");
    if(generation!=h.generation)return failed("object generation differs from handle");
    if(!Read(object+0x0c,flags))return failed("unreadable object flags");
    if(flags&1)return failed("object retired");
    observation={object,generation,"resolved body differs from expected body"};
    return object;
}
inline std::uintptr_t Resolve(Handle h){Resolution ignored{};return ResolveObserved(h,ignored);}
inline Handle Seat(unsigned slot) {
    Handle h{};
    if(slot>1 || !Read(game+0x41227b0+slot*16,h)) return {};
    h.reserved=0;
    return Resolve(h)?h:Handle{};
}
inline std::uintptr_t Player(int slot) { return Resolve(Seat(static_cast<unsigned>(slot))); }
inline bool Flag(const pin::Pin& p) {
    __try{return reinterpret_cast<bool(__fastcall*)()>(game+p.rva)();}
    __except(NR_FREEZE_FILTER(89, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline int PauseState() {
    std::uintptr_t p{};std::uint8_t b{};
    if(!Read(game+0x360e568,p)||!p||!Read(p+0x63,b))return -1;
    ::standalone::freeze::ObservedPause(b!=0);
    return b!=0;
}
inline bool Paused() {return PauseState()!=0;}
inline std::uintptr_t WidgetParent(std::uintptr_t widget) {
    if(!widget)return 0;
    __try {
        std::uintptr_t handle{}, parentSlot{}, parent{};
        if(!Read(widget+0x80,handle)||!handle||!Read(handle+0x28,parentSlot)||!parentSlot||!Read(parentSlot+8,parent)||!parent)return 0;
        // Process parents above the GUI root are not widgets. Never interpret
        // their +0x128/+0x330 fields as widget identity or animation state.
        return reinterpret_cast<std::uintptr_t(__fastcall*)(std::uintptr_t)>(game+pin::WidgetCast.rva)(parent);
    }__except(NR_FREEZE_FILTER(90, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
inline std::uintptr_t WidgetFind(std::uintptr_t root,const char* name) {
    if(!root)return 0;
    __try{return reinterpret_cast<std::uintptr_t(__fastcall*)(std::uintptr_t,const char*,bool)>(game+0x1e51810)(root,name,false);}
    __except(NR_FREEZE_FILTER(91, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
inline bool WidgetWithin(std::uintptr_t widget,std::uintptr_t ancestor) {
    if(!ancestor)return false;
    for(unsigned i=0;widget&&i<24;++i){if(widget==ancestor)return true;widget=WidgetParent(widget);}
    return false;
}
inline std::uintptr_t FocusedWidget() {
    __try {
        const auto manager=reinterpret_cast<void*(__fastcall*)()>(game+pin::MenuManager.rva)();
        return reinterpret_cast<std::uintptr_t(__fastcall*)(void*)>(game+0x1b3e830)(manager);
    }__except(NR_FREEZE_FILTER(92, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
inline bool TakeFocus(std::uintptr_t widget) {
    if(!widget)return false;
    __try{return reinterpret_cast<bool(__fastcall*)(std::uintptr_t,int)>(game+0x1ffa270)(widget,1);}
    __except(NR_FREEZE_FILTER(93, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
// Same selected-task reader as the movement trace. Stored next-hub fields can differ from the loaded map.
inline Hub LoadedHub() {
    using Select = std::uintptr_t(__fastcall*)(void*,bool,bool);
    __try {
        const auto task=reinterpret_cast<Select>(game+0x1b73b10)(reinterpret_cast<void*>(game+0x933c850),false,false);
        std::uintptr_t def{};std::uint64_t node{},sub{};unsigned phase{};
        if(task&&Read(task+0x120,def)&&def&&Read(def+0x6c,phase)&&phase==2&&
           Read(def+8,node)&&Read(task+8,sub))return IdentifyHub(node,sub);
    }__except(NR_FREEZE_FILTER(94, EXCEPTION_EXECUTE_HANDLER)){}
    return Hub::Unknown;
}
inline Scene CurrentScene() {
    std::uint8_t active{},noReturn{};
    if(!Read(game+0x4169f98,noReturn)||!Read(game+0x4162d50,active))return Scene::Other;
    if(noReturn&&Player(0)&&Flag(pin::InHub))return Scene::Hub;
    if(noReturn&&Player(0)&&Flag(pin::InEncounter))return Scene::Encounter;
    return active&&noReturn?Scene::Loading:Scene::Menu;
}
}
