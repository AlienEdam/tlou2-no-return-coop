// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "dog_jobs.hpp"
#include "lib/enemy/types.hpp"
#include "enemy_death_presentation.hpp"
#include "host_motion.hpp"
#include <sstream>

namespace standalone::dog {
static_assert(FrameAgeUs==host_motion::FreshUs);
struct Life {
    enemy_death::Room room{};
    nr_enemy::Key key{};
    Id scope{},peer{},actor{},handle{},look{},table{},type{},component{};
    unsigned generation{},visible{};
    Rig rig{};
    bool host{};
    bool operator==(const Life&)const=default;
    bool Matches(const nr_enemy::View& v)const{
        return room&&scope&&key&&key==v.key&&key.run==room.run&&key.encounter==room.encounter&&key.book==room.book&&
            Recipe(key.spawner)&&peer&&peer==v.peerId&&v.alive&&v.peerAlive&&v.paired&&!v.friendly&&
            !v.guestDeathReported&&!v.killed&&!v.peerKilled&&handle&&actor&&generation&&look&&
            v.AdmitsBody(key.id,handle,generation);
    }
};
enum Reason : unsigned {Verified,Pair,Player,Family,Type,Health,Skeleton,Changed};
inline constexpr const char* reasons[]{"verified","unpaired or expired","player","unknown table or family conflict",
    "type unavailable or not Dog","health unavailable or terminal","no visible skeleton","identity or rig changed"};
struct Probe {
    Life life{};
    bool readable{},known{},player{},typed{},healthy{},stable{};
    Reason Result(const nr_enemy::View& v)const{
        if(!life.Matches(v))return Pair;
        if(player)return Player;
        if(!readable||!life.table||known)return Family;
        if(!life.type||!typed)return Type;
        if(!healthy||!life.component)return Health;
        if(!life.visible||!life.rig||life.visible!=life.rig.skeleton)return Skeleton;
        return stable?Verified:Changed;
    }
};
struct Entry {Life life{};Token token{};};
struct First {Life life{};Reason reason{};bool typed{},health{};};
inline std::array<std::atomic<Entry>,128> entries{};
inline std::array<std::atomic<First>,128> first{};
inline std::array<Life,128> initial{}; // script thread only
inline unsigned serial{};
inline std::atomic<bool> pins{},observed{};
inline Entry Get(Token t){
    if(!t||t.slot>=entries.size())return {};
    const auto e=entries[t.slot].load();
    return e.token==t?e:Entry{};
}
// A recipe can recur with the same ID. Never adopt a replacement in the same occurrence.
inline Token Publish(const nr_enemy::View& v,const Probe& probe){
    if(v.slot>=entries.size())return {};
    const auto& l=probe.life;
    auto& original=initial[v.slot];
    auto reason=probe.Result(v);
    auto prior=first[v.slot].load().life;
    if(prior.room!=l.room||prior.scope!=l.scope||prior.key!=l.key||prior.host!=l.host){
        original={};first[v.slot].store({l,reason,probe.typed,probe.healthy});jobs[v.slot].store({});
    }
    if(reason==Verified&&original.actor&&original!=l)reason=Changed;
    if(reason!=Verified){entries[v.slot].store({});return {};}
    original=l;
    auto saved=entries[v.slot].load();
    if(saved.token&&saved.life==l)return saved.token;
    if(!++serial)++serial;
    const Token t{v.slot,serial};
    entries[v.slot].store({l,t});
    return t;
}
template<class M> Token Match(const nr_enemy::View& v,const M& m){
    if(!Recipe(v.key.spawner)||v.slot>=entries.size())return {};
    const auto e=entries[v.slot].load();
    const auto& l=e.life;
    return e.token&&l.Matches(v)&&m.scope==l.scope&&m.spawner==l.key.spawner&&m.occurrence==l.key.occurrence&&
        m.id==l.key.id&&m.peerId==l.peer&&m.actor==l.actor&&m.look==l.look&&m.handle==l.handle&&m.generation==l.generation?e.token:Token{};
}
template<class A> bool Bound(const A& a,bool host){
    const auto e=Get(a.dog);
    const auto& l=e.life;
    return e.token&&l.host==host&&l.room==a.room&&l.scope==a.key.scope&&l.key.spawner==a.key.spawner&&
        l.key.occurrence==a.key.occurrence&&l.key.id==a.id&&l.peer==a.peerId&&l.actor==a.actor&&
        l.generation==a.generation&&l.handle==a.nativeHandle&&l.look==a.look&&Live(a.dog,a.actor);
}
// Both clocks are microseconds. A clip is usable only inside a fresh root bracket.
// Revocation fences both streams, even if the next draw is in the same render.
struct Pairing {
    Id floor{},claimed{},submitted{},fallbackFrame{};
    unsigned capture{};
    bool rootOnly{}; // Placed without a clip. The frame's own clip may still replace it.
    void Relinquish(Id now){floor=(std::max)(floor,now);submitted=0;rootOnly=false;}
    bool Owns(Id frame)const{return frame&&submitted==frame;}
    host_motion::Choice Select(const host_motion::History& history,Id frame,Id now,unsigned stamp,Id arrived)const{
        using namespace host_motion;
        if(!frame||frame==fallbackFrame||!stamp||arrived<=floor||arrived>now||now-arrived>FreshUs)return {};
        const auto* last=history.Latest();
        if(!last||Age(*last,now)>FreshUs||std::int32_t(last->captured-stamp)<0||last->captured-stamp>FreshUs)return {};
        const auto choice=history.AtCapture(stamp,now);
        if(!choice.Ready()||choice.capture!=stamp||choice.age>FreshUs||choice.upper.received<=floor||
           choice.upper.received>now||choice.upper.age>=choice.upper.received-floor)return {};
        return choice;
    }
};
inline std::string Json(){
    std::ostringstream o;
    o<<"{\"pins\":"<<pins<<",\"capture\":"<<captures<<",\"sent\":"<<sent<<",\"received\":"<<received
     <<",\"stored\":"<<stored<<",\"selected\":"<<selected<<",\"applied\":"<<applied<<",\"fallback\":"<<fallback
     <<",\"followed\":"<<followed<<",\"refused\":"<<refused<<",\"submittedRoots\":"<<roots<<",\"visibleRigs\":"<<visible
     <<",\"rejectedJobs\":"<<rejectedJobs<<",\"first\":[";
    bool comma=false;
    for(unsigned i=0;i<first.size();++i){
        const auto f=first[i].load();const auto& l=f.life;if(!l.scope)continue;
        const auto j=jobs[i].load();
        if(comma)o<<',';comma=true;
        o<<"{\"scope\":"<<l.scope<<",\"book\":"<<l.key.book<<",\"host\":"<<l.host<<",\"spawner\":"<<l.key.spawner
         <<",\"occurrence\":"<<l.key.occurrence<<",\"id\":"<<l.key.id<<",\"peer\":"<<l.peer<<",\"generation\":"<<l.generation
         <<",\"handle\":"<<l.handle<<",\"look\":"<<l.look<<",\"tableRva\":"<<l.table<<",\"typeDog\":"<<f.typed
         <<",\"healthValid\":"<<f.health<<",\"visibleSkeleton\":"<<l.visible<<",\"reason\":\""<<reasons[f.reason]<<'"';
        if(j.scope==l.scope&&j.generation==l.generation&&j.handle==l.handle)
            o<<",\"jobSkeleton\":"<<j.rig.skeleton<<",\"hierarchy\":"<<j.rig.hierarchy<<",\"joints\":"<<j.rig.joints
             <<",\"controller\":"<<j.owner<<",\"move\":"<<j.move<<",\"admitted\":"<<j.accepted;
        o<<'}';
    }
    return o.str()+"]}";
}
}
