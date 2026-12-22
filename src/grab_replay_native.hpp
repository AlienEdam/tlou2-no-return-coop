// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "paired_down_tracks.hpp"
#include "standing_proof.hpp"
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
inline std::optional<tracks::Cursor> ScanRole(const Request& r,unsigned role,Id actor,Id body,unsigned pass,
                                               bool* complete,bool identityOnly=false,paired_down::RoleAsset asset={}){
    tracks::ScanProof proof{};
    const auto result=tracks::Sample(body,r.cue.move.clips[role],complete,{},identityOnly,history_log::On()?&proof:nullptr,asset);
    if(proof.failed){
        const auto pair=history_log::Next();
        for(unsigned n=0;n<2;++n){
            const auto& w=proof.walk[n];
            const auto c=proof.results[n].value_or(w.candidate);
            history_log::Keep(history_log::Bite,"cursor",
                "pair index complete present instanceTag samplerTag artTag dataTag phaseBits secondsBits layer track entry budget resolved frames fpsBits",
                {pair,n,proof.complete[n],bool(proof.results[n]),obs::Tag(c.instance),obs::Tag(c.sampler),obs::Tag(c.art),obs::Tag(c.data),
                 c.phase,c.seconds,w.layer,w.track,w.entry,w.budget,w.resolved,w.frames,w.rate},w.failure?w.failure:"");
            if(pass==6||!result||asset){
                history_log::Keep(history_log::Bite,"cursor names",
                    "pair index visited matched layer track entry first second third fourth fifth sixth",
                    {pair,n,w.visited,w.matched,w.matchedLayer,w.matchedTrack,w.matchedEntry,
                     w.names[0],w.names[1],w.names[2],w.names[3],w.names[4],w.names[5]});
            }
        }
        history_log::Keep(history_log::Bite,"walk result",
            "pair scope binding episode hit local standing move role actor bodyTag clip pass identityOnly stable present observed expectedName expectedArt expectedData",
            {pair,r.scope,r.binding,r.cue.episode,r.bite.hit,r.local,r.cue.standing,r.cue.move.action,role,actor,obs::Tag(body),
             r.cue.move.clips[role],pass,identityOnly,!*proof.failed,bool(result),r.received,asset.name,
             obs::Tag(asset.art),obs::Tag(asset.data)},proof.failed);
    }
    return result;
}
#include "standing_scene.inl"

// Native event checks cannot wait for the VM or inherit a previous roster
// decision. Verify both live controllers, their reciprocal roles and the floor.
inline const char* CurrentHold(const deadly_bite::Key& k,Id now){
    if(!hp::installed||!hp::stockSet||!Shared(k.scope)||!enemies::worldActive||::standalone::actors::departing)return "inactive";
    hp::Pair pair{};
    {
        std::unique_lock guard(hp::pairMutex,std::try_to_lock);
        if(!guard)return "publication busy";
        pair=hp::bound;
    }
    const auto& c=k.cast;const auto& seat=pair.physical;
    if(pair.binding!=k.binding||pair.version!=k.scope||pair.detached||!enemies::CurrentLink().Fresh(now))return "binding lost";
    if(seat.actor.id!=k.player||seat.body!=c.patientBody||!hp::Current(pair,seat,true))return "patient changed";
    if(!hp::Current(pair,pair.partner,false)||!pair.place.Matches(hp::CurrentCard(),false))return "partner or card changed";
    const guest_combat::Actor holder{{c.enemySlot,c.enemyGeneration},c.move.ownerEnemy};
    Id component{};float health{};hp::Health patient{};
    if(!holder.Matches(c.holderBody))return "holder changed";
    if(!guest_combat::ReadHealth(mem::game,holder,c.holderBody,0,component,health)||health<=0)return "holder health";
    if(!hp::Vitals(seat.component,patient)||patient.current!=1)return "patient floor";
    nr_enemy::View roster{};
    if(!enemies::book.TryLocal(holder.id,roster))return "roster busy";
    if(roster.guestDeathReported||roster.killed||roster.peerKilled||!roster.alive)return "holder death";
    if(roster.peerId!=c.move.otherEnemy||roster.key.occurrence!=c.move.occurrence||roster.key.spawner!=c.move.spawner)return "roster changed";
    Cast live{};injuries::Row sample{};TraceSelection trace(sample);
    Capture(k.scope,pair.link.host,c.playerSlot,k.player,c.playerGeneration,live);
    if(!live.struggle)return sample.gate;
    if(live!=c||!hp::SeatCurrent(seat,true))return "hold or roster changed";
    namespace stun=clicker_reaction::native_stun;
    if(!holder.Matches(c.holderBody)||!stun::Clear(stun::Controller(c.holderBody)))return "native stun or unreadable";
    if(!pair.link.host){
        std::array<r20_awareness::Authority::StunnedCopy,r20_awareness::Capacity> copies;
        const auto n=r15_awareness::channel.authority.TryStunnedCopies(pair.link,k.scope,GetTickCount64(),copies);
        if(!n)return "guest stun unavailable";
        for(unsigned i=0;i<*n;++i)if(copies[i].binding.npc==r20_awareness::Identity(holder))return "guest stun";
    }
    return nullptr;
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
        if(::standalone::deadly_bite::enabled&&::standalone::deadly_bite::local->Active()){
            nr_enemy::View row{};const auto& m=cast.move;
            if(body!=cast.holderBody||seat.body!=cast.patientBody)return "participant moved";
            if(enemies::book.TryLocal(holder.id,row)&&(!row.paired||row.friendly||row.key.id!=holder.id||
               row.key.spawner!=m.spawner||row.key.occurrence!=m.occurrence||row.peerId!=m.otherEnemy||
               row.killed||row.peerKilled||row.guestDeathReported||!row.alive))return "holder roster changed";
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
        const auto refusal=[&](unsigned why){
            ObserveRole(r,i,"actor refused",why,obs::Tag(bodies[i]));return false;
        };
        if(r.scope!=enemies::scopeVersion.load())return refusal(1);
        if(!actors[i].Matches(bodies[i]))return refusal(2);
        const bool seat=i?bodies[i]!=mem::Player(0)&&bodies[i]!=mem::Player(1):
            bodies[0]==mem::Player(r.local?0:1);
        return seat||refusal(3);
    }
    // Repeat the stock selection from the patient outward. A new holder can
    // already own the victim action before its first pose reaches the wire.
    bool StillHeld(const Request& r,const Actor& patient)const{
        const auto& saved=r.cast;
        Cast confirmedCast{};const char* gate{};
        const auto outcome=[&](const char* why){
            history_log::Keep(history_log::Bite,"retry check","scope binding episode player move expectedStep observedStep accepted",
                {r.scope,r.binding,r.cue.episode,patient.id,r.cue.move.action,saved.lineage.step,confirmedCast.lineage.step,!why},why?why:"");
            return !why;
        };
        if(!r.local)return outcome("remote");
        if(!saved.successor)return outcome("not successor");
        if(!saved.lineage.Valid())return outcome("invalid lineage");
        if(!saved.victimAction)return outcome("no saved victim action");
        if(!CaptureSelection(r.scope,enemies::CurrentLink().host,saved.playerSlot,patient.id,saved.playerGeneration,confirmedCast,&gate))
            return outcome(gate?gate:"capture failed");
        if(!saved.SamePair(confirmedCast))return outcome("pair changed");
        if(confirmedCast.move!=r.cue.move)return outcome("move changed");
        if(confirmedCast.lineage!=saved.lineage)return outcome("lineage changed");
        if(confirmedCast.victimAction!=saved.victimAction)return outcome("victim action changed");
        return outcome(nullptr);
    }
    #include "standing_owner.inl"
    End Check(const Request& r,bool started,bool retry){
        if(r.scope!=enemies::scopeVersion.load()||!enemies::worldActive||::standalone::actors::departing)return End::Travel;
        const auto link=enemies::CurrentLink();
        if(!link.Fresh(GetTickCount64()))return End::Disconnect;
        const auto& m=r.cue.move;
        const auto v=enemies::book.TrialView(m.spawner,m.occurrence);
        if(!v.key||v.key.id!=(r.local?m.ownerEnemy:m.otherEnemy)||v.peerId!=(r.local?m.otherEnemy:m.ownerEnemy)||
           v.friendly||v.key.run!=link.run||v.key.encounter!=link.encounter)return End::Replaced;
        if(v.killed||v.peerKilled||v.guestDeathReported||!v.alive)return End::Kill;
        if(started&&r.cue.standing){
            for(unsigned i=0;i<2;++i){
                const auto body=mem::Resolve(actors[i].handle);
                if(!body||!actors[i].Matches(body))return End::Replaced;
                bodies[i]=body;
            }
        }
        if(!started){
            const auto pair=r97_melee::Actors(script.context,v,r.local?0u:1u);
            if(!pair.Live(r.local?0u:1u)){ObserveRole(r,2,"pair not live",0);return End::Replaced;}
            if(!r20_off_guard::Infected(pair.enemyBody)){ObserveRole(r,1,"wrong family",0);return End::Replaced;}
            if(r.local&&(pair.player.handle.slot!=r.cast.playerSlot||pair.player.handle.generation!=r.cast.playerGeneration)){
                ObserveRole(r,0,"player replaced",pair.player.handle.generation);return End::Replaced;
            }
            if(r.local&&(pair.enemy.handle.slot!=r.cast.enemySlot||pair.enemy.handle.generation!=r.cast.enemyGeneration)){
                ObserveRole(r,1,"holder replaced",pair.enemy.handle.generation);return End::Replaced;
            }
            if(retry){
                if(!StillHeld(r,pair.player))return End::Replaced;
            }else if(!r.cue.standing&&r.local&&r.cue.elapsed){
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
        if(r.cue.standing){
            if(!v.paired||!Compatible(r))return End::Replaced;
            if(r.local&&!started){
                End why=End::Replaced;
                if(WaitRefusal(r,why))return why;
            }
            enemies::Game status{script.context};
            if(enemy_stun::ReadHost(status,actors[1].id)!=enemy_stun::Stun::Clear||
               (!link.host&&enemy_stun::Facts{status}.Read(actors[1])!=enemy_stun::Stun::Clear))return End::Stun;
            return End::None;
        }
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
            seconds[i]=script.Seconds(actors[i].id,clips[i],true);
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
        if(sent[i].SameMove(r)){ObservePlayback(r,i,"play already issued",retrying);return false;}
        if(!current()){ObservePlayback(r,i,"play no longer current",retrying);return false;}
        issued={actors[i].id,actors[i].handle.slot,bodies[i]};
        issued.generation=actors[i].handle.generation;
        bool accepted{};
        const auto cancel=[&]{
            unsigned guard=0;
            const auto test=[&](bool ok){if(ok)++guard;return ok;};
            // Pin the new layer before yielding, even if its sampler isn't ready.
            if(test(accepted)&&test(r.local)&&test(r.cast.successor)&&test(StandingShared(r.scope))&&
               test((issued.instance=scene.LayerId(r,i,issued.actor,issued.body))!=0)){
                ObserveRole(r,i,"pending layer",obs::Tag(issued.instance),issued.command);
                const auto now=GetTickCount64();
                const auto fill=coop_revive::channel.Fallback(now,&r);
                std::array<float,2> seconds{};
                if(test(fill.cue.standing)&&test(fill.cue.elapsed<=AcquireMs)&&test(Check(fill,false,false)==End::None)&&
                   test(Fit(fill,seconds,fill.cue.elapsed)==FitResult::Clear)&&test(Ready(fill,i))&&
                   test(coop_revive::channel.Fallback(GetTickCount64(),&r).Same(fill))){
                    ObserveRole(fill,i,"retained",guard,issued.command);
                    issued.retained=true;
                    Note(now,fill,Event::Layer,End::None,i,static_cast<unsigned>(Layer::Issued),"stock command pending");
                    return true;
                }
                Unwatch();
                issued.instance=0;
            }
            ObserveRole(r,i,"retention refused",guard+1,issued.command);
            const bool cancelled=actors[i].Matches(issued.body)&&script.Fade(issued.actor,clip,0.f);
            ObserveRole(r,i,"cancel",cancelled,issued.command);
            Note(GetTickCount64(),r,Event::Cleanup,End::None,i,
                 static_cast<unsigned>(cancelled?Cleanup::CancelDispatched:Cleanup::CancelFailed));
            return cancelled;
        };
        bool invalid=false;
        unsigned pass=0;
        const bool ok=StartRole(issued,[&](bool& complete){
            const auto seen=ScanRole(r,i,issued.actor,issued.body,pass,&complete);
            ObserveScan(r,i,issued.actor,issued.body,pass++,complete,seen);
            return seen;
        },[&](bool& submitted){
            accepted=Issue(i,r,phase,issued,[&]{
                submitted=current();invalid=!submitted;return submitted;
            });
            return accepted;
        },cancel);
        ObserveRole(r,i,"play result",ok,issued.command);
        if(invalid)issued.retryable=false;
        return ok;
    }
    std::optional<float> Phase(unsigned i,const Request& r,Instance& issued){
        if(!issued.instance||!Same(i,r))return {};
        const auto c=ScanRole(r,i,issued.actor,issued.body,4,nullptr,false,issued.asset);
        if(!c||!issued.Same(c->instance,c->sampler,c->art,c->data,c->phase))return {};
        return issued.phase=c->phase;
    }
    Cleanup Fade(unsigned i,const Request& r,Instance& issued){
        if(issued.borrowed)return Cleanup::Borrowed;
        if(r.cue.standing||issued.retained){
            const auto body=mem::Resolve({issued.slot,issued.generation});
            if(!body)return Cleanup::Retry;
            issued.body=body;
        }
        const auto actor=guest_combat::Identify(issued.body);
        if(!actor.id)return Cleanup::Retry;
        if(actor.id!=issued.actor||actor.handle.slot!=issued.slot||actor.handle.generation!=issued.generation||
           !actor.Matches(issued.body))return Cleanup::Replaced;
        if(i?(issued.body==mem::Player(0)||issued.body==mem::Player(1)):issued.body!=mem::Player(r.local?0:1))
            return Cleanup::Retry;
        const auto clip=r.cue.move.clips[i];
        if(issued.unconfirmed&&issued.instance&&issued.command){
            const auto id=scene.LayerId(r,i,issued.actor,issued.body);
            if(!id)return Cleanup::Retry;
            if(!issued.Owns(id,clip,GetTickCount64()))return Cleanup::Replaced;
            return actor.Matches(issued.body)&&script.Fade(issued.actor,clip,0.f)?Cleanup::CancelDispatched:Cleanup::Retry;
        }
        return StopRole(issued,GetTickCount64(),[&](bool& complete){
            return tracks::Sample(issued.body,clip,&complete,{},false,nullptr,issued.asset);
        },[&]{return actor.Matches(issued.body)&&script.Fade(issued.actor,clip,.08f);});
    }
};
inline Driver driver;
inline Api api;
// Sample the live struggle on the VM. No script dispatch or collision
// query runs in the injury callback. Releasing the grip invalidates this plan.
inline void Prime(void* vm,Id now){
    const auto pair=hp::Snapshot();
    const auto& p=pair.physical;
    if(!StandingShared(pair.version)||!p.body||!pair.binding||!r15_context::OwnsIdleFrame())return;
    Request r{};r.local=true;r.binding=pair.binding;r.scope=pair.version;r.received=now;
    const auto clear=[&](unsigned why){
        if(r.cast.struggle||why>1)ObserveRole(r,2,"preparation refused",why,p.actor.id);
        coop_revive::channel.PrepareBite({{},{},r.scope,r.binding});
    };
    const auto grip=tracks::Current(p.actor,p.body,true);
    const auto* def=grip?::standalone::deadly_bite::Definition(grip->name):nullptr;
    if(!def||def->move!=standingMove){clear(1);return;}
    auto& c=r.cast;
    Capture(pair.version,pair.link.host,p.actor.handle.slot,p.actor.id,p.actor.handle.generation,c);
    ObserveGrip("preflight grip",c,r.scope,r.binding,p.actor.id,now,0);
    if(!c.struggle||c.move.action!=def->name||c.patientBody!=p.body||!p.actor.Matches(c.patientBody)||
       grip->instance!=c.patientAction||grip->generation!=c.patientGeneration||grip->lineage!=c.lineage||
       !hp::Current(pair,pair.physical,true)||!hp::Current(pair,pair.partner,false)){clear(2);return;}
    const Actor enemy{{c.enemySlot,c.enemyGeneration},c.move.ownerEnemy};
    if(!enemy.Matches(c.holderBody)){clear(3);return;}
    r.cue.standing=true;r.cue.move=c.move;r.cue.move.action=standingMove;r.cue.move.clips=standingClips;
    r.bite={c.move.action,p.actor.id,0,0,c.playerGeneration,c.enemyGeneration,
            static_cast<unsigned>(c.patientGeneration),static_cast<unsigned>(c.holderGeneration),c.lineage};
    coop_revive_play::Seats seats{};seats.player[0]=p.actor;seats.object[0]=p.body;
    if(!coop_revive_play::OnOwner(seats,[&]{
        api.script={mem::game,vm};api.actors={p.actor,enemy};api.bodies={p.body,c.holderBody};
        const bool ready=api.scene.Prepare(r,api.actors,api.bodies,[&](const auto& targets){
            return api.Fit(r,r.bite.seconds,0,&targets)!=FitResult::Refuse&&r.bite.Length()&&bystander::ValidPose(api.reference);
        },[&]{
            Cast again{};
            Capture(pair.version,pair.link.host,p.actor.handle.slot,p.actor.id,p.actor.handle.generation,again);
            return again==c&&hp::Current(pair,pair.physical,true)&&hp::Current(pair,pair.partner,false);
        });
        api.script={};
        if(!ready)return false;
        r.bite.reference=api.reference;coop_revive::channel.PrepareBite(r);return true;
    }))clear(4);
}
inline bool Service(void* vm,End reason){
    if(!vm||!r15_context::OwnsIdleFrame())return false;
    api.script={mem::game,vm};
    const bool playing=driver.Tick(api,coop_revive::channel,GetTickCount64(),
        static_cast<Id>(tw_state::frames.oneWayMs.load()),reason);
    api.script={};
    cleaning=driver.Cleaning();presenting=playing;
    occupied=playing?driver.play.request:Request{};
    if(standingPlayback){
        ::standalone::deadly_bite::Fight active{};
        if(occupied.cue.standing&&driver.play.mask==3){
            const auto& enemy=api.actors[1];
            active={occupied.scope,enemy.id,enemy.handle.slot,driver.play.deadline,enemy.handle.generation,occupied.local};
        }
        ::standalone::deadly_bite::fight.store(active);
    }
    return playing&&(!occupied.cue.standing||bool(driver.play.mask&1u));
}
}
