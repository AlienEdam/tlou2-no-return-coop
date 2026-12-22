// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "enemy_ping_reticle.hpp"
#include "enemy_ping_hud_pins.hpp"
#include "perception_native.hpp"
#include "enemy_ping_stock.hpp"
#include "enemy_ping_marker.hpp"
#include "guest_hit_owners.hpp"
#include <bit>
#include <initializer_list>

namespace standalone::enemy_ping_hud {
namespace mem = native_join::native;
namespace input = tw_player_inputs::detail;

inline bool Verify(std::uintptr_t image) {
    for (const auto& binding : retail::Bindings) {
        if (!input::Matches(image,binding.entry) || !input::Matches(image,binding.registration))
            return false;
    }
    return input::Matches(image,input::ContextPlayer)&&enemy_ping_stock::retail::Verify(image);
}

struct CoverStats {std::atomic<Id> presses{},broad{},center{},edge{},misses{};};
inline CoverStats cover;
class Game {
    void* vm_;
    const nr_enemy::Link& link_;
public:
    static bool ReadPool(bool previous, RayPool& out) {
        unsigned active{}, confirmed{};
        if (!mem::Read(mem::game+r17_perception::RayFrame,active) || active > 1) return false;
        const auto index = previous ? active^1u : active;
        if (!mem::Read(mem::game+r17_perception::RayFirst+4*index,out.first) ||
            !mem::Read(mem::game+r17_perception::RayCount+4*index,out.count) ||
            !mem::Read(mem::game+r17_perception::RayFrame,confirmed) ||
            confirmed != active || out.count > 200) return false;
        out.current = active;
        return true;
    }
private:
    bool Call(retail::Native which, std::initializer_list<Id> args, Id& result) const {
        alignas(16) Id out[2]{};
        const auto fn = reinterpret_cast<nr_enemy::Native>(mem::game+retail::Bindings[which].entry.rva);
        if (!nr_enemy::GuardedNative(fn,out,args.size(),args.begin(),vm_)) return false;
        result = out[0];
        return true;
    }
    static constexpr Id Float(float value) { return std::bit_cast<std::uint32_t>(value); }
public:
    Game(void* vm,const nr_enemy::Link& link):vm_(vm),link_(link) {}
    bool ButtonDown(bool& down) const {
        Id value{};
        if (!Call(retail::Button,{nr_runner::Sid("flashlight-toggle")},value) || value > 1)
            return false;
        down = value != 0;
        return true;
    }
    bool Aiming() const {
        Id value{};
        return Call(retail::Aim,{},value) && value == 1;
    }
    bool StartCast(CastTicket& ticket) const {
        ++cover.presses;Id frame{},origin{};
        RayPool initial{};
        if(!Call(retail::Frame,{},frame)||!ReadPool(false,initial)||initial.count==200||
           !Call(retail::Reticle,{},origin)||!origin)return false;
        ticket={frame,initial.current,0};
        for(const auto& probe:CoverProbes){
            RayPool before{},after{};Id forward{},end{},number{};
            if(!ReadPool(false,before)||before.current!=initial.current||before.first!=initial.first||before.count==200||
               !Call(retail::Vector,{Float(probe.side),Float(probe.up),Float(60),Float(1),0},forward)||!forward||
               !Call(retail::Offset,{origin,forward},end)||!end||
               !Call(retail::Cast,{origin,end,Float(probe.radius),nr_runner::Sid("player"),0x107},number)||
               !ReadPool(false,after)||!OwnsNewTicket(before,after,number))break;
            ticket.probes[ticket.count++]=static_cast<unsigned>(number);
        }
        ticket.number=ticket.probes[0];return ticket.count!=0;
    }
    Poll PollCast(const CastTicket& ticket, Id& hit) const {
        hit=0;Id frame{};RayPool previous{};
        if(!Call(retail::Frame,{},frame)||!ReadPool(true,previous))return Poll::Finished;
        const auto phase=Phase(ticket,frame,previous.current);
        if(phase==PhysicsPhase::Waiting)return Poll::Waiting;
        if(phase!=PhysicsPhase::Previous||ticket.count>CoverProbes.size())return Poll::Finished;
        std::array<ProbeHit,CoverProbes.size()> hits{};
        for(unsigned i=0;i<ticket.count;++i){
            const auto number=ticket.probes[i];
            if(nr_runner::RayInPreviousFrame(ticket.pool,previous.current,number,previous.first,previous.count))
                hits[i].checked=Call(retail::Hit,{number},hits[i].object);
        }
        const auto choice=CoveredTarget(hits,[&](Id sid){
            if(enemy_ping::FromLocal(enemies::book,link_,sid))return UnderReticle::Hostile;
            if(enemies::book.Local(sid).key)return UnderReticle::ExcludedActor;
            for(unsigned seat=0;seat<2;++seat){Id playerId{};const auto actor=mem::Player(seat);
                if(actor&&mem::Read(actor+0xc0,playerId)&&sid==playerId)return UnderReticle::ExcludedActor;}
            return UnderReticle::World;
        });
        hit=choice.object;
        if(hit){if(choice.probe<2)++(choice.probe?cover.center:cover.broad);else ++cover.edge;}
        else ++cover.misses;
        return Poll::Finished;
    }
};

// These entry points run on the serialized ServiceEnemies callback. Its caller already
// owns the idle retail script fiber and a nested r15_context::Scope would reject every call.
inline Reticle reticle;
inline enemy_ping::MarkerAnchors<guest_combat::Actor> markers;
inline enemy_ping::VisibleChildren<enemy_ping_stock::Child> visible;
inline bool clearVisible{};
inline void EndFrame(void* vm){
    if(!visible.Any()||!vm||!r15_context::OwnsIdleFrame())return;
    visible.Finish([&](const auto& child){enemy_ping_stock::Retire(vm,child);},clearVisible);clearVisible=false;
}
inline void Cancel(void* vm=nullptr,bool roomChanged=false){
    reticle.Reset();if(roomChanged)markers.Clear();clearVisible=visible.Any();
    if(clearVisible&&vm&&r15_context::OwnsIdleFrame()&&!mem::Paused())EndFrame(vm);
}
inline Id Acquire(void* vm, const enemy_ping::Room& room, Id now) {
    const Id scope=room.generation;
    if (!vm || !scope || !mem::game || input::image != mem::game) {
        Cancel();
        return 0;
    }
    if (!r15_context::OwnsIdleFrame()) return 0;
    const auto seat = mem::Seat(0);
    const auto body = mem::Resolve(seat);
    if (!body) { Cancel(); return 0; }
    // Named player input and the reticle must come from this PC's human, on both roles.
    Game game(vm,room.link);
    // A different script fiber can collect last frame's camera query: the physics ticket
    // already stores the local reticle and the hit getter takes only that ticket.
    const Id hit = reticle.Tick(game,scope,{seat.slot,seat.generation},now,input::IsLocalContext(body));
    if (hit && (mem::Seat(0) != seat || mem::Resolve(seat) != body)) {
        Cancel();
        return 0;
    }
    return hit;
}
inline std::pair<guest_combat::Actor,std::uintptr_t> BindTarget(void* vm,Id sid){
    if(!r17_perception::CanUseProcessManager(mem::game))return {};
    const auto native=nr_enemy::Adapter(mem::game,vm).IdentityBinding(sid);
    if(!native||native.id!=sid)return {};
    const auto actor=guest_combat::Identify(native.actor);
    if(actor.id!=sid||actor.handle.generation!=native.generation||
       (enemies::book.HasNamedBodies()&&!enemies::FindActor(actor).key))return {};
    return {actor,native.actor};
}
inline bool Show(void* vm,const enemy_ping::Visual& mark,Id now,unsigned ageMs) {
    if(!vm||!mem::game||!r15_context::OwnsIdleFrame())return false;
    if(clearVisible)EndFrame(vm);
    return markers.Present(mark,now,ageMs,[&](Id sid){return BindTarget(vm,sid);},
    [](const guest_combat::Actor& actor,std::uintptr_t body){return actor.Matches(body);},
    [&](const guest_combat::Actor& actor,float){
        enemy_ping_stock::Child child{};
        if(!enemy_ping_stock::Draw(vm,actor.handle,actor.id,child))return false;
        visible.Keep(mark.body.slot,child,[&](const auto& old){enemy_ping_stock::Retire(vm,old);});return true;
    });
}
}
