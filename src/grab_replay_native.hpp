// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "paired_down_tracks.hpp"
#include "coop_revive_game.hpp"
#include "lib/method6/enemy/grab_moves.hpp"
#include "partner_grab_prompt.hpp"

namespace standalone::grab_replay::native {
namespace mem=native_join::native;
namespace by=bystander::native;
namespace hp=coop_revive_health;
namespace vr=victim_roots;
namespace tracks=paired_down::native;
using Actor=guest_combat::Actor;

#include "grab_replay_decision.inl"

// Read the existing publication without resetting, retaining or rebinding it.
inline bool CanPresent(Id binding,Id scope,const coop_revive::LocalBody& local,Id now){
    const auto pair=hp::Snapshot();
    const auto link=enemies::CurrentLink();
    return hp::installed&&hp::stockSet&&enemies::worldActive&&link.Fresh(now)&&
        VerifiedPair(pair,binding,scope,local)&&pair.link.Same(link)&&
        hp::Current(pair,pair.physical,true)&&hp::Current(pair,pair.partner,false)&&
        pair.place.Matches(hp::CurrentCard(),false);
}

struct Api {
    bystander::clips::Script script{};
    std::array<Actor,2> actors{};
    std::array<Id,2> bodies{};
    bystander::Pose reference{};
    bool Same(unsigned i,const Request& r)const{
        if(r.scope!=enemies::scopeVersion.load()||!actors[i].Matches(bodies[i]))return false;
        return i?bodies[i]!=mem::Player(0)&&bodies[i]!=mem::Player(1):
            bodies[0]==mem::Player(r.local?0:1);
    }
    by::Pair pairBinding{};
    bool Free(const Request& r)const{
        const auto local=mem::Player(0);
        const auto fighter=guest_combat::Identify(local);
        if(!local||!fighter.id||!fighter.handle.slot||!fighter.handle.generation||
           !vr::SameHandle(mem::Seat(0),fighter.handle)||!fighter.Matches(local))return false;
        const auto physical=tracks::Current(fighter,local,true);
        const auto attack=tracks::Current(actors[1],bodies[1],false);
        if(!physical||!attack)return false;
        const auto allowed=[&](const auto& action,bool npc){
            if(!action.instance)return !action.generation;
            std::array<mem::Handle,4> roles{};
            if(!action.generation||!mem::Read(action.instance+0x1108,roles))return false;
            for(const auto& h:roles)if(!vr::NoActor(h)&&(!h.slot||!h.generation))return false;
            if(r.local){
                return (!npc||action.name==r.cue.move.action)&&
                    (!r.cast.lineage.Valid()||action.lineage==r.cast.lineage)&&
                    vr::SameHandle(roles[0],actors[1].handle)&&vr::SameHandle(roles[1],fighter.handle)&&
                    vr::NoActor(roles[2])&&vr::NoActor(roles[3]);
            }
            if(npc)return by::ClickerTargetOnly(pairBinding,*physical,*attack);
            for(const auto& h:roles)if(vr::SameHandle(h,actors[1].handle))return false;
            return true;
        };
        return allowed(*physical,false)&&allowed(*attack,true)&&vr::SameHandle(mem::Seat(0),fighter.handle)&&
            mem::Player(0)==local&&fighter.Matches(local)&&tracks::Current(fighter,local,true)==physical&&
            tracks::Current(actors[1],bodies[1],false)==attack;
    }
    End Check(const Request& r,bool started){
        if(r.scope!=enemies::scopeVersion.load()||!enemies::worldActive||::standalone::actors::departing)return End::Travel;
        const auto link=enemies::CurrentLink();
        if(!link.Fresh(GetTickCount64()))return End::Disconnect;
        const auto& m=r.cue.move;
        const auto v=enemies::book.TrialView(m.spawner,m.occurrence);
        if(!v.key||v.key.id!=(r.local?m.ownerEnemy:m.otherEnemy)||v.peerId!=(r.local?m.otherEnemy:m.ownerEnemy)||
           v.friendly||v.key.run!=link.run||v.key.encounter!=link.encounter)return End::Replaced;
        if(v.killed||v.peerKilled||v.guestDeathReported||!v.alive)return End::Kill;
        if(!started){
            const auto pair=r97_melee::Actors(script.context,v,r.local?0u:1u);
            if(!pair.Live(r.local?0u:1u)||!r20_off_guard::Infected(pair.enemyBody))return End::Replaced;
            if(r.local&&(pair.player.handle.slot!=r.cast.playerSlot||pair.player.handle.generation!=r.cast.playerGeneration||
               pair.enemy.handle.slot!=r.cast.enemySlot||pair.enemy.handle.generation!=r.cast.enemyGeneration))return End::Replaced;
            if(!pair.player.handle.slot||!pair.player.handle.generation||
               !pair.enemy.handle.slot||!pair.enemy.handle.generation)return End::Replaced;
            pairBinding={v.key,v.peerId,pair.player,pair.enemy,pair.playerBody,pair.enemyBody};
            actors={pair.player,pair.enemy};bodies={pair.playerBody,pair.enemyBody};
        }
        if(!Same(0,r)||!Same(1,r)||(!r.local&&!animation::OwnedEncounterPartner(actors[0].handle,bodies[0],link.run)))return End::Replaced;
        // The signed cut closes an older draw even when this observer
        // cannot play the new clips. Never release from an unbound cast.
        if(!started&&!r.local&&!by::ReleaseGrab(script,r,pairBinding,link.host))return End::Replaced;
        if(!Free(r))return End::Replaced;
        if(!started&&r.local&&!publications.Available(r.scope,r.cast))return End::Replaced;
        enemies::Game query{script.context};
        if(enemy_stun::ReadHost(query,actors[1].id)==enemy_stun::Stun::Active||
           (!link.host&&enemy_stun::Facts{query}.Read(actors[1])==enemy_stun::Stun::Active))return End::Stun;
        return End::None;
    }
    bool Prepare(const Request& r,std::array<float,2>& seconds,Id delay){
        const auto& clips=r.cue.move.clips;
        for(unsigned i=0;i<2;++i){
            seconds[i]=script.Seconds(actors[i].id,clips[i]);
            if(!bystander::Duration(seconds[i]))return false;
        }
        bystander::Pose shown{};bystander::MoveReference alignment{};float solved{};
        const float onset=bystander::Phase(static_cast<float>(delay)*.001f,seconds[0]);
        if(!by::Displayed(actors[0],bodies[0],shown)||
           !bystander::SamplePlacedReference(alignment,shown,onset,seconds[0],solved,[&](float phase,bystander::Pose& offset){
               return script.Aligned(actors[0].id,clips[0],{},phase,offset);
           }))return false;
        reference=*alignment.world;
        if(r.local){
            if(by::source.last.sequence&&by::source.actors.defender==actors[1])
                by::EndSource(script,r.scope,GetTickCount64());
        }
        // No observer may adopt an ordinary layer, even during its fade.
        for(unsigned i=0;i<2;++i){
            bool complete{};
            const auto prior=tracks::Sample(bodies[i],clips[i],&complete);
            if(!complete||(!r.local&&prior))return false;
        }
        if(r.local&&!coop_revive_play::YieldFall(script,r.binding,r.cue.episode))return false;
        return true;
    }
    bool Play(unsigned i,const Request& r,float phase,Instance& issued){
        const auto clip=r.cue.move.clips[i];
        const auto current=[&]{
            End why{};
            return Same(0,r)&&Same(1,r)&&Check(r,true)==End::None&&
                coop_revive::channel.Visual(GetTickCount64(),why).Same(r);
        };
        if(!current())return false;
        issued={actors[i].id,actors[i].handle.slot,bodies[i]};
        issued.generation=actors[i].handle.generation;
        const auto cancel=[&]{
            const bool cancelled=actors[i].Matches(issued.body)&&script.Fade(issued.actor,clip,0.f);
            Note(GetTickCount64(),r,Event::Cleanup,End::None,i,
                 static_cast<unsigned>(cancelled?Cleanup::CancelDispatched:Cleanup::CancelFailed));
            return cancelled;
        };
        bool invalid=false;
        const bool ok=StartRole(issued,[&](bool& complete){
            return tracks::Sample(issued.body,clip,&complete);
        },[&](bool& submitted){
            return script.PlayLayer(issued.actor,clip,&reference,phase,.08f,[&]{
                submitted=current();invalid=!submitted;return submitted;
            });
        },cancel,r.local);
        if(invalid)issued.retryable=false;
        return ok;
    }
    std::optional<float> Phase(unsigned i,const Request& r,Instance& issued){
        if(!issued.instance||!Same(i,r))return {};
        bool complete{};
        const auto c=tracks::Sample(issued.body,r.cue.move.clips[i],&complete);
        issued.lost=complete&&(!c||!issued.Same(c->instance,c->sampler,c->art,c->data,c->phase));
        if(!c||!issued.Same(c->instance,c->sampler,c->art,c->data,c->phase))return {};
        return issued.phase=c->phase;
    }
    Cleanup Fade(unsigned i,const Request& r,Instance& issued){
        if(issued.borrowed)return Cleanup::Borrowed;
        const auto actor=guest_combat::Identify(issued.body);
        if(!actor.id)return Cleanup::Retry;
        if(actor.id!=issued.actor||actor.handle.slot!=issued.slot||actor.handle.generation!=issued.generation||
           !actor.Matches(issued.body))return Cleanup::Replaced;
        if(i?(issued.body==mem::Player(0)||issued.body==mem::Player(1)):issued.body!=mem::Player(r.local?0:1))
            return Cleanup::Retry;
        const auto clip=r.cue.move.clips[i];
        return StopRole(issued,GetTickCount64(),[&](bool& complete){
            return tracks::Sample(issued.body,clip,&complete);
        },[&]{return actor.Matches(issued.body)&&script.Fade(issued.actor,clip,.08f);});
    }
};
inline Driver driver;
inline Api api;
inline bool Service(void* vm,End reason){
    if(!vm||!r15_context::OwnsIdleFrame())return false;
    api.script={mem::game,vm};
    const bool playing=driver.Tick(api,coop_revive::channel,GetTickCount64(),
        static_cast<Id>(tw_state::frames.oneWayMs.load()),reason);
    api.script={};
    cleaning=driver.Cleaning();presenting=playing;
    occupied=playing?driver.play.request:Request{};
    return playing;
}
}
