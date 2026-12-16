#pragma once
#include "coop_revive.hpp"
#include "coop_revive_outcome.hpp"
#include "coop_death_native.hpp"
#include "failed_board_game.hpp"
#include "encounter_outcome_native.hpp"

namespace standalone::coop_revive_outcome {
namespace mem=native_join::native;
using Dispatch=void(__fastcall*)(void*,void*,void*);
inline Dispatch original{};
inline std::array<std::atomic<Id>,4> counts{};

// Both broadcast-event and the native player/AI death publishers pass through
// this routine before the event is queued or delivered to either script.
inline constexpr std::uintptr_t DispatchRva=0x1b8ada0;
using Pin=tw_player_inputs::detail::Pin;
inline constexpr std::array Pins{
    Pin{"retail event router before queue or dispatch",DispatchRva,0x1e1,0x90c099e3b1e37867ULL},
    Pin{"native event name and sender to router",0x1b8b1d0,0x129,0x8a6c26fb4f5c5879ULL},
    Pin{"broadcast router tail",0x1b8ad90,0xa,0xab160c2992de052cULL},
    Pin{"script broadcast packet to router",0x16508d5,0x78,0xf5e915082f7dd5a5ULL},
    Pin{"native player fall death event",0xb55a16,0x58,0x978aa1e7a97156aeULL},
    Pin{"native NPC death victim",0x50575c,0x5a,0xb578be4e32dfca81ULL},
    Pin{"alternate NPC death victim",0x505236,0x1a,0x7612613abddb795bULL}
};
inline bool Verify(std::uintptr_t base){
    for(const auto& p:Pins)if(!tw_player_inputs::detail::Matches(base,p))return false;
    return true;
}
inline Suppress Inspect(const Id* packet,Id kind){
    const auto now=GetTickCount64();
    const auto addr=reinterpret_cast<std::uintptr_t>(packet);
    mem::Handle sender{};Message m{kind};
    if(kind==NpcDied){
        std::int16_t count{};encounter_start::Box arg{};
        if(!mem::Read(addr+0x128,count)||count<1||count>16||!mem::Read(addr+0x28,arg)||arg.tag!=7)return Suppress::None;
        m.victim=arg.payload;
    }else{
        if(!mem::Read(addr+8,sender))return Suppress::None;
        sender.reserved=0;
        m.sender=sender.slot;m.generation=sender.generation;
    }
    coop_revive_health::CurrentCopy current;
    if(current.Resolve()&&CopyDeath(m,current.copy.actor)){
        const bool authorized=current.Released();
        if(current.Current())return authorized?Suppress::None:Suppress::Partner;
    }
    const auto state=coop_revive::channel.Inspect(now);
    if(state.terminal||!(state.armed||state.localDown||state.remoteDown))return Suppress::None;
    if(coop_revive_health::EnvironmentalDeathNotice(now,kind==NpcDied,sender,m.victim)||
       (state.localDown&&coop_revive_health::ProtectedOwner(now,sender,m.victim)))return Suppress::Patient;
    const auto lease=animation::publishedBinding.load();
    const auto link=enemies::CurrentLink();
    if(!state.negotiated||!lease||!enemies::worldActive||!link.Fresh(now)||!link.run||lease->place.start!=link.run||
       actors::departing||!animation::VerifiedPartner(lease->local,lease->partner,lease->place,lease->ticket,now))return Suppress::None;
    const auto local=encounter_outcome::ReadSeat(0,lease->local);
    const auto partner=encounter_outcome::ReadSeat(1,lease->partner);
    const auto latest=coop_revive::channel.Inspect(now);
    if(!state.binding||latest.binding!=state.binding||latest.terminal||!latest.negotiated||
       animation::publishedBinding.load()!=lease||mem::Seat(0)!=lease->local||mem::Seat(1)!=lease->partner)return Suppress::None;
    // The old placement proof can outlast removal. This path still owns
    // anonymous notices and the physical patient, never a named copy.
    const auto decision=Decide(m,local,partner,latest.armed||latest.localDown||latest.remoteDown,latest.localDown,latest.remoteDown);
    return decision==Suppress::Partner?Suppress::None:decision;
}
inline void __fastcall Deliver(void* router,void* target,void* event){
    const auto* packet=static_cast<const Id*>(event);
    if(packet&&*packet==coop_death_native::Displayed&&!coop_death_native::Event(*packet,GetTickCount64()))return;
    // Every retail event has a valid first word. Leave the hot path for all
    // other event types before doing any registry or seat lookups.
    if(packet&&(*packet==Sid("rogue-run-failed")||*packet==Sid("post-flow-complete")||*packet==failed_board::DeathCard)){
        failed_board::Event(*packet,encounter_outcome::journal.Active(),actors::encounterStart.load(),
                            native_join::shared.actorAllowed.load());
    }
    if(packet&&failed_board::guest_scores::Signal(*packet))failed_board::guest_scores::Signal(*packet,GetTickCount64());
    if(packet&&(*packet==PlayerDied||*packet==NpcDied)){
        const auto error=GetLastError();const auto decision=Inspect(packet,*packet);
        ++counts[static_cast<unsigned>(decision)];SetLastError(error);
        if(decision!=Suppress::None)return;
        if(*packet==PlayerDied&&!coop_death_native::Event(*packet,GetTickCount64()))return;
    }else if(packet&&EndsEncounter(*packet)){
        const auto error=GetLastError();const auto link=enemies::CurrentLink();
        if(link.run&&link.encounter)coop_revive::channel.CloseEncounter(link.run,link.encounter);
        else{const auto held=coop_revive::channel.Inspect(GetTickCount64());
            if(held.binding)coop_revive::channel.CloseEncounter(held.run,held.encounter);}
        SetLastError(error);
    }
    original(router,target,event);
}
inline std::string Json(){
    std::ostringstream out;out<<"{\"passedDeaths\":"<<counts[0].load()<<",\"ownerDownEvents\":"<<counts[1].load()
        <<",\"replicaDeathEvents\":"<<counts[2].load()<<",\"anonymousDownEvents\":"<<counts[3].load()<<'}';return out.str();
}
}
