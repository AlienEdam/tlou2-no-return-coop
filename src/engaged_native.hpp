#pragma once
#include "engaged_interrupt.hpp"
#include "terminal_tracks.hpp"
#include "player_shot_wire.hpp"

namespace standalone::engaged {
namespace mem=native_join::native;
struct Contact {
    Window window{};
    guest_combat::Actor enemy{};
    bool attackerHost{},rescue{};
};
inline Contact Bind(Id body,mem::Handle source,Id now,GateSample* trace=nullptr){
    const Id scope=state.activeScope.load();
    if(!scope||scope!=enemies::scopeVersion.load()||!enemies::worldActive||native_join::practiceProfile)return {};
    const bool host=state.hostScope.load()==scope;
    Id local{};
    if(!mem::Read(body+0xc0,local))return {};
    if(trace)trace->local=local;
    const auto w=state.Find(scope,host,local,now,trace);
    if(!w.target)return {};
    if(trace)trace->reason="infected type";
    if(!r20_off_guard::Infected(body))return {};
    if(trace)trace->reason="source seat";
    const auto attacker=mem::Resolve(source);
    const auto physical=mem::Player(0),partner=mem::Player(1);
    if(!attacker||!physical||!partner||physical==partner||(attacker!=physical&&attacker!=partner))return {};
    const auto seat=unsigned(attacker==partner);
    const bool owner=host!=(seat!=0);
    const auto enemy=guest_combat::Identify(body);
    if(trace){trace->attacker=int(owner);trace->reason="engagement owner";}
    if(w.ownerHost==owner)return {};
    if(trace)trace->reason="generation or body identity";
    if(source.generation!=mem::Seat(seat).generation||enemy.id!=local)return {};
    const auto held=mem::Seat(seat^1u);
    const bool rescue=w.hold||r28_grab::VictimOwned(r28_grab::NativePhase(mem::game,body,enemy.handle.generation,
        mem::Resolve(held),held.generation,seat^1u));
    return {w,enemy,owner,rescue};
}
// This predicate only controls stock's reaction selection. HP, damage modifiers,
// credit, victim death, and the stock lethal finisher run on their normal paths.
inline bool Reaction(Id controller,Id event){
    if(!state.activeScope.load()||!enabled||!controller||!event)return false;
    Id body{},weapon{};mem::Handle source{};unsigned kind{};float amount{};
    const auto* origin=guest_combat::reactionSource.Get();
    const bool trace=traceGates.load(std::memory_order_relaxed);
    if(!mem::Read(controller+8,body)||!body)return false;
    const auto now=GetTickCount64(),scope=state.activeScope.load();
    GateSample sample{scope,0,now,0,0,"stock reaction","scope or identity"};
    if(!origin||body!=origin->victim){
        if(trace&&mem::Read(body+0xc0,sample.local)){
            const auto w=state.Find(scope,state.hostScope.load()==scope,sample.local,now,&sample);
            if(w.target){
                sample.reason=origin?"origin victim differs":"no reaction source";
                gateJournal.Note(sample);
            }
        }
        return false;
    }
    // The reaction controller takes a different descriptor from NPC damage.
    // Join the reaction to the same victim inside the stock attack's fiber.
    event=origin->attack;
    if(!mem::Read(event+0x18,kind)||kind!=1||!mem::Read(event+0x20,weapon)||
       guest_combat::ImpactItem(weapon)||player_shots::IsThrownItem(weapon)||weapon==player_shots::TrapMineItem||
       weapon==player_shots::ArrowExplosion||
       !mem::Read(event+8,source)||!mem::Read(event+0x40,amount)||!std::isfinite(amount)||amount<=0)return false;
    const auto c=Bind(body,source,now,trace?&sample:nullptr);
    if(!c.window.target){if(trace)gateJournal.Note(sample);return false;}
    Id component{};float hp{};
    if(!guest_combat::ReadHealth(mem::game,c.enemy,body,0,component,hp)){
        if(trace){sample.reason="health unavailable";gateJournal.Note(sample);}return false;
    }
    // Stock settles death independently of this local animation. A surviving
    // victim after an actual debit cannot be made lethal by the nominal amount.
    const bool suppressed=Suppress(c.window,c.attackerHost,Input::Melee,hp<=0,c.rescue);
    if(trace){sample.reason=suppressed?"suppressed":c.rescue?"rescue":hp<=0?"lethal":"passed";gateJournal.Note(sample);}
    return suppressed;
}
inline bool Selection(Id descriptor){
    if(!state.activeScope.load()||!enabled||!descriptor)return false;
    Id def{},name{};std::array<mem::Handle,2> actors{};
    if(!mem::Read(descriptor,def)||!def||!mem::Read(def,name)||!mem::Read(descriptor+8,actors))return false;
    const bool reaction=r97_melee::RecordedInfectedReaction(name);
    std::array<mem::Handle,2> extras{};
    if(!mem::Read(descriptor+40,extras)||mem::Resolve(extras[0])||mem::Resolve(extras[1]))return false;
    std::array<Id,2> clips{};
    const bool terminal=victim_roots::RoleClip(def,0,clips[0])&&victim_roots::RoleClip(def,1,clips[1])&&terminal_tracks::Matches(clips);
    if(reaction){
        // Stock can select the victim's flinch independently of its damage response.
        // Identify the victim in either ordered role before the constructor publishes a stage.
        for(unsigned role=0;role<actors.size();++role){
            const Id victim=mem::Resolve(actors[role]);
            if(!victim||!r20_off_guard::Infected(victim))continue;
            const Id now=GetTickCount64();
            const bool trace=traceGates.load(std::memory_order_relaxed);
            GateSample sample{state.activeScope.load(),0,now,0,0,"native reaction commit","scope or identity"};
            const auto c=Bind(victim,actors[role^1u],now,trace?&sample:nullptr);
            bool blocked=false;
            if(c.window.target){
                Id component{};float hp{};
                if(guest_combat::ReadHealth(mem::game,c.enemy,victim,0,component,hp)){
                    const bool lethal=terminal||c.window.terminal||hp<=0;
                    blocked=Suppress(c.window,c.attackerHost,Input::Melee,lethal,c.rescue);
                    sample.reason=blocked?"suppressed":c.rescue?"rescue":lethal?"lethal":"passed";
                }else sample.reason="health unavailable";
            }
            if(trace){sample.move=name;sample.blocked=int(blocked);gateJournal.Note(sample);}
            return blocked;
        }
        return false;
    }
    const auto body=mem::Resolve(actors[1]);if(!body)return false;
    if(!terminal&&!player_dodge::FinisherStage(name,def)&&!player_dodge::SignedFinisher(name))return false;
    const auto now=GetTickCount64();
    const bool trace=traceGates.load(std::memory_order_relaxed);
    GateSample sample{state.activeScope.load(),0,now,0,0,"native finisher commit","scope or identity"};
    const auto c=Bind(body,actors[0],now,trace?&sample:nullptr);
    const bool blocked=Suppress(c.window,c.attackerHost,Input::Finisher,terminal,c.rescue);
    if(trace){
        sample.move=name;sample.blocked=int(blocked);
        if(c.window.target)sample.reason=blocked?"suppressed":c.rescue?"rescue":terminal?"lethal":"passed";
        gateJournal.Note(sample);
    }
    return blocked;
}
}

