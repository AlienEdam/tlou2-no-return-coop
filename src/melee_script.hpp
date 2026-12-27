#pragma once
#include "guest_combat.hpp"
#include "camera_history.hpp"
#include "human_melee_hooks.hpp"
#include "guest_dodge.hpp"
#include "explosion_start.hpp"
#include "grab.hpp"
#include "melee.hpp"
#include "commands.hpp"
#include "perception_native.hpp"
#include "attack_trace.hpp"
#include "enemy_evaluation_fiber.hpp"

namespace standalone::r97_melee {
struct ActorPair {
    guest_combat::Actor player{},enemy{};
    std::uintptr_t playerBody{},enemyBody{};
    nr_enemy::View enrollment{};
    bool Live(unsigned seat)const{
        return player.id&&enemy.id&&player.id!=enemy.id&&playerBody!=enemyBody&&
            enrollment.AdmitsBody(enemy.id,enemy.handle.slot,enemy.handle.generation)&&
            native_join::native::Resolve(native_join::native::Seat(seat))==playerBody&&player.Matches(playerBody)&&enemy.Matches(enemyBody);
    }
};
inline bool Participants(const melee_query::Reading& seen,Id move,Id a,Id d){
    return seen.valid&&seen.move==move&&seen.attacker==a&&seen.defender==d;
}
inline bool Bound(const nr_enemy::View& v){return v.key&&v.paired&&v.alive&&v.peerAlive&&!v.friendly&&v.peerId;}
inline ActorPair Actors(void* context,const nr_enemy::View& view,unsigned seat){
    ActorPair pair;pair.enrollment=view;const auto handle=native_join::native::Seat(seat);pair.playerBody=native_join::native::Resolve(handle);
    pair.player=guest_combat::Identify(pair.playerBody);
    const auto enemy=enemies::Resolve(context,view.key);pair.enemyBody=enemy.actor;pair.enemy=guest_combat::Identify(enemy.actor);
    if(native_join::native::Resolve(handle)!=pair.playerBody||pair.enemy.id!=view.key.id||pair.enemy.handle.generation!=enemy.generation||!pair.Live(seat))return {};
    return pair;
}
struct Published { Move move{};Id sent{};VisualPhase actors{};Id spacingAt{}; };
struct StageTrace {
    guest_dodge::Stage stage{};Id npc{},player{},defender{};
    bool operator==(const StageTrace&)const=default;
};
struct Pending {
    Move move{};Id seen{};bool attempted{},verified{},closed{};VisualPhase actors{};bool visualOnly{};Id visualSeen{};
    StageTrace trace{};
    r28_grab::Attempt grab{};
};
inline void TraceGuestStage(Pending& p,guest_dodge::Stage stage,const melee_query::Reading& npc,const melee_query::Reading& player){
    if(!runner_trace::Runner(p.move.guestId))return;
    const StageTrace next{stage,npc.move,player.move,npc.defender};
    if(next==p.trace)return;
    std::array<float,8> lanes{};
    // Four exact 16-bit lanes per SID: current P2 move followed by the native NPC defender (zero during solo windups).
    guest_dodge::Split(player.move,lanes,0);guest_dodge::Split(npc.defender,lanes,4);
    if(runner_trace::Push(runner_trace::Kind::GuestAttackStage,static_cast<unsigned>(stage),p.move.episode,p.move.name,npc.move,lanes))p.trace=next;
}
inline void TraceGuestDodge(Id scope,const guest_combat::Actor& player,const melee_query::Reading& state){
    static Id previousScope{},previousRunner{},previousPlayer{},previousMove{};static unsigned previousGeneration{};
    if(!runner_trace::Hot()||!state.valid||!player.id)return;
    const auto runner=runner_trace::subject.load(std::memory_order_relaxed);
    if(!runner)return;
    if(scope!=previousScope||runner!=previousRunner||player.id!=previousPlayer||player.handle.generation!=previousGeneration){
        previousScope=scope;previousRunner=runner;previousPlayer=player.id;previousGeneration=player.handle.generation;previousMove=0;
    }
    const auto move=state.attacker==player.id&&nr_dodge::DodgeMove(state.move)?state.move:0;
    if(move==previousMove)return;
    std::array<float,8> lanes{};guest_dodge::Split(state.attacker,lanes,0);guest_dodge::Split(state.defender,lanes,4);
    // The label is the local native move at observation (0 = exit, 1 = dodge, 2 = counter).
    const unsigned flags=move?(nr_dodge::CounterMove(move)?2u:1u):0u;
    if(runner_trace::Push(runner_trace::Kind::GuestDodge,flags,runner,player.id,state.move,lanes))previousMove=move;
}

inline VisualPhase Phase(const Move& m,Id scope,const ActorPair& pair,bool host){
    return {scope,m.episode,m.name,m.spawner,m.hostId,m.guestId,pair.player.id,pair.enemyBody,pair.playerBody,
            pair.enemy.handle.generation,pair.player.handle.generation,m.ordinal,host};
}
inline bool SameRoute(const nr_enemy::Link& link,Id version,Id now){
    const auto current=enemies::CurrentLink();
    return enemies::scopeVersion.load()==version&&enemies::worldActive.load()&&native_join::shared.actorAllowed.load()&&
        current.host==link.host&&current.Same(link)&&current.Fresh(now);
}
inline Move ActionOf(const nr_enemy::View& v,const nr_enemy::Link& link,Id name,bool npc,bool onOther){
    Move m{};m.spawner=v.key.spawner;m.ordinal=v.key.occurrence;m.hostId=link.host?v.key.id:v.peerId;
    m.guestId=link.host?v.peerId:v.key.id;m.name=name;m.npcAttacks=npc;m.partnerTarget=onOther;return m;
}
// Bracket the host's observed attack against its own player. This is
// observation time, not a physical press or a confirmed damaging contact.
inline void RecordAttackWindow(const Published& sent,Id now,bool end){
    const auto& m=sent.move;const auto& p=sent.actors;
    if(!p.host||!m.npcAttacks||m.partnerTarget||!m.episode)return;
    history_log::Keep(history_log::Action,"local attack window",
        "scope now episode move spawner ordinal host guest player playerGeneration enemyGeneration end",
        {p.scope,now,m.episode,m.name,m.spawner,m.ordinal,m.hostId,m.guestId,p.playerId,p.playerGeneration,p.enemyGeneration,end});
}
inline void End(Published& sent,Id scope,Id now){
    if(sent.move.episode){
        RecordAttackWindow(sent,now,true);
        auto end=sent.move;end.ended=true;
        messages.Publish(scope,now,end);
        if(sent.actors.host&&sent.move.npcAttacks&&sent.move.partnerTarget){
            const auto source=enemies::book.TrialView(sent.move.spawner,sent.move.ordinal);
            if(source.key.id==sent.move.hostId)r28_victim::NoteStage(source.slot,sent.actors,now,true);
            enemy_animation::NoteHostDefense(sent.actors,now,true);
        }
        if(!sent.actors.host&&!sent.move.npcAttacks){
            visual.End(scope,end.episode);r15_audio::EndPairedSwing(end.episode);
        }
    }
    sent={};
}
inline void Publish(Published& sent,Move m,const ActorPair& pair,unsigned seat,const nr_enemy::Link& link,Id version,Id now){
    if(!pair.Live(seat)||!SameRoute(link,version,now)||
       (seat==1&&!animation::OwnedEncounterPartner(native_join::native::Seat(1),pair.playerBody,link.run)))return;
    const bool sameBodies=sent.actors.enemyActor==pair.enemyBody&&sent.actors.playerActor==pair.playerBody&&
        sent.actors.enemyGeneration==pair.enemy.handle.generation&&sent.actors.playerGeneration==pair.player.handle.generation;
    if(!sameBodies||!SameAction(sent.move,m)||!sent.move.episode){
        End(sent,version,now);
        if(m.npcAttacks)m.alignment=Alignment(pair.enemyBody,pair.playerBody);
        if(!pair.Live(seat))return;
        Id serial{};const auto recording=human_melee_trace::enabled.load(std::memory_order_relaxed);
        m.episode=messages.Publish(version,now,m,recording?&serial:nullptr);
        if(!m.episode)return;
        if(recording&&serial){
            auto observed=m;observed.serial=serial;
            human_melee_trace::Sign(observed,0,m.npcAttacks?pair.enemyBody:pair.playerBody,human_melee_trace::PolledStages);
        }
        sent={m,now,Phase(m,version,pair,link.host)};++observations;
        RecordAttackWindow(sent,now,false);
        if(m.npcAttacks){++hostAttackStages;if(m.partnerTarget)++targetsP2;}
        if(!link.host&&!m.npcAttacks)++visualBegins;
    }else if(now-sent.sent>=100){
        if(messages.Publish(version,now,sent.move))sent.sent=now;
    }
    if(link.host&&m.npcAttacks&&m.partnerTarget){
        const auto source=enemies::book.TrialView(m.spawner,m.ordinal);
        if(source.key.id==m.hostId)r28_victim::NoteStage(source.slot,sent.actors,now,false);
        enemy_animation::NoteHostDefense(sent.actors,now,false);
    }
    if(!link.host&&!m.npcAttacks)visual.Observe(Phase(sent.move,version,pair,false),now);
    if(!link.host&&!m.npcAttacks&&seat==0)r15_audio::PairedSwing(pair.playerBody,pair.enemyBody,sent.move.name,sent.move.episode,now);
    if(link.host&&m.npcAttacks&&m.partnerTarget&&runner_trace::Runner(m.hostId)&&now>=sent.spacingAt&&now-sent.spacingAt>=30){
        nr_enemy::pose::NativePose player{},enemy{};std::array<float,8> spacing{};
        const auto us=static_cast<std::uint32_t>(enemy_animation::Micros());
        if(enemy_animation::ReadRoot(pair.playerBody,player)&&enemy_animation::ReadRoot(pair.enemyBody,enemy)&&pair.Live(seat)&&
           victim_root::Spacing(pair_alignment::FromNative(player.position,player.rotation),
                                pair_alignment::FromNative(enemy.position,enemy.rotation),spacing)&&
           runner_trace::Push(runner_trace::Kind::PairSpacing,3,m.spawner,sent.move.episode,us,spacing))sent.spacingAt=now;
    }
}
inline r28_grab::Actors GrabActors(const ActorPair& pair){
    return {pair.enemy.id,pair.player.id,pair.enemyBody,pair.playerBody,
            pair.enemy.handle.generation,pair.player.handle.generation};
}
inline void (*standingGrabObserved)(const nr_enemy::Link&,Id,Id,const nr_enemy::View&,const ActorPair&,Id){};
inline void ObserveLocalGrab(void* context,const nr_enemy::Link& link,Id version,Id now,
                             const guest_combat::Actor& own,const melee_query::Reading& player){
    if(player.valid){
        if(player.attacker&&player.attacker!=own.id&&player.defender==own.id&&r28_grab::Holds(r28_grab::Classify(player.move)))
            fight_shove::Held(player.attacker,now);
        else fight_shove::Out(player.move!=0);
    }
    if(!player.valid||!player.attacker||player.attacker==own.id||player.defender!=own.id||
       !r28_grab::VictimOwned(r28_grab::Classify(player.move)))return;
    if(link.host&&(!standingGrabObserved||!StandingGrab(player.move)))return;
    const auto view=enemies::book.Local(player.attacker);
    if(!Bound(view))return;
    const auto pair=Actors(context,view,0);
    if(pair.player!=own||pair.enemy.id!=player.attacker||!pair.Live(0))return;
    enemies::Game game{context};
    const auto npc=melee_query::Read(game,pair.enemy.id);
    if(r28_grab::LocalPair(GrabActors(pair),player,npc)==r28_grab::Phase::None||!pair.Live(0)||!SameRoute(link,version,now))return;
    if(!link.host){
        if(!OwnsGrabRoot(version,pair.enemy.id,pair.enemyBody,pair.enemy.handle.generation,now))
            enemies::host_root::WithPairBody(version,{view.key.spawner,view.key.occurrence,view.key.id,view.peerId},
                {pair.enemy.handle.slot,pair.enemy.handle.generation,view.key.book},enemies::host_root::NewPair);
        Hold(0,version,pair.enemy.id,now+120,pair.enemyBody,pair.enemy.handle.generation,now);
    }
    if(standingGrabObserved&&StandingGrab(player.move))standingGrabObserved(link,version,now,view,pair,player.move);
}
inline void ObservePlayer(void* context,const nr_enemy::Link& link,Id version,Id now,Published& sent){
    const auto seat=native_join::native::Seat(0);const auto actor=native_join::native::Resolve(seat);
    const auto own=guest_combat::Identify(actor);
    enemies::Game game{context};
    const auto state=own.Matches(actor)?melee_query::Read(game,own.id):melee_query::Reading{};
    if(!link.host&&own.handle==seat&&own.Matches(actor))
        enemies::ObserveVictimDodge(game,{version,own.id,actor,seat.generation},state,now);
    if(!link.host)TraceGuestDodge(version,own,state);
    ObserveLocalGrab(context,link,version,now,own,state);
    r15_host_audio::Action sound{};
    if(state.valid){
        if(!state.move||state.attacker==own.id)r15_audio::Swing(actor,state.move,now);
        if(state.move&&state.attacker==own.id&&state.defender){
            const auto v=enemies::book.Local(state.defender);
            if(Bound(v)){
                const auto pair=Actors(context,v,0);
                if(pair.player==own&&pair.Live(0)){
                    auto move=ActionOf(v,link,state.move,false,false);
                    const bool registered=PairedAction(move.name);
                    if(!registered&&!hits::OpeningMove(move.name))
                        move.witnessedPair=Participants(melee_query::Read(game,pair.enemy.id),move.name,pair.player.id,pair.enemy.id);
                    if(registered||move.witnessedPair)Publish(sent,move,pair,0,link,version,now);
                    else End(sent,version,now);
                    if(link.host)sound={link,v.key,v.peerId,state.move,now,pair.player,pair.enemy};
                }
            }else End(sent,version,now);
        }else End(sent,version,now);
    }
    if(link.host)r15_host_audio::Observe(sound);
    if(state.valid&&state.move&&state.attacker==own.id)
        history_log::Keep(history_log::Action,"physical swing",
            "scope hostBoot guestBoot run encounter host now actor generation bodyTag move defender observed",
            {version,link.hostBoot,link.joinBoot,link.run,link.encounter,link.host,now,own.id,own.handle.generation,
             obs::Tag(actor),state.move,state.defender,sound.move});
}
// Windup often has no melee defender until the strike lands. Read the NPC's own move and
// its stock AI target, as r97 does, then bind that target to a verified physical player.
inline void ObserveEnemies(void* context,const nr_enemy::Link& link,Id version,Id now,
    std::array<Published,encounter_join::MaxEnemies>& sent,unsigned& cursor){
    namespace mem=native_join::native;
    const auto local=guest_combat::Identify(mem::Player(0)),partner=guest_combat::Identify(mem::Player(1));
    if(!local.id||!partner.id||local.id==partner.id)return;
    enemies::Game game{context};nr_enemy::Adapter native(enemies::base,context);
    unsigned probes{};
    for(unsigned scanned=0;scanned<sent.size();++scanned){
        const auto i=cursor;cursor=(cursor+1)%static_cast<unsigned>(sent.size());
        const auto v=enemies::book.TrialAt(i);
        if(!v.key){cursor=0;break;}
        if(!Bound(v)){End(sent[i],version,now);continue;}
        const auto seen=melee_query::Read(game,v.key.id);
        r21_attack_trace::Observe(context,version,link.run,now,v,seen);
        if(seen.valid){
            if(!seen.move||!NpcStage(seen.move)||(seen.attacker!=v.key.id&&!Spore(seen.move))){
                human_melee_trace::PolledDecline(v.key.id,seen.move,!NpcStage(seen.move)?"ObserveEnemies NPC stage family":"ObserveEnemies attacker identity");
                End(sent[i],version,now);
            }
            else {
                Id target=seen.defender;
                if(!target){
                    const auto binding=enemies::Resolve(context,v.key);
                    if(binding)native.Target(binding,target);
                }
                if(!target&&Spore(seen.move))target=local.id;
                if(target==local.id||target==partner.id){
                    const unsigned seat=target==partner.id?1u:0u;
                    const auto pair=Actors(context,v,seat);
                    if(seat==1&&!native_join::practiceProfile&&VictimAttack(seen.move)){
                        human_melee_trace::PolledDecline(v.key.id,seen.move,"ObserveEnemies delegates partner-victim action");End(sent[i],version,now);
                    }
                    else if(pair.player.id==target&&pair.Live(seat))
                        Publish(sent[i],ActionOf(v,link,seen.move,true,seat!=0),pair,seat,link,version,now);
                }else End(sent[i],version,now);
            }
        }
        if(++probes==8||game.Faulted())break;
    }
}
inline bool SameEnemy(const nr_enemy::View& v,const nr_enemy::Link& link,const Move& m){
    return Bound(v)&&v.key.id==(link.host?m.hostId:m.guestId)&&v.peerId==(link.host?m.guestId:m.hostId);
}
inline void RejectGuest(bool host,Id scope,const Move& m){
    if(host&&!m.npcAttacks&&m.episode){
        visual.End(scope,m.episode);
        r97_commands::RejectEpisode(scope,m.episode);
    }
}
inline void Retire(Pending& p,bool host,Id scope){
    if(!p.closed){
        RejectGuest(host,scope,p.move);
        if(!host&&p.move.npcAttacks&&p.move.partnerTarget)defense.End(scope,p.move.episode);
        p.closed=true;
    }
}
using PendingMoves=std::array<Pending,encounter_join::MaxEnemies>;
inline PendingMoves pendingReports{};
inline Id pendingRoom{};
inline void Receive(const nr_enemy::Link& link,Id scope,Id now,PendingMoves& work){
    Move next{};Id observed{};
    while(messages.Take(scope,now,next,&observed)){
        if(!next.npcAttacks)camera_history::Stage(camera_history::Kind::Poll,scope,link,next,now,observed);
        // Kept for either target: the copy's own explosion follows the host's.
        if(!link.host&&next.npcAttacks&&!next.ended&&Spore(next.name)&&LocalObservationAge(now,observed)<PhaseWindow::Life)
            explosion_start::host.Note(scope,next.spawner,next.ordinal,next.name,observed);
        const auto path=PlaybackFor(link.host,next.npcAttacks,next.partnerTarget);
        if(path==Playback::Invalid||path==Playback::HostNpc||(!next.npcAttacks&&!next.witnessedPair&&!PairedAction(next.name)))continue;
        Pending* same{};Pending* target{};Pending* free{};
        for(auto& p:work){
            if(p.move.episode==next.episode){same=&p;break;}
            if(p.move.spawner==next.spawner&&p.move.ordinal==next.ordinal)target=&p;
            if(!free&&(!p.move.episode||p.closed||LocalObservationAge(now,p.seen)>=PhaseWindow::Life))free=&p;
        }
        if(same&&!SameSignedMove(same->move,next)){++signedConflicts;Retire(*same,link.host,scope);continue;}
        if(!same&&target&&target->move.episode>next.episode){RejectGuest(link.host,scope,next);continue;}
        auto* p=same?same:(target?target:free);
        if(!p){++unbound;continue;}
        if(!same){
            // The guest has one local player. A newer signed source episode releases its previous victim.
            if(path==Playback::GuestPlayer)for(auto& old:work)
                if(old.move.episode&&!old.move.npcAttacks&&!old.closed&&old.move.episode<next.episode)Retire(old,true,scope);
            if(p->move.episode)Retire(*p,link.host,scope);
            const bool sameAttacker=!link.host&&p->move.spawner==next.spawner&&p->move.ordinal==next.ordinal&&
                p->move.hostId==next.hostId&&p->move.guestId==next.guestId;
            const auto grab=sameAttacker?p->grab:r28_grab::Attempt{};
            *p={next,observed};p->grab=grab;
        }
        if(next.ended&&p->grab.episode==next.episode)p->grab.ended=true;
        if(next.ended&&path==Playback::LocalDefender&&p->actors.scope==scope&&p->actors.episode==next.episode){
            const auto source=enemies::book.TrialView(next.spawner,next.ordinal);
            if(SameEnemy(source,link,next))r28_victim::NoteStage(source.slot,p->actors,observed,true);
        }
        if(next.ended||LocalObservationAge(now,observed)>=PhaseWindow::Life||
           (same&&LocalObservationAge(now,p->seen)>=PhaseWindow::Life)){Retire(*p,link.host,scope);continue;}
        if(!p->closed&&observed>=p->seen)p->seen=observed;
    }
}
struct NpcCheck {
    const nr_enemy::Link& link;Id scope;const nr_enemy::Key& key;const ActorPair& pair;const Move& move;
};
// The older defender route also enters the script constructor on this fiber.
inline r21_enemy_evaluation::FiberValues<NpcCheck> incomingNpc;
inline Playback CurrentNpc(const void* data){
    const auto& check=*static_cast<const NpcCheck*>(data);
    const auto path=PlaybackFor(check.link.host,check.move.npcAttacks,check.move.partnerTarget);
    if(path!=Playback::LocalDefender||!check.pair.Live(0)||!SameRoute(check.link,check.scope,GetTickCount64()))return Playback::Invalid;
    const auto v=enemies::book.TrialView(check.move.spawner,check.move.ordinal);
    nr_enemy::Key held{};
    return v.key==check.key&&SameEnemy(v,check.link,check.move)&&
        enemies::group.Holds(check.move.spawner,check.move.ordinal,held)&&held==v.key?path:Playback::Invalid;
}
inline void Replay(void* context,const nr_enemy::Link& link,Id version,Id now,Pending& p){
    const auto& m=p.move;
    if(!m.episode||p.closed)return;
    if(LocalObservationAge(now,p.seen)>=PhaseWindow::Life){Retire(p,link.host,version);return;}
    const auto v=enemies::book.TrialView(m.spawner,m.ordinal);
    // An initial missing spawn, half of a pair, or newly created partner may become live
    // before the signed sample expires. A bound replacement or an already-issued death is final.
    if(!v.key||!v.paired){++unbound;return;}
    if(!SameEnemy(v,link,m)){
        ++unbound;
        if(v.friendly||v.killed||p.actors.episode||(v.peerId&&(v.key.id!=(link.host?m.hostId:m.guestId)||v.peerId!=(link.host?m.guestId:m.hostId))))
            Retire(p,link.host,version);
        return;
    }
    const auto path=PlaybackFor(link.host,m.npcAttacks,m.partnerTarget);
    if(path==Playback::Invalid||path==Playback::HostNpc){Retire(p,link.host,version);return;}
    const auto seat=ReceiverSeat(m);
    const auto pair=Actors(context,v,seat);
    if(!pair.Live(seat)||(seat==1&&!animation::OwnedEncounterPartner(native_join::native::Seat(1),pair.playerBody,link.run))){++unbound;return;}
    human_melee_trace::Inbound incoming(m,human_melee_trace::PolledStages,link,m.npcAttacks?pair.enemyBody:pair.playerBody,m.npcAttacks?pair.playerBody:pair.enemyBody);
    const auto currentActors=Phase(m,version,pair,link.host);
    if(!p.actors.episode)p.actors=currentActors;
    else if(p.actors!=currentActors){++unbound;Retire(p,link.host,version);return;}
    if(!SameRoute(link,version,now))return;
    if(path==Playback::GuestPlayer||path==Playback::HostPlayer){
        if(path==Playback::GuestPlayer&&p.visualSeen!=p.seen){
            if(!visual.Observe(currentActors,p.seen)){Retire(p,true,version);return;}
            p.visualSeen=p.seen;
        }
        if(!p.visualOnly){
            // This observation supplies the fallback pose. Authenticated native player actions own
            // their two participants while the receiving game's stock action is playing.
            Hold(seat,version,pair.enemy.id,0);r97_players::Hold(pair.playerBody,0);p.visualOnly=true;
            if(path==Playback::GuestPlayer){++guestPlayerWindows;if(guest_combat::TerminalMove(m.name))++guestKillWindows;}
            else ++hostPlayerWindows;
        }
        return;
    }
    const NpcCheck check{link,version,v.key,pair,m};
    if(CurrentNpc(&check)!=Playback::LocalDefender)return;
    r28_victim::NoteStage(v.slot,currentActors,p.seen,false);
    enemies::Game game{context};
    const auto playerMove=melee_query::Read(game,pair.player.id),npcMove=melee_query::Read(game,pair.enemy.id);
    if(!playerMove.valid||!npcMove.valid)return;
    using Stage=guest_dodge::Stage;
    const auto trace=[&](Stage stage){TraceGuestStage(p,stage,npcMove,playerMove);};
    Id target{};bool targetRead{};
    const auto localTarget=[&]{
        if(!npcMove.defender&&!targetRead){
            targetRead=true;
            nr_enemy::Adapter native(enemies::base,context);
            const auto binding=enemies::Resolve(context,v.key);
            if(binding)native.Target(binding,target);
        }
        return guest_dodge::TargetsLocal(npcMove,pair.enemy.id,pair.player.id,target,Spore(m.name));
    };
    using Grab=r28_grab::Phase;
    const auto actors=GrabActors(pair);
    const auto phase=r28_grab::Classify(m.name);
    const bool dodgeTarget=(phase==Grab::Lunge||phase==Grab::Connected)&&
        guest_dodge::SoloDodge(playerMove,pair.player.id)&&localTarget();
    const auto admission=r28_grab::Admit(p.grab,actors,m.episode,m.name,playerMove,npcMove,dodgeTarget);
    using Decision=r28_grab::Decision;
    if(admission!=Decision::Continue){
        // A signed connection can describe a different outcome on P1's proxy.
        // Only the physical P2 struggle owns these roots and its native damage.
        const bool localPair=r28_grab::LocalPair(actors,playerMove,npcMove)!=Grab::None;
        if(admission==Decision::NativePair)defense.Observe(currentActors,now);
        else defense.End(version,m.episode);
        if(localPair)Hold(seat,version,pair.enemy.id,now+120,pair.enemyBody,pair.enemy.handle.generation,now);
        else if(owned[seat].scope==version&&owned[seat].enemy==pair.enemy.id)Hold(seat,version,pair.enemy.id,0);
        if(admission==Decision::NativePair){
            trace(Stage::Matched);
            if(!p.verified){p.verified=true;++confirmed;}
        }else if(admission==Decision::Evaded)trace(Stage::GrabEvaded);
        else if(admission==Decision::Escaped)trace(Stage::GrabEscaped);
        else trace(Stage::GrabOwnerRequired);
        return;
    }
    const bool ordinary=OrdinaryNpcAttack(m.name);
    const bool pairedPlayer=ordinary&&playerMove.attacker==pair.enemy.id&&playerMove.defender==pair.player.id&&PairedAction(playerMove.move);
    const bool playerBusy=guest_dodge::PlayerBusy(playerMove,pair.player.id,pair.enemy.id,ordinary,pairedPlayer);
    const bool differentNpc=guest_dodge::DifferentNpcParticipants(npcMove,pair.enemy.id,pair.player.id);
    if(ordinary&&(playerBusy||differentNpc)){
        trace(playerBusy?Stage::PlayerBusy:Stage::NpcBusy);++conflicts;
        // A current, contradictory participant cancels this exact local defense. A
        // stale report on the other participant cannot renew or move that runner.
        VisualPhase live{};
        if(defense.Read(false,version,now,live)&&live==currentActors){
            Retire(p,false,version);
            if(owned[seat].scope==version&&owned[seat].enemy==pair.enemy.id)Hold(seat,version,pair.enemy.id,0);
        }
        return;
    }
    const bool precursor=ordinary&&NativeWindupFor(npcMove.move,m.name);
    const bool paired=Participants(playerMove,m.name,pair.enemy.id,pair.player.id)||Participants(npcMove,m.name,pair.enemy.id,pair.player.id);
    bool directed=paired;
    if(!directed&&(npcMove.move==m.name||precursor)&&(npcMove.attacker==pair.enemy.id||Spore(m.name))){
        directed=localTarget();
    }
    if(directed&&CurrentNpc(&check)==Playback::LocalDefender){
        // The stock windup can advance to this exact signed strike itself. Keep its
        // defensive context while it advances; only the actual strike is a confirmation.
        if(precursor&&!paired)trace(Stage::Precursor);
        else{
            trace(Stage::Matched);
            if(!p.verified){++confirmed;if(p.attempted)++verifiedStarts;}
            p.verified=true;
        }
        defense.Observe(currentActors,now);Hold(seat,version,pair.enemy.id,now+120);return;
    }
    if(p.attempted||p.verified){trace(Stage::Awaiting);return;}
    // A late explosion would run from its first frame after the host's cloud. The
    // ordinary copy already shows the host's drawn animation.
    if(Spore(m.name)&&!explosion_start::Ask(explosion_start::Path::Signed,version,m.spawner,m.ordinal,pair.enemy.id,m.name,now)){
        trace(Stage::Awaiting);return;
    }
    const bool occupiedNpc=npcMove.move&&((npcMove.defender&&npcMove.defender!=pair.player.id&&npcMove.attacker!=pair.player.id)||
        (ordinary&&PairedAction(npcMove.move)));
    if(!CanEnter(true,m.name,npcMove.move,playerBusy,occupiedNpc,true)){
        trace(playerBusy?Stage::PlayerBusy:Stage::NpcBusy);++conflicts;return;
    }
    std::array<float,3> localPosition{};
    if(!Spore(m.name)){
        std::array<float,3> enemy{};
        if(!enemies::PlayerPosition(pair.enemyBody,enemy)||!enemies::PlayerPosition(pair.playerBody,localPosition)||
           !NpcInReach(m.name,enemy,localPosition)){
            trace(Stage::Range);++outOfReach;return;
        }
    }
    if(!r17_perception::CanUseProcessManager(enemies::base)){trace(Stage::ProcessWait);++processWaits;return;}
    bool relative{};
    StartResult result{};
    auto submit=[&]{
        result=StartNpcAgainstDefender(enemies::base,context,pair.enemy.id,pair.enemyBody,pair.enemy.handle.generation,
            pair.player.id,pair.playerBody,pair.player.handle.generation,m.name,m.alignment,localPosition,{&check,&CurrentNpc},relative);
    };
    incomingNpc.Within(&check,[](void* fn){(*static_cast<decltype(submit)*>(fn))();},&submit);
    if(result==StartResult::Unavailable){trace(Stage::Arguments);++argumentRefusals;return;}
    p.attempted=true;++starts;
    if(result==StartResult::Submitted){
        trace(Stage::Submitted);if(relative)++relativeStarts;
        if(CurrentNpc(&check)==Playback::LocalDefender){
            defense.Observe(currentActors,now);Hold(seat,version,pair.enemy.id,now+55);
        }
    }
    else{trace(Stage::Refused);++stageRefusals;}
}
inline void Script(void* context,Id now,bool held){
    static Id scope{},last{};static Published own{};
    static std::array<Published,encounter_join::MaxEnemies> enemiesSeen{};
    auto& pending=pendingReports;static unsigned cursor{};
    const auto link=enemies::CurrentLink();const auto version=enemies::scopeVersion.load();
    const bool ready=!held&&context&&enemies::worldActive.load()&&native_join::shared.actorAllowed&&link.Fresh(now);
    if(!ready||scope!=version){
        if(last||scope!=version){
            if(scope!=version){pending={};visual.Reset();defense.Reset();}
            else{
                for(auto& item:pending)if(item.move.episode)Retire(item,link.host,version);
                visual.Close(version);defense.Close(version);
            }
            scope=pendingRoom=version;last=0;own={};enemiesSeen={};cursor=0;
            for(auto& row:owned)row.until.store(0);
            r15_host_audio::Observe({});
        }
        if(!ready)return;
    }
    const bool periodic=!last||now<last||now-last>=28;
    const bool arrived=!link.host&&messages.TakeDefenseArrival();
    if(!periodic&&!arrived)return;
    if(periodic){
        last=now;ObservePlayer(context,link,version,now,own);
        if(link.host)ObserveEnemies(context,link,version,now,enemiesSeen,cursor);
    }
    Receive(link,version,now,pending);
    for(auto& item:pending)if(item.move.episode&&(periodic||(item.move.npcAttacks&&item.move.partnerTarget)))
        Replay(context,link,version,now,item);
}
}
