// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive_interact_pins.hpp"
#include "enemy_ping_stock.hpp"
#include "coop_revive.hpp"

namespace standalone::coop_revive_interact {
namespace mem=native_join::native;
namespace stock=enemy_ping_stock;
using Ptr=std::uintptr_t;
using Id=std::uint64_t;
using Handle=mem::Handle;
enum class Hint { Hidden, Hold, Release, Reviving };
inline Hint For(const coop_revive::View& state){
    if(state.terminal||state.localDown||!state.remoteDown||state.patientRestoring)return Hint::Hidden;
    if(state.helping)return Hint::Reviving;
    if(state.releaseToRetry)return Hint::Release;
    return state.canOffer||state.awaitingReply?Hint::Hold:Hint::Hidden;
}
inline const char* Words(Hint hint){
    if(hint==Hint::Reviving)return "Reviving";
    if(hint==Hint::Release)return "Release to retry";
    return "Hold to revive";
}
inline constexpr Id PrivateKey=stock::sid("standalone-patient-revive-input"),Shoulder=stock::sid("r_shoulder");
using Key=std::array<Id,3>;
struct Child {Handle hud{},manager{},widget{};Id patient{};};
inline Child visible;
inline std::atomic<Id> offeredFrames{},retryFrames{},rescueFrames{},glyphFrames{},labelFrames{};
inline std::string Stats(){
    return "{\"offeredFrames\":"+std::to_string(offeredFrames.load())+",\"releaseToRetryFrames\":"+
        std::to_string(retryFrames.load())+",\"revivingFrames\":"+std::to_string(rescueFrames.load())+
        ",\"glyphSubmissions\":"+std::to_string(glyphFrames.load())+",\"visibleLabelSubmissions\":"+
        std::to_string(labelFrames.load())+"}";
}
inline Ptr Hud(){return reinterpret_cast<Ptr(__fastcall*)()>(mem::game+HudOwner)();}
inline bool Owned(const Child& c,Ptr hud,Ptr widget){
    Handle parent{};Ptr table{},slot{};Key key{};
    return c.patient&&hud&&widget&&mem::Resolve(c.hud)==hud&&mem::Read(hud+0x4c0,parent)&&
           stock::Same(parent,c.manager)&&mem::Resolve(parent)&&mem::Resolve(c.widget)==widget&&
           mem::Read(c.widget.slot+0x28,slot)&&slot==parent.slot&&mem::Read(widget,table)&&
           table==mem::game+0x2d36770&&mem::Read(widget+0x4c8,key)&&key==Key{c.patient,Shoulder,PrivateKey};
}
inline void Opacity(Ptr widget,float alpha){reinterpret_cast<void(__fastcall*)(Ptr,float)>(mem::game+Alpha)(widget,alpha);}
inline void Clear(){
    const auto c=visible;visible={};
    if(c.patient&&mem::game){
        const auto widget=mem::Resolve(c.widget);
        if(Owned(c,Hud(),widget))Opacity(widget,0.f);
    }
}
struct Request;
using Emit=Ptr(__fastcall*)(Request*,Id*);
struct Request {const Emit* dispatch{};Ptr hud{};Handle manager{},actor{};Id patient{};Hint hint{};bool drawn{};};
inline Ptr __fastcall EmitRecord(Request* request,Id* record){
    if(!record||!request)return 0;
    const auto& r=*request;
    Handle attached{};std::memcpy(&attached,record+0x40/8,sizeof(attached));
    const auto owner=mem::Resolve(r.manager),actor=mem::Resolve(attached);
    Id actorId{};
    if(!owner||!actor||!stock::Same(r.actor,attached)||!mem::Read(actor+0xc0,actorId)||actorId!=r.patient||
       record[0x50/8]!=Shoulder||!record[0]||r.hud!=Hud())return 0;
    // Project built this per-call stack record from the current input device's
    // interact-default template. The stock glyph resolver interprets gen:interact.
    record[0x10/8]=reinterpret_cast<Ptr>("gen:interact");
    record[0x128/8]=0;
    record[0x130/8]=0;
    reinterpret_cast<unsigned char*>(record)[0x139]=0; // the separate patient ring owns progress
    const Key key{r.patient,Shoulder,PrivateKey};
    using Find=Ptr(__fastcall*)(Ptr,const Key*,const char*,const char*,std::uint8_t,Id,Id,Id);
    if(!mem::Write(owner+0x32,std::uint8_t{1}))return 0; // stock manager's touched flag
    const auto found=reinterpret_cast<Find>(mem::game+FindWidget)(owner,&key,reinterpret_cast<const char*>(record[0]),"interact",0,0,0,0);
    const auto widget=reinterpret_cast<Ptr(__fastcall*)(Ptr)>(mem::game+Cast)(found);
    Child child{stock::Weak(r.hud),r.manager,stock::Weak(widget),r.patient};
    if(!Owned(child,r.hud,widget))return 0;
    if(record[0x88/8])reinterpret_cast<void(__fastcall*)(Ptr,Ptr)>(mem::game+ApplyStyle)(widget,record[0x88/8]);
    reinterpret_cast<void(__fastcall*)(Ptr,Id*)>(mem::game+Refresh)(widget,record);
    if(!Owned(child,r.hud,widget))return 0;
    Handle label{},container{};
    Ptr textTable{},setter{},visibilityTable{},show{};
    Id literal{};
    if(mem::Read(widget+0x998,container)&&mem::Read(widget+0x9a8,label)){
        const auto box=mem::Resolve(container),text=mem::Resolve(label);
        if(box&&text&&mem::Read(box,visibilityTable)&&mem::Read(visibilityTable+0x2e8,show)&&show==mem::game+SetVisible&&
           mem::Read(text+0x4c0,textTable)&&mem::Read(textTable+0x10,setter)&&setter==mem::game+SetText&&
           mem::Read(mem::game+0x2fc7de8,literal)){
            reinterpret_cast<void(__fastcall*)(Ptr,Id,const char*)>(setter)(text+0x4c0,literal,Words(r.hint));
            // Refresh hides textActionContainer on a glyph-only request; the
            // container owns visibility for its textAction child in both retail skins.
            reinterpret_cast<void(__fastcall*)(Ptr,bool)>(show)(box,true);
            ++labelFrames;
        }
    }
    Opacity(widget,1.f);visible=child;request->drawn=true;++glyphFrames;return widget;
}
inline bool Present(Handle actor,Id patient,Hint hint){
    if(hint==Hint::Hidden||!patient||!mem::Resolve(actor)){Clear();return false;}
    if(hint==Hint::Release)++retryFrames;
    else if(hint==Hint::Reviving)++rescueFrames;
    else ++offeredFrames;
    if(visible.patient&&visible.patient!=patient)Clear();
    const auto hud=Hud();Handle manager{};
    if(!hud||!mem::Read(hud+0x4c0,manager)||!mem::Resolve(manager)){Clear();return false;}
    // This retail builder delegates its completed stack record through one
    // virtual callback. Supply that sink locally; every other HUD request uses stock.
    static constexpr auto callbacks=[] {std::array<Emit,0x3c8/sizeof(Ptr)+1> table{};table.back()=&EmitRecord;return table;}();
    Request r{callbacks.data(),hud,manager,actor,patient,hint};
    reinterpret_cast<void(__fastcall*)(Request*,Id,const Handle*,Id,bool)>(mem::game+Project)(
        &r,stock::sid("interact-default"),&actor,Shoulder,true);
    if(!r.drawn)Clear();
    return r.drawn;
}
}
