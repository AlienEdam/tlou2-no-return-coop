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
inline Gate Decision(tw_player_root_owner::RootMode rootMode,Gate blocked){
    using Mode=tw_player_root_owner::RootMode;
    switch(rootMode){
    case Mode::Ordinary:return Gate::Ordinary;
    case Mode::ContextualDodge:return Gate::Dodge;
    case Mode::CoverImpact:return Gate::Cover;
    case Mode::KnifeImpact:return Gate::Knife;
    default:return blocked;
    }
}
using GetWorld=void*(__fastcall*)(void*,native_join::Body*);
inline GetWorld stockGetWorld{};
struct ClimbCall {std::uintptr_t out{},actor{};Id lease{},entryUs{};unsigned generation{};};
inline thread_local ClimbCall climbCall{};
inline void* __fastcall ClimbRoot(void* frame,native_join::Body* out) noexcept{
    void* result=stockGetWorld(frame,out);
    const auto error=GetLastError();
    const auto lease=animation::publishedBinding.load(std::memory_order_acquire);
    const auto actor=reinterpret_cast<std::uintptr_t>(frame)-0x100;
    climbCall={};
    if(result==out&&out&&lease&&native_join::shared.actorAllowed.load()&&mem::Seat(0)==lease->local&&
       mem::Resolve(lease->local)==actor&&mem::Resolve(lease->partner)!=actor){
        const auto us=r97_players::Micros();
        climbCall={reinterpret_cast<std::uintptr_t>(out),actor,lease->traceId,us,lease->local.generation};
        journal.NativeEntry(lease->traceId,lease->local.generation,us);
    }
    SetLastError(error);return result;
}
using SendEvent=std::uintptr_t(__fastcall*)(void*,const char*,std::uintptr_t,std::uintptr_t,void*,unsigned);
inline SendEvent stockEvent{};
inline std::uintptr_t vaultLabel{},clamberLabel{};
inline std::uintptr_t __fastcall ClimbEvent(void* receiver,const char* label,std::uintptr_t third,
        std::uintptr_t fourth,void* pose,unsigned flags) noexcept{
    const auto saved=climbCall;climbCall={};
    const auto result=stockEvent(receiver,label,third,fourth,pose,flags);
    const auto error=GetLastError();
    // Retail passes [rbp+0x10] to the root read and [rbp+0x2e0] to its selected event.
    // Both that activation and the physical actor lease must agree.
    const auto name=reinterpret_cast<std::uintptr_t>(label);
    if(saved.out&&reinterpret_cast<std::uintptr_t>(pose)==saved.out+0x2d0&&(name==vaultLabel||name==clamberLabel)){
        const auto lease=animation::publishedBinding.load();
        if(lease&&lease->traceId==saved.lease&&lease->local.generation==saved.generation&&native_join::shared.actorAllowed&&
           mem::Seat(0)==lease->local&&mem::Resolve(lease->local)==saved.actor&&mem::Resolve(lease->partner)!=saved.actor)
            journal.StockEvent(saved.lease,saved.generation,saved.entryUs,name==vaultLabel?Action::Vault:Action::Clamber);
    }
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
    callbackClock=&r97_players::Micros;
    stockEvent=reinterpret_cast<SendEvent>(base+retail::traversal::SendEvent);
    vaultLabel=base+retail::traversal::VaultLabel;clamberLabel=base+retail::traversal::ClamberLabel;
    stockGetWorld=reinterpret_cast<GetWorld>(base+retail::traversal::GetWorld);
    stockPosition=reinterpret_cast<PositionWriter>(base+retail::traversal::SetWorldPosition);
    return MH_CreateCallHook(reinterpret_cast<void*>(base+retail::traversal::EventCall),
        reinterpret_cast<void*>(stockEvent),reinterpret_cast<void*>(&ClimbEvent))==MH_OK&&
        MH_CreateCallHook(reinterpret_cast<void*>(base+retail::traversal::CollisionWrite),
        reinterpret_cast<void*>(stockPosition),reinterpret_cast<void*>(&CollisionPosition))==MH_OK&&
        MH_CreateCallHook(reinterpret_cast<void*>(base+retail::traversal::RootRead),
        reinterpret_cast<void*>(stockGetWorld),reinterpret_cast<void*>(&ClimbRoot))==MH_OK;
}
}
