// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "animation_native.hpp"

namespace standalone::player_traversal {
namespace mem=native_join::native;
inline bool Verify(std::uintptr_t base){
    for(const auto& pin:retail::traversal::Pins)if(!pin_match::Matches(base,pin))return false;
    return base!=0;
}
inline Action StateName(Id name){
    switch(name){
    case 0x15a477e9f9a165adULL:return Action::Jump;
    case 0x276ddc1c82d092caULL:return Action::Climb;
    case 0x30d1fd450727a3cbULL:return Action::Drop;
    case 0x1999418517f28100ULL:return Action::Fall;
    case 0x117429acc5213882ULL:return Action::FallingGrab;
    default:return Action::Other;
    }
}
// Read the two state names tested by retail player-in-state? without opening a VM frame.
inline Action PhysicalState(std::uintptr_t actor){
    std::uintptr_t machine{},leaf{},parent{},definition{},confirm{};Id name{};
    if(!mem::Read(actor+0x98,machine)||!machine)return Action::Other;
    Action action=Action::Other;
    if(mem::Read(machine+8,leaf)&&leaf&&mem::Read(leaf+0x18,name))action=StateName(name);
    if(action==Action::Other&&mem::Read(machine,parent)&&parent&&mem::Read(parent+0x10,definition)&&
       definition&&mem::Read(definition+0x18,name))action=StateName(name);
    return mem::Read(actor+0x98,confirm)&&confirm==machine?action:Action::Other;
}
inline Gate Decision(tw_player_root_owner::RootMode mode,Gate blocked){
    using Mode=tw_player_root_owner::RootMode;
    switch(mode){
    case Mode::Ordinary:return Gate::Ordinary;
    case Mode::ContextualDodge:return Gate::Dodge;
    case Mode::CoverImpact:return Gate::Cover;
    case Mode::KnifeImpact:return Gate::Knife;
    default:return blocked;
    }
}
using GetWorld=void*(__fastcall*)(void*,native_join::Body*);
inline GetWorld stockGetWorld{};
inline void* __fastcall ClimbRoot(void* frame,native_join::Body* out) noexcept{
    void* result=stockGetWorld(frame,out);
    const auto error=GetLastError();
    const auto lease=animation::publishedBinding.load(std::memory_order_acquire);
    const auto actor=reinterpret_cast<std::uintptr_t>(frame)-0x100;
    if(result==out&&lease&&native_join::shared.actorAllowed.load()&&mem::Seat(0)==lease->local&&
       mem::Resolve(lease->local)==actor&&mem::Resolve(lease->partner)!=actor)
        journal.NativeEntry(lease->traceId,lease->local.generation,r97_players::Micros());
    SetLastError(error);return result;
}
using PositionWriter=std::uintptr_t(__fastcall*)(std::uintptr_t,const float*);
inline PositionWriter stockPosition{};
inline std::atomic<std::uintptr_t> watchedCopy{};
inline float UnparentedY(std::uintptr_t actor){
    tw_player_root_commit::Frame f{};
    return mem::Read(actor+0x100,f)&&tw_player_root_commit::Unparented(f.parent)&&
        native_join::ValidBody(f.local)?f.local.v[1]:Missing;
}
inline std::uintptr_t __fastcall CollisionPosition(std::uintptr_t actor,const float* position) noexcept{
    if(!actor||actor!=watchedCopy.load(std::memory_order_relaxed))return stockPosition(actor,position);
    const auto incoming=GetLastError();
    const auto lease=animation::publishedBinding.load();
    const auto bound=[&]{return lease&&native_join::shared.actorAllowed.load()&&mem::Seat(1)==lease->partner&&
        mem::Resolve(lease->partner)==actor&&mem::Resolve(lease->local)!=actor;};
    const auto token=bound()?journal.Attachment(1,lease->traceId):Token{};
    Ground row{};
    if(token){row.before=UnparentedY(actor);mem::Read(reinterpret_cast<std::uintptr_t>(position)+sizeof(float),row.requested);}
    SetLastError(incoming);const auto result=stockPosition(actor,position);const auto error=GetLastError();
    if(token&&lease==animation::publishedBinding.load()&&bound()){
        row.after=UnparentedY(actor);journal.GroundWrite(token,r97_players::Micros(),row);
    }
    SetLastError(error);return result;
}
inline bool Prepare(std::uintptr_t base){
    if(!Verify(base))return false;
    stockGetWorld=reinterpret_cast<GetWorld>(base+retail::traversal::GetWorld);
    stockPosition=reinterpret_cast<PositionWriter>(base+retail::traversal::SetWorldPosition);
    return MH_CreateCallHook(reinterpret_cast<void*>(base+retail::traversal::CollisionWrite),
        reinterpret_cast<void*>(stockPosition),reinterpret_cast<void*>(&CollisionPosition))==MH_OK&&
        MH_CreateCallHook(reinterpret_cast<void*>(base+retail::traversal::RootRead),
        reinterpret_cast<void*>(stockGetWorld),reinterpret_cast<void*>(&ClimbRoot))==MH_OK;
}
}
