// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "solo_rescue.hpp"
#include "paired_down_tracks.hpp"
#include "grab.hpp"

namespace standalone::solo_rescue {
namespace mem=native_join::native;
namespace tracks=paired_down::native;
inline bool Solo(){
    return impact::ring.enabled&&!enemies::worldActive.load(std::memory_order_relaxed)&&
        !native_join::shared.actorAllowed.load(std::memory_order_relaxed)&&!native_join::practiceProfile;
}
inline Route CurrentRoute(){
    if(!Solo())return {};
    const auto seat=mem::Seat(0);
    return {enemies::scopeVersion.load(),seat.slot,seat.generation};
}
inline void NativeCamera(const camera::Sample& sample){
    const auto route=CurrentRoute();
    auto copy=sample;
    if(route.seat&&std::string_view(copy.event)=="input")
        copy.owner=copy.target&&copy.target==mem::Resolve({route.seat,route.life})?1u:0u;
    Camera(copy,&route);
}
inline void NativeSpeech(const speech::Record& r){
    const auto route=CurrentRoute();
    Speech(r,&route);
}
inline mem::Handle Handle(Life x){return {x.slot,x.generation};}
inline Life Identity(mem::Handle h){
    const auto a=guest_combat::Identify(mem::Resolve(h));
    if(!a.id||a.handle.slot!=h.slot||a.handle.generation!=h.generation)return {};
    return {a.id,h.slot,h.generation};
}
inline Pose Location(Life x){
    bystander::Pose p{};
    if(!x||!bystander::native::Displayed({Handle(x),x.actor},mem::Resolve(Handle(x)),p))return {};
    return {p.position[0],p.position[1],p.position[2],bystander::Yaw(p),true};
}
inline Track Role(Id def,unsigned index,unsigned generation){
    Track t{};if(!def||!mem::Read(def,t.action))return {};
    t.generation=generation;victim_roots::RoleClip(def,index,t.clip);
    return t;
}
inline bool Participants(const tracks::Controller& c,std::array<mem::Handle,2>& roles){
    unsigned generation{};
    return mem::Read(c.instance+0x1108,roles)&&mem::Read(c.instance+0x94,generation)&&generation==c.generation;
}
inline Track Live(Life x,bool player){
    const auto c=tracks::Current({Handle(x),x.actor},mem::Resolve(Handle(x)),player);
    if(!c||!c->instance)return {};
    std::array<mem::Handle,2> roles{};
    if(!Participants(*c,roles))return {};
    for(unsigned i=0;i<2;++i)if(grapple_rescue::SameActor(roles[i],Handle(x)))
        return Role(c->definition,i,c->generation);
    return {c->name,0,c->generation};
}
inline constexpr Id Bank=nr_runner::Sid("buddy-melee-struggle-saves");
inline void Observe(Id def,unsigned generation,const std::array<mem::Handle,2>& roles,Id now){
    Id name{},bank{},category{};
    if(!def||!generation||!mem::Read(def,name)||!name||!mem::Read(def+8,bank))return;
    using P=r28_grab::Phase;
    const auto phase=r28_grab::Classify(name);
    const bool hold=phase==P::Connected||(phase==P::None&&mem::Read(def+0x10,category)&&category==partner_grab_prompt::GrabType);
    if(!hold&&phase!=P::Escape&&phase!=P::Terminal&&bank!=Bank)return;
    const auto scope=enemies::scopeVersion.load();
    const auto seat=mem::Seat(0);
    if(!seat.slot||!roles[0].slot||!roles[1].slot)return;
    const bool localFirst=grapple_rescue::SameActor(roles[0],seat);
    if(bank!=Bank&&!grapple_rescue::SameActor(roles[1],seat))return;
    Cast c{};c.player=Identity(seat);c.enemy=Identity(roles[bank==Bank?1:0]);
    if(!c.player||!c.enemy||c.enemy==c.player||c.enemy==Identity(mem::Seat(1)))return;
    if(bank==Bank&&!localFirst)c.helper=Identity(roles[0]);
    const auto first=Role(def,0,generation),second=Role(def,1,generation);
    if(first.action!=name||second.action!=name)return;
    if(bank!=Bank){
        c.playerMove=second;c.enemyMove=first;
    }else if(localFirst){
        c.playerMove=first;c.enemyMove=Live(c.enemy,false);
    }else{
        if(!c.helper||c.helper==Identity(mem::Seat(1)))return;
        c.helperMove=first;c.playerMove=Live(c.player,true);c.enemyMove=Live(c.enemy,false);
        c.p=Location(c.player);c.e=Location(c.enemy);c.h=Location(c.helper);
    }
    if(scope!=enemies::scopeVersion.load()||mem::Seat(0)!=seat||Identity(Handle(c.enemy))!=c.enemy||
       (c.helper&&Identity(Handle(c.helper))!=c.helper)||!Solo())return;
    Guard lock;if(!lock.held)return;
    auto& g=Current();
    if(bank==Bank){
        if(g.scope!=scope)return;
        // Saved-player descriptors put the physical victim first. Both other
        // descriptors put the helper first. The intro has no grabber track.
        if(localFirst)Action(g,Stage::Saved,c,now);
        else{
            bool sync=second.clip!=0;
            for(const auto& m:grapple_rescue::Moves){
                if(name==m.sync)sync=true;
                if(name==m.entry)sync=false;
            }
            if(sync)c.enemyMove=second;
            Action(g,sync?Stage::Sync:Stage::Intro,c,now);
        }
    }else if(hold)Open(c,now,speech::frame.load(),scope);
    else Action(g,phase==P::Escape?Stage::Self:Stage::Terminal,c,now);
}
inline void Birth(void* descriptor,Id result){
    if(!descriptor||!result||!Solo())return;
    const auto at=reinterpret_cast<Id>(descriptor);
    Id def{};unsigned generation{};std::array<mem::Handle,2> roles{};
    if(mem::Read(at,def)&&def&&mem::Read(at+8,roles)&&mem::Read(result+0x94,generation))
        Observe(def,generation,roles,GetTickCount64());
}
// Serialized VM fallback for a missed constructor, and the first readable exit.
inline void Frame(Id now){
    const auto active=watching.load();
    const bool solo=Solo();
    if(!solo&&!active&&!camera::solo.Live(now))return;
    const auto seat=solo?mem::Seat(0):mem::Handle{};
    if(!seat.slot){
        Guard lock;if(lock.held){
            auto& g=Current();g.detached=true;
            Finish(g,now,solo?"seat-lost":"route-end");
        }
        return;
    }
    const auto body=mem::Resolve(seat);
    if(!active){
        const auto a=tw_player_paired::detail::Observe(mem::game,body,true);
        if(!a.action.live||a.rows[1].process.live!=body)return;
    }
    const Life player=Identity(seat);
    const auto p=player?tracks::Current({seat,player.actor},body,true):std::nullopt;
    std::array<mem::Handle,2> roles{};
    if(!p||(p->instance&&!Participants(*p,roles))){
        Guard lock;if(lock.held&&active&&active==count){
            auto& g=Current();++g.misses;g.Resume();
            if(now>g.begin+33000)Finish(g,now,"unreadable");
        }
        return;
    }
    if(p->instance)Observe(p->definition,p->generation,roles,now);
    if(!active)return;
    const auto placement=Location(player);
    Guard lock;if(!lock.held||active!=count)return;
    auto& g=Current();
    if(g.detached||g.scope!=enemies::scopeVersion.load()||!Solo()){Finish(g,now,"route-end");return;}
    if(player!=g.held.player){Finish(g,now,"new-life");return;}
    if(now>g.begin+33000){Finish(g,now,"timeout");return;}
    if(p->name&&(p->name==g.held.playerMove.action||p->name==g.victim.playerMove.action||
       p->name==g.self.playerMove.action||r28_grab::Classify(p->name)==r28_grab::Phase::Terminal)){
        g.Resume();return;
    }
    Ordinary(g,now,placement);
}
}
