// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_health.hpp"
#include "animation_native.hpp"
#include "coop_death_scene.hpp"
#include "enemy_ping_stock.hpp"
#include "coop_revive_interact_pins.hpp"
#include "retail_pins.hpp"

namespace standalone::partner_hud {
namespace mem=native_join::native;
namespace stock=enemy_ping_stock;
using Ptr=std::uintptr_t;
using VisibleFn=void(__fastcall*)(Ptr,bool);
inline VisibleFn originalVisible{};
inline constexpr auto Canvas=stock::sid("canvas");
inline constexpr auto RootName=stock::sid("hudRoot");

// Use the virtual query made by gui2-widget-visible?, including its inherited
// visibility checks. Individual prompts and the revive widget are children.
inline bool Visible(Ptr widget,bool& visible){
    Ptr table{},query{};
    if(!widget||!mem::Read(widget,table)||!table||!mem::Read(table+0x2f0,query)||!query)return false;
    __try{
        visible=reinterpret_cast<bool(__fastcall*)(Ptr)>(query)(widget);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline Ptr Owner(){
    mem::Handle h{};
    return mem::Read(mem::game+retail::sharedHudHandle,h)?mem::Resolve(h):0;
}
inline Ptr Lookup(Ptr name){
    // The service may disappear while the shared HUD still resolves.
    __try{return stock::Widget(name);}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
inline void Hidden(Ptr caller,const char* method,const animation::OwnershipPtr& observed){
    if(!observed||observed!=animation::retained.load())return;
    const auto now=GetTickCount64();
    const bool terminal=coop_death::channel.Active()!=coop_death::Mode::Idle;
    const auto address=caller>=mem::game&&caller-mem::game<0x4000000?caller-mem::game:caller;
    partner_health::journal.Update([&](partner_health::Evidence& e){if(e.current.lease==observed->serial)e.Visibility(true,false,now,address,method,terminal);});
}
inline void __fastcall SetVisible(Ptr widget,bool show){
    const auto caller=reinterpret_cast<Ptr>(_ReturnAddress());
    const auto error=GetLastError();
    Ptr name{};bool before{};
    const bool candidate=!show&&widget&&mem::Read(widget+0xc0,name)&&
        (name==stock::Canvas||name==RootName||name==Canvas);
    const auto observed=candidate?animation::retained.load():animation::OwnershipPtr{};
    const bool root=observed&&Owner()&&Lookup(name==Canvas?Canvas:stock::Canvas)==widget;
    const auto handle=root?stock::Weak(widget):mem::Handle{};
    const bool watch=handle.slot&&Visible(widget,before)&&before;
    SetLastError(error);
    originalVisible(widget,show);
    if(!watch)return;
    const auto outgoing=GetLastError();
    bool after{};
    if(mem::Resolve(handle)==widget&&Visible(widget,after)&&!after)Hidden(caller,"stock HUD root visibility",observed);
    SetLastError(outgoing);
}
inline void Cleanup(Ptr caller,void (__fastcall* original)()){
    const auto incoming=GetLastError();
    const auto observed=animation::retained.load();
    const auto owner=observed?Owner():0;
    bool visible{};
    const bool watch=owner&&Visible(Lookup(stock::Canvas),visible)&&visible;
    SetLastError(incoming);
    original();
    const auto outgoing=GetLastError();
    if(watch&&!Owner())Hidden(caller,"stock HUD cleanup",observed);
    SetLastError(outgoing);
}
}
