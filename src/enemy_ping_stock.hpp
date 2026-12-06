#pragma once
#include "enemy_ping.hpp"
#include "enemy_ping_stock_pins.hpp"
#include "lib/join-run/native_memory.hpp"
#include "lib/enemy/native.hpp"

namespace standalone::enemy_ping_stock {
namespace mem=native_join::native;
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
using Handle=mem::Handle;
inline constexpr char Art[]="hud-buddy-status/marked-npc";
inline constexpr Id Canvas=sid("canvas.hudRoot"), OrdinaryJoint=sid("headb"), DogJoint=sid("head");
inline constexpr unsigned Category=32768;
inline constexpr std::array<float,4> Offset{0,.4f,0,1};
struct Child {
    Handle root{},canvas{},widget{},actor{};Id sid{},joint{},art{},widgetSid{};
    bool operator==(const Child&)const=default;
};
inline Ptr Hud(){return reinterpret_cast<Ptr(__fastcall*)()>(mem::game+retail::Hud)();}
inline Ptr Widget(Id sid){
    const auto pool=reinterpret_cast<Ptr(__fastcall*)(unsigned,unsigned)>(mem::game+retail::Service)(23,0);
    return pool?reinterpret_cast<Ptr(__fastcall*)(Ptr,Id)>(mem::game+retail::Lookup)(pool,sid):0;
}
inline Handle Weak(Ptr object){
    Handle h{};return object&&mem::Read(object+0x80,h.slot)&&mem::Read(object+0x94,h.generation)&&
        mem::Resolve(h)==object?h:Handle{};
}
inline bool Same(Handle a,Handle b){return a.slot&&a.slot==b.slot&&a.generation==b.generation;}
inline bool IsOurs(const Child& c,Ptr widget,Ptr canvas,Ptr root){
    std::array<Id,3> key{};Ptr parentSlot{};Handle attached{};Id sid{},resource{};
    return c.sid&&c.art&&(c.joint==OrdinaryJoint||c.joint==DogJoint)&&widget&&root&&canvas&&
        mem::Resolve(c.root)==root&&mem::Resolve(c.canvas)==canvas&&mem::Resolve(c.widget)==widget&&
        mem::Read(c.widget.slot+0x28,parentSlot)&&parentSlot==c.canvas.slot&&mem::Read(widget+0xc0,sid)&&sid==c.widgetSid&&
        reinterpret_cast<Ptr(__fastcall*)(Ptr)>(mem::game+retail::AsAttachable)(widget)==widget&&
        mem::Read(widget+0x130,resource)&&resource==c.art&&mem::Read(widget+0x4c8,key)&&
        key==std::array<Id,3>{c.sid,c.joint,0}&&mem::Read(widget+0x5c0,attached)&&Same(attached,c.actor);
}
inline bool Draw(void* vm,Handle actor,Id sid,Child& child){
    if(!vm||!sid||!mem::game)return false;
    const auto body=mem::Resolve(actor);Id entity{};Ptr type{};
    if(!body||!mem::Read(body+0xc0,entity)||entity!=sid||!mem::Read(body+0x40,type)||!type)return false;
    const Id joint=reinterpret_cast<bool(__fastcall*)(Ptr,Id)>(mem::game+retail::HasType)(type,enemy_ping_stock::sid("Dog"))?DogJoint:OrdinaryJoint;
    const auto root=Hud(),canvas=Widget(Canvas);
    if(!root||!canvas)return false;
    Id art{},widgetSid{};
    reinterpret_cast<Id*(__fastcall*)(Id*,const char*)>(mem::game+retail::AssetId)(&art,Art);
    if(!art||mem::Resolve(actor)!=body)return false;
    using Show=Id*(__fastcall*)(Id*,Id,const char*,Ptr,Id,const float*,unsigned,float,Id);
    reinterpret_cast<Show>(mem::game+retail::Show)(&widgetSid,Canvas,Art,body,joint,Offset.data(),6,.3f,0);
    const auto widget=widgetSid?Widget(widgetSid):0;
    if(!widget)return false;
    actor.reserved=0;
    Child candidate{Weak(root),Weak(canvas),Weak(widget),actor,sid,joint,art,widgetSid};
    if(!IsOurs(candidate,widget,canvas,root))return false;
    reinterpret_cast<void(__fastcall*)(Ptr,unsigned)>(mem::game+retail::AssignCategory)(widget,Category);
    child=candidate;return true;
}
enum class Ownership { Manual, Automatic, Unknown };
template<class ReadBox> Ownership InNativeList(Id sid,Id count,ReadBox box){
    if(count>enemy_ping::Capacity)return Ownership::Unknown;
    bool unknown=false;
    for(unsigned i=0;i<count;++i){
        Id value{};unsigned type{};
        if(!box(i,value,type)){unknown=true;continue;}
        if((type==7||type==5||type==4)&&value==sid)return Ownership::Automatic;
    }
    return unknown?Ownership::Unknown:Ownership::Manual;
}
inline bool Native(void* vm,unsigned rva,const Id* args,unsigned count,Id& value){
    alignas(16) Id out[2]{};
    if(!nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(mem::game+rva),out,count,args,vm))return false;
    value=out[0];return true;
}
inline Ownership Owner(void* vm,Id enemy){
    // The state script posts to the globally named d-array. Both native accessors
    // resolve that SID via the shared registry; neither selects the caller's fiber.
    const Id args[2]={sid("enemies-marked"),0};Id count{};
    if(!Native(vm,retail::ArrayCount,args,1,count))return Ownership::Unknown;
    const auto owner=InNativeList(enemy,count,[&](unsigned i,Id& value,unsigned& type){
        const Id index[2]={args[0],i};Id box{};std::uint16_t tag{};
        if(!Native(vm,retail::ArrayAt,index,2,box)||!box||!mem::Read(box+12,tag)||!mem::Read(box,value))return false;
        type=tag;return true;
    });
    if(owner!=Ownership::Automatic)return owner;
    // The stock list can still contain the entity while its auto-display mode is
    // disabled. This check is only for handback, never for a manual request.
    Id mode{};if(!Native(vm,retail::EnemyMode,nullptr,0,mode))return Ownership::Unknown;
    if(mode!=1&&mode!=3)return Ownership::Manual;
    const auto prototypes=reinterpret_cast<Ptr(__fastcall*)(Id,Ptr)>(mem::game+retail::Definition)(sid("*hud-prototypes*"),0);
    std::uint8_t show=1;if(prototypes&&!mem::Read(prototypes+2,show))return Ownership::Unknown;
    return show?Ownership::Automatic:Ownership::Manual;
}
inline bool Retire(void* vm,const Child& c){
    if(!vm||!mem::game||!c.widgetSid)return false;
    const auto child=mem::Resolve(c.widget),root=Hud(),canvas=Widget(Canvas);
    unsigned category{};
    if(!IsOurs(c,child,canvas,root)||!mem::Read(child+0x278,category)||!(category&Category))return false;
    if(Owner(vm,c.sid)!=Ownership::Manual)return false;
    const auto currentCanvas=Widget(Canvas),currentChild=Widget(c.widgetSid);
    if(child!=currentChild||!IsOurs(c,currentChild,currentCanvas,Hud())||
       !mem::Read(currentChild+0x278,category)||!(category&Category))return false;
    // The untouched stock updater normally tolerates two missing frames, then
    // fades the art for .3 seconds. A purely manual lease ends this frame.
    reinterpret_cast<void(__fastcall*)(Ptr,float)>(mem::game+retail::Alpha)(child,0.f);
    reinterpret_cast<void(__fastcall*)(Id)>(mem::game+retail::Kill)(c.widgetSid);
    return true;
}
}
