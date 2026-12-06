#pragma once
#include "enemy_wound_wire.hpp"
#include "enemy_wound_pins.hpp"
#include "enemies.hpp"
#include "guest_combat.hpp"

namespace standalone::enemy_wounds {
namespace mem=native_join::native;
inline Decision CheckNative(const Body& saved){
    if(!saved)return Decision::Pending;
    Id id{};std::uint32_t generation{};std::uint8_t flags{};
    if(!mem::Read(saved.actor+0xc0,id)||!mem::Read(saved.actor+0x94,generation)||!mem::Read(saved.actor+0x0c,flags))return Decision::Pending;
    if(id!=saved.key.id||generation!=saved.generation||(flags&1))return Decision::Refused;
    const auto who=guest_combat::Identify(saved.actor);
    if(!who.id)return Decision::Pending;
    return who.id==saved.key.id&&who.handle.generation==saved.generation&&who.handle!=mem::Seat(0)&&who.handle!=mem::Seat(1)?
        Decision::Presented:Decision::Refused;
}
inline bool RouteCapture(std::uintptr_t shooter,std::uintptr_t victim,const Outcome& outcome,Id now){
    const auto epoch=enemies::scopeVersion.load();
    const auto link=enemies::CurrentLink();
    if(!enemies::worldActive||!native_join::shared.actorAllowed||!link.Fresh(now)||mem::Player(0)!=shooter)return false;
    const auto actor=guest_combat::Identify(victim);
    if(!actor.id||actor.handle==mem::Seat(0)||actor.handle==mem::Seat(1))return false;
    const auto row=enemies::FindLocal(actor.id);const auto target=Target(row,link.host);
    if(!target||CheckRow(row,link,target)!=Decision::Presented)return false;
    const auto saved=pins.Lookup(row.key,epoch);
    if(saved.key?(saved.refused||saved.actor!=victim||saved.generation!=actor.handle.generation):
       (!row.alive||enemies::SourceKey(link.host,victim,actor.id,actor.handle.generation,now)!=row.key))return false;
    if(!actor.Matches(victim)||epoch!=enemies::scopeVersion.load()||mem::Player(0)!=shooter)return false;
    return channel.Queue(Scope(link),target,outcome,now,actor.handle.generation)!=0;
}
inline void EnableCapture(unsigned mask=3){routeCapture.store(RouteCapture,std::memory_order_release);channel.SetLocalFeatures(mask);}
template<class Show> void Present(void* context,Id now,Show&& show){
    if(!context||!enemies::worldActive||!native_join::shared.actorAllowed)return;
    channel.Drain(now,[&](const Header& h,const Outcome& fields,Id epoch,std::uint32_t& generation){
        const auto link=enemies::CurrentLink();
        if(!link.Fresh(now)||epoch!=enemies::scopeVersion.load()||Scope(link)!=h.scope)return Decision::Pending;
        const auto row=enemies::book.TrialView(h.target.spawner,h.target.occurrence);
        const auto verdict=CheckRow(row,link,h.target);
        if(verdict!=Decision::Presented)return verdict;
        const auto body=pins.Lookup(row.key,epoch);
        generation=body.generation;
        if(body.refused)return Decision::Refused;
        if(!body)return Decision::Pending;
        const auto native=CheckNative(body);if(native!=Decision::Presented)return native;
        if(!channel.Current(h,epoch,GetTickCount64())||epoch!=enemies::scopeVersion.load())return Decision::Pending;
        const auto final=enemies::book.TrialView(h.target.spawner,h.target.occurrence);
        if(final.key!=row.key||CheckRow(final,link,h.target)!=Decision::Presented)return Decision::Refused;
        const auto recheck=CheckNative(body);if(recheck!=Decision::Presented)return recheck;
        const Presenting replay;return show(body.actor,fields);
    });
}
}
