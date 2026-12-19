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

// Native event checks cannot wait for the VM or inherit a previous roster
// decision. Verify both live controllers, their reciprocal roles and the floor.
inline bool CurrentHold(const deadly_bite::Key& k,Id now){
    if(!hp::installed||!hp::stockSet||!Shared(k.scope)||!enemies::worldActive||::standalone::actors::departing)return false;
    hp::Pair pair{};
    {
        std::unique_lock guard(hp::pairMutex,std::try_to_lock);
        if(!guard)return false;
        pair=hp::bound;
    }
    const auto& seat=pair.physical;
    if(pair.binding!=k.binding||pair.version!=k.scope||pair.detached||!enemies::CurrentLink().Fresh(now)||
       seat.actor.id!=k.player||seat.body!=k.patientBody||seat.actor.handle.slot!=k.victimSlot||
       seat.actor.handle.generation!=k.victimLife||!hp::Current(pair,seat,true)||!hp::Current(pair,pair.partner,false)||
       !pair.place.Matches(hp::CurrentCard(),false))return false;
    Id component{},table{};hp::Health patient{},holder{};
    if(!hp::Vitals(seat.component,patient)||patient.current!=1||
       !mem::Read(k.holderBody+0x610,component)||!component||!mem::Read(component,table)||
       table!=mem::game+guest_combat::HealthVtable||!hp::Vitals(component,holder)||holder.current<=0)return false;
    nr_enemy::View roster{};
    if(!enemies::book.TryLocal(k.enemy,roster)||roster.guestDeathReported)return false;
    Cast live{};
    injuries::Row sample{};
    TraceSelection trace(sample);
    Capture(k.scope,pair.link.host,k.victimSlot,k.player,static_cast<unsigned>(k.victimLife),live);
    return live.struggle&&live.move.action==k.hold&&live.move.ownerEnemy==k.enemy&&
        live.enemySlot==k.enemySlot&&live.enemyGeneration==k.enemyLife&&live.patientBody==k.patientBody&&
        live.holderBody==k.holderBody&&live.patientAction==k.victimAction&&live.holderAction==k.enemyAction&&
        live.patientGeneration==k.victimGeneration&&live.holderGeneration==k.enemyGeneration&&
        live.lineage.id==k.chain&&live.lineage.step==k.step&&live.lineage.context==k.context&&
        hp::SeatCurrent(seat,true);
}

// Read the existing publication without resetting, retaining or rebinding it.
inline bool CanPresent(Id binding,Id scope,const coop_revive::LocalBody& local,Id now){
    const auto pair=hp::Snapshot();
    const auto link=enemies::CurrentLink();
    using ::standalone::injuries::Check;
    return Check(hp::installed&&hp::stockSet,"health protection unavailable")&&
        Check(enemies::worldActive,"world inactive")&&Check(link.Fresh(now),"link stale")&&
        Check(VerifiedPair(pair,binding,scope,local),"health pair changed")&&Check(pair.link.Same(link),"link changed")&&
        Check(hp::Current(pair,pair.physical,true),"physical patient changed")&&
        Check(hp::Current(pair,pair.partner,false),"partner changed")&&
        Check(pair.place.Matches(hp::CurrentCard(),false),"encounter card changed");
}

struct Api {
    bystander::clips::Script script{};
    std::array<Actor,2> actors{};
    std::array<Id,2> bodies{};
    bystander::Pose reference{};
    const char* WaitRefusal(const Request& r,End& reason)const{
        using enemy_stun::Stun;
        const auto pair=hp::Snapshot();
        const auto& seat=pair.physical;
        const auto& cast=r.cast;
        if(pair.binding!=r.binding||pair.version!=r.scope||pair.detached||
           seat.actor.handle.slot!=cast.playerSlot||seat.actor.handle.generation!=cast.playerGeneration||
           !hp::Current(pair,seat,true))return "patient binding changed";
        const Actor holder{{cast.enemySlot,cast.enemyGeneration},cast.move.ownerEnemy};
        const auto body=mem::Resolve(holder.handle);
        if(!body)return "holder body missing";
        if(!holder.Matches(body)||!r20_off_guard::Infected(body))return "holder changed";
        if(::standalone::deadly_bite::boundHolder&&::standalone::deadly_bite::local->Active()&&cast.holderBody){
            if(body!=cast.holderBody||seat.body!=cast.patientBody)return "participant moved";
            if(!::standalone::deadly_bite::boundHolder(holder.id)){reason=End::Kill;return "attacker dead";}
        }
        enemies::Game query{script.context};
        const auto local=enemy_stun::ReadHost(query,holder.id);
        if(local==Stun::Active){reason=End::Stun;return "attacker stunned";}
        if(local!=Stun::Clear)return "holder stun unreadable";
        if(!pair.link.host){
            const auto fact=enemy_stun::Facts{query}.Read(holder);
            if(fact==Stun::Active){reason=End::Stun;return "guest stun fact active";}
            if(fact!=Stun::Clear)return "guest stun fact unreadable";
        }
        hp::Health patientVitals{};
        if(const auto why=hp::LivingPatientRefusal(pair,patientVitals))return why;
        if(!hp::SeatCurrent(seat,true))return "patient component changed during read";
        return holder.Matches(body)?nullptr:"holder changed during read";
    }
    bool Same(unsigned i,const Request& r)const{
        if(r.scope!=enemies::scopeVersion.load()||!actors[i].Matches(bodies[i]))return false;
        return i?bodies[i]!=mem::Player(0)&&bodies[i]!=mem::Player(1):
            bodies[0]==mem::Player(r.local?0:1);
    }
    // Repeat the stock selection from the patient outward. A new holder can
    // already own the victim action before its first pose reaches the wire.
    bool StillHeld(const Request& r,const Actor& patient)const{
        const auto& saved=r.cast;
        Cast confirmedCast{};
        return r.local&&saved.successor&&saved.lineage.Valid()&&saved.victimAction&&
            Capture(r.scope,enemies::CurrentLink().host,saved.playerSlot,patient.id,saved.playerGeneration,confirmedCast)&&
            saved.SamePair(confirmedCast)&&confirmedCast.move==r.cue.move&&confirmedCast.lineage==saved.lineage&&
            confirmedCast.victimAction==saved.victimAction;
    }
    End Check(const Request& r,bool started,bool retry){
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
            if(retry){
                if(!StillHeld(r,pair.player))return End::Replaced;
            }else if(r.local&&r.cue.elapsed){
                const auto attack=tracks::Current(pair.enemy,pair.enemyBody,false);
                if(!attack)return End::Replaced;
                if(attack->instance){
                    std::array<mem::Handle,4> roles{};
                    if(attack->name!=m.action||(r.cast.lineage.Valid()&&attack->lineage!=r.cast.lineage)||
                       !mem::Read(attack->instance+0x1108,roles)||!vr::SameHandle(roles[0],pair.enemy.handle)||
                       !vr::SameHandle(roles[1],pair.player.handle)||!vr::NoActor(roles[2])||!vr::NoActor(roles[3])||
                       tracks::Current(pair.enemy,pair.enemyBody,false)!=attack)return End::Replaced;
                }
            }
            actors={pair.player,pair.enemy};bodies={pair.playerBody,pair.enemyBody};
        }
        if(!Same(0,r)||!Same(1,r)||(!r.local&&!animation::OwnedEncounterPartner(actors[0].handle,bodies[0],link.run)))return End::Replaced;
        enemies::Game query{script.context};
        if(enemy_stun::ReadHost(query,actors[1].id)==enemy_stun::Stun::Active||
           (!link.host&&enemy_stun::Facts{query}.Read(actors[1])==enemy_stun::Stun::Active))return End::Stun;
        return End::None;
    }
    bool OrdinarySource()const{
        return by::source.last.sequence&&by::source.actors.defender==actors[1];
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
        if(r.local&&OrdinarySource())
            by::EndSource(script,r.scope,GetTickCount64());
        if(!r.local){
            if(by::referencePlayback.draw.scope&&by::referencePlayback.draw.pair.defender==actors[1])by::EndReference(script,false);
            if(by::active.playing&&by::active.actors.defender==actors[1])by::Drop(script,true);
            if(by::current&&by::current->frame.move.target.spawner==r.cue.move.spawner&&
               by::current->frame.move.target.occurrence==r.cue.move.occurrence)by::current.reset();
        }
        return true;
    }
    bool Play(unsigned i,const Request& r,float phase,Instance& issued,bool retrying){
        const auto clip=r.cue.move.clips[i];
        const auto current=[&]{
            End why{};
            return Same(0,r)&&Same(1,r)&&!::standalone::actors::departing&&
                coop_revive::channel.Visual(GetTickCount64(),why).Same(r)&&
                (!retrying||StillHeld(r,actors[0]));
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
        },cancel);
        if(invalid)issued.retryable=false;
        return ok;
    }
    std::optional<float> Phase(unsigned i,const Request& r,Instance& issued){
        if(!issued.instance||!Same(i,r))return {};
        const auto c=tracks::Sample(issued.body,r.cue.move.clips[i]);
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
