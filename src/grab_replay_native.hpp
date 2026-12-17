// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "paired_down_tracks.hpp"
#include "coop_revive_game.hpp"

namespace standalone::grab_replay::native {
namespace mem=native_join::native;
namespace by=bystander::native;
namespace hp=coop_revive_health;
namespace vr=victim_roots;
namespace tracks=paired_down::native;
using Actor=guest_combat::Actor;

#include "grab_replay_decision.inl"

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
            actors={pair.player,pair.enemy};bodies={pair.playerBody,pair.enemyBody};
        }
        if(!Same(0,r)||!Same(1,r)||(!r.local&&!animation::OwnedEncounterPartner(actors[0].handle,bodies[0],link.run)))return End::Replaced;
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
        // Retire only the conflicting ordinary grab before taking its layer.
        if(r.local&&by::source.last.sequence&&by::source.actors.defender==actors[1])
            by::EndSource(script,r.scope,GetTickCount64());
        if(!r.local){
            if(by::referencePlayback.draw.scope&&by::referencePlayback.draw.pair.defender==actors[1])by::EndReference(script,false);
            if(by::active.playing&&by::active.actors.defender==actors[1])by::Drop(script,true);
            if(by::current&&by::current->frame.move.target.spawner==r.cue.move.spawner&&
               by::current->frame.move.target.occurrence==r.cue.move.occurrence)by::current.reset();
        }
        return true;
    }
    bool Play(unsigned i,const Request& r,float phase){
        return script.PlayLayer(actors[i].id,r.cue.move.clips[i],&reference,phase,.08f,[&]{
            return Same(0,r)&&Same(1,r)&&!::standalone::actors::departing;
        });
    }
    auto Phase(unsigned i,const Request& r){return script.CurrentPhase(actors[i].id,r.cue.move.clips[i]);}
    void Fade(unsigned i,const Request& r){
        // Disconnect can change the room before this final VM call. Fade only
        // the saved actor generation while its original seat is still valid.
        if(actors[i].Matches(bodies[i])&&(i?bodies[i]!=mem::Player(0)&&bodies[i]!=mem::Player(1):
           bodies[0]==mem::Player(r.local?0:1)))script.Fade(actors[i].id,r.cue.move.clips[i],.08f);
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
    presenting=playing;
    occupied=playing?driver.play.request:Request{};
    return playing;
}
}
