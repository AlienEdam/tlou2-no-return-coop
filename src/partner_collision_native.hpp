// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_collision.hpp"
#include "tw_player_root_commit.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <array>
#include <atomic>
#include <mutex>

namespace standalone::partner_collision::native {
namespace mem=native_join::native;
using Point=std::array<float,4>;
using Pin=tw_player_inputs::detail::Pin;
inline constexpr Pin Pins[]{
    {"GroundCaller",0xc3e665,17,0x2d6afa43741a6914ULL},
    {"OrdinaryEarlyVel",0xc3e724,17,0x6764cee7f68ee16bULL},
    {"OrdinarySteeredVel",0xc3eaaf,19,0x2d1e3b8ce0069f67ULL},
    {"OrdinaryBlendVel",0xc3f070,20,0x9509647065676f3eULL},
    {"OrdinaryDrivenVel",0xc3f203,19,0xfecfd099e765813bULL},
    {"OrdinaryRootVel",0xc3f435,22,0x2b6f3c26465f9376ULL},
    {"OrdinaryEarlyStep",0xc3eb38,56,0x55f441491f26c895ULL},
    {"OrdinaryDrivenStep",0xc3f2ce,55,0x990d645a38d76d22ULL},
    {"OrdinaryRootStep",0xc3f4ef,68,0x5d52e84e1faa6bfdULL},
    {"VelocitySetter",0x1d379f0,13,0xe752ce1d5036305fULL},
    {"GroundSolver",0x1d35690,112,0xf5df3b623e493a6fULL},
    {"SolverUsesDisplacement",0x1d3ad3d,38,0x11fe3ce0ee34fdf3ULL},
    {"ClampRunsBeforeWorld",0x1d3af57,51,0x20c13e75c1dae961ULL},
    {"NativeRadius",0xc93402,53,0xc40e87929b93a590ULL},
    {"EffectiveRadius",0xb451f0,30,0xfced08ce23ee57f3ULL},
    {"WorldRadius",0x1d2f15d,21,0x55c82d3bfbe3e0acULL},
    {"OwnedShapeConstructor",0xb45980,120,0xf2045aa67f17133fULL},
    {"OwnedShapePolicy",0xb45210,312,0x60ca72937b6657ffULL},
    {"PlayerScale",0xda7960,9,0x4c242c04988d12d4ULL},
    {"StanceResource",0x1340d70,46,0x9eb8ecf60cf88d64ULL}
};
inline constexpr std::array<std::uintptr_t,5> VelocityCalls{0xc3e730,0xc3eabd,0xc3f07f,0xc3f211,0xc3f446};
inline constexpr std::array<std::uintptr_t,3> StepCalls{0xc3eb6b,0xc3f300,0xc3f52e};
inline constexpr std::uintptr_t VelocityRva=0x1d379f0,StepRva=0x1d35690,ControllerTable=0x2ca41e8,
    ShapeTable=0x2ca4330,Radius=0xb451f0,ShapeRadius=0xb45210;
struct Pair {
    Id session{},lease{},look{};std::uint32_t stream{},life{};
    mem::Handle owner{},other{};
    bool operator==(const Pair&)const=default;
};
struct Witness {Pair pair{};Motion peer{};};
inline Witness contact{};
inline std::mutex contactLock;
inline std::atomic<bool> installed{},armed{};
inline std::atomic<Id> velocityStops{},stepStops{};
using VerifyRoom=bool(*)(const Pair&,std::uintptr_t,std::uintptr_t,Id,Id);
inline VerifyRoom inRoom{};
inline void Clear(){
    if(!armed.load(std::memory_order_acquire))return;
    std::lock_guard lock(contactLock);contact={};armed.store(false,std::memory_order_release);
}
inline void Publish(const Pair& pair,const Sample& sample){
    if(!installed.load(std::memory_order_acquire)||!pair.session||!pair.lease||!pair.look||!pair.stream||!pair.owner.generation||!pair.other.generation||
       pair.owner==pair.other||!sample.seq||!sample.received||!Finite(sample.position)){Clear();return;}
    std::lock_guard lock(contactLock);
    if(contact.pair!=pair){contact={};contact.pair=pair;}
    contact.peer.Update(sample);armed.store(true,std::memory_order_release);
}
inline bool Verify(std::uintptr_t base){
    if(!base)return false;
    for(const auto& pin:Pins)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    return tw_player_locator::MatchImagePointers(base,[&](std::uintptr_t code){
        std::uintptr_t a{},b{},scale{};
        return mem::Read(base+ControllerTable+0x78,a)&&a==code+Radius&&mem::Read(base+ShapeTable+0x40,b)&&b==code+ShapeRadius&&
            mem::Read(base+tw_player_locator::PlayerVtable+0xb30,scale)&&scale==code+0xda7960;
    });
}
inline bool Typed(std::uintptr_t controller,std::uintptr_t actor,mem::Handle expected){
    std::uintptr_t table{},owned{},slot{},object{},actorTable{},scaleMethod{};std::uint32_t generation{};
    return controller&&actor&&mem::Read(actor+0x50c0,owned)&&owned==controller&&
        mem::Read(controller,table)&&table==mem::game+ControllerTable&&mem::Read(controller+0xb0,slot)&&slot==expected.slot&&
        mem::Read(controller+0xb8,generation)&&generation==expected.generation&&mem::Read(slot+8,object)&&object==actor&&
        mem::Read(actor,actorTable)&&actorTable&&mem::Read(actorTable+0xb30,scaleMethod)&&scaleMethod==mem::game+0xda7960;
}
inline bool Width(std::uintptr_t controller,float& radius){
    // This is the same no-shrink query used by the stock world sweep. Keep the
    // shape implementation and override typed before calling the retail method.
    std::uintptr_t shape{},table{};mem::Handle body{},owner{};float configured{};
    if(!mem::Read(controller+0x6a8,shape)||!shape||!mem::Read(shape,table)||table!=mem::game+ShapeTable||
       !mem::Read(controller+0xb0,body)||!mem::Read(shape+8,owner)||owner.slot!=body.slot||owner.generation!=body.generation||
       !mem::Read(controller+0x6a0,configured)||!SoundRadius(configured))return false;
    using ReadRadius=float(__fastcall*)(std::uintptr_t,bool);
    __try{radius=reinterpret_cast<ReadRadius>(mem::game+Radius)(controller,false);}
    __except(NR_FREEZE_FILTER(87,EXCEPTION_EXECUTE_HANDLER)){return false;}
    return SoundRadius(radius);
}
inline bool Correct(std::uintptr_t controller,const Point* input,bool velocity,Point& output){
    if(!installed.load(std::memory_order_acquire)||!armed.load(std::memory_order_acquire)||!inRoom||!input)return false;
    Point source{};if(!mem::Read(reinterpret_cast<std::uintptr_t>(input),source)||(source[0]==0&&source[2]==0))return false;
    Witness proof;{std::lock_guard lock(contactLock);proof=contact;}
    const auto now=GetTickCount64(),local=mem::Resolve(proof.pair.owner),other=mem::Resolve(proof.pair.other);
    if(!local||!other||local==other||now<proof.peer.last.received||now-proof.peer.last.received>FreshMs||
       !Typed(controller,local,proof.pair.owner)||mem::Seat(0)!=proof.pair.owner||mem::Seat(1)!=proof.pair.other)return false;
    // Grounded owners have an unparented frame. Lifts and scripted attachments
    // keep their own motion. A generation-checked world root anchors our step.
    tw_player_root_commit::Frame frame{},partnerFrame{};
    if(!mem::Read(local+0x100,frame)||!tw_player_root_commit::Unparented(frame.parent)||!native_join::ValidBody(frame.local))return false;
    const Vec at{frame.local.v[0],frame.local.v[1],frame.local.v[2]};
    const auto sep=Sub(at,proof.peer.last.position);
    float seconds{};if(!tw_player_inputs::FrameDelta(seconds))return false;
    const Vec raw{source[0],source[1],source[2]};const auto step=velocity?Scale(raw,seconds):raw;
    if(!Finite(step)||std::abs(step.y)>3.)return false;
    const auto travel=std::sqrt(Dot(step,step));
    const auto reach=2.5+travel+.240*std::sqrt(Dot(proof.peer.velocity,proof.peer.velocity));
    if(travel>LongestGroundStep||Dot(sep,sep)>reach*reach||std::abs(sep.y)>4.)return false;
    std::uintptr_t partnerController{};
    if(!mem::Read(other+0x100,partnerFrame)||!tw_player_root_commit::Unparented(partnerFrame.parent)||
       !mem::Read(other+0x50c0,partnerController)||controller==partnerController||!Typed(partnerController,other,proof.pair.other)||
       !inRoom(proof.pair,local,other,now,proof.peer.last.sourceUs))return false;
    float r1{},r2{};if(!Width(controller,r1)||!Width(partnerController,r2))return false;
    const auto result=Limit(at,step,r1,r2,proof.peer,now,seconds);
    if(!result.clipped)return false;
    const auto value=velocity?Scale(result.step,1./seconds):result.step;
    // An incoming retire or new life may invalidate the frame during the native
    // shape reads. Recheck both the exact signed state and its local incarnation.
    {std::lock_guard lock(contactLock);if(contact.pair!=proof.pair||contact.peer.last.seq!=proof.peer.last.seq)return false;}
    if(!inRoom(proof.pair,local,other,now,proof.peer.last.sourceUs)||!Typed(controller,local,proof.pair.owner)||
       mem::Seat(0)!=proof.pair.owner||mem::Seat(1)!=proof.pair.other)return false;
    output=source;output[0]=value.x;output[2]=value.z;return true;
}
using VelocityFn=void(__fastcall*)(std::uintptr_t,const Point*);
using StepFn=void(__fastcall*)(std::uintptr_t,const char*,unsigned,const char*,const Point*,const Point*);
inline VelocityFn stockVelocity{};
inline StepFn stockStep{};
inline void __fastcall Velocity(std::uintptr_t ctrl,const Point* v){
    const auto error=GetLastError();alignas(16) Point result{};
    const bool clip=Correct(ctrl,v,true,result);
    if(clip)++velocityStops;SetLastError(error);stockVelocity(ctrl,clip?&result:v);
}
inline void __fastcall Step(std::uintptr_t ctrl,const char* src,unsigned line,const char* caller,const Point* v,const Point* facing){
    const auto error=GetLastError();alignas(16) Point result{};
    const bool clip=Correct(ctrl,v,false,result);
    if(clip)++stepStops;SetLastError(error);stockStep(ctrl,src,line,caller,clip?&result:v,facing);
}
template<class AddHook,class RemoveHook> inline bool RegisterSites(std::uintptr_t base,AddHook add,RemoveHook remove){
    std::array<std::uintptr_t,VelocityCalls.size()+StepCalls.size()> created{};std::size_t count{};
    const auto group=[&](const auto& sites,std::uintptr_t callee,void* adapter){
        for(const auto site:sites){
            if(!add(base+site,base+callee,adapter))return false;
            created[count++]=base+site;
        }
        return true;
    };
    if(group(VelocityCalls,VelocityRva,reinterpret_cast<void*>(&Velocity))&&
       group(StepCalls,StepRva,reinterpret_cast<void*>(&Step)))return true;
    while(count)remove(created[--count]);
    return false;
}
inline bool Prepare(std::uintptr_t base,VerifyRoom room){
    if(!room||!Verify(base))return false;
    stockVelocity=reinterpret_cast<VelocityFn>(base+VelocityRva);stockStep=reinterpret_cast<StepFn>(base+StepRva);
    if(!RegisterSites(base,[](auto at,auto target,void* adapter){
        return MH_CreateCallHook(reinterpret_cast<void*>(at),reinterpret_cast<void*>(target),adapter)==MH_OK;
    },[](auto at){MH_RemoveHook(reinterpret_cast<void*>(at));}))return false;
    inRoom=room;installed.store(true,std::memory_order_release);return true;
}
inline std::string Status(){
    return "{\"physicalVelocityClipped\":"+std::to_string(velocityStops.load())+",\"physicalStepClipped\":"+std::to_string(stepStops.load())+"}";
}
}

