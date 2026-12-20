#pragma once
#include "hostage_release.hpp"
#include "shield_state.hpp"
#include "captive_entry.hpp"
#include "peer_death_damage.hpp"

namespace standalone::hostage_release {
namespace mem=native_join::native;
namespace gc=guest_combat;
namespace vr=victim_roots;
inline bool supported{};
inline void Verify(U image){
    constexpr auto p=retail::shield::EndDispatch;
    U symbol{};
    supported=shield_trace::verified&&mem::Read(image+retail::shield::EndSymbol,symbol)&&
        symbol==nr_runner::Sid("player-end-meatshield")&&pin_match::Strict(image+p.rva,p.size,p.expected);
}
// The stock script resolves its own player. Do not call it for the other seat.
inline U Physical(){
    using Resolve=U(__fastcall*)();
    __try{return reinterpret_cast<Resolve>(mem::game+retail::shield::PhysicalPlayer)();}
    __except(NR_FREEZE_FILTER(194,r15_context::NativeException(GetExceptionCode()))){return 0;}
}
inline Sample Read(){
    const auto version=enemies::scopeVersion.load();
    if(!supported||!version||!native_join::shared.actorAllowed||native_join::practiceProfile||!enemies::worldActive)return {};
    const auto seat=mem::Seat(0);
    const auto player=mem::Resolve(seat);
    const auto h=shield_trace::Holder(player);
    if(h.state!=shield_trace::Yes||h.zero==shield_trace::Unknown||!player||h.victim.live==player)return {};
    const auto link=enemies::CurrentLink();
    const auto row=enemies::book.SelectionView(h.id);
    const auto& k=row.key;
    if(!link.Fresh(GetTickCount64())||!k||k.run!=link.run||k.encounter!=link.encounter||k.id!=h.id||
       !row.paired||row.friendly||!row.peerId||(!row.alive&&!row.killed)||
       (link.host&&row.observedHostGeneration&&row.observedHostGeneration!=h.victim.generation))return {};
    const auto partner=mem::Player(1);
    if(!partner||partner==player||h.victim.live==partner)return {};
    const gc::Actor captive{{h.victim.slot,h.victim.generation},h.id};
    U component{};float hp{};
    if(!gc::ReadHealth(mem::game,captive,h.victim.live,0,component,hp)||practice::Exact(h.id,component)||
       (hp==0)!=(h.zero==shield_trace::Yes)||version!=enemies::scopeVersion.load()||
       mem::Seat(0)!=seat||mem::Resolve(seat)!=player)return {};
    const Key key{gc::Scope(link),{k.spawner,k.occurrence,link.host?row.peerId:h.id,link.host?h.id:row.peerId},
        {k.book,h.victim.generation,h.victim.slot,component}};
    return {{key,version,player,seat.slot,seat.generation,h.controller,h.link.slot,h.link.generation,
        h.link.live,h.victim.live,h.family,link.host},hp==0};
}
// A carry may outlive the opening. A new attack, reverse grab or finisher
// must never be interrupted just because the shield link has not cleared yet.
inline bool Compatible(const Grip& g,bool beforeDeath){
    const auto holder=gc::Identify(g.player);
    const auto victim=gc::Identify(g.body);
    if(!holder.id||holder.handle.slot!=g.playerSlot||holder.handle.generation!=g.playerGeneration||
       victim.id!=(g.host?g.key.target.hostId:g.key.target.guestId)||victim.handle.slot!=g.key.victim.entry||
       victim.handle.generation!=g.key.victim.generation)return false;
    const vr::Pair pair{{},0,holder,victim,g.player,g.body};
    const auto allowed=[&](const gc::Actor& a,U body){
        vr::Action act{};
        if(!vr::ReadCurrent(a,body,act))return false;
        if(!act.instance)return true;
        return player_dodge::PairRoles(act,pair)&&!gc::TerminalMove(act.name)&&
            carry::Opening(tw_player_dodge_root::CurrentDefinition(act));
    };
    return allowed(holder,g.player)&&(!beforeDeath||allowed(victim,g.body));
}
inline bool Holding(const Key& key,bool host){
    if(!watch.Matches(key,host))return false;
    const auto s=Read();
    return !s.zero&&s.grip==watch.live&&Compatible(s.grip,true)&&Read().grip==s.grip;
}
inline void Begin(bool active){
    watch.Begin(active?Read():Sample{});
}
inline void Finish(void* context){
    enemies::Game game{context};
    watch.Finish(Read,[&](const Grip& g){
        const auto id=g.host?g.key.target.hostId:g.key.target.guestId;
        if(peer_death_damage::Resolve(mem::game,id)!=g.body||!Compatible(g,false))return false;
        const auto life=game.ReadEnemyLife(id);
        return !game.Faulted()&&!life.alive&&life.killed&&Physical()==g.player&&Compatible(g,false);
    },[&](const Grip&){
        U out[2]{};
        nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(mem::game+retail::shield::End),out,0,nullptr,context);
    });
}
}
