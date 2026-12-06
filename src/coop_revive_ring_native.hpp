// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive_marker.hpp"
#include "coop_revive_ring_pins.hpp"
#include "enemy_ping_stock.hpp"
#include <bit>

namespace standalone::coop_revive_ring {
namespace stock=enemy_ping_stock;
namespace mem=native_join::native;
using stock::Id;
using stock::Ptr;
using stock::Handle;
using coop_revive_play::ReviveMarker;
using coop_revive_play::RingMode;
inline constexpr char Art[]="hud-buddy-status/buddy-health-attachable";
inline constexpr Id Parameters=stock::sid("*buddy-health-attach-params*");
inline constexpr Id Red=stock::sid("t2-red"),White=stock::sid("t2-white");
inline constexpr unsigned Category=256,ScreenClamp=6;
alignas(16) inline constexpr std::array<float,4> Offset{0.f,.32f,0.f,1.f};
inline constexpr std::array<float,2> DisplayScale{1.6f,1.6f};
struct Lease {
    stock::Child parent{};
    Handle progress{};
    Id path{},episode{};
    std::array<float,2> originalScale{};
};
inline Lease lease;
inline bool Active(){return lease.parent.widgetSid!=0;}
inline bool ProgressIsCurrent(const Lease& token,Ptr widget){
    const auto child=mem::Resolve(token.progress);
    Ptr slot{};Id path{};
    return child&&widget&&mem::Read(token.progress.slot+0x28,slot)&&slot==token.parent.widget.slot&&
        mem::Read(child+0xc0,path)&&path==token.path&&stock::Widget(path)==child&&
        reinterpret_cast<Ptr(__fastcall*)(Ptr)>(mem::game+retail::ProgressCast)(child)==child;
}
inline bool Scale(void* vm,Ptr widget,Id sid,const std::array<float,2>& scale){
    Id transform{},unused{};
    if(!stock::Native(vm,retail::Transform,&sid,1,transform)||transform!=widget+0x188)return false;
    alignas(16) const std::array<float,4> vector{scale[0],scale[1],0.f,0.f};
    const Id args[]{transform,reinterpret_cast<Id>(vector.data())};
    return stock::Native(vm,retail::Scale,args,2,unused);
}
inline bool Tint(void* vm,Id child,Id color){
    const Id args[]{child,color};Id unused{};
    return stock::Native(vm,retail::Tint,args,2,unused);
}
inline void Clear(void* vm){
    if(!Active())return;
    const auto previous=lease;lease={};
    if(!vm||!mem::game)return;
    const auto& c=previous.parent;
    const auto widget=mem::Resolve(c.widget);
    if(!stock::IsOurs(c,widget,stock::Widget(stock::Canvas),stock::Hud())||widget!=stock::Widget(c.widgetSid))return;
    // The original buddy-status task keys this exact art on buddy-low-health-state.
    // A stock producer on the same character shares the widget and resumes its own meter.
    const Id args[]{c.sid,stock::sid("buddy-low-health-state"),0,0};
    Id stockOwner{};
    if(!stock::Native(vm,retail::StockBuddyDown,args,4,stockOwner))return;
    if(!stock::IsOurs(c,widget,stock::Widget(stock::Canvas),stock::Hud())||widget!=stock::Widget(c.widgetSid))return;
    if(stockOwner){
        Scale(vm,widget,c.widgetSid,previous.originalScale);
        if(ProgressIsCurrent(previous,widget))Tint(vm,previous.path,Red);
        return;
    }
    reinterpret_cast<void(__fastcall*)(Ptr,float)>(mem::game+stock::retail::Alpha)(widget,0.f);
    reinterpret_cast<void(__fastcall*)(Id)>(mem::game+stock::retail::Kill)(c.widgetSid);
}
inline bool Present(void* vm,const ReviveMarker& marker,Handle actor,Id sid){
    if(!vm||!mem::game)return false;
    if(Active()&&(!marker||marker.episode!=lease.episode||lease.parent.sid!=sid||!stock::Same(lease.parent.actor,actor)))Clear(vm);
    if(!marker||!sid)return false;
    const auto body=mem::Resolve(actor);Id entity{};
    if(!body||!mem::Read(body+0xc0,entity)||entity!=sid){Clear(vm);return false;}
    const auto root=stock::Hud(),canvas=stock::Widget(stock::Canvas);
    if(!root||!canvas||mem::Resolve(actor)!=body){Clear(vm);return false;}
    Id widgetSid{};
    using Show=Id*(__fastcall*)(Id*,Id,const char*,Ptr,Id,const float*,unsigned,float,Id);
    reinterpret_cast<Show>(mem::game+stock::retail::Show)(&widgetSid,stock::Canvas,Art,body,stock::OrdinaryJoint,
        Offset.data(),ScreenClamp,.25f,Parameters);
    const auto widget=widgetSid?stock::Widget(widgetSid):0;
    if(!widget){Clear(vm);return false;}
    if(!Active()||widgetSid!=lease.parent.widgetSid||!stock::IsOurs(lease.parent,widget,canvas,root)||!ProgressIsCurrent(lease,widget)){
        Id art{};
        reinterpret_cast<Id*(__fastcall*)(Id*,const char*)>(mem::game+stock::retail::AssetId)(&art,Art);
        stock::Child parent{stock::Weak(root),stock::Weak(canvas),stock::Weak(widget),actor,sid,stock::OrdinaryJoint,art,widgetSid};
        if(!stock::IsOurs(parent,widget,canvas,root))return false;
        if(Active()&&!stock::Same(lease.parent.widget,parent.widget))Clear(vm);
        const Id pathArgs[]{widgetSid,reinterpret_cast<Id>("progress"),0,0,0,0,0,0,0};
        Id path{};
        if(!stock::Native(vm,retail::ChildPath,pathArgs,9,path)||!path)return false;
        Lease next{parent,stock::Weak(stock::Widget(path)),path,marker.episode,{}};
        if(!ProgressIsCurrent(next,widget)||
           !mem::Read(widget+0x188+0x30,next.originalScale))return false;
        if(Active()&&stock::Same(lease.parent.widget,parent.widget))next.originalScale=lease.originalScale;
        if(!Scale(vm,widget,widgetSid,DisplayScale))return false;
        lease=next;
    }
    reinterpret_cast<void(__fastcall*)(Ptr,unsigned)>(mem::game+stock::retail::AssignCategory)(widget,Category);
    const Id progress[]{lease.path,std::bit_cast<std::uint32_t>(marker.fraction),0,12};Id unused{};
    return stock::Native(vm,retail::Progress,progress,4,unused)&&
        Tint(vm,lease.path,marker.mode==RingMode::Helping?White:Red);
}
}
