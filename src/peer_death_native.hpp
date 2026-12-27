#pragma once
#include "victim_roots_native.hpp"
#include "peer_death_damage.hpp"
#include "off_guard.hpp"
#include "melee_start.hpp"
#include "grab.hpp"
#include "terminal_tracks.hpp"
#include "bystander_clips.hpp"

#include "lethal_blow_native.hpp"
#include "human_death.hpp"
#include "shield_state.hpp"
#include "terminal_finisher_service.hpp"

namespace standalone::enemies {
inline encounter_join::MeleeBody Game::MeleeBinding(std::uint64_t id,std::uintptr_t actor)const{
    const auto a=guest_combat::Identify(actor?actor:peer_death_damage::Resolve(base,id));
    if(a.id!=id)return {};
    return {a.handle.slot,a.handle.generation};
}
inline encounter_join::PairOwner Game::RegisteredPartner(std::uint64_t id,std::uintptr_t& actor)const{
    if(!guest_combat::paired_hit::Enabled()||!guest_combat::activeHost||native_join::practiceProfile)return {};
    const auto body=peer_death_damage::Resolve(base,id);
    if(!body||guest_combat::Identify(body).id!=id)return {};
    actor=body;
    return guest_combat::paired_hit::ProtectedPartner(body,true);
}
inline bool Game::FollowMelee(unsigned slot,std::uint64_t id,EnemyReading& reading,std::uint64_t now){
    return guest_combat::paired_hit::Follow(*this,slot,id,reading,now);
}
inline std::optional<EnemyReading> Game::ReadHeldEnemyLife(std::uint64_t id,std::uint32_t generation){
    if(!context||!worldActive||!native_join::shared.actorAllowed)return {};
    return peer_death_damage::ReadHeldLife(id,generation,
        [](std::uint64_t enemy){return peer_death_damage::Resolve(base,enemy);},
        [&](std::uint64_t enemy){return ReadEnemyLife(enemy);});
}
// Resolve the seats locally on the receiving script thread. A zero handle is a
// missing seat. A nonzero handle that no longer resolves is an unstable sample.
inline bool ReadDeathSeat(unsigned slot, native_join::native::Handle& out){
    namespace mem=native_join::native;
    if(slot>1 || !mem::Read(mem::game+0x41227b0+slot*16,out))return false;
    out.reserved=0;
    return (!out.slot&&!out.generation)||mem::Resolve(out);
}
template<class Bound,class ReadSeat>
std::optional<encounter_join::NativeDeathObservation> InfectedDeathObservation(
        const guest_combat::Actor& victim, std::uintptr_t victimBody, Bound bound, ReadSeat seat){
    namespace mem=native_join::native;
    std::array<mem::Handle,2> seats{};
    if(!seat(0,seats[0])||!seat(1,seats[1])||!seats[0].slot)return {};
    const std::array<std::uintptr_t,3> bodies{victimBody,mem::Resolve(seats[0]),mem::Resolve(seats[1])};
    const std::array<guest_combat::Actor,3> actors{victim,guest_combat::Identify(bodies[1]),guest_combat::Identify(bodies[2])};
    const auto stable=[&]{
        if(!bound()||!victim.Matches(victimBody))return false;
        for(unsigned i=0;i<2;++i){
            mem::Handle same{};
            if(!seat(i,same)||same!=seats[i])return false;
            if(!same.slot)continue;
            const auto& a=actors[i+1];
            if(!a.id||a.id==victim.id||a.handle!=same||!a.Matches(bodies[i+1]))return false;
        }
        return !seats[1].slot || actors[1].id!=actors[2].id;
    };
    auto observed=encounter_join::ReadNativeDeathObservation([&](unsigned index,encounter_join::NativeMeleeAction& action){
        if(index==2 && !seats[1].slot){action={};return true;}
        if(index){
            if(!victim_roots::ReadCurrentInstance(actors[index],bodies[index],action.instance))return false;
            return !action.instance||mem::Read(action.instance+0x94,action.generation);
        }
        victim_roots::Action native{};
        if(!victim_roots::ReadCurrent(actors[index],bodies[index],native))return false;
        action={native.instance,native.name,native.generation};
        return true;
    },stable,r97_melee::StandingStruggle);
    if(observed&&encounter_join::MarkHeldVictim(*observed,[&](unsigned seat){
        return seats[seat].slot&&r28_grab::EnemyHoldsPlayer(mem::game,victimBody,victim.handle.generation,
                                                               bodies[seat+1],actors[seat+1].handle.generation,seat)&&stable();
    }))r28_grab::roleRescues.fetch_add(1,std::memory_order_relaxed);
    return observed;
}
#include "terminal_finisher_native.inl"
// On both PCs the guest's seated performer must share the human attacker's
// exact action. A nominated target or a player's own finisher is insufficient.
inline encounter_join::DeathAction HumanHoldingSeat(const guest_combat::Actor& enemy,std::uintptr_t body,unsigned seat){
    namespace mem=native_join::native;
    const auto handle=mem::Seat(seat);
    const auto playerBody=mem::Resolve(handle);
    const auto player=guest_combat::Identify(playerBody);
    if(!player.id||player.handle!=handle||player==enemy||!enemy.Matches(body))return {};
    const auto action=victim_roots::HumanController(enemy,body);
    if(!action||!action->instance||!action->generation)return {};
    std::array<mem::Handle,4> roles{};
    if(!mem::Read(action->instance+0x1108,roles)||!victim_roots::SameHandle(roles[0],enemy.handle)||
       !victim_roots::SameHandle(roles[1],handle)||!victim_roots::NoActor(roles[2])||!victim_roots::NoActor(roles[3]))return {};
    victim_roots::Action defender{};
    if(!victim_roots::ReadCurrent(player,playerBody,defender)||defender!=*action||
       !r28_grab::EnemyHoldsPlayer(mem::game,body,enemy.handle.generation,playerBody,handle.generation,seat)||
       victim_roots::HumanController(enemy,body)!=action||mem::Seat(seat)!=handle||
       !player.Matches(playerBody))return {};
    return {body,playerBody,action->instance,action->name,enemy.handle.generation,handle.generation,action->generation};
}
inline void Game::ReleaseKilledHumanGrab(std::uint64_t id){
    namespace mem=native_join::native;
    const auto link=CurrentLink();
    if(!link.host||!link.Fresh(GetTickCount64())||!worldActive||!native_join::shared.actorAllowed||
       native_join::practiceProfile||!context||Faulted())return;
    const auto row=book.Local(id);
    if(!row.key||!row.paired||row.friendly||row.key.run!=link.run||row.key.encounter!=link.encounter)return;
    const auto body=peer_death_damage::Resolve(base,id);
    const auto enemy=guest_combat::Identify(body);
    if(!body||enemy.id!=id||enemy_animation::Family(body)!=2)return;
    encounter_join::ReleaseKilledGrab([&]{return HumanHoldingSeat(enemy,body,1);},[&](const auto& grab){
        if(!animation::OwnedEncounterPartner(mem::Seat(1),grab.partnerBody,link.run))return false;
        Game verify{context};
        const auto life=verify.ReadEnemyLife(id);
        const auto fresh=CurrentLink();
        return !verify.Faulted()&&!life.alive&&life.killed&&fresh.Same(link)&&fresh.Fresh(GetTickCount64())&&
               peer_death_damage::Resolve(base,id)==body;
    },[&](const auto& grab){
        return victim_roots::AbortExact(enemy,body,{grab.instance,grab.move,{},grab.actionGeneration},true);
    });
}
// The script can lose one side of a pair first. Inspect the two actual seats
// and the NPC, including shield links which can outlive a melee action.
inline bool HumanDeathFree(Game& query,const peer_death_damage::Target& target,const nr_enemy::View& row,
                           const nr_enemy::Link& link,std::uint64_t version){
    namespace mem=native_join::native;
    const auto id=target.actor.id,now=GetTickCount64();
    if(!shield_trace::verified||!target.Same()||r97_melee::Owns(version,id,now)||
       infected_finisher_order::observer.Holds(version,now,row.key,row.peerId,target.actor))return false;
    const auto npc=victim_roots::HumanController(target.actor,target.body);
    if(!npc||npc->instance)return false;
    std::array<guest_combat::Actor,2> players{};
    std::array<std::uintptr_t,2> bodies{};
    for(unsigned i=0;i<2;++i){
        mem::Handle h{};
        if(!ReadDeathSeat(i,h)||!h.slot)return false;
        bodies[i]=mem::Resolve(h);
        players[i]=guest_combat::Identify(bodies[i]);
        if(!players[i].id||players[i].handle!=h||players[i].id==id)return false;
    }
    if(players[0].id==players[1].id||!animation::OwnedEncounterPartner(players[1].handle,bodies[1],link.run))return false;
    for(auto who:{id,players[0].id,players[1].id})
        if(!human_death::Clear(melee_query::Read(query,who),who,id,players[0].id,players[1].id))return false;
    for(unsigned i=0;i<2;++i){
        std::uintptr_t action{};
        if(!victim_roots::ReadCurrentInstance(players[i],bodies[i],action))return false;
        if(action){
            std::array<mem::Handle,4> roles{};
            std::uintptr_t again{};
            if(!mem::Read(action+0x1108,roles)||!human_death::Unrelated(roles,players[i].handle,target.actor.handle)||
               !victim_roots::ReadCurrentInstance(players[i],bodies[i],again)||again!=action)return false;
        }
        const auto hold=shield_trace::Holder(bodies[i]);
        if((hold.state==shield_trace::Unknown&&!shield_trace::Gone(hold.outer))||
           (hold.state==shield_trace::Yes&&hold.id==id))return false;
    }
    if(shield_trace::Npc<true>(target.body,bodies[0]).state!=shield_trace::No||
       (r97_melee::playerDodges.SupportsHostage(version)&&
        !hostage::channel.WoundFree(version,GetTickCount64(),guest_combat::captive::Key(row,false))))return false;
    for(unsigned i=0;i<2;++i)
        if(mem::Seat(i)!=players[i].handle||!players[i].Matches(bodies[i]))return false;
    return !query.Faulted()&&victim_roots::HumanController(target.actor,target.body)==npc;
}
template<class Current>
encounter_join::DeathAttempt Game::MirrorPeerDeath(std::uint64_t id,std::uint64_t peer,
    const encounter_join::DeathAction& previous,Current current){
    namespace ej=encounter_join;
    namespace mem=native_join::native;
    const auto row=book.Local(id);
    const auto initial=CurrentLink();
    const auto version=scopeVersion.load();
    guest_combat::Actor subject{};
    std::uintptr_t subjectBody{};
    if(!context||practice::Exact(id)||!row.key||!row.paired||!row.alive||row.friendly||row.peerId!=peer||
       initial.run!=row.key.run||initial.encounter!=row.key.encounter)return {};
    if(initial.host&&row.terminalFinisher)
        return ServiceTerminalFinisher(*this,row,initial,current);
    const bool ordinary=!native_join::practiceProfile.load();
    peer_death_damage::Target target{};
    bool infected{};
    if(ordinary){
        if(!worldActive||!native_join::shared.actorAllowed||!initial.Fresh(GetTickCount64())){
            book.DeathSample(row,ej::DeathGate::StaleLink,GetTickCount64(),0);return {};
        }
        target=peer_death_damage::Identify(peer_death_damage::Resolve(base,id),id);
        if(!target.actor.id){book.DeathSample(row,ej::DeathGate::TargetUnavailable,GetTickCount64(),0);return {};}
        subject=target.actor;subjectBody=target.body;
        if(!row.AdmitsBody(subject.id,subject.handle.slot,subject.handle.generation))return {};
        infected=r20_off_guard::Infected(subjectBody);
    }
    const lethal_contacts::Key blowKey{guest_combat::Scope(initial),
        {row.key.spawner,row.key.occurrence,initial.host?peer:id,initial.host?id:peer},
        {row.key.book,subject.handle.generation,subject.handle.slot,target.component}};
    const bool confirmedHumanDeath=ordinary&&!initial.host&&row.peerKilled&&!row.peerAlive&&
        enemy_animation::Family(subjectBody)==2;
    const auto verifiedBody=!initial.host&&(infected||confirmedHumanDeath)&&peer_death_damage::Supported(base,target)?
        guest_combat::VerifiedDeathBody(base,id,blowKey.victim):0;
    const bool humanBlow=confirmedHumanDeath&&!infected&&verifiedBody&&verifiedBody==subjectBody&&!row.killed;
    if(ordinary&&!initial.host&&!infected&&row.peerKilled&&!row.peerAlive){
        Game query{context};
        const auto health=[&]()->float{
            const auto live=CurrentLink();
            if(!version||version!=scopeVersion.load()||live.host||!live.Same(initial)||!live.Fresh(GetTickCount64())||
               !worldActive||!native_join::shared.actorAllowed||native_join::practiceProfile||Faulted()||
               practice::Exact(id,target.component)||!target.Same()||enemy_animation::Family(subjectBody)!=2||
               enemy_death::retail::ReadBound(base,subjectBody,id,subject.handle.generation)!=enemy_death::Life::Alive||
               !current(false,subject.handle.generation)||peer_death_damage::Resolve(base,id)!=subjectBody)return -1;
            std::uintptr_t component{};float hp{};
            return guest_combat::ReadHealth(base,subject,subjectBody,target.component,component,hp)&&target.Same()?hp:-1;
        };
        const auto readAt=GetTickCount64();
        if(auto result=human_death::Check(row.slot,blowKey,verifiedBody,humanBlow,readAt,current,
            [&]{return HumanDeathFree(query,target,row,initial,version);},health,[&]{
                const wave_spawns::LocalBody body{id,verifiedBody,subject.handle.generation,subject.handle.slot};
                const auto now=GetTickCount64();
                if(assault_director::director.ReserveHumanDeath(WaveScope(initial),body,readAt,now))return human_death::Request{};
                return human_death::Submit(*this,id,now);
            }))return *result;
    }
    namespace fp=finisher_presentation;
    const fp::Key presentationKey{blowKey.scope,blowKey.target,row.key.book,subject.handle.generation};
    if(!initial.host&&infected&&target.Same()){
        const auto successor=victim_roots::grabSuccessor.load();
        const auto now=GetTickCount64();
        if(successor.Same(version,row.key,peer,subject)&&(successor.Waiting(now)||successor.Playing(now))){
            bool meleeContact=false;
            {
                std::lock_guard guard(lethal_contacts::lock);
                if(row.slot<lethal_contacts::slots.size()){
                    const auto& hit=lethal_contacts::slots[row.slot];
                    meleeContact=hit.key==blowKey&&hit.serial&&!hit.ambiguous&&!hit.issued&&fp::Melee(hit.hit.cause);
                }
            }
            if(meleeContact){
                const auto phase=successor.clip?bystander::clips::Script{base,context}.CurrentPhase(id,successor.clip):std::nullopt;
                if(successor.HoldDeath(now,meleeContact,phase)){
                    ej::DeathAttempt wait{};wait.held=true;wait.recheckBeforeDamage=true;return wait;
                }
            }
        }
    }
    const bool incomingHostDeath=!initial.host&&ordinary&&infected&&row.peerKilled&&!row.peerAlive;
    // A registered pair on either seat must finish before the ordinary stock
    // death or a quiet settlement can take ownership of its victim.
    const auto committedMelee=[&](hits::BlowCause cause){
        namespace ph=guest_combat::paired_hit;
        return ordinary&&infected&&!row.reportedShot&&fp::Melee(cause)&&ph::Enabled()&&
            ph::Paired(ph::ProtectedPartner(subjectBody,initial.host));
    };
    const auto shownHostKill=[&](hits::BlowCause cause){
        return fp::ledger.ForHostKill(row.slot,presentationKey,cause,incomingHostDeath);
    };
    fp::Entry copied{};
    if((incomingHostDeath||fp::ownsDeath)&&infected&&ordinary&&target.Same()){
        hits::Blow contact{};std::uint64_t contactSerial{};
        {
            std::lock_guard guard(lethal_contacts::lock);
            if(row.slot<lethal_contacts::slots.size()){
                const auto& s=lethal_contacts::slots[row.slot];
                const bool moved=fp::Melee(s.hit.cause)&&verifiedBody&&verifiedBody==subjectBody&&
                    lethal_contacts::SameDeathLife(s.key,blowKey)&&lethal_contacts::MovedDeathContact(s,blowKey,verifiedBody);
                if((s.key==blowKey||moved)&&s.serial&&!s.issued&&!s.ambiguous&&(!row.reportedShot||row.reportedShot==s.serial)){
                    contactSerial=s.serial;contact=s.hit;
                }
            }
        }
        fp::ledger.Track(presentationKey,contactSerial,0,contact.cause,GetTickCount64());
        if(fp::Melee(contact.cause)){
            if(fp::ownsDeath)copied=fp::ledger.ForDeath(presentationKey,0,contact.cause);
            if(copied.wire||shownHostKill(contact.cause)!=fp::ShownBy::None){
                fp::ledger.Track(presentationKey,contactSerial,copied.wire,contact.cause,GetTickCount64());
                float hp=-1;std::uintptr_t component{};
                if(!guest_combat::ReadHealth(base,subject,subjectBody,target.component,component,hp))hp=-1;
                const auto check=[&]{
                    const auto live=CurrentLink();
                    const bool bound=live.Same(initial)&&live.Fresh(GetTickCount64())&&version==scopeVersion.load()&&
                        worldActive&&native_join::shared.actorAllowed&&!native_join::practiceProfile&&
                        peer_death_damage::Resolve(base,id)==target.body&&target.Same()&&peer_death_damage::Supported(base,target)&&
                        current(false,subject.handle.generation);
                    if(committedMelee(contact.cause))return VictimDeathPlan{true,false};
                    const bool hostMeleeDeath=!initial.host&&row.peerKilled&&!row.peerAlive;
                    if(shownHostKill(contact.cause)!=fp::ShownBy::None){
                        const bool ready=bound&&hp>0&&guest_combat::originalHealth&&
                            FinisherPhysical(target)==terminal_finisher::Physical::Released;
                        return VictimDeathPlan{!ready,ready};
                    }
                    if(copied.wire)return PlayingVictimOwnsDeath(context,target,copied,contactSerial,hp,bound,GetTickCount64(),0,hostMeleeDeath);
                    return VictimDeathPlan{};
                };
                // A relocated retail actor can retain the exact signed victim action.
                // Rebind only while the original partner roles and clip still read back.
                if(copied.wire&&verifiedBody&&verifiedBody==subjectBody&&hp>0&&contactSerial&&
                   ej::MovedDeathBinding(copied.clip.body,copied.clip.slot,copied.clip.component,
                                         subjectBody,subject.handle.slot,target.component)&&
                   target.Same()&&current(false,subject.handle.generation)){
                    victim_roots::Action live{};
                    if(!VictimClipCheck(subject,subjectBody,copied.clip,live)&&target.Same()&&
                       FinisherPhysical(target)==terminal_finisher::Physical::Released&&
                       !VictimClipCheck(subject,subjectBody,copied.clip,live)&&target.Same())
                        fp::ledger.RelocatedClip(copied,subjectBody,target.component);
                }
                auto plan=check();
                if(plan.waiting){ej::DeathAttempt waiting{};waiting.held=true;waiting.recheckBeforeDamage=true;return waiting;}
                if(plan.debit){
                    ej::DeathAttempt retry{};retry.held=true;retry.recheckBeforeDamage=true;
                    if(!current(true,subject.handle.generation))return retry;
                    using P=hits::ShotPrecondition;
                    if(verifiedBody==subjectBody)lethal_contacts::CheckDeathBinding(row.slot,blowKey,verifiedBody);
                    const auto claim=lethal_contacts::ClaimShot(row.slot,blowKey,contactSerial,[&]{
                        float latest{};std::uintptr_t storage{};
                        plan=check();
                        return plan.debit&&guest_combat::ReadHealth(base,subject,subjectBody,target.component,storage,latest)&&latest==hp?
                            P::None:P::HpChanged;
                    },[&]{return current(false,subject.handle.generation,true);});
                    if(claim==P::None){
                        ej::DeathAttempt settled{};settled.issued=true;
                        const bool zero=DebitFinisher(target,copied,contactSerial,hp,plan.phase,settled.damage);
                        if(zero)fp::ledger.QuietSettlement(presentationKey,shownHostKill(contact.cause));
                        if(!zero&&
                           lethal_contacts::ReleaseUnconfirmedDebit(row.slot,blowKey,contactSerial)){
                            current(false,subject.handle.generation,false,true);
                            settled.issued=false;settled.recheckBeforeDamage=true;
                        }
                        return settled;
                    }
                    // A concurrent change invalidated the debit. Sample again before choosing a reaction.
                    return retry;
                }
            }
        }
    }
    // A numbered lethal gun contact and the peer death must describe this same
    // living shield. Let stock process the shot with the hold still intact.
    const auto captiveShot=[&]()->std::uint64_t{
        if(!ordinary||!hostage_release::watch.Matches(blowKey,initial.host)||
           row.slot>=lethal_contacts::slots.size()||!peer_death_damage::Supported(base,target))return 0;
        std::lock_guard guard(lethal_contacts::lock);
        return hostage_release::Contact(lethal_contacts::slots[row.slot],blowKey,row,initial.host);
    };
    // Read once. The claim marks this contact as issued before the last checks run.
    const bool partnerShot=ordinary&&infected&&[&]{
        std::lock_guard guard(lethal_contacts::lock);
        if(row.slot>=lethal_contacts::slots.size())return false;
        const auto& s=lethal_contacts::slots[row.slot];
        return s.key==blowKey&&s.serial&&!s.issued&&!s.ambiguous&&
            (!row.reportedShot||row.reportedShot==s.serial)&&
            (s.hit.cause==hits::BlowCause::Gun||s.hit.cause==hits::BlowCause::Headshot||s.hit.cause==hits::BlowCause::Explosive);
    }();
    const auto shot=captiveShot();
    const bool heldShot=shot&&hostage_release::Holding(blowKey,initial.host);
    const auto inspect=[&]()->ej::DeathReading {
        const auto link=CurrentLink();
        if(!link.Fresh(GetTickCount64())||!link.Same(initial)||version!=scopeVersion.load()||!worldActive||!native_join::shared.actorAllowed)return {};
        if(heldShot){
            if(captiveShot()!=shot||!target.Same()||!current(false,subject.handle.generation)||
               !hostage_release::Holding(blowKey,initial.host))return {};
            return {ej::MeleeAtDeath::Free,{subjectBody,0,0,0,subject.handle.generation,0}};
        }
        if(infected){
            const auto bound=[&]{
                const auto live=CurrentLink();
                return version==scopeVersion.load()&&worldActive&&native_join::shared.actorAllowed&&
                       live.Same(initial)&&live.Fresh(GetTickCount64())&&target.Same()&&current(false,subject.handle.generation);
            };
            bool seatUnavailable=false;
            auto observed=InfectedDeathObservation(subject,subjectBody,bound,[&](unsigned i,mem::Handle& h){
                const bool ok=ReadDeathSeat(i,h);
                seatUnavailable|=!ok||(!i&&!h.slot);return ok;
            });
            if(observed){
                observed->healthBinding=target.component;
                if(verifiedBody==subjectBody){
                    observed->verifiedBody=verifiedBody;observed->verifiedEntry=subject.handle.slot;
                }
                const auto& action=observed->victim;
                if(action.instance&&!observed->rescueStruggle){
                    const auto check=[&](std::array<std::uint64_t,2>& clips,unsigned& registeredSeat){
                        victim_roots::Action live{};
                        std::array<mem::Handle,4> roles{};
                        if(!victim_roots::ReadCurrent(subject,subjectBody,live)||live.instance!=action.instance||
                           live.generation!=action.generation||live.name!=action.move||!mem::Read(live.instance+0x1108,roles)||
                           !victim_roots::SameHandle(roles[1],subject.handle)||!victim_roots::NoActor(roles[2])||
                           !victim_roots::NoActor(roles[3])||victim_roots::NoActor(roles[0])||
                           !(roles[0]==mem::Seat(0)||roles[0]==mem::Seat(1)))return false;
                        const auto def=tw_player_dodge_root::CurrentDefinition(live);
                        if(!victim_roots::RoleClip(def,0,clips[0])||!victim_roots::RoleClip(def,1,clips[1])||
                           !terminal_tracks::Matches(clips)||!bound())return false;
                        // The registered victim can outlive the attacker's controller allocation.
                        const unsigned seat=roles[0]==mem::Seat(0)?0:1;
                        const auto body=mem::Player(seat);
                        const auto attacker=guest_combat::Identify(body);
                        if(attacker.handle!=roles[0]||!attacker.Matches(body)||mem::Seat(seat)!=roles[0])return false;
                        registeredSeat=1u<<seat;
                        return bound();
                    };
                    std::array<std::uint64_t,2> clips{},again{};
                    unsigned seat{},confirmedSeat{};
                    if(check(clips,seat)){
                        const auto phase=bystander::clips::Script{base,context}.CurrentPhase(subject.id,clips[1]);
                        if(!check(again,confirmedSeat)||clips!=again||seat!=confirmedSeat)return {};
                        if(incomingHostDeath&&seat==2&&phase&&bound()&&fp::visibleVictim&&fp::visibleVictim(subjectBody)){
                            tw_movement::Locator drawn{};
                            if(animation::TraceSkeleton(subjectBody,drawn)&&bound())
                                fp::ledger.Presented(row.slot,presentationKey,GetTickCount64(),fp::ShownBy::SignedRole);
                        }
                        observed->terminalSeat=seat;
                        observed->terminalVictim=true;
                        observed->victimFinished=phase&&*phase>=1.f;
                    }
                }
            }
            if(observed&&partnerShot&&!observed->rescueStruggle){
                victim_roots::Action live{};
                const auto& action=observed->victim;
                const bool same=action.instance&&victim_roots::ReadCurrent(subject,subjectBody,live)&&
                    live.instance==action.instance&&live.generation==action.generation&&live.name==action.move;
                const bool finisher=!same||player_dodge::SignedFinisher(live.name)||
                    player_dodge::FinisherStage(live.name,tw_player_dodge_root::CurrentDefinition(live));
                if(ej::PartnerShotEnds(*observed,partnerShot,finisher))observed->rescueStruggle=true;
            }
            if(observed&&observed->rescueStruggle&&(observed->sharedSeats&1u)&&melee_trace::memory.load()){
                const auto& action=observed->victim;
                melee_trace::Edge(melee_trace::ActorLife,30,action.instance,action.generation,
                    {initial.host?id:peer,initial.host?peer:id,action.move,subject.handle.generation,observed->sharedSeats},version);
            }
            const auto now=GetTickCount64();
            if(!observed)book.DeathSample(row,seatUnavailable?ej::DeathGate::SeatUnavailable:
                ej::DeathGate::UnstableActions,now,subject.handle.generation);
            if(observed){
                observed->signedReservation=infected_finisher_order::observer.Holds(version,now,row.key,peer,subject);
                observed->signedPlayback=infected_finisher_order::observer.PlayingDeath(version,now,row.key,peer,subject);
            }
            return ej::ClassifyNativeDeath(subjectBody,subject.handle.generation,observed,[&](const auto& sample){
                return book.ObserveNativeDeath(row,subject.handle.generation,sample,now);
            },[]{return false;});
        }
        const auto localSeat=mem::Seat(0),partnerSeat=mem::Seat(1);
        const auto localBody=mem::Resolve(localSeat),partnerBody=mem::Resolve(partnerSeat);
        const auto local=guest_combat::Identify(localBody),partner=guest_combat::Identify(partnerBody);
        if(!local.id||id==local.id||id==partner.id||local.handle!=localSeat||local.id==partner.id)return {};
        if(ordinary&&(!target.Same()||!current(false,subject.handle.generation)))return {};
        if(confirmedHumanDeath){
            const auto grab=HumanHoldingSeat(subject,subjectBody,0);
            if(grab.instance&&grab.partnerBody==localBody)return {ej::MeleeAtDeath::HoldingGuest,grab};
        }
        if(ordinary&&infected_finisher_order::observer.Holds(version,GetTickCount64(),row.key,peer,subject))
            return {ej::MeleeAtDeath::LocalPair};
        Game query{context};
        const auto npc=melee_query::Read(query,id);
        const auto player=melee_query::Read(query,local.id);
        const auto relation=melee_query::DeathRelation(npc,player,id,local.id,partner.id);
        if(!local.Matches(localBody)||mem::Seat(0)!=localSeat||mem::Seat(1)!=partnerSeat)return {};
        if(subjectBody&&!subject.Matches(subjectBody))return {};
        if(ordinary&&(!target.Same()||!current(false,subject.handle.generation)))return {};
        if(relation==ej::MeleeAtDeath::LocalPair||relation==ej::MeleeAtDeath::Unavailable)return {relation};
        if(relation!=ej::MeleeAtDeath::ReplicaPair)
            return {relation,{subjectBody,0,0,0,subject.handle.generation,0}};
        if(!partner.Matches(partnerBody)||partner.handle!=partnerSeat||
           !animation::OwnedEncounterPartner(partnerSeat,partnerBody,link.run))return {};
        if(!ordinary){
            const auto binding=nr_enemy::Adapter(base,context).IdentityBinding(id);
            const auto actor=guest_combat::Identify(binding.actor);
            if(!binding||actor.id!=id||actor.handle.generation!=binding.generation||!actor.Matches(binding.actor)||
               !row.AdmitsBody(id,actor.handle.slot,actor.handle.generation)||
               (subjectBody&&(subjectBody!=binding.actor||subject!=actor)))return {};
            subject=actor;subjectBody=binding.actor;
        }
        victim_roots::Action action{};
        if(!victim_roots::ReadCurrent(subject,subjectBody,action)||!action.instance||action.name!=npc.move)return {};
        return {relation,{subjectBody,partnerBody,action.instance,action.name,subject.handle.generation,partner.handle.generation}};
    };
    hits::Blow blow{};
    ej::PeerDeathDamage damage{};
    ej::DeathReading accepted{};
    bool observationChanged{},humanCheck{};
    const auto returnedContact=[&](bool enter=false){
        if(!playback_options::grabKillRelay.load()||!initial.host||!ordinary||!infected||!row.guestDeathReported||
           !row.reportedShot||!target.Same()||row.slot>=guest_combat::hostWrites.size()||
           peer_death_damage::Resolve(base,id)!=subjectBody||practice::Exact(id,target.component))return false;
        const auto& watch=guest_combat::hostWrites[row.slot];
        return lethal_contacts::MatchReturnedContact(row.slot,blowKey,row.reportedShot,
            static_cast<float>(peer_death_damage::ReadHp(base,target.component)),watch.other.load(),watch.ours.load(),enter);
    };
    const bool returnedWound=returnedContact();
    const auto protectedMelee=[&]{
        if(committedMelee(blow.cause))return true;
        return initial.host&&ordinary&&!row.reportedShot&&!returnedWound&&
            (fp::Melee(blow.cause)||blow.cause==hits::BlowCause::Unknown)&&
            guest_combat::paired_hit::PairedFloor(subjectBody,guest_combat::paired_hit::Owner::Guest).outside;
    };
    auto result=ej::SettlePeerDeath(previous,[&]{
        accepted=inspect();
        if(accepted.state==ej::MeleeAtDeath::Unavailable)
            book.DeathSample(row,ej::DeathGate::ObservationUnavailable,GetTickCount64(),subject.handle.generation);
        if(ordinary&&peer_death_damage::Supported(base,target)&&
           (accepted.state==ej::MeleeAtDeath::Free||accepted.state==ej::MeleeAtDeath::HoldingGuest||ej::NeedsRelease(accepted.state))){
            if(!initial.host&&verifiedBody&&target.Same()){
                using S=lethal_contacts::BindingStatus;
                const auto bind=lethal_contacts::CheckDeathBinding(row.slot,blowKey,verifiedBody);
                if(bind!=S::Current)book.DeathSample(row,bind==S::Moved?ej::DeathGate::MovedContactBinding:
                    bind==S::Issued?ej::DeathGate::ContactClaimed:ej::DeathGate::ContactBindingChanged,
                    GetTickCount64(),subject.handle.generation);
            }
            if(returnedWound){
                if(returnedContact())return accepted;
                observationChanged=true;return ej::DeathReading{};
            }
            lethal_contacts::ReadySample why{};
            if(!lethal_contacts::Ready(row.slot,blowKey,row.reportedShot,GetTickCount64(),blow,&why)){
                if(initial.host&&row.guestDeathReported){
                    using S=lethal_contacts::Readiness;using N=terminal_finisher::Note;
                    const auto reason=why.result;
                    const auto n=reason==S::Binding?N::Binding:reason==S::Claimed?N::Claimed:reason==S::Ambiguous?N::Ambiguous:
                        reason==S::Serial?N::Serial:N::Timer;
                    terminal_finisher::journal.Predicate(terminal_finisher::Identity(blowKey.scope,blowKey.target,row),
                        {why.prior.victim,why.body},{blowKey.victim,subjectBody},n,terminal_finisher::names[static_cast<unsigned>(n)],GetTickCount64(),0,why.serial,row.reportedShot,why.waiting);
                }
                book.DeathSample(row,ej::DeathGate::ContactPending,GetTickCount64(),subject.handle.generation);
                observationChanged=true;return ej::DeathReading{};
            }
        }
        if(protectedMelee()){observationChanged=true;return ej::DeathReading{};}
        return accepted;
    },[&](const ej::DeathAction& action){
        const auto again=inspect();
        if(protectedMelee()||!ej::NeedsRelease(again.state)||again.action!=action||!current(false)){
            observationChanged=true;return false;
        }
        if(shownHostKill(blow.cause)!=fp::ShownBy::None){observationChanged=true;return false;}
        const bool cancelled=victim_roots::AbortExact(subject,subjectBody,{action.instance,action.move,{},action.actionGeneration});
        if(!cancelled)book.DeathSample(row,ej::DeathGate::CancelRefused,GetTickCount64(),subject.handle.generation);
        return cancelled;
    },[&]{
        const auto stillEligible=[&]{
            const auto reading=inspect();
            if(protectedMelee()){observationChanged=true;return false;}
            const bool ready=reading.state==ej::MeleeAtDeath::Free||
                             ((ej::NeedsRelease(reading.state)||reading.state==ej::MeleeAtDeath::HoldingGuest)&&reading==accepted);
            if(!ready)observationChanged=true;
            return ready;
        };
        // MirrorPeerDeath can run before the next frame presenter. Close the
        // host stream on this still-living body before stock takes its ragdoll.
        if(!initial.host&&ordinary&&!infected&&row.peerKilled&&host_timing::humanAllStates.load()&&
           accepted.state==ej::MeleeAtDeath::Free&&target.Same()&&current(false,subject.handle.generation)){
            host_root::Body body{};enemy_animation::Map map{};
            if(host_root::ForActor(subjectBody,body,map)&&host_root::DeathHandoff(body,row)&&
               map.actor==subjectBody&&map.generation==subject.handle.generation)
                host_root::Present(body,map,GetTickCount64());
        }
        if(!ordinary||!peer_death_damage::Supported(base,target)){
            if(ordinary&&initial.host&&row.guestDeathReported)return false;
            return (!infected||stillEligible())&&Die(id);
        }
        book.DeathSample(row,ej::DeathGate::BeforeBlow,GetTickCount64(),subject.handle.generation);
        if(returnedWound){
            if(!stillEligible()||!returnedContact()||!current(false,subject.handle.generation,true))return false;
            if(!returnedContact(true)){
                current(false,subject.handle.generation,false,true);
                return false;
            }
            return Die(id);
        }
        bool returned{};
        const bool issued=lethal_blow::Apply(base,*this,target,initial,blow,stillEligible,damage,[&]{
            if constexpr(requires{current(false,subject.handle.generation,true);})
                return current(false,subject.handle.generation,true);
            else return current(false,subject.handle.generation);
        },[&]{
            if constexpr(requires{current(false,subject.handle.generation,false,true);})
                current(false,subject.handle.generation,false,true);
        },[&]{
            // A final rendered pose can arrive between the script checks and the claim.
            const auto claim=[&]{
                if(protectedMelee())return false;
                if(!heldShot)return lethal_contacts::Claim(row.slot,blowKey);
                std::lock_guard guard(lethal_contacts::lock);
                auto& slot=lethal_contacts::slots[row.slot];
                if(hostage_release::Contact(slot,blowKey,row,initial.host)!=shot||slot.hit!=blow)return false;
                return slot.issued=true;
            };
            if(!incomingHostDeath||!fp::Melee(blow.cause))return claim();
            if(fp::ledger.ClaimUnshown(row.slot,presentationKey,claim))return true;
            observationChanged=true;return false;
        },blowKey,humanBlow?&returned:nullptr,nullptr,nullptr,!heldShot,humanBlow);
        if(humanBlow&&issued)
            humanCheck=human_death::Returned(row.slot,blowKey,verifiedBody,returned,damage);
        if(issued&&shot&&damage.after&&*damage.after==0&&hostage_release::Gun(blow))
            hostage_release::watch.Applied(blowKey,initial.host,shot);
        if(!issued)book.DeathSample(row,ej::DeathGate::StockNotIssued,GetTickCount64(),subject.handle.generation);
        return issued;
    },current);
    result.recheckBeforeDamage=humanCheck||((infected||confirmedHumanDeath)&&!result.issued&&(result.recheckBeforeDamage||observationChanged));
    if(result.issued&&(incomingHostDeath||fp::ownsDeath)&&ordinary&&infected)fp::ledger.Track(presentationKey,0,copied.wire,blow.cause,GetTickCount64(),true);
    if(result.issued&&copied.wire)fp::ledger.Issued(copied.key,copied.wire);
    result.damage=damage;
    if(melee_trace::memory.load()&&(result.issued||result.released.instance))
        melee_trace::Edge(melee_trace::ActorLife,31,result.released.instance,result.released.actionGeneration,
            {initial.host?id:peer,initial.host?peer:id,result.issued,static_cast<unsigned>(damage.before),
             damage.after?static_cast<unsigned>(*damage.after):UINT32_MAX},version);
    return result;
}
}
