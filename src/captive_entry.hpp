#pragma once
#include "captive_sync.hpp"

namespace standalone::carry {
namespace mem=native_join::native;
namespace pd=player_dodge;
namespace vr=victim_roots;
namespace gc=guest_combat;

inline std::atomic<U> refused{},aborted{},failedExit{},placements{},releases{};
inline bool Opening(U definition){
    U mask{},first{},second{};
    if(!definition||!mem::Read(definition+0x60,mask)||!vr::RoleClip(definition,0,first)||
       !vr::RoleClip(definition,1,second)||terminal_tracks::Matches({first,second}))return false;
    // The stock shield predicate checks the player-first definition and its second role.
    return (mask&(1ULL<<51))!=0;
}
inline bool Confirmed(const Receipt& r,const Attack& a,const Guard& local,
                      U partnerSlot,U partnerGeneration){
    return r.episode&&r.episode==a.episode&&r.move==a.move&&r.npc.life==a.life&&
        r.holderSlot==partnerSlot&&r.holderGeneration==partnerGeneration&&
        r.npc.scope==local.scope&&r.npc.book==local.book&&r.npc.life==local.life&&
        r.npc.slot==local.slot&&r.npc.generation==local.generation;
}
inline Receipt AttackState(U scope,Life key,unsigned slot){
    const auto r=slot<attacking.size()?attacking[slot].load():Receipt{};
    const auto end=r97_melee::victimRoots.EndedThrough(scope,Target(key));
    if(end&&(r.npc.scope!=scope||r.npc.life!=key||r.episode<=end))return {{key,scope},0,0,end};
    return r;
}
inline Attack Report(const Received& peer,U now,U scope,Life key,const Receipt& r){
    const auto a=peer.Fresh(now)&&now<peer.reportUntil?peer.frame.Against(key):Attack{};
    if(r.npc.scope==scope&&r.npc.life==key&&(a.episode<r.episode||(a.episode==r.episode&&!r.npc.until)))return {};
    return a;
}
inline bool RefuseOpening(const std::array<mem::Handle,2>& roles,U body,U definition,U now){
    const auto version=enemies::scopeVersion.load();
    if(!version||!body||!enemies::worldActive||!native_join::shared.actorAllowed||native_join::practiceProfile||
       !vr::SameHandle(roles[0],mem::Seat(0))||pd::replay.Current()||vr::expected.Current()||
       !gc::InfectedHealthTarget(mem::game,body)||!r97_melee::playerDodges.SupportsCarry(version))return false;
    const auto link=enemies::CurrentLink();
    const auto peer=channel.Read(version);
    if(!link.Fresh(now))return false;
    const auto player=gc::Identify(mem::Resolve(roles[0])),enemy=gc::Identify(body);
    if(!player.id||!enemy.id||!vr::SameHandle(roles[1],enemy.handle)||
       !Opening(definition))return false;
    const auto v=enemies::book.SelectionView(enemy.id);
    const auto key=gc::captive::Key(v,link.host);
    const auto partner=mem::Seat(1);
    if(v.slot>=attacking.size())return false;
    const auto r=AttackState(version,key,v.slot);
    const auto attack=Report(peer,now,version,key,r);
    const Guard binding{key,version,v.key.book,enemy.handle.slot,enemy.handle.generation};
    // Either signed stream can arrive first. A receipt alone expires from its original arrival.
    if(!attack.episode){
        if(now>=r.npc.until||!Confirmed(r,{key,r.episode,r.move},binding,partner.slot,partner.generation))return false;
    }else if(r.npc.scope==version&&r.npc.life==key&&r.episode==attack.episode&&r.move==attack.move&&
             !Confirmed(r,attack,binding,partner.slot,partner.generation))return false;
    U pool{};float hp{};
    if(!v.key||!v.paired||!v.alive||!v.peerAlive||v.friendly||v.killed||v.peerKilled||
       !gc::ReadHealth(mem::game,enemy,body,0,pool,hp)||!(hp>0)||
       v.key.run!=link.run||v.key.encounter!=link.encounter||
       !mem::Resolve(partner)||mem::Resolve(partner)==mem::Player(0)||!player.Matches(mem::Player(0))||
       !enemy.Matches(body)||version!=enemies::scopeVersion.load())return false;
    ++refused;
    return true;
}
}
