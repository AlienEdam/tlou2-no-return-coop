#pragma once
#include "impact_trace.hpp"
#include "grapple_rescue_selection.hpp"
#include "melee_script.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "victim_roots.hpp"
#include "guest_enemy_chain.hpp"
#include "player_melee_participants.hpp"
#include "runner_approach.hpp"
#include "runner_contact.hpp"
#include "runner_contact_evidence.hpp"
#include "swing_contact_binding.hpp"
#include "swing_origin.hpp"
#include "bystander_clips.hpp"
#include "bystander_lease.hpp"
#include "melee_getter.hpp"
#include "human_melee_hooks.hpp"
#include "human_state_native.hpp"
#include "coop_revive_target.hpp"
#include "rescue_successors_native.hpp"

namespace standalone::victim_roots {
namespace mem=native_join::native;
inline void RecordContestBirth(void* descriptor,std::uintptr_t result){
    if(result)grapple_rescue::successors::ActionStarted(descriptor);
    const auto scope=stage_priority::decisions.activeScope.load(std::memory_order_relaxed);
    if(!scope||!descriptor)return;
    std::array<mem::Handle,2> roles{};unsigned generation{};
    if(!mem::Read(reinterpret_cast<std::uintptr_t>(descriptor)+8,roles))return;
    const bool host=stage_priority::decisions.hostScope.load()==scope;
    const auto physical=mem::Seat(0);
    const auto& role=roles[host?1:0];
    if(!physical.slot||role.slot!=physical.slot||role.generation!=physical.generation||!roles[host?0:1].slot||
       !mem::Read(result+0x94,generation))return;
    stage_priority::births.Note(scope,result,generation,GetTickCount64());
}
inline bool RoleClip(std::uintptr_t def,unsigned role,std::uint64_t& clip){
    std::uintptr_t track{};
    return def&&role<2&&mem::Read(def+0x68+role*8,track)&&track&&mem::Read(track+0x20,clip)&&clip;
}
inline bool HumanRoleClip(std::uintptr_t def,unsigned role,std::uint64_t& clip){
    std::uintptr_t track{};
    return human_melee_trace::RoleTrack(def,role,[](auto at,auto& value){return mem::Read(at,value);},track)&&
           track&&mem::Read(track+0x20,clip)&&clip;
}
inline std::optional<Id> HumanVictimClip(std::uintptr_t definition){
    Id track{},clip{};
    if(!human_melee_trace::RoleTrack(definition,1,[](auto at,auto& value){return mem::Read(at,value);},track)||
       (track&&!mem::Read(track+0x20,clip)))return std::nullopt;
    return clip;
}
namespace melee=r97_melee;
using Pin=encounter_start_pin::Target;
inline constexpr std::array Pins{
    Pin{"AI commits chosen attack",0x6e3763,36,0x02629945bb608093ULL},
    Pin{"script commits chosen attack",0xe7a364,36,0xba99baef3442e12dULL},
    Pin{"stock action start",0xef9de0,40,0x910532b90561eed8ULL},
    Pin{"script tests queue argument",0xe7a28a,22,0x016fb5804860d22dULL},
    Pin{"get action definition",0xede220,32,0x1402016aa08fce93ULL},
    Pin{"cancel exact action",0xed8680,40,0x0e5c45d305491064ULL},
    Pin{"AI commits a continuation of the current melee action",0xefb4f0,32,0x2d23fdd494195a58ULL},
    Pin{"retail copies the preceding action's local lineage into the continuation",0xefb1f6,87,0x8db1e874e57fe1e2ULL}
};
using Commit=std::uintptr_t(__fastcall*)(void*);
inline Commit stock{};
inline std::uintptr_t ObservedStock(void* args){
    const auto result=stock(args);
    grapple_rescue::successors::StockResult(args,result);
    return result;
}
struct Descriptor {
    Id name{};
    std::uintptr_t a{},b{};
    mem::Handle attacker{},defender{};
};
// Only the local rescue veto needs the wider opening set. Do not admit
// these extra moves to the normal recording or replication paths.
inline bool GrabOpening(Id name){
    const auto phase=r28_grab::Classify(name);
    return phase==r28_grab::Phase::Tell||phase==r28_grab::Phase::Lunge||
        (melee::StandingGrab(name)&&!melee::CanContinueStandingStage(name))||
        name==0x16c02bae5d8b3108ULL||name==0x8ee84c65a2165906ULL; // crawler back/front enter
}
inline Descriptor ReadDescriptor(void* args,bool playerFirst=false,Id debitFinisher=0,Id pairedMove=0,bool localPause=false){
    const auto data=reinterpret_cast<std::uintptr_t>(args);
    std::uintptr_t definition{};Descriptor d;mem::Handle third{},fourth{};
    if(!mem::Read(data,definition)||!mem::Read(definition,d.name)||
       !(playerFirst?((pairedMove&&d.name==pairedMove)||(debitFinisher&&d.name==debitFinisher&&guest_combat::TerminalMove(d.name))||
                      melee::PlayerMeleeName(d.name)||melee::FreeSwingName(d.name)||d.name==melee::PlayerDodgeRoot||melee::DodgeDirection(d.name)||d.name==melee::DodgeBackCounter):
            (melee::VictimRootMove(d.name)||(localPause&&GrabOpening(d.name))||
             stalker_swings::ComboTell(d.name)||runner_swing::Part(d.name)!=runner_swing::ContactPart::Other))||
       !mem::Read(data+8,d.attacker)||!mem::Read(data+24,d.defender)||!mem::Read(data+40,third)||!mem::Read(data+56,fourth)||
       mem::Resolve(third)||mem::Resolve(fourth))return {};
    d.a=mem::Resolve(d.attacker);d.b=mem::Resolve(d.defender);return d;
}
inline Action AcceptedAction(std::uintptr_t instance,Id name){
    Action action{instance,name};
    if(instance){
        mem::Read(instance+0x94,action.generation);
        mem::Read(instance+0xd18,action.lineage);
    }
    if(instance&&action.generation&&melee_trace::memory.load()){
        const auto* ctx=melee_trace::Context();
        if(ctx&&ctx->call)melee_trace::Edge(melee_trace::ActorLife,4,ctx->call,0,
            {instance,action.generation,name,action.lineage.id,melee_trace::Pack(action.lineage.step,action.lineage.context)});
    }
    return action;
}
inline const char* BindingFailure(const Pair& p,unsigned seat,const nr_enemy::Link& link,Id version,Id now){
    if(seat>1||native_join::practiceProfile||!melee::SameRoute(link,version,now))return "co-op encounter route unavailable";
    const auto other=mem::Player(1-seat);
    if(!other)return "other player seat unavailable";
    if(p.enemy.run!=link.run||p.enemy.encounter!=link.encounter)return "runner encounter changed";
    if(!p.attacker.Matches(p.attackerBody))return "runner body no longer matched its recorded identity";
    if(!p.defender.Matches(p.defenderBody))return "victim body no longer matched its recorded identity";
    if(mem::Player(seat)!=p.defenderBody)return "victim no longer occupied the recorded player seat";
    if(other==p.attackerBody||other==p.defenderBody||p.attackerBody==p.defenderBody)return "runner and player seats overlapped";
    const auto row=enemies::FindActor(p.attacker);
    if(!melee::Bound(row))return "runner no longer live and paired in the roster";
    if(row.key!=p.enemy||row.peerId!=p.peer||p.attacker.id!=p.enemy.id)return "runner roster identity changed";
    if(seat&&!animation::OwnedEncounterPartner(mem::Seat(1),p.defenderBody,link.run))return "displayed partner ownership changed";
    return nullptr;
}
inline bool Bound(const Pair& p,unsigned seat,const nr_enemy::Link& link,Id version,Id now){
    return !BindingFailure(p,seat,link,version,now);
}
inline Id PublishOwnedSwing(const nr_enemy::Link& link,Id scope,Id now,Move move,const Pair& pair){
    if(!move.solo&&melee::TimedRunnerSwing(move)&&melee::victimRoots.SupportsRunnerStagePlacement(scope)&&
       Bound(pair,0,link,scope,now)){
        const auto world=infected_melee_frame::ReadWorldInput(pair.attackerBody+0x100);
        if(world&&Bound(pair,0,link,scope,GetTickCount64()))
            move.swingOrigin=melee::SwingOrigin{*world,pair.attacker.handle.generation,pair.defender.handle.generation};
    }
    Id serial{};const auto recording=human_melee_trace::enabled.load(std::memory_order_relaxed);
    const auto episode=melee::victimRoots.Publish(scope,now,move,recording?&serial:nullptr);
    if(recording&&episode&&serial){move.episode=episode;move.serial=serial;human_melee_trace::Sign(move,0,pair.attackerBody,human_melee_trace::VictimStages);}
    return episode;
}
inline bool FollowOwnerBody(Pair& actors,void* context,const nr_enemy::View& view){
    if(!melee::Bound(view)||view.key!=actors.enemy||view.peerId!=actors.peer)return false;
    auto observed=actors;
    observed.attackerBody=mem::Resolve(actors.attacker.handle);
    if(!actors.attacker.Matches(observed.attackerBody)){
        const auto binding=enemies::Resolve(context,view.key);
        if(!binding||binding.generation!=actors.attacker.handle.generation)return false;
        observed.attackerBody=binding.actor;
        observed.attacker=guest_combat::Identify(binding.actor);
    }
    return SameParticipants(actors,observed);
}
struct Owner {
    Id scope{},last{};
    Move move{};
    Pair pair{};
    Action action{};
    nr_enemy::Link link{};
    Id started{};
    StandingStageContinuity standingStage{};
    const char* endReason{};
    Id endLocalMove{};
    bool windupAwaitingRead{};
    bool strikeReplacementReported{};
    StrikeWatch strikeWatch{};
    Id strikeBegan{}; // Diagnostic timestamp for the signed strike that can produce a contact.
    Id soloClip{};
    Id actionStart{};
};
inline std::mutex sourcesLock;
inline std::array<Owner,Slots> sources{};
inline std::array<HostRoot,Slots> mirrors{};
struct WaitingStalkerPhase {
    Id room{},arrival{},tried{};Pair actors{};Move move{};
    void Received(Id scope,const Pair& p,const Move& m,Id seen,Id now,const HostRoot& mirror){
        if(move.episode&&(room!=scope||actors!=p||m.episode>move.episode||
           (m.episode==move.episode&&(m.ended||m.phase.index>move.phase.index))))*this={};
        if(!mirror.PendingStalkerPhase(scope,p,m)||m.serial<move.serial)return;
        room=scope;actors=p;move=m;arrival=seen;tried=now;
    }
    bool Due(Id scope,Id now,const HostRoot& mirror){
        if(!move.episode)return false;
        if(room!=scope||standalone::LocalObservationAge(now,arrival)>500||
           !mirror.PendingStalkerPhase(scope,actors,move)||mirror.attemptStage==move.phase.index){
            *this={};return false;
        }
        return tried!=now;
    }
};
inline std::array<WaitingStalkerPhase,Slots> waitingStalkerPhases{};
struct PendingPriority {Move move{};Id scope{},seen{},tried{};};
inline std::array<PendingPriority,Slots> priorityStages{};
inline std::mutex hostStalkerLock;
inline std::array<HostStalkerPredecessor,Slots> hostStalkerPredecessors{};
inline std::array<PendingHostStrike,Slots> pendingHostStrikes{};
inline std::mutex guestChainsLock;
inline std::array<GuestEnemyChain,Slots> guestChains;
inline std::mutex contactLock;
inline std::array<std::array<RunnerContact,Slots>,2> contacts;
inline bool ReadCurrent(const guest_combat::Actor&,std::uintptr_t,Action&);
inline bool AbortExact(const guest_combat::Actor&,std::uintptr_t,Action,bool human=false,bool (*admit)()=nullptr);
inline Id SoloClip(const Pair&,const Action&,bool&);
inline void NoteAcceptedStage(const Move& move,const char* event,const nr_enemy::Link& link,
                              const Pair& pair,unsigned seat,Id scope,const Action& accepted,
                              const char* reason=nullptr,Id localMove=0,bool usedRunnerFrames=false){
    impact::Binding(scope,move.episode,move.serial,move.name,accepted.instance,accepted.generation,seat,2,move.ended);
    if(link.host&&seat==1&&!move.ended&&melee::StalkerStage(move)&&accepted.instance){
        const auto v=enemies::FindActor(pair.attacker);
        if(v.slot<Slots&&v.key==pair.enemy&&v.peerId==pair.peer){
            std::lock_guard lock(hostStalkerLock);
            hostStalkerPredecessors[v.slot]={scope,move.episode,GetTickCount64(),pair,accepted,melee::RootName(move),move.phase.index};
        }
    }
    if(ContactStrikeStage(move)&&accepted.instance&&accepted.generation)
        runnerBindings.Note(scope,move,link.host,GetTickCount64(),event,pair,pair,accepted);
    // The caller has the action the game accepted or witnessed. Capture the two
    // body roots here, using the same seats and handles on both sides of the read.
    const auto stillBound=[&]{
        return enemies::scopeVersion.load()==scope && enemies::worldActive.load() && native_join::shared.actorAllowed.load() &&
               mem::Player(seat)==pair.defenderBody && pair.attacker.Matches(pair.attackerBody) && pair.defender.Matches(pair.defenderBody);
    };
    auto positions=MeasureSwing(move,pair,link,seat,accepted,stillBound,enemies::PlayerPosition,GetTickCount64);
    if(positions.begin&&!link.host&&stillBound())positions.hostRunner=enemies::GuestRunnerAtMelee(link,pair,scope,positions.end);
    if(melee::ValidRunnerInputFrames(move)||melee::UsableNpcInputFrames(move)){
        positions.contactFrames=move.contactFrames;
        positions.usedContactFrames=usedRunnerFrames;
    }
    history.Note(move,event,link,0,reason,localMove,positions);
}
inline bool DuplicateContact(unsigned slot,Id version,const Pair&,const Action&,Id name);
inline void NoteContactDecision(OwnerContactDecision& row,unsigned seat,const nr_enemy::Link& link,Id scope,
                                const Pair& pair,Id leaf,const char* gate){
    if(seat||link.host||!infected_archetype::Runner(pair.enemy.spawner))return;
    row.tick=GetTickCount64();row.scope=scope;row.pair=pair;row.leaf=leaf;row.gate=gate;
    if(currentContactHit)row.physicalHit=currentContactHit(row);
    ownerContactDecisions.Add(row);
}
inline std::uintptr_t ObserveContact(void* args,const Descriptor& d,const Pair& p,unsigned slot,unsigned seat,
                                    Id scope,const nr_enemy::Link& link,DWORD error){
    // Both natural stock selections run exactly once, regardless of eligibility to publish.
    const auto pass=[&]{SetLastError(error);return ObservedStock(args);};
    Action parent{};Lineage chosen{};
    OwnerContactDecision decision{};
    const auto note=[&](const char* gate){
        decision.nativeParent=parent;decision.parent=parent.name;decision.parentGeneration=parent.generation;
        NoteContactDecision(decision,seat,link,scope,p,d.name,gate);
    };
    const auto unobserved=[&](const char* gate){note(gate);return pass();};
    if(!melee::victimRoots.SupportsRunnerContacts(scope))return unobserved("runner contacts not negotiated");
    if(!infected_archetype::Runner(p.enemy.spawner))return pass();
    if(!ReadCurrent(p.attacker,p.attackerBody,parent))return unobserved("runner native action unreadable");
    if(!parent.instance)return unobserved("no native runner strike");
    if(!mem::Read(reinterpret_cast<std::uintptr_t>(args)+0x3c0,chosen))return unobserved("selected contact lineage unreadable");
    if(!Follows(chosen,parent.lineage))return unobserved("selected contact does not follow runner action");
    if(seat&&DuplicateContact(slot,scope,p,parent,d.name)){SetLastError(error);return 0;}
    const auto result=pass();const auto after=GetLastError();
    const auto observe=[&]{
        const auto now=GetTickCount64();
        if(!result){note("stock contact child did not start");return;}
        if(!Bound(p,seat,link,scope,now)){note("contact actors changed after stock start");return;}
        const auto accepted=AcceptedAction(result,d.name);
        RunnerContact witness;
        {
            std::lock_guard guard(contactLock);auto& entry=contacts[seat][slot];
            if(entry.scope==scope&&entry.pair==p&&entry.SameParent(parent))decision.previousWitnessAt=entry.at;
            const char* why{};
            const bool complete=entry.Observe(scope,p,parent,chosen,accepted,now,&why);
            if(entry.scope==scope&&entry.pair==p&&entry.SameParent(parent)){
                decision.reaction=entry.reaction.name;decision.follow=entry.follow.name;
            }
            if(!complete){note(why);return;}
            witness=entry;
        }
        if(seat){
            if(!link.host){
                std::lock_guard guard(guestChainsLock);
                auto& chain=guestChains[slot];Move localContact{};
                if(chain.ObserveContact(scope,p,parent,witness.follow,witness.reaction.name,&localContact)){
                    if(localContact.episode)
                        history.Note(localContact,"guest-copy-native-landing",link,0,"native runner follow and partner flinch",witness.reaction.name);
                    chain.Confirm([&](const Move& move,const Action& action){
                        history.Note(move,move.runnerReaction?"guest-copy-native-follow-confirmed":"guest-copy-chained",link,0,nullptr,action.name);
                    });
                }
            }
            return;
        }
        std::lock_guard guard(sourcesLock);auto& owner=sources[slot];Move next{};
        if(owner.scope!=scope||owner.pair!=p){note("owner has no bound strike for this pair");return;}
        decision.episode=owner.move.episode;decision.phase=owner.move.phase.index;
        if(const auto* why=witness.AdvanceRefusal(scope,p,owner.move,owner.action,next)){note(why);return;}
        if(!melee::victimRoots.SupportsRunnerContacts(scope,&next)){note("signed contact variant not negotiated");return;}
        const bool queued=PublishOwnedSwing(link,scope,now,next,p)!=0;
        note(queued?"published":"publication queue refused contact");
        owner.actionStart=now;owner.action=witness.follow;owner.move=next;owner.last=queued?now:0;
        history.Note(next,link.host?"host-owner-phase":"guest-phase",link,0,"runner contact and victim reaction confirmed",
                     witness.reaction.name,{}, {},nullptr,queued);
    };
    observe();SetLastError(after);return result;
}
inline std::uintptr_t GuestNaturalPhase(void* args,Id name,const Pair& pair,unsigned slot,Id scope,const nr_enemy::Link& link,DWORD error);
inline std::array<GuestWindow,Slots> offered{}; // protected by sourcesLock
template<class Publish> bool FinishOwner(Owner& row,Id now,const char* reason,Id localMove,Publish publish,bool retainEnd=false){
    const bool timed=melee::ClickerFrenzy(row.move.name)||melee::TimedRunnerSwing(row.move);
    if((retainEnd||melee::StandingGrab(row.move.name)||timed)&&!row.move.ended){
        row.move.ended=true;
        row.endReason=reason;
        row.endLocalMove=localMove;
        if(timed&&row.started&&!row.move.solo)
            row.move.playedMs=static_cast<std::uint32_t>(std::min<Id>(UINT32_MAX,LocalObservationAge(now,row.started)));
    }
    auto m=row.move;m.ended=true;m.contactFrames.reset();
    // A superseding native action owns its new locator. End the signed stage without borrowing it.
    const auto queued=publish(m);
    if(!queued)return false;
    if(row.link.host)stage_priority::decisions.AttackEnded(row.scope,{m.spawner,m.ordinal,m.guestId,m.hostId},m.episode);
    if(row.link.host&&melee::StandingGrab(m.name)&&row.endLocalMove&&row.endLocalMove!=m.name)
        ownerReversal.store({row.scope,now,row.endLocalMove,row.pair});
    history.Note(m,row.link.host?"host-owner-ended":"guest-ended",row.link,0,
        row.endReason?row.endReason:reason,row.endLocalMove?row.endLocalMove:localMove);
    ++(row.link.host?hostOwnerEnds:ownerEnds);row={};return true;
}
inline bool EndOwner(Owner& row,Id now,const char* reason=nullptr,Id localMove=0,bool retainEnd=false){
    return FinishOwner(row,now,reason,localMove,[&](const Move& m){
        return row.endLocalMove&&row.endLocalMove!=m.name?melee::victimRoots.Publish(row.scope,now,m):
            PublishOwnedSwing(row.link,row.scope,now,m,row.pair);
    },retainEnd);
}
template<class Read> bool AttachedStandingGrab(const Pair& pair,Id name,Action& action,Read read,Action* defender=nullptr){
    Action enemy{},player{};
    if(!StandingGrabEnabled(pair.enemy.spawner)||!melee::StandingGrab(name)||
       !pair.attackerBody||!pair.defenderBody||pair.attackerBody==pair.defenderBody||
       !read(pair.attacker,pair.attackerBody,enemy)||enemy.name!=name||!enemy.instance||
       !read(pair.defender,pair.defenderBody,player)||!enemy.Matches(player))return false;
    if(defender)*defender=player;
    action=enemy;return true;
}
inline bool AttachedStandingGrab(const Pair& pair,Id name,Action& action,Action* defender=nullptr){
    return AttachedStandingGrab(pair,name,action,[](const auto& actor,auto body,Action& out){return ReadCurrent(actor,body,out);},defender);
}
// A physical victim can move while both controllers still name the exact
// same hold. Only change addresses after verifying the seats and roster.
// Never bridge a new allocation or inherit the press on a different life.
inline bool SameStandingHold(const Owner& row,const Pair& current,const Action& active,const Action& victim){
    const auto& prior=row.pair;
    return row.move.episode&&!row.move.ended&&row.move.name==melee::StandingStruggle&&
        prior.defenderBody!=current.defenderBody&&prior.defender==current.defender&&
        prior.attacker==current.attacker&&prior.enemy==current.enemy&&prior.peer==current.peer&&
        row.action.name==row.move.name&&row.action.generation&&row.action.generation==active.generation&&
        row.action.Matches(active)&&active==victim;
}
inline bool FollowOwnerStage(Owner& row,const Pair& pair,const Action& attached){
    const bool first=!row.standingStage.replaced;
    if(!row.standingStage.Observe(row.pair,pair,row.action,attached))return false;
    if(first&&row.standingStage.replaced)
        history.Note(row.move,row.link.host?"host-owner-stage-continued":"guest-stage-continued",row.link);
    return true;
}
inline void ObserveStandingGrab(const nr_enemy::Link& link,Id version,Id now,const nr_enemy::View& v,
                                const melee::ActorPair& physical,Id name){
    if(v.slot>=Slots)return;
    const Pair pair{v.key,v.peerId,physical.enemy,physical.player,physical.enemyBody,physical.playerBody};
    Action action{},defender{};
    if(!Bound(pair,0,link,version,now)||!AttachedStandingGrab(pair,name,action,&defender)||!physical.Live(0))return;
    std::lock_guard guard(sourcesLock);
    auto& row=sources[v.slot];
    if(row.scope!=version)row={};
    // Preserve a witnessed separation even if its signed end has to wait for space.
    if(row.move.ended&&!EndOwner(row,now))return;
    if(SameStandingHold(row,pair,action,defender))row.pair=pair;
    if(row.move.episode&&FollowOwnerStage(row,pair,action))return;
    if(row.move.episode&&SameParticipants(row.pair,pair)&&row.action.Matches(action))return;
    if(row.move.episode&&!EndOwner(row,now,"a new shared grab stage was observed",name))return;
    // The observed enter and hold can each reach a peer whose preceding action already ended.
    auto move=melee::ActionOf(v,link,name,true,false);
    move.episode=melee::victimRoots.Publish(version,now,move);
    if(!move.episode)return;
    row={version,now,move,pair,action,link,now};
    row.standingStage.Observe(row.pair,pair,row.action,action);
    ++(link.host?hostOwnerStarts:ownerStarts);
    history.Note(move,link.host?"host-owner-started":"guest-started",link);
}
using ReadRunnerAction=bool(*)(const guest_combat::Actor&,std::uintptr_t,Action&);
inline WindupAtSelection ReadSelectingWindup(unsigned slot,Id version,const Pair& pair,Id strike,const Lineage& chosen,
                                            ReadRunnerAction read=ReadCurrent){
    if(!chosen.Valid()||!infected_archetype::Runner(pair.enemy.spawner)||!runner_swing::FamilyForStrike(strike))return {};
    Pair priorPair{};WindupAtSelection witness{};
    {
        std::lock_guard guard(sourcesLock);
        const auto& owner=sources[slot];
        if(owner.scope!=version||!WindupAtSelection::NeedsRead(owner.move,owner.action,strike))return {};
        witness.episode=owner.move.episode;
        priorPair=owner.pair;
    }
    if(!SameParticipants(priorPair,pair)||!read(pair.attacker,pair.attackerBody,witness.live)||
       !Follows(chosen,witness.live.lineage))return {};
    return witness;
}

struct RefusedStrike {
    Id scope{},strike{};
    Pair pair{};
    Move opening{};
    Lineage child{};
    SwingPositions::StrikeReach reach{};
    bool Matches(Id room,const Pair& actors,Id next,const Lineage& selected,const Owner& owner)const{
        auto recorded=pair;
        return scope==room&&strike==next&&selected.Valid()&&child==selected&&
            (!owner.move.episode||(owner.scope==room&&owner.move.episode==opening.episode))&&SameParticipants(recorded,actors);
    }
};
inline std::array<RefusedStrike,Slots> refusedStrikes{}; // protected by sourcesLock

// Only the physical guest may withdraw its own first strike. The receiving host
// already declines local continuations against this partner and follows the signed stage.
template<class ReadAction,class Sample,class Cancel,class End,class Note>
bool CheckGuestStrikeReach(Route route,unsigned slot,Id scope,const Pair& pair,Id strike,const Lineage& child,
                           ReadAction read,Sample sample,Cancel cancel,End end,Note note){
    if(route!=Route::LocalGuest||slot>=Slots)return false;
    const auto* runner=runner_swing::FamilyForStrike(strike);
    const auto* stalker=stalker_swings::FamilyForStrike(strike);
    if(!((runner&&infected_archetype::Runner(pair.enemy.spawner))||
         (stalker&&infected_archetype::Stalker(pair.enemy.spawner))))return false;
    Move opening{};Action parent{};
    {
        std::lock_guard guard(sourcesLock);
        auto& owner=sources[slot];
        const auto& prior=refusedStrikes[slot];
        if(prior.Matches(scope,pair,strike,child,owner)){
            SwingPositions positions{};positions.strikeReach=prior.reach;
            note(prior.opening,"repeat of refused strike",positions);
            return true;
        }
        if(owner.scope!=scope||!owner.move.episode||owner.move.ended||!owner.move.npcAttacks||
           owner.move.partnerTarget||owner.move.witnessedPair||owner.move.phase.index||
           (runner?RunnerStrikeFor(owner.move.name):stalker_swings::FirstStrike(owner.move.name))!=strike||
           !SameParticipants(owner.pair,pair))return false;
        opening=owner.move;parent=owner.action;
    }
    Action live{};
    // The selected roles identify whose positions to read. Withdrawing a strike
    // also requires its exact signed predecessor, including when stock detached it.
    const char* missing=nullptr;
    if(!parent.instance||!parent.generation||parent.name!=opening.name)missing="opening action unavailable";
    else if(!read(live))missing="current action unreadable";
    else if(live.instance&&(!parent.Matches(live)||live.generation!=parent.generation))missing="live windup mismatch";
    else if(!Follows(child,live.instance?live.lineage:parent.lineage))missing="selected sequence mismatch";
    auto positions=sample(opening);
    positions.strikeReach=MeasureStrikeReach(positions,runner?runner->reachMetres:stalker->reachMetres);
    auto& reach=*positions.strikeReach;
    reach.predecessor=missing?missing:(live.instance?"verified live windup":"verified detached windup");
    if(missing||!OutsideStrikeReach(reach)){
        std::lock_guard guard(sourcesLock);
        if(refusedStrikes[slot].Matches(scope,pair,strike,child,sources[slot])){
            positions.strikeReach=refusedStrikes[slot].reach;
            note(opening,"repeat of refused strike",positions);
            return true;
        }
        note(opening,missing?"stock selection, predecessor unverified":
            !reach.distance?"stock selection, body positions unavailable":"stock selection, within reach",positions);
        return false;
    }
    {
        std::lock_guard guard(sourcesLock);
        auto& owner=sources[slot];
        if(refusedStrikes[slot].Matches(scope,pair,strike,child,owner)){
            note(opening,"repeat of refused strike",positions);
            return true;
        }
        Action current{};
        if(owner.scope!=scope||owner.move.episode!=opening.episode||owner.move.ended||owner.move.name!=opening.name||
           owner.move.phase.index||owner.action!=parent||owner.pair!=pair||!read(current)||current!=live){
            note(opening,"stock selection, windup changed during reach check",positions);
            return false;
        }
        // Commit the terminal stage before calling the native cancel, which can
        // re-enter selection. EndOwner retains the terminal row if the wire queue is full.
        reach.queued=end(owner);
        refusedStrikes[slot]={scope,strike,pair,opening,child,reach};
    }
    reach.cancel=!live.instance?"windup already detached":
        cancel(live)?"exact windup cancelled":"exact windup no longer cancellable";
    note(opening,"outside reach, first strike refused",positions);
    return true;
}
// Read the accepted opening's two world inputs before the game can reuse the selection.
inline void CaptureRunnerOpening(Move& move,const Pair& pair,void* selection,bool compatible){
    if(compatible&&melee::RunnerOpening(move))
        move.contactFrames=infected_melee_frame::ReadContactFrames(reinterpret_cast<std::uintptr_t>(selection),
                                                                   pair.defenderBody,pair.attackerBody);
}
inline bool WindupRolesMatch(const Pair&,const std::array<mem::Handle,4>&);
inline std::optional<infected_melee_frame::ContactFrames> ReadStrikeSelection(const Pair& pair,void* selection,std::optional<Id> hostVictimClip={}){
    const auto address=reinterpret_cast<std::uintptr_t>(selection);
    std::array<mem::Handle,4> roles{};
    if(!address||!mem::Read(address+sizeof(std::uintptr_t),roles)||!WindupRolesMatch(pair,roles)||
       !pair.attacker.Matches(pair.attackerBody)||!pair.defender.Matches(pair.defenderBody))return {};
    if(hostVictimClip)return infected_melee_frame::ReadHumanContactFrames(address,pair.defenderBody,pair.attackerBody,*hostVictimClip==0);
    return infected_melee_frame::ReadContactFrames(address,pair.defenderBody,pair.attackerBody);
}
inline bool NoActor(mem::Handle handle);
inline bool SameHandle(mem::Handle a,mem::Handle b);
// Both AI selection entries pass here. Inspect the two authored roles before
// catalogue filtering, so a new paired move cannot choose the partner copy.
inline bool (*expectedNativePlayerAttack)(void*,Id,Id,mem::Handle,mem::Handle,std::uintptr_t,std::uintptr_t){};
inline bool BystanderSelection(void* args){
    if(native_join::practiceProfile||!enemies::worldActive.load(std::memory_order_relaxed))return false;
    const auto at=reinterpret_cast<std::uintptr_t>(args);
    std::uintptr_t def{};std::array<mem::Handle,4> roles{};
    if(!at||!mem::Read(at,def)||!def||!mem::Read(at+8,roles)||!NoActor(roles[2])||!NoActor(roles[3]))return false;
    const auto physical=mem::Seat(0),copy=mem::Seat(1);
    if(SameHandle(roles[0],physical)||SameHandle(roles[1],physical))return false;
    if(!copy.slot||!copy.generation)return false;
    const bool playerFirst=SameHandle(roles[0],copy);
    if(!playerFirst&&!SameHandle(roles[1],copy))return false;
    const auto scope=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();
    if(!melee::SameRoute(link,scope,GetTickCount64())||!melee::playerDodges.SupportsBystander(scope))return false;
    const auto actor=mem::Resolve(roles[playerFirst?1:0]);
    if(!actor||actor==mem::Player(0)||!guest_combat::InfectedHealthTarget(mem::game,actor)||
       !animation::OwnedEncounterPartner(copy,mem::Resolve(copy),link.run))return false;
    Id name{},clipA{},clipB{};std::array<std::uintptr_t,2> tracks{};
    if(!mem::Read(def,name))return false;
    if(!link.host){
        // A receiving guest only owns a witnessed host grab on this exact copy and enemy.
        const auto lease=bystander::Enemy(actor);
        return !playerFirst&&lease&&lease->victim==0&&lease->copy==mem::Resolve(copy)&&
               lease->playerHandle==copy&&infected_archetype::Clicker(lease->stage.target.spawner)&&melee::StandingGrab(name);
    }
    if(playerFirst&&expectedNativePlayerAttack&&expectedNativePlayerAttack(args,scope,name,copy,roles[1],mem::Resolve(copy),actor))
        return false;
    if(playerFirst&&grapple_rescue::ownerSync&&grapple_rescue::ownerSync(args,scope))return false;
    return melee::StandingGrab(name)||(mem::Read(def+0x68,tracks)&&tracks[0]&&tracks[1]&&
        mem::Read(tracks[0]+0x20,clipA)&&clipA&&mem::Read(tracks[1]+0x20,clipB)&&clipB);
}
inline void CheckPhysicalCommit(std::uintptr_t instance){
    if(!instance||(!bystander::leasedEnemy.load(std::memory_order_acquire)&&!bystander::handbacks.Armed()))return;
    std::array<mem::Handle,2> roles{};
    if(!mem::Read(instance+0x1108,roles))return;
    const auto physical=mem::Seat(0);
    if(SameHandle(roles[0],physical))bystander::PhysicalTakes(mem::Resolve(roles[1]),instance,physical);
    if(SameHandle(roles[1],physical))bystander::PhysicalTakes(mem::Resolve(roles[0]),instance,physical);
}
// Use the same controller slot for admission, owner polling and host playback readback.
inline std::optional<Action> HumanController(const guest_combat::Actor& actor,std::uintptr_t body){
    std::uintptr_t agent{},data{},controller{},table{},getter{};mem::Handle current{},again{};
    if(!actor.Matches(body)||enemy_animation::Family(body)!=2||
       !mem::Read(body+0x1bc8,agent)||!agent||!mem::Read(agent+8,data)||!data||
       !mem::Read(data+0x28,controller)||!controller||!mem::Read(controller,table)||
       !mem::Read(table+0xe8,getter)||getter!=mem::game+melee_getter::NpcControllerAction||
       !mem::Read(controller+0x18,current))return {};
    Action action{};
    if(current.slot||current.generation){
        const auto instance=mem::Resolve(current);
        const auto name=instance?human_state::native::CachedName(instance):std::nullopt;
        if(!name||!*name)return {};
        action=AcceptedAction(instance,*name);
        if(!action.generation||action.generation!=current.generation)return {};
    }
    std::uintptr_t checkedAgent{},checkedData{},checkedController{};
    if(!mem::Read(body+0x1bc8,checkedAgent)||checkedAgent!=agent||!mem::Read(agent+8,checkedData)||checkedData!=data||
       !mem::Read(data+0x28,checkedController)||checkedController!=controller||!mem::Read(controller+0x18,again)||
       again!=current||mem::Resolve(current)!=action.instance||!actor.Matches(body))return {};
    return action;
}
inline std::uintptr_t Selected(void* args,bool continuation){
    const auto error=GetLastError();
    const auto pass=[&]{SetLastError(error);const auto result=ObservedStock(args);const auto after=GetLastError();
        CheckPhysicalCommit(result);SetLastError(after);return result;};
    if(BystanderSelection(args)){SetLastError(error);return 0;}
    if(native_join::practiceProfile||!enemies::worldActive.load(std::memory_order_relaxed))return pass();
    auto d=ReadDescriptor(args);
    Id humanClip{};
    std::optional<Id> humanVictim;
    if(!d.a||!d.b){
        // The physical victim owns a human's AI selection. A victim reaction alone
        // cannot identify the attacking clip. Verify that clip again on the returned allocation.
        const auto at=reinterpret_cast<std::uintptr_t>(args);
        std::uintptr_t def{};Id name{};mem::Handle physical{};
        if(mem::Read(at+24,physical)&&physical.slot&&physical==mem::Seat(0)&&mem::Read(at,def)&&
           mem::Read(def,name)&&name){
            const bool hostVictim=enemies::CurrentLink().host;
            auto human=ReadDescriptor(args,true,0,name);
            if(human.a&&human.b&&enemy_animation::Family(human.a)==2&&
               melee::victimRoots.SupportsHumanMelee(enemies::scopeVersion.load(),hostVictim)&&
               (!hostVictim||(humanVictim=HumanVictimClip(def)).has_value())&&HumanRoleClip(def,0,humanClip))d=human;
        }
    }
    if(!d.a||!d.b){
        if(const auto selected=human_melee_trace::SelectedHumanAttack()){
            const bool admitted=melee::VictimRootMove(selected)||stalker_swings::ComboTell(selected)||runner_swing::Part(selected)!=runner_swing::ContactPart::Other;
            human_melee_trace::Declined(admitted?"victim-root ordered actor admission":"victim-root NPC move-family admission");
        }
        return pass();
    }
    if(coop_revive_target::active.load(std::memory_order_acquire)){
        const auto patients=coop_revive_target::CurrentFrame(GetTickCount64());
        if(coop_revive_target::IsPatient(patients,d.defender)&&coop_revive_target::Hostile(patients,d.a)){
            ++coop_revive_target::movesPrevented;SetLastError(error);return 0;
        }
    }
    // Only the later observation of a shared native action on the physical victim can publish a catch.
    if(melee::StandingGrab(d.name)){human_melee_trace::Declined("victim-root standing grab waits for a shared physical action");return pass();}
    const auto now=GetTickCount64(),version=enemies::scopeVersion.load();
    const auto link=enemies::CurrentLink();
    if(!link.Fresh(now)){human_melee_trace::Declined("victim-root link is stale");return pass();}
    const auto route=RouteFor(link.host,d.b,mem::Player(0),mem::Player(1));
    if(route==Route::Stock){human_melee_trace::Declined("victim-root victim seat has no signed route");return pass();}
    const auto attacker=guest_combat::Identify(d.a),defender=guest_combat::Identify(d.b);
    const auto v=enemies::FindActor(attacker);
    const Pair pair{v.key,v.peerId,attacker,defender,d.a,d.b};
    const bool onPartner=route==Route::HostOffer||route==Route::RemoteGuest;
    if(v.slot>=Slots||!Bound(pair,onPartner?1u:0u,link,version,now)){
        human_melee_trace::Declined("victim-root attacker or victim failed the current pair binding");
        if(runner_swing::Part(d.name)!=runner_swing::ContactPart::Other){
            OwnerContactDecision row{};
            NoteContactDecision(row,onPartner?1u:0u,link,version,pair,d.name,"contact actors not bound at selection");
        }
        return pass();
    }
    if(humanClip&&(onPartner||link.host!=humanVictim.has_value()||pair.defenderBody!=mem::Player(0)))return pass();
    if(stalker_swings::ComboTell(d.name)){
        if(!continuation||!infected_archetype::Stalker(pair.enemy.spawner))return pass();
        if(route==Route::HostOffer){
            if(!melee::victimRoots.TracksStalkerBranches(version))return pass();
            Action current{};
            if(!ReadCurrent(pair.attacker,pair.attackerBody,current))return pass();
            bool signedPredecessor{};
            {
                std::lock_guard lock(hostStalkerLock);
                signedPredecessor=hostStalkerPredecessors[v.slot].OwnsTell(version,pair,d.name,current,now);
            }
            if(!signedPredecessor)return pass();
            // The physical victim chooses the branch. Its signed script path
            // uses the game's constructor with the actual predecessor.
            ++declinedHost;SetLastError(error);return 0;
        }
        if(route==Route::RemoteGuest){
            if(!melee::victimRoots.TracksStalkerBranches(version))return pass();
            bool tracked{};
            {
                std::lock_guard guard(guestChainsLock);
                tracked=guestChains[v.slot].TracksStalker(version,pair);
            }
            if(!tracked)return pass();
        }
    }
    if(runner_swing::Part(d.name)!=runner_swing::ContactPart::Other){
        if(continuation)return ObserveContact(args,d,pair,v.slot,onPartner?1u:0u,version,link,error);
        OwnerContactDecision row{};
        NoteContactDecision(row,onPartner?1u:0u,link,version,pair,d.name,"contact child was not a continuation");
        return pass();
    }
    const bool runnerWindup=!continuation&&infected_archetype::Runner(pair.enemy.spawner)&&RunnerStrikeFor(d.name);
    const auto subject=runnerWindup&&!onPartner&&runner_approach::enabled.load(std::memory_order_relaxed)
        ?runner_approach::Identify(link,v,now):std::nullopt;
    if(runnerWindup)++(onPartner?partnerWindupRequests:localWindupRequests);
    if(route==Route::RemoteGuest){
        if(continuation)return GuestNaturalPhase(args,d.name,pair,v.slot,version,link,error);
        SetLastError(error);return 0;
    }
    auto move=melee::ActionOf(v,link,d.name,true,onPartner);
    move.humanAttackerClip=humanClip;move.humanVictimClip=humanVictim;
    if(runnerWindup&&!onPartner)
        CaptureRunnerOpening(move,pair,args,melee::victimRoots.SupportsRunnerOpeningFrames(version));
    // R159: with a current peer, every owner stage carries the two inputs of its own stock
    // selection. Copy them before stock can reuse the selection; the roles must be this pair.
    const bool genericFrames=!onPartner&&melee::victimRoots.SupportsGenericInputFrames(version);
    if(genericFrames&&!continuation&&!move.contactFrames){
        move.contactFrames=ReadStrikeSelection(pair,args,humanVictim);
        if(move.contactFrames&&!melee::UsableNpcInputFrames(move))move.contactFrames.reset();
        if(move.contactFrames)++genericOpeningInputs;
    }
    Lineage wanted{};
    const bool selectionRead=!continuation||onPartner||mem::Read(reinterpret_cast<std::uintptr_t>(args)+0x3c0,wanted);
    if(!selectionRead)wanted={};
    if(continuation&&route==Route::LocalGuest&&CheckGuestStrikeReach(route,v.slot,version,pair,d.name,wanted,
        [&](Action& current){return ReadCurrent(pair.attacker,pair.attackerBody,current);},
        [&](const Move& opening){
            return MeasureSwingBodies(opening,pair,link,0,[&]{return Bound(pair,0,link,version,GetTickCount64());},
                                enemies::PlayerPosition,GetTickCount64);
        },
        [&](const Action& live){return Bound(pair,0,link,version,GetTickCount64())&&
            AbortExact(pair.attacker,pair.attackerBody,live);},
        [&](Owner& owner){return EndOwner(owner,GetTickCount64(),"physical victim beyond first-strike reach",0,true);},
        [&](const Move& opening,const char* reason,const SwingPositions& positions){
            history.Note(opening,"guest-strike-reach",link,0,reason,d.name,positions);
        })){
        SetLastError(error);return 0;
    }
    if(!selectionRead)return pass();
    const auto windup=continuation&&!onPartner?ReadSelectingWindup(v.slot,version,pair,d.name,wanted):WindupAtSelection{};
    // Copy the inputs before stock can reuse its selection. The accepted
    // lineage below decides whether these are the first strike of this windup.
    std::optional<infected_melee_frame::ContactFrames> strikeInputs;
    if(continuation&&!onPartner&&(genericFrames||(infected_archetype::Runner(pair.enemy.spawner)&&runner_swing::FollowThroughFor(d.name)&&
       melee::victimRoots.SupportsRunnerStrikeFrames(version))))strikeInputs=ReadStrikeSelection(pair,args,humanVictim);
    const auto offer=[&]{
        if(continuation){++declinedHost;return;}
        std::lock_guard guard(sourcesLock);
        if(!offered[v.slot].OpenFor(v,version,now)){
            move.episode=melee::victimRoots.Publish(version,now,move);
            if(move.episode){offered[v.slot].Open(v,version,now,180);++proposals;history.Note(move,"host-offered",link);}
        }
        ++declinedHost;
    };
    auto stockError=error;
    const auto original=[&]{const auto value=pass();stockError=GetLastError();return value;};
    const auto observe=[&](std::uintptr_t instance){
        const auto committedAt=GetTickCount64();
        if(!Bound(pair,0,link,version,committedAt))return;
        if(humanClip){
            const auto& inputs=continuation?strikeInputs:move.contactFrames;
            std::uintptr_t def{};Id clip{},name{};std::array<mem::Handle,4> roles{};
            if(!instance||!inputs||!mem::Read(instance+0xe90,def)||!mem::Read(def,name)||name!=d.name||
               (humanVictim&&HumanVictimClip(def)!=humanVictim)||!HumanRoleClip(def,0,clip)||clip!=humanClip||!mem::Read(instance+0x1108,roles)||!WindupRolesMatch(pair,roles)||
               HumanController(pair.attacker,pair.attackerBody)!=AcceptedAction(instance,d.name))return;
        }
        std::lock_guard guard(sourcesLock);auto& row=sources[v.slot];
        if(row.scope!=version)row={};
        const auto accepted=AcceptedAction(instance,d.name);
        if(humanClip&&HumanController(pair.attacker,pair.attackerBody)!=accepted)return;
        const bool sameActors=SameParticipants(row.pair,pair);
        if(row.action==accepted&&sameActors)return;
        // Stock can enter a committed continuation after the previous signed episode ended.
        // A verified human owns this clip and both selection frames even without that predecessor.
        const bool advanced=continuation&&sameActors&&AdvanceOwner(row.move,row.action,wanted,accepted,move);
        const bool windupAdvanced=continuation&&!advanced&&sameActors&&windup.Advance(row.move,row.action,wanted,accepted,move);
        if(continuation&&!advanced&&!windupAdvanced){
            if(!HumanOpeningFromContinuation(move,accepted,humanClip,strikeInputs))return;
        }else if(continuation){
            if(strikeInputs&&melee::RunnerFirstStrike(move))move.contactFrames=strikeInputs;
            else if(strikeInputs&&genericFrames){
                move.contactFrames=strikeInputs;
                if(!melee::UsableNpcInputFrames(move))move.contactFrames.reset();
                else ++genericPhaseInputs;
            }
            // A legacy receiver cannot acknowledge an unfamiliar tell or its following swing.
            // Preserve the last published owner stage so it can still end on that peer.
            if(melee::StalkerTellInPhase(move)&&!melee::victimRoots.CanPublishStalkerStage(version,move))return;
            // A full queue can retry the observed phase on the next script poll.
            const auto queued=PublishOwnedSwing(link,version,committedAt,move,pair);
            row.action=accepted;row.move=move;row.last=queued?committedAt:0;row.actionStart=committedAt;
            if(ContactStrikeStage(move))row.strikeBegan=committedAt;
            NoteAcceptedStage(move,link.host?"host-owner-phase":"guest-phase",link,pair,0,version,accepted,
                              advanced?nullptr:"native windup sequence verified at strike selection");return;
        }
        if(row.move.episode&&!EndOwner(row,committedAt,"another native action committed",d.name))return;
        move.episode=PublishOwnedSwing(link,version,committedAt,move,pair);
        if(move.episode){
            row={version,committedAt,move,pair,accepted,link,committedAt};
            bool boundDefender{};
            if(melee::victimRoots.SupportsSolo(version))row.soloClip=SoloClip(pair,accepted,boundDefender);
            ++(link.host?hostOwnerStarts:ownerStarts);
            NoteAcceptedStage(move,link.host?"host-owner-started":"guest-started",link,pair,0,version,accepted);
        }
    };
    const auto result=CommitForVictim(route==Route::HostOffer,original,offer,observe);
    if(subject)runner_approach::journal.PhysicalRequest(*subject,now,GetTickCount64(),d.name,result!=0);
    if(runnerWindup&&!onPartner)++(result?localWindupAccepts:localWindupDeclines);
    SetLastError(stockError);return result;
}
inline bool PauseLocalStart(void* args,const char* path);
// An explosion is not in the paired move lists below, so stock took every start as its own.
inline bool HoldExplosion(void* args,explosion_start::Path path){
    if(!spores::authority.suppress.load(std::memory_order_relaxed)||native_join::practiceProfile||
       !enemies::worldActive.load(std::memory_order_relaxed)||(melee::incomingNpc.Any()&&melee::incomingNpc.Current()))return false;
    melee_trace::ErrorState preserve;
    const auto data=reinterpret_cast<std::uintptr_t>(args);
    std::uintptr_t definition{};Id name{};mem::Handle attacker{};
    if(!data||!mem::Read(data,definition)||!mem::Read(definition,name)||!melee::Spore(name)||!mem::Read(data+8,attacker))return false;
    const auto actor=guest_combat::Identify(mem::Resolve(attacker));
    const auto v=enemies::FindActor(actor);
    const auto now=GetTickCount64();
    const auto link=enemies::CurrentLink();
    if(link.host||!link.Fresh(now)||!v.key||!v.paired||!v.alive||!v.peerAlive||v.friendly)return false;
    return !explosion_start::Ask(path,enemies::scopeVersion.load(),v.key.spawner,v.key.occurrence,actor.id,name,now);
}
inline std::uintptr_t NaturalImplementation(void* args){return Selected(args,false);}
inline std::uintptr_t __fastcall Natural(void* args){
    if(PauseLocalStart(args,"AI")||HoldExplosion(args,explosion_start::Path::Ai))return 0;
    human_melee_trace::Selection trace(human_melee_trace::Route::Ai,args);
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::AiCommit,mt::Word(args),0,0,0,_ReturnAddress(),mt::Active(mt::AiCommit)?(mt::SelectedSubject(mt::Word(args))):-1);
    mt::Chosen(edge,mt::Word(args));
    const auto result=NaturalImplementation(args);
    return edge.Result(result);
}
inline std::uintptr_t NaturalPhaseImplementation(void* args){return Selected(args,true);}
inline std::uintptr_t __fastcall NaturalPhase(void* args){
    if(HoldExplosion(args,explosion_start::Path::Continuation))return 0;
    human_melee_trace::Selection trace(human_melee_trace::Route::Continuation,args);
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::AutoCommit,mt::Word(args),0,0,0,_ReturnAddress(),mt::Active(mt::AutoCommit)?(mt::SelectedSubject(mt::Word(args))):-1);
    mt::Chosen(edge,mt::Word(args));
    namespace successor=grapple_rescue::successors;
    const successor::SelectionEvent* capture{};
    {mt::ErrorState preserve;if(successor::activeRequest.Any())capture=successor::activeRequest.Current();}
    auto* previous=capture?capture->descriptor:nullptr;
    if(capture)capture->descriptor=args;
    const char* refused{};
    if(capture&&capture->victimOwner){
        mt::ErrorState preserve;
        auto check=grapple_rescue::VictimCommit(*capture->victimOwner,capture->source,args,enemies::scopeVersion.load());
        if(grapple_rescue::victimSync.load()!=capture->victimOwner)check.gate="committed owner changed during selection";
        const char* priorSource=nullptr;
        // Selection may yield. A vacated helper slot is normal handback, but
        // a recycled action or changed authored row cannot authorize a commit.
        const bool sameEntry=grapple_rescue::VictimRowParameters(*capture->victimOwner,capture->action,capture->eventRow,&priorSource)!=0;
        if(sameEntry)priorSource=grapple_rescue::IntroCastGate(*capture->victimOwner,capture->action,enemies::scopeVersion.load(),true);
        unsigned moved{};
        if(!priorSource&&capture->corrected){
            priorSource=successor::SavedSelection(*capture->victimOwner,moved);
            if(grapple_rescue::victimSync.load()!=capture->victimOwner)priorSource="committed owner changed during health check";
        }
        if(priorSource)check.gate=priorSource;
        refused=check.gate;
        if(sameEntry&&!priorSource&&check.helperSelected&&grapple_rescue::victimSync.load()==capture->victimOwner){
            Id def{},clip{};
            if(mem::Read(reinterpret_cast<Id>(args),def)&&RoleClip(def,0,clip)){
                auto retry=std::make_shared<const successor::VictimRetry>(successor::VictimRetry{
                    capture->victimOwner,capture->source,*capture,GetTickCount64(),clip,capture->action,capture->eventRow});
                successor::watchedRow.store(retry);
                successor::victimRetry.store(std::move(retry));
            }
        }
        successor::records.Update(*capture,[&](successor::Row& r){
            r.selectionMoves=moved;
            r.victimRefused=refused!=nullptr;r.victimCheck=check;r.parentAtCommit=priorSource?priorSource:"matched original intro checks";
            if(!refused)r.victimCheck.gate="passed to native continuation";
        });
    }
    const auto result=refused?0:NaturalPhaseImplementation(args);
    if(capture){capture->descriptor=previous;successor::CommitResult(result,refused);}
    return edge.Result(result);
}
inline bool ReadCurrentInstance(const guest_combat::Actor& actor,std::uintptr_t body,std::uintptr_t& instance){
    if(!actor.Matches(body))return false;
    std::uintptr_t table{},getter{};
    if(!mem::Read(body,table)||!mem::Read(table+melee_getter::Slot,getter)||!getter||
       !melee_getter::Allow(mem::game,table,getter))return false;
    using Get=std::uintptr_t(__fastcall*)(std::uintptr_t);
    __try{instance=reinterpret_cast<Get>(getter)(body);}
    __except(NR_FREEZE_FILTER(194, r15_context::NativeException(GetExceptionCode()))){return false;}
    return actor.Matches(body);
}
inline bool ReadCurrent(const guest_combat::Actor& actor,std::uintptr_t body,Action& out){
    Action a{};
    if(!ReadCurrentInstance(actor,body,a.instance))return false;
    using Get=std::uintptr_t(__fastcall*)(std::uintptr_t);
    __try{
        if(a.instance){const auto def=reinterpret_cast<Get>(mem::game+0xede220)(a.instance);if(!mem::Read(def,a.name))return false;}
    }__except(NR_FREEZE_FILTER(195, r15_context::NativeException(GetExceptionCode()))){return false;}
    if(!actor.Matches(body))return false;
    out=a.instance?AcceptedAction(a.instance,a.name):a;return true;
}
inline bool ReadCurrent(const Pair& pair,Action& out){return ReadCurrent(pair.attacker,pair.attackerBody,out);}
inline PhysicalContactEvidence ContactAtHit(Id scope,Id now,const Pair& p,const Owner* owner,const RunnerContact* witness,
        const Action* runner,const Action* victim,bool negotiated,const char* binding){
    PhysicalContactEvidence e{};e.sampled=now;e.scope=scope;
    e.observedRunner=RunnerOf(p);
    if(owner&&owner->scope==scope)e.cachedRunner=RunnerOf(owner->pair);
    if(runner){e.beforeHitParent=*runner;e.runnerRead=true;e.runner=runner->name;e.runnerGeneration=runner->generation;}
    if(victim){e.victimRead=true;e.victim=victim->name;e.victimGeneration=victim->generation;}
    const bool boundOwner=owner&&owner->scope==scope&&owner->pair==p&&owner->move.episode;
    const bool boundWitness=witness&&witness->scope==scope&&witness->pair==p;
    if(boundOwner){
        e.episode=owner->move.episode;e.phase=owner->move.phase.index;e.stage=owner->move.name;
        e.strike=owner->action.name;e.strikeGeneration=owner->action.generation;
        e.started=owner->started;e.lastPublished=owner->last;e.strikeBegan=owner->strikeBegan;
    }
    if(boundWitness){
        e.reaction=witness->reaction.name;e.follow=witness->follow.name;e.witnessAt=witness->at;
        e.reactionAt=witness->reactionAt;e.followAt=witness->followAt;
    }
    if(!negotiated)e.gate="runner contacts not negotiated";
    else if(binding)e.gate=binding;
    else if(!owner)e.gate="owner state unavailable at hit";
    else if(!boundOwner)e.gate="owner has no bound strike for this pair";
    else if(owner->move.runnerReaction&&!owner->move.ended)e.gate=owner->last?"owner already published contact":"owner has an unqueued contact";
    else if(!ContactStrikeStage(owner->move)||!owner->action.instance)e.gate="no active signed runner strike";
    else if(!runner)e.gate="runner native action unreadable";
    else if(!runner->instance)e.gate="no native runner strike";
    else if(!witness)e.gate="contact witness unavailable at hit";
    else if(!boundWitness)e.gate="no native contact children recorded for this pair";
    else{
        Move preview{};
        e.gate=witness->AdvanceRefusal(scope,p,owner->move,owner->action,preview);
        if(!e.gate)e.gate="both children ready for publication";
    }
    return e;
}
inline PhysicalContactEvidence ReadContactAtHit(const Pair& pair,unsigned slot,const nr_enemy::Link& link,Id scope,Id now){
    const auto* binding=BindingFailure(pair,0,link,scope,now);
    Owner owner{};RunnerContact witness{};bool snapshot=false;
    if(slot<Slots){
        std::unique_lock source(sourcesLock,std::defer_lock),contact(contactLock,std::defer_lock);
        if(std::try_lock(source,contact)==-1){owner=sources[slot];witness=contacts[0][slot];snapshot=true;}
    }
    Action runner{},victim{};
    const bool runnerRead=!binding&&ReadCurrent(pair,runner);
    const bool victimRead=!binding&&ReadCurrent(pair.defender,pair.defenderBody,victim);
    auto evidence=ContactAtHit(scope,now,pair,snapshot?&owner:nullptr,snapshot?&witness:nullptr,
                        runnerRead?&runner:nullptr,victimRead?&victim:nullptr,melee::victimRoots.SupportsRunnerContacts(scope),binding);
    if(!runnerRead&&pair.attacker.Matches(pair.attackerBody)){
        // An unrelated roster gate may already have failed. Inspect the actor's resident allocation without invoking a getter.
        std::uintptr_t first{},last{},definition{};Id move{};
        if(ReadCurrentInstance(pair.attacker,pair.attackerBody,first)&&first&&mem::Read(first+0xe90,definition)&&mem::Read(definition,move)&&move){
            const auto actual=AcceptedAction(first,move);
            if(actual.generation&&ReadCurrentInstance(pair.attacker,pair.attackerBody,last)&&last==first&&AcceptedAction(last,move)==actual)
                evidence.beforeHitParent=actual;
        }
    }
    return evidence;
}
inline Action ReadPartnerAttackOnRunner(void* context,const nr_enemy::Link& link,Id scope,const Pair& pair,const Move& phase){
    Action first{},checked{};
    if(link.host||!ReadCurrent(pair,first)||!first.instance||first.name==phase.name||first.name==phase.phase.previous)return {};
    const auto body=mem::Player(0);
    const auto local=guest_combat::Identify(body);
    if(!local.id||!local.Matches(body))return {};
    enemies::Game game{context};
    const auto runner=melee_query::Read(game,pair.attacker.id);
    const auto physical=melee_query::Read(game,local.id);
    if(!PartnerAttackingRunner(first,runner,physical,pair.attacker.id,pair.defender.id,local.id)||
       !Bound(pair,1,link,scope,GetTickCount64())||mem::Player(0)!=body||!local.Matches(body)||
       !ReadCurrent(pair,checked)||checked!=first)return {};
    return checked;
}
struct IdleRunnerSwing {
    guest_combat::Actor physical{};
    Action local{},partner{};
    bool StillIdle(const Pair& pair)const{
        Action enemy{},nowLocal{},nowPartner{};
        const auto body=mem::Player(0);
        return physical.Matches(body)&&ReadCurrent(pair,enemy)&&!enemy.instance&&
               ReadCurrent(physical,body,nowLocal)&&nowLocal==local&&
               ReadCurrent(pair.defender,pair.defenderBody,nowPartner)&&nowPartner==partner;
    }
};
struct Replay {
    nr_enemy::Link link{};Id scope{};Move move{};Pair pair{};void* context{};
    mutable bool entered{},retryable{true};
    mutable Action result{};
    Action previous{};
    mutable const char* refusal{};
    const Id* searchArgs{};
    player_melee_participants::Copies copied{};
    bool repairedDefender{};
    void* preparedOpening{};
    // R159: the stock search output for a signed stage that carries both owner inputs.
    void* framedSelection{};
    mutable const char* reboundRole{};
    mutable bool selectedOtherParticipants{};
    mutable bool usedRunnerFrames{};
    const IdleRunnerSwing* idleSwing{};
    const Move* contactMessage{};
    const HostRoot* contactMirror{};
    guest_combat::Actor contactPhysical{};
    const Action* checkedPhysical{};
    const Action* checkedPartner{};
    const PendingHostStrike* signedStrike{};
    const HostRoot* windupMirror{};
    const Move* idleSignedFirstStrike{};
    bool unavailableBeforeSearch{};
    swing_search::Sample* searchSample{};
    bool physicalWait{};
};
inline r21_enemy_evaluation::FiberValues<Replay> expected;
inline bool ConfirmedContactReplay(const Replay& request){
    const auto* message=request.contactMessage;
    return message&&message->runnerReaction&&melee::ValidVictimPhase(*message)&&!message->ended&&
        (request.move.name==message->runnerReaction||request.move.name==message->name);
}
inline melee::Playback Authority(const void* proof){
    const auto& r=*static_cast<const Replay*>(proof);
    if(!Bound(r.pair,1,r.link,r.scope,GetTickCount64()))return melee::Playback::Invalid;
    if(r.move.humanAttackerClip&&(r.link.host==r.move.humanVictimClip.has_value()||enemy_animation::Family(r.pair.attackerBody)!=2))return melee::Playback::Invalid;
    if(!r.move.ended&&coop_revive_target::active.load()&&
       coop_revive_target::IsPatient(coop_revive_target::CurrentFrame(GetTickCount64()),r.pair.defender.handle))
        return melee::Playback::Invalid;
    if(r.signedStrike){
        const auto& saved=*r.signedStrike;
        const auto now=GetTickCount64();
        const Move& signedMove=r.idleSignedFirstStrike?*r.idleSignedFirstStrike:r.move;
        if(r.idleSignedFirstStrike){
            if(!r.idleSwing||!r.windupMirror||r.windupMirror->action.instance||signedMove!=r.move)return melee::Playback::Invalid;
        }
        if(!r.windupMirror||!saved.CanReplay()||saved.scope!=r.scope||saved.actors!=r.pair||
           now<saved.firstSeen||now-saved.firstSeen>500||!melee::SameSignedMove(saved.strike,signedMove)||
           !PendingHostStrike::InOpening(*r.windupMirror,r.scope,r.pair,signedMove))return melee::Playback::Invalid;
    }
    if(r.contactMessage){
        const auto body=mem::Player(0);Action local{},partner{};
        if(!ConfirmedContactReplay(r)||!r.contactMirror||!SameContactParent(*r.contactMirror,r.scope,r.pair,*r.contactMessage)||
           !r.checkedPhysical||!r.checkedPartner||!r.contactPhysical.Matches(body)||
           !ReadCurrent(r.contactPhysical,body,local)||local!=*r.checkedPhysical||
           !ReadCurrent(r.pair.defender,r.pair.defenderBody,partner)||partner!=*r.checkedPartner)
            return melee::Playback::Invalid;
    }
    return melee::Playback::PartnerDefender;
}

// Both retail AI and script callers pass this description on their own stack.
// Only the receiver's own successful search output can supply the template.
struct alignas(16) OpeningAction {
    std::uintptr_t definition{};
    std::array<mem::Handle,4> actors{};
    std::array<std::byte,0x440-8-4*sizeof(mem::Handle)> properties{};
};
static_assert(sizeof(mem::Handle)==16&&offsetof(OpeningAction,actors)==8&&sizeof(OpeningAction)==0x440);
inline bool OwnerOpening(const Move& move,bool searchFromIdle=false){
    return move.episode&&move.npcAttacks&&!move.partnerTarget&&!move.witnessedPair&&!move.ended&&
        (!move.phase.index||searchFromIdle)&&(move.humanAttackerClip||melee::VictimRootMove(move.name));
}
inline bool NoActor(mem::Handle handle){return !handle.slot&&!handle.generation;}
inline bool SameHandle(mem::Handle a,mem::Handle b){return a.slot==b.slot&&a.generation==b.generation;}
inline bool WindupRolesMatch(const Pair& pair,const std::array<mem::Handle,4>& roles){
    return roles[0].slot&&roles[0].generation&&roles[1].slot&&roles[1].generation&&roles[0].slot!=roles[1].slot&&
           SameHandle(roles[0],pair.attacker.handle)&&SameHandle(roles[1],pair.defender.handle)&&
           NoActor(roles[2])&&NoActor(roles[3]);
}
inline const char* BindMissingOpeningActors(const Replay& r,void* args,const Descriptor& selected,OpeningAction& local){
    if(!args||args!=r.preparedOpening||r.entered||!OwnerOpening(r.move,r.idleSwing!=nullptr)||selected.name!=r.move.name||
       !r.pair.attacker.Matches(r.pair.attackerBody)||!r.pair.defender.Matches(r.pair.defenderBody)||
       r.pair.attackerBody==r.pair.defenderBody||!mem::Read(reinterpret_cast<std::uintptr_t>(args),local))return nullptr;
    const auto templateSelection=ReadDescriptor(&local);
    if(templateSelection.name!=selected.name||templateSelection.attacker!=selected.attacker||
       templateSelection.defender!=selected.defender||!NoActor(local.actors[2])||!NoActor(local.actors[3]))return nullptr;
    const bool attackerMissing=NoActor(local.actors[0]),defenderMissing=NoActor(local.actors[1]);
    if((!attackerMissing&&!SameHandle(local.actors[0],r.pair.attacker.handle))||
       (!defenderMissing&&!SameHandle(local.actors[1],r.pair.defender.handle))||
       (!attackerMissing&&!defenderMissing))return nullptr;
    // The reference receiver also checks these optional actor handles. A local
    // description tied to another actor must retain its original ownership.
    for(auto offset:{0xf0,0x108,0x118,0x330}){
        mem::Handle auxiliary{};
        std::memcpy(&auxiliary,reinterpret_cast<const std::byte*>(&local)+offset,sizeof(auxiliary));
        if(!NoActor(auxiliary)&&!SameHandle(auxiliary,r.pair.attacker.handle)&&
           !SameHandle(auxiliary,r.pair.defender.handle))return nullptr;
    }
    Lineage lineage{};
    std::memcpy(&lineage,reinterpret_cast<const std::byte*>(&local)+0x3c0,sizeof(lineage));
    if(lineage.Valid())return nullptr;
    const auto bind=[](mem::Handle& target,const mem::Handle& actor){
        target.slot=actor.slot;
        target.generation=actor.generation;
    };
    if(attackerMissing)bind(local.actors[0],r.pair.attacker.handle);
    if(defenderMissing)bind(local.actors[1],r.pair.defender.handle);
    return attackerMissing?(defenderMissing?"attacker and defender":"attacker"):"defender";
}
template<class Owned,class Invoke>
std::uintptr_t CommitSelected(const Replay& r,const Descriptor& d,Owned owned,Invoke invoke){
    const bool same=d.name==r.move.name&&d.a==r.pair.attackerBody&&d.b==r.pair.defenderBody;
    if(r.entered)return same?0:invoke();
    if(!same){r.refusal=d.name!=r.move.name?"different move selected":"different participants selected";return 0;}
    if(!owned()){r.refusal="participants changed before commit";return 0;}
    r.entered=true;r.retryable=false;
    r.refusal="matched selection did not start";
    const auto instance=invoke();
    if(instance)r.result=AcceptedAction(instance,d.name);
    return instance;
}
template<class Read,class Invoke>
std::uintptr_t CommitPhase(std::uintptr_t descriptor,const Action& previous,Read read,Invoke invoke){
    const auto current=read();
    if(!previous.lineage.Valid()||previous.lineage.step==UINT32_MAX||!current||!previous.Matches(*current))return 0;
    // Only this locally constructed stock descriptor borrows the previous local action.
    // The participant handles, definitions and lineage never travel between computers.
    Lineage original{},next=previous.lineage;++next.step;
    const auto field=descriptor+0x3c0;
    if(!mem::Read(field,original)||(original.Valid()&&original!=next)||!mem::Write(field,next))return 0;
    const auto result=invoke();
    mem::Write(field,original);return result;
}
template<class Start>
std::uintptr_t StartWithRunnerFrames(const Move& move,const Pair& pair,void* selected,bool& used,Start start){
    const bool runner=melee::ValidRunnerInputFrames(move);
    if(!runner&&!melee::UsableNpcInputFrames(move))return start(selected);
    // R159 counts the stages outside the r157 runner subset separately.
    const auto unplaced=[&]{if(!runner)++genericInputsUnplaced;return move.humanAttackerClip?std::uintptr_t{}:start(selected);};
    OpeningAction local{};
    if(!mem::Read(reinterpret_cast<std::uintptr_t>(selected),local))return unplaced();
    const auto copy=move.humanAttackerClip?ReadDescriptor(&local,true,0,move.name):ReadDescriptor(&local);
    if(copy.name!=move.name||copy.a!=pair.attackerBody||copy.b!=pair.defenderBody||
       !SameHandle(copy.attacker,pair.attacker.handle)||!SameHandle(copy.defender,pair.defender.handle)||
       !NoActor(local.actors[2])||!NoActor(local.actors[3])||
       !infected_melee_frame::PlaceContactFrames(std::as_writable_bytes(std::span{&local,1}),*move.contactFrames,
                                                  pair.defenderBody,pair.attackerBody,mem::Player(0)))
        return unplaced();
    // The receiver owns the actor handles, definition and local frame parents.
    const auto result=start(&local);
    used=result!=0;
    if(used&&!runner)++genericInputsPlaced;
    return result;
}
template<class Owned,class Start>
std::uintptr_t SubmitSelected(const Replay& r,void* args,Owned owned,Start start){
    if(r.entered&&args&&args==r.preparedOpening)return 0;
    auto d=r.move.humanAttackerClip?ReadDescriptor(args,true,0,r.move.name):ReadDescriptor(args);
    if(r.move.humanAttackerClip){
        std::uintptr_t definition{};Id clip{};
        if(r.entered||!args||(args!=r.preparedOpening&&args!=r.framedSelection)||!r.move.contactFrames||
           d.a!=r.pair.attackerBody||d.b!=r.pair.defenderBody||enemy_animation::Family(d.a)!=2||
           !mem::Read(reinterpret_cast<std::uintptr_t>(args),definition)||!HumanRoleClip(definition,0,clip)||clip!=r.move.humanAttackerClip||
           (r.move.humanVictimClip&&HumanVictimClip(definition)!=r.move.humanVictimClip)){
            r.refusal="signed human clip, selection or roles changed";return 0;
        }
    }
    // R159: any prepared opening or framed stage whose signed move carries both owner inputs.
    const bool useFrames=!r.entered&&args&&(args==r.preparedOpening||args==r.framedSelection)&&
        (melee::ValidRunnerInputFrames(r.move)||melee::UsableNpcInputFrames(r.move));
    const auto submit=[&](void* selected,const Descriptor& actors,const char* repaired){
        return CommitSelected(r,actors,owned,[&]{
            if(repaired)r.reboundRole=repaired;
            if(!useFrames)return start(selected);
            return StartWithRunnerFrames(r.move,r.pair,selected,r.usedRunnerFrames,start);
        });
    };
    if(!r.entered&&args&&args==r.preparedOpening&&OwnerOpening(r.move,r.idleSwing!=nullptr)&&d.name==r.move.name&&
       (d.a!=r.pair.attackerBody||d.b!=r.pair.defenderBody)){
        OpeningAction local;
        if(const auto* role=BindMissingOpeningActors(r,args,d,local)){
            const auto repaired=ReadDescriptor(&local);
            return submit(&local,repaired,role);
        }
        r.selectedOtherParticipants=(d.a&&d.a!=r.pair.attackerBody)||(d.b&&d.b!=r.pair.defenderBody);
    }
    return submit(args,d,nullptr);
}
inline std::uintptr_t GuestNaturalPhase(void* args,Id name,const Pair& pair,unsigned slot,Id scope,const nr_enemy::Link& link,DWORD error){
    const auto decline=[&]{SetLastError(error);return std::uintptr_t{};};
    if(slot>=guestChains.size()||(!melee::OrdinaryNpcAttack(name)&&!stalker_swings::ComboTell(name)))return decline();
    {
        std::lock_guard guard(guestChainsLock);
        if(!guestChains[slot].Same(scope,pair))return decline();
    }
    Lineage selected{};Action current{},physical{},partner{};
    const auto localBody=mem::Player(0);
    if(!mem::Read(reinterpret_cast<std::uintptr_t>(args)+0x3c0,selected)||!selected.Valid()||
       !ReadCurrent(pair.attacker,pair.attackerBody,current)||!current.instance||
       !ReadCurrent(guest_combat::Identify(localBody),localBody,physical)||!ReadCurrent(pair.defender,pair.defenderBody,partner)||
       !SeparatePhysicalAction(physical,current,partner)||
       melee::OwnsGrabRoot(scope,pair.enemy.id,pair.attackerBody,pair.attacker.handle.generation,GetTickCount64()))return decline();
    Id episode{};std::optional<Move> signedStrike;
    {
        std::lock_guard guard(guestChainsLock);auto& chain=guestChains[slot];
        if(!chain.Permits(scope,pair,name,current,selected))return decline();
        episode=chain.remote.front().episode;
        signedStrike=chain.NaturalStrikeInputs(scope,pair,name,GetTickCount64());
        // R159: any later signed stage the guest's own continuation is about to construct.
        if(!signedStrike)signedStrike=chain.NaturalPhaseInputs(scope,pair,name,GetTickCount64());
    }
    if(!Bound(pair,1,link,scope,GetTickCount64()))return decline();
    bool usedRunnerFrames=false;
    const auto invoke=[&](void* selection){SetLastError(error);return ObservedStock(selection);};
    const auto result=signedStrike?StartWithRunnerFrames(*signedStrike,pair,args,usedRunnerFrames,invoke):invoke(args);
    const auto lastError=GetLastError();
    if(result&&Bound(pair,1,link,scope,GetTickCount64())){
        const auto chosen=AcceptedAction(result,name);
        std::lock_guard guard(guestChainsLock);auto& chain=guestChains[slot];
        Move localStrike{},stalkerPhase{};
        if(chain.Observe(scope,episode,pair,current,selected,chosen,&localStrike,&stalkerPhase)){
            if(localStrike.episode){
                if(signedStrike)localStrike.contactFrames=signedStrike->contactFrames;
                NoteAcceptedStage(localStrike,"guest-copy-native-strike",link,pair,1,scope,chosen,
                    "native continuation of the recorded windup",chosen.name,usedRunnerFrames);
            }
            if(stalkerPhase.episode)history.Note(stalkerPhase,"guest-copy-native-stalker-phase",link,0,nullptr,chosen.name);
            chain.Confirm([&](const Move& move,const Action& action){
                if(move.runnerReaction)history.Note(move,"guest-copy-native-follow-confirmed",link,0,nullptr,action.name);
                else if(action==chosen)NoteAcceptedStage(move,"guest-copy-chained",link,pair,1,scope,action,nullptr,0,
                    usedRunnerFrames&&signedStrike&&move.serial==signedStrike->serial);
                else history.Note(move,"guest-copy-chained",link);
            });
        }
    }
    SetLastError(lastError);return result;
}
inline bool (*playerDodgeScript)(void*,std::uintptr_t&){};
inline bool MirrorIsFree(void*,const Pair&);
inline WindupRead ReadWindup(void*,const Pair&,unsigned,const nr_enemy::Link&,Id,const Action&,const Action&,bool* = nullptr);
inline std::uintptr_t FromScriptImplementation(void* args,grapple_rescue::Selection* rescue){
    const auto error=GetLastError();
    if(BystanderSelection(args)){
        if(rescue)rescue->commitStep="bystander entry guard refused";
        SetLastError(error);return 0;
    }
    std::uintptr_t result{};
    if(playerDodgeScript&&playerDodgeScript(args,result)){
        if(rescue)rescue->commitStep="player replay handled the entry";
        return result;
    }
    const auto* r=expected.Any()?expected.Current():nullptr;
    if(!r){
        if(rescue)rescue->commitStep="stock constructor called without acceptance";
        SetLastError(error);const auto started=stock(args);const auto after=GetLastError();
        CheckPhysicalCommit(started);SetLastError(after);return started;
    }
    if(rescue)rescue->commitStep="victim replay handled the entry";
    auto stockError=error;
    const bool nested=r->entered;
    const auto selected=[&](void* selectedArgs){
        const auto invoke=[&]{
            human_melee_trace::Inbound incoming(r->move,human_melee_trace::VictimStages,r->link,r->pair.attackerBody,r->pair.defenderBody);
            SetLastError(error);const auto started=stock(selectedArgs);stockError=GetLastError();
            if(!started&&!nested)r->refusal="stock action declined";
            return started;
        };
        if(nested||!r->move.phase.index||r->idleSwing)return invoke();
        const auto current=[&]()->std::optional<Action>{
            Action action{};
            if(r->move.humanVictimClip)return HumanController(r->pair.attacker,r->pair.attackerBody);
            if(!ReadCurrent(r->pair,action))return {};
            if(r->signedStrike&&(action!=r->previous||!MirrorIsFree(r->context,r->pair)||
               ReadWindup(r->context,r->pair,1,r->link,r->scope,r->windupMirror->action,action)!=WindupRead::Following))return {};
            return action;
        };
        return CommitPhase(reinterpret_cast<std::uintptr_t>(selectedArgs),r->previous,current,invoke);
    };
    const auto instance=SubmitSelected(*r,args,[&]{return Authority(r)==melee::Playback::PartnerDefender&&
        (!r->move.humanVictimClip||MirrorIsFree(r->context,r->pair))&&
        (!r->idleSwing||r->idleSwing->StillIdle(r->pair));},selected);
    SetLastError(stockError);return instance;
}
inline std::uintptr_t __fastcall FromScript(void* args){
    if(PauseLocalStart(args,"script")||HoldExplosion(args,explosion_start::Path::Script))return 0;
    human_melee_trace::Selection trace(human_melee_trace::Route::Script,args);
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::ScriptCommit,mt::Word(args),0,0,0,_ReturnAddress(),mt::Active(mt::ScriptCommit)?(mt::SelectedSubject(mt::Word(args))):-1);
    mt::Chosen(edge,mt::Word(args));
    namespace successor=grapple_rescue::successors;
    if(const auto* solo=successor::victimScript.Any()?successor::victimScript.Current():nullptr){
        if(args&&args!=solo->selected){
            mt::ErrorState preserve;Id definition{},name{};
            if(mem::Read(mt::Word(args),definition)&&definition&&mem::Read(definition,name)&&name==solo->move){
                solo->check.gate="victim constructor used a different selected descriptor";
                return edge.Result(std::uintptr_t{});
            }
        }
        if(args&&args==solo->selected){
            {
                mt::ErrorState preserve;
                auto& c=solo->check;
                if(solo->consumed)c.gate="victim script already committed";
                else if(!solo->current(solo->binding))c.gate="signed victim start expired or controller changed";
                else if(!(c.gate=grapple_rescue::VictimSeats(solo->cast,solo->localVictim)))
                    c.gate=grapple_rescue::VictimDescriptor(c,solo->cast,solo->move,args);
                if(c.gate)return edge.Result(std::uintptr_t{});
                solo->consumed=true;
            }
            if(BystanderSelection(args)){
                solo->check.gate="bystander ownership declined victim action";return edge.Result(std::uintptr_t{});
            }
            solo->allocation=stock(args);
            {mt::ErrorState preserve;CheckPhysicalCommit(solo->allocation);}
            return edge.Result(solo->allocation);
        }
    }
    auto* rescue=grapple_rescue::ThisSelection();
    const bool own=rescue&&rescue->selected==args&&args;
    if(rescue&&!own&&args){
        mt::ErrorState preserve;Id def{},name{};
        if(mem::Read(mt::Word(args),def)&&mem::Read(def,name)&&name==rescue->attempt.grab.Stock(rescue->family).entry){
            rescue->commitStep="script presented the entry in a different descriptor";
            return edge.Result(std::uintptr_t{});
        }
    }
    if(own){
        if(rescue->committing||!grapple_rescue::Selected(*rescue,args))return edge.Result(std::uintptr_t{});
        rescue->committing=true;
        if(rescue->armSync)rescue->armSync(rescue->binding,rescue->attempt);
    }
    const auto result=FromScriptImplementation(args,own?rescue:nullptr);
    if(own)rescue->accepted=result;
    return edge.Result(result);
}
inline bool (*ownsLosingPlayerStage)(Id,const Pair&,const stage_priority::Verdict&){};
inline bool MirrorIsFree(void* context,const Pair& p){
    enemies::Game game{context};
    const auto local=guest_combat::Identify(mem::Player(0));
    const auto npc=melee_query::Read(game,p.attacker.id);
    const auto player=melee_query::Read(game,local.id);
    if(MayMirrorAttack(npc,player,p.attacker.id,local.id,p.defender.id))return true;
    const auto* r=expected.Any()?expected.Current():nullptr;
    if(!r||r->link.host||r->move.ended||r->pair!=p||!ownsLosingPlayerStage||!npc.valid||!player.valid||
       player.attacker!=local.id||player.defender!=p.attacker.id||
       (npc.move&&(npc.attacker!=local.id||npc.defender!=p.attacker.id)))return false;
    if(guest_combat::paired_hit::ProtectedPartner(p.attackerBody,false)==guest_combat::paired_hit::Owner::Guest)return false;
    const auto verdict=stage_priority::decisions.Find(r->scope,false,p.attacker.id,GetTickCount64()).verdict;
    return verdict.winner()==stage_priority::Winner::Enemy&&verdict.enemyEpisode==r->move.episode&&
        verdict.enemyMove==r->move.name&&ownsLosingPlayerStage(r->scope,p,verdict);
}
// Read the roles of the current native allocation. An unbound defender is
// permitted only on the existing victim-owned occurrence and never proves a hit.
inline Id SoloClip(const Pair& p,const Action& a,bool& boundDefender){
    if(!a.instance||!a.generation||!p.attacker.Matches(p.attackerBody)||!p.defender.Matches(p.defenderBody)||
       !guest_combat::InfectedHealthTarget(mem::game,p.attackerBody))return 0;
    std::uintptr_t def{};std::array<Id,2> tracks{};std::array<mem::Handle,4> roles{};Id name{},clip{};
    unsigned gen{};Action current{};
    if(!mem::Read(a.instance+0x94,gen)||gen!=a.generation||!mem::Read(a.instance+0xe90,def)||!def||
       !mem::Read(def,name)||name!=a.name||!mem::Read(def+0x68,tracks)||!tracks[0]||tracks[1]||
       !mem::Read(tracks[0]+0x20,clip)||!clip||!mem::Read(a.instance+0x1108,roles)||
       !SameHandle(roles[0],p.attacker.handle)||!NoActor(roles[2])||!NoActor(roles[3]))return 0;
    boundDefender=SameHandle(roles[1],p.defender.handle);
    return (boundDefender||NoActor(roles[1]))&&ReadCurrent(p,current)&&current==a?clip:0;
}
inline SoloResult AdoptSolo(void* context,const nr_enemy::Link& link,Id scope,Id now,const Pair& p,
                           const Move& m,HostRoot& mirror,const char*& why){
    auto pair=mirror.pair;
    if(mirror.scope!=scope||mirror.episode!=m.episode||mirror.closed||mirror.pendingEnd.episode||
       mirror.stage!=mirror.verifiedStage.phase||pair.attacker!=p.attacker||!SameParticipants(pair,p)||
       !Bound(p,1,link,scope,now)||!MirrorIsFree(context,p)){
        why="solo predecessor or physical conflict";return SoloResult::Reject;
    }
    Action live{};bool defender{};
    if(!ReadCurrent(p,live)){why="infected controller unreadable";return SoloResult::Reject;}
    const auto edge=SoloEdge::Read(m);
    const bool exact=live.name==m.name&&SoloClip(p,live,defender)==m.solo->clip&&defender==m.solo->hasDefender;
    const auto result=SoloDecision(mirror.verifiedStage,mirror.action,edge,m.ended,live,true,exact);
    if(result==SoloResult::Reject){why="signed solo lineage or ordered predecessor differs";return result;}
    if(result==SoloResult::Wait){why="local infected has no matching native strike";return result;}
    if(result==SoloResult::Repeat)return result;
    Action checked{};
    if(!Bound(p,1,link,scope,now)||!MirrorIsFree(context,p)||!ReadCurrent(p,checked)||checked!=live){
        why="solo roles changed before commit";return SoloResult::Reject;
    }
    if(result==SoloResult::Release){
        if(!AbortExact(p.attacker,p.attackerBody,live)){why="solo END could not release exact attacker";return SoloResult::Reject;}
        mirror.closed=true;return result;
    }
    mirror.pair=p;mirror.verifiedStage=edge;mirror.action=live;mirror.stage=mirror.attemptStage=m.phase.index;
    mirror.stagePrevious=m.phase.previous;mirror.attemptSerial=m.serial;mirror.signedStage=m;mirror.retryable=false;
    return result;
}
inline WindupRead ReadWindup(void* context,const Pair& pair,unsigned seat,const nr_enemy::Link& link,
                             Id scope,const Action& prior,const Action& live,bool* usedNativeRoles){
    if(usedNativeRoles)*usedNativeRoles=false;
    if(!infected_archetype::Runner(pair.enemy.spawner)||prior.name!=live.name||!RunnerStrikeFor(prior.name))
        return WindupRead::Other;
    enemies::Game game{context};
    const auto npc=melee_query::Read(game,pair.attacker.id);
    bool fromRoles=false;
    const auto rolesMatch=[&]{
        std::array<mem::Handle,4> roles{};
        return Bound(pair,seat,link,scope,GetTickCount64())&&mem::Read(live.instance+0x1108,roles)&&WindupRolesMatch(pair,roles);
    };
    const auto result=link.host&&seat==1?ObserverWindup(prior,live,npc,pair.attacker.id,pair.defender.id,rolesMatch,fromRoles):
        CompareWindup(prior,live,npc,pair.attacker.id,pair.defender.id);
    if(result!=WindupRead::Following)return result;
    Action checked{};
    if(!Bound(pair,seat,link,scope,GetTickCount64())||!ReadCurrent(pair,checked)||checked!=live)
        return WindupRead::Waiting;
    if(usedNativeRoles)*usedNativeRoles=fromRoles;
    return WindupRead::Following;
}
inline bool ConfirmRunnerStrike(void* context,const Pair& pair,unsigned seat,const nr_enemy::Link& link,
                                Id scope,const Action& prior,const Action& current,const char** refusal=nullptr){
    if(!infected_archetype::Runner(pair.enemy.spawner)||!RunnerWindupToStrike(prior.name,current.name))return false;
    const auto decline=[&](const char* why){if(refusal)*refusal=why;return false;};
    if(!NextRunnerStrike(prior,current))return decline("strike did not follow this windup in the native sequence");
    enemies::Game game{context};
    const auto npc=melee_query::Read(game,pair.attacker.id);
    if(!npc.valid)return decline("runner attack query unavailable");
    if(npc.move!=current.name)return decline("script and native strike names differed");
    if(!melee::Participants(npc,current.name,pair.attacker.id,pair.defender.id))return decline("strike targeted different participants");
    Action checked{};
    if(!Bound(pair,seat,link,scope,GetTickCount64())||!ReadCurrent(pair,checked)||!current.Matches(checked))
        return decline("runner or strike changed during confirmation");
    return true;
}
inline StrikeReplacement ReadOwnerStrikeReplacement(void* context,const Pair& pair,const nr_enemy::Link& link,
                                                    Id scope,const Move& move,const Action& previous,const Action& live){
    enemies::Game game{context};
    const auto npc=melee_query::Read(game,pair.attacker.id);
    const auto result=CompareStrikeReplacement(move,previous,live,npc,pair.attacker.id,pair.defender.id);
    Action checked{};
    if(!Bound(pair,0,link,scope,GetTickCount64()))return StrikeReplacement::BindingLost;
    if(!ReadCurrent(pair,checked))return StrikeReplacement::Unverified;
    if(!checked.instance||checked.name!=move.name)return StrikeReplacement::OtherMove;
    return checked==live?result:StrikeReplacement::Unverified;
}
inline bool ConfirmGuestRunnerStrike(void* context,unsigned slot,const Pair& pair,const Move& move,Id scope,const nr_enemy::Link& link,const char** refusal=nullptr){
    auto& mirror=mirrors[slot];
    if(link.host||move.ended||move.phase.index!=1||mirror.scope!=scope||mirror.stage||mirror.closed||
       mirror.episode!=move.episode||mirror.pair!=pair||move.phase.previous!=mirror.action.name||
       !RunnerWindupToStrike(mirror.action.name,move.name))return false;
    const auto prior=mirror.action;Action running{};
    if(!Bound(pair,1,link,scope,GetTickCount64())||!ReadCurrent(pair,running)||running.name!=move.name||
       !ConfirmRunnerStrike(context,pair,1,link,scope,prior,running,refusal))return false;
    if(!MirrorIsFree(context,pair)){
        if(refusal)*refusal="physical player or runner was engaged elsewhere";
        return false;
    }
    std::lock_guard guard(guestChainsLock);auto& chain=guestChains[slot];
    if(!chain.AgreeWithPlayingSwing(scope,pair,move,prior,running,[&](const Move& signedMove,const Action& action){
        NoteAcceptedStage(signedMove,"guest-copy-already-playing",link,pair,1,scope,action,"runner already playing this signed strike",action.name);
    })){
        if(refusal)*refusal="guest opening and local action history did not match";
        return false;
    }
    chain.UpdateMirror(scope,mirror);return true;
}
inline void SearchAgainstDefender(Replay& r){
    r.unavailableBeforeSearch=true;
    if(!r17_perception::CanUseProcessManager(mem::game))return;
    std::array<float,3> position{};
    if(r.searchSample)r.searchSample->gate="defender position unavailable";
    if(!melee::StartFromAttackerFrame(r.move.name,melee::Playback::PartnerDefender)&&!enemies::PlayerPosition(r.pair.defenderBody,position))return;
    if(r.searchSample)r.searchSample->gate="physical fight or ownership unreadable";
    if(!MirrorIsFree(r.context,r.pair)){r.physicalWait=true;return;}
    if(r.searchSample)r.searchSample->gate="native start unavailable";
    bool relative{};
    r.unavailableBeforeSearch=false;
    const auto result=melee::StartNpcAgainstDefender(mem::game,r.context,r.pair.attacker.id,r.pair.attackerBody,r.pair.attacker.handle.generation,
        r.pair.defender.id,r.pair.defenderBody,r.pair.defender.handle.generation,r.move.name,0,position,
        {&r,&Authority,(r.move.humanAttackerClip||enemy_animation::Family(r.pair.attackerBody)==1)?&r.searchArgs:nullptr,
         melee::StandingGrab(r.move.name)&&melee::ValidVictimPhase(r.move),
         ConfirmedContactReplay(r),r.link.host&&stalker_swings::ComboTell(r.move.name)&&melee::StalkerStage(r.move),r.move.humanAttackerClip!=0},relative);
    r.unavailableBeforeSearch=result==melee::StartResult::Unavailable;
    if(result!=melee::StartResult::Unavailable){
        r.retryable=r.selectedOtherParticipants&&!r.entered;
        if(r.searchSample)r.searchSample->gate="native start returned";
    }
}
inline void __fastcall ReplayOne(void* raw){
    auto& r=*static_cast<Replay*>(raw);
    if(expected.Current()!=&r)return;
    const auto& move=r.contactMessage?*r.contactMessage:r.move;
    if(!swing_search::Tracked(move)){SearchAgainstDefender(r);return;}
    swing_search::Sample sample{};
    sample.tick=GetTickCount64();sample.scope=r.scope;sample.hostBoot=r.link.hostBoot;sample.guestBoot=r.link.joinBoot;
    sample.run=r.link.run;sample.encounter=r.link.encounter;sample.observerHost=r.link.host;
    sample.episode=move.episode;sample.wire=move.serial;sample.phase=move.phase.index;
    sample.move=move.name;sample.submittedMove=r.move.name;sample.spawner=move.spawner;sample.occurrence=move.ordinal;
    sample.hostId=move.hostId;sample.guestId=move.guestId;sample.inputs=move.contactFrames;
    sample.infectedGeneration=r.pair.attacker.handle.generation;sample.defenderGeneration=r.pair.defender.handle.generation;
    sample.gate="process manager unavailable";
    {
        melee_trace::ErrorState preserve;
        if(r.pair.attacker.Matches(r.pair.attackerBody)&&r.pair.defender.Matches(r.pair.defenderBody)){
            auto infected=infected_melee_frame::ReadWorldInput(r.pair.attackerBody+0x100);
            auto defender=infected_melee_frame::ReadWorldInput(r.pair.defenderBody+0x100);
            if(r.pair.attacker.Matches(r.pair.attackerBody)&&r.pair.defender.Matches(r.pair.defenderBody)){
                sample.infected=infected;sample.defender=defender;
            }
        }
    }
    r.searchSample=&sample;
    SearchAgainstDefender(r);
    r.searchSample=nullptr;
    melee_trace::ErrorState preserve;
    sample.entered=r.entered;sample.returnedMove=r.result.name;sample.usedInputs=r.usedRunnerFrames;
    if(r.result.instance)sample.gate="native start accepted";
    else if(r.refusal)sample.gate=r.refusal;
    swing_search::history.Add(sample);
}
inline bool AbortExact(const guest_combat::Actor& actor,std::uintptr_t body,Action expectedAction,bool human,bool (*admit)()){
    Action current{};
    if(human){
        const auto active=HumanController(actor,body);
        if(!active)return false;
        current=*active;
    }else if(!ReadCurrent(actor,body,current))return false;
    if(!expectedAction.instance||!expectedAction.Matches(current)||
       (expectedAction.generation&&current.generation!=expectedAction.generation))return false;
    using Abort=void(__fastcall*)(std::uintptr_t);
    if(admit&&!admit())return false;
    __try{reinterpret_cast<Abort>(mem::game+0xed8680)(expectedAction.instance);return true;}
    __except(NR_FREEZE_FILTER(196, r15_context::NativeException(GetExceptionCode()))){return false;}
}
inline bool PlayersFreeForSwing(const melee_query::Reading& player,const melee_query::Reading& partner,
                                Id attacker,Id physical,Id replica){
    if(!attacker||!physical||!replica||attacker==replica||attacker==physical||physical==replica||
       !player.valid||!partner.valid)return false;
    if(player.move&&(!player.attacker||player.attacker==attacker||player.attacker==replica||
                    player.defender==attacker||player.defender==replica))return false;
    if(!partner.move)return true;
    const bool knownAttacker=partner.attacker==replica||partner.attacker==attacker;
    return knownAttacker&&(!partner.defender||partner.defender==replica||partner.defender==attacker);
}
inline bool CanResumeAgainstPartner(const melee_query::Reading& enemy,const melee_query::Reading& player,
                                    const melee_query::Reading& partner,Id attacker,Id physical,Id replica){
    return enemy.valid&&!enemy.move&&PlayersFreeForSwing(player,partner,attacker,physical,replica);
}
inline bool ConfirmIdleRunnerSample(void* context,const nr_enemy::Link& link,Id scope,const Pair& pair,const IdleRunnerSwing& idle){
    enemies::Game game{context};
    const auto enemy=melee_query::Read(game,pair.attacker.id);
    const auto player=melee_query::Read(game,idle.physical.id);
    const auto partner=melee_query::Read(game,pair.defender.id);
    return CanResumeAgainstPartner(enemy,player,partner,pair.attacker.id,idle.physical.id,pair.defender.id)&&
           Bound(pair,1,link,scope,GetTickCount64())&&idle.StillIdle(pair);
}
inline bool ReadIdleRunner(void* context,const nr_enemy::Link& link,Id scope,const Pair& pair,IdleRunnerSwing& idle){
    const auto body=mem::Player(0);
    idle.physical=guest_combat::Identify(body);
    if(!ReadCurrent(idle.physical,body,idle.local)||!ReadCurrent(pair.defender,pair.defenderBody,idle.partner))return false;
    return ConfirmIdleRunnerSample(context,link,scope,pair,idle);
}
inline void PlayIdleRunner(Replay& request,const IdleRunnerSwing& idle){
    // The signed move keeps its predecessor. Only the receiver's stock search starts fresh.
    request.idleSwing=&idle;
    expected.Within(&request,&ReplayOne,&request);
}
inline bool TryIdleGuestSwing(void* context,const nr_enemy::Link& link,Id scope,unsigned slot,const Pair& pair,
                              const Move& move,const std::optional<Action>& current){
    if(link.host||!current||current->instance||!move.phase.index||move.ended)return false;
    auto& mirror=mirrors[slot];auto& chain=guestChains[slot];
    {
        std::lock_guard guard(guestChainsLock);
        if(!chain.IdleCandidate(scope,pair,move,mirror)||chain.idleAttempt>=move.phase.index)return false;
    }
    IdleRunnerSwing idle{};
    if(!ReadIdleRunner(context,link,scope,pair,idle))return false;
    {
        std::lock_guard guard(guestChainsLock);
        if(!chain.ReserveIdle(scope,pair,move,mirror))return false;
    }
    Replay request{link,scope,move,pair,context};
    PlayIdleRunner(request,idle);
    const bool bound=Bound(pair,1,link,scope,GetTickCount64());
    std::lock_guard guard(guestChainsLock);
    if(bound&&chain.AcceptedIdle(scope,pair,move,mirror,request.result)){
        ++guestCopyStarts;
        NoteAcceptedStage(move,"guest-copy-phase-started-as-root",link,pair,1,scope,request.result,nullptr,0,request.usedRunnerFrames);
    }else if(request.entered){
        ++guestCopyRefusals;
        history.Note(move,"guest-copy-refused",link,0,request.refusal?request.refusal:"idle runner phase was not confirmed");
    }else if(chain.scope==scope&&chain.hostPhase.episode==move.episode&&chain.idleAttempt==move.phase.index){
        // No stock call was made. A later signed refresh can retry if the actors become available.
        chain.idleAttempt=0;
    }
    return true;
}
inline bool TryIdleHostSwing(void* context,const nr_enemy::Link& link,Id scope,HostRoot& mirror,const Pair& pair,const Move& move,
                             bool deferred=false,const PendingHostStrike* saved=nullptr){
    if(!link.host||!move.phase.index||move.ended||!CanStartHostSwingFromIdle(move))return false;
    const bool openingUnplayed=!mirror.action.instance;
    if((saved&&!saved->CanReplay())||(openingUnplayed&&(!saved||!mirror.ReceivedFirstStrike(scope,pair,move))))return false;
    Action running{};
    const bool readable=ReadCurrent(pair,running);
    if(!deferred&&mirror.FirstStalkerReceipt(scope,pair,move))
        history.Note(move,"host-received-stalker-strike",link,0,
                     !readable?"controller unreadable":running.instance?"native action active":"native controller idle",running.name);
    if(!readable)return false;
    if(running.instance){
        const auto alive=[&]{return enemy_death::retail::ReadBound(mem::game,pair.attackerBody,pair.attacker.id,
                                        pair.attacker.handle.generation)==enemy_death::Life::Alive;};
        const auto free=[&]{
            if(!Bound(pair,1,link,scope,GetTickCount64())||!alive())return false;
            const auto body=mem::Player(0);
            const auto local=guest_combat::Identify(body);
            if(!local.Matches(body))return false;
            enemies::Game game{context};
            const auto player=melee_query::Read(game,local.id);
            const auto partner=melee_query::Read(game,pair.defender.id);
            const auto npc=melee_query::Read(game,pair.attacker.id);
            const auto belongs=[&](Id role){return !role||role==pair.attacker.id||role==pair.defender.id;};
            return npc.move==running.name&&belongs(npc.attacker)&&belongs(npc.defender)&&
                   MayMirrorAttack(npc,player,pair.attacker.id,local.id,pair.defender.id)&&
                   PlayersFreeForSwing(player,partner,pair.attacker.id,local.id,pair.defender.id);
        };
        if(!mirror.YieldCopiedFlinch(scope,pair,move,running,GetTickCount64(),free,[&](const Action& exact){
            return AbortExact(pair.attacker,pair.attackerBody,exact);
        }))return false;
        history.Note(move,"host-stalker-copied-flinch-yielded",link,0,"signed follow-up after copied flinch",running.name);
        if(!mirror.PendingStalkerPhase(scope,pair,move)||!alive()||!ReadCurrent(pair,running)||running.instance)return false;
    }
    Replay request{link,scope,move,pair,context};
    IdleRunnerSwing idle{};
    if(!ReadIdleRunner(context,link,scope,pair,idle))return false;
    if(deferred||openingUnplayed){
        const auto binding=enemies::Resolve(context,pair.enemy);
        Id target{};
        if(!binding||binding.actor!=pair.attackerBody||binding.generation!=pair.attacker.handle.generation||
           !nr_enemy::Adapter(enemies::base,context).Target(binding,target)||target!=pair.defender.id)return false;
    }
    const bool handled=mirror.StartIdleHostPhase(scope,move,pair,running,[&]{
        if(openingUnplayed){
            request.signedStrike=saved;request.windupMirror=&mirror;request.idleSignedFirstStrike=&move;
        }
        PlayIdleRunner(request,idle);
        if(!Bound(pair,1,link,scope,GetTickCount64()))return Submission{{},false};
        return Submission{request.result,!request.entered};
    });
    if(handled&&mirror.scope==scope&&mirror.episode==move.episode&&mirror.pair==pair){
        if(request.result.instance&&mirror.action==request.result&&melee::SameSignedMove(mirror.signedStage,move)){
            ++nativeStarts;NoteAcceptedStage(move,"host-phase-started-as-root",link,pair,1,scope,request.result,
                openingUnplayed?"signed strike started after unplayed windup":melee::StalkerStage(move)?"signed stalker strike started from idle":
                deferred?"saved signed strike started on idle runner":nullptr,0,request.usedRunnerFrames);
        }else if(request.entered){
            ++refusedStarts;history.Note(move,"host-refused",link,0,request.refusal);
        }
    }
    return handled;
}
inline bool RecognizeHostStrike(void* context,const nr_enemy::Link& link,Id scope,HostRoot& mirror,
                                const Pair& pair,const Move& move,bool deferred=false,const Action* sampled=nullptr){
    if(!mirror.AgreeWithPlayingSwing(scope,move,pair,[&](const Action& prior)->std::optional<Action>{
        Action current{};
        if(sampled)current=*sampled;
        else if(!ReadCurrent(pair,current))return {};
        if(!ConfirmRunnerStrike(context,pair,1,link,scope,prior,current)||!MirrorIsFree(context,pair))return {};
        return current;
    }))return false;
    NoteAcceptedStage(move,"host-phase",link,pair,1,scope,mirror.action,deferred?"saved signed strike matched the running action":"runner already playing this signed strike",move.name);
    return true;
}
inline void CheckPendingHostStrike(void* context,const nr_enemy::Link& link,Id scope,unsigned slot,Id now,const Move* end=nullptr,
                                   bool atReceipt=false,const Action* atReadback=nullptr){
    auto& mirror=mirrors[slot];
    auto& saved=pendingHostStrikes[slot];
    const auto pending=saved.Pending(mirror,scope,mirror.pair,now,end);
    if(!pending)return;
    // Stock selection can yield. Keep the actor binding that the packet named.
    const Pair pair=mirror.pair;
    if(!Bound(pair,1,link,scope,now))return;
    const auto watch=[&](const Action& reading){
        if(saved.WatchPlayingStrike(mirror,scope,pair,*pending,reading))
            history.Note(*pending,"host-strike-visible",link,0,"runner already showed the requested strike",reading.name);
    };
    if(atReadback)watch(*atReadback);
    Action live{};
    if(!ReadCurrent(pair,live))return;
    watch(live);
    if(RecognizeHostStrike(context,link,scope,mirror,pair,*pending,!atReceipt,&live)||!saved.CanReplay())return;
    if(!live.instance){
        if(!end||mirror.action.instance)TryIdleHostSwing(context,link,scope,mirror,pair,*pending,!atReceipt,&saved);
        return;
    }
    if(saved.triedWindup)return;
    const bool deferredBeforeSearch=saved.deferredWindupAt!=0;
    Replay request{link,scope,*pending,pair,context};
    bool usedNativeRoles=false;
    const bool handled=saved.ContinueWindup(mirror,scope,pair,*pending,live,[&](const Action& prior,const Action& current){
        return ReadWindup(context,pair,1,link,scope,prior,current,&usedNativeRoles)==WindupRead::Following&&MirrorIsFree(context,pair);
    },[&](const Action& predecessor){
        request.previous=predecessor;request.signedStrike=&saved;request.windupMirror=&mirror;
        expected.Within(&request,&ReplayOne,&request);
        return Submission{request.result,!request.entered,0,false,request.unavailableBeforeSearch};
    });
    if(!handled||scope!=mirror.scope||mirror.episode!=pending->episode||mirror.pair!=pair)return;
    if(request.result.instance&&mirror.action==request.result&&melee::SameSignedMove(mirror.signedStage,*pending)){
        ++nativeStarts;
        NoteAcceptedStage(*pending,"host-phase",link,pair,1,scope,request.result,
            deferredBeforeSearch?"signed strike continued after deferred search":
            usedNativeRoles?"windup confirmed by runner action participants":"signed strike continued from live windup",live.name,request.usedRunnerFrames);
    }else if(!deferredBeforeSearch&&saved.deferredWindupAt==now&&saved.strike==*pending){
        history.Note(*pending,"host-windup-search-deferred",link,0,"native strike search unavailable on first check",live.name);
    }else if(request.entered){
        ++refusedStarts;
        history.Note(*pending,"host-refused",link,0,"live windup transition was not confirmed",live.name);
    }
}
#include "runner_contact_native.inl"
// One placement per received wire, before the contact retry queue. Stock owns selection and damage.
inline std::array<SwingOriginTrack,Slots> swingOrigins{};
inline void PresentSwingOrigin(void* context,const nr_enemy::Link& link,Id scope,Id seen,const Move& move,const nr_enemy::View& view){
    if(!move.swingOrigin||!melee::TimedRunnerSwing(move)||!melee::Bound(view))return;
    const auto actors=melee::Actors(context,view,1);
    const Pair pair{view.key,view.peerId,actors.enemy,actors.player,actors.enemyBody,actors.playerBody};
    const auto now=GetTickCount64();
    auto& track=swingOrigins[view.slot];
    if(!Bound(pair,1,link,scope,now)||!track.Accept(scope,move,pair))return;
    const auto allowed=[&]{
        const auto tick=GetTickCount64();
        if(tick<seen||tick-seen>150||!Bound(pair,1,link,scope,tick)||bystander::Enemy(pair.attackerBody)||
           !MirrorIsFree(context,pair)||coop_revive_target::IsPatient(coop_revive_target::CurrentFrame(tick),1,pair.defenderBody))return false;
        Action npc{},partner{},physical{};
        const auto local=mem::Player(0);
        return ReadCurrent(pair,npc)&&ReadCurrent(pair.defender,pair.defenderBody,partner)&&
               ReadCurrent(guest_combat::Identify(local),local,physical)&&SeparatePhysicalAction(physical,npc,partner)&&
               (!npc.instance||npc.name==move.name||npc.name==move.phase.previous||npc.name==melee::RootName(move));
    };
    if(!allowed())return;
    const auto local=infected_melee_frame::ReadWorldInput(pair.attackerBody+0x100);
    if(!local)return;
    const auto target=SwingPlacement(*local,*move.swingOrigin);
    if(target&&allowed())bystander::clips::Script{mem::game,context}.Place(pair.attacker.id,*target);
}
struct WaitingSolo {Move move{};Id room{};SoloWindow window{};};
inline std::array<WaitingSolo,Slots> waitingSolo{};
// Only a displaced replica opening can wait. Never end either physical action.
struct WaitingHumanOpening {Move move{}; Id room{},seen{},tried{};};
inline std::array<WaitingHumanOpening,Slots> waitingHumanOpening{};
inline std::array<std::array<coop_revive_target::RetiredAttack,2>,Slots> retiredPatientAttacks{};
inline void Script(void* context,Id now,bool held){
    if(native_join::practiceProfile||held||!context||!r15_context::OwnsIdleFrame())return;
    const auto link=enemies::CurrentLink();const auto scope=enemies::scopeVersion.load();
    if(!melee::SameRoute(link,scope,now))return;
    const auto apply=[&](const Move& m,Id seen,bool reconsiderPhysical=false,bool retryHuman=false){
        host_frame::Timer holdCost(host_frame::Part::Hold,host_frame::current&&melee::StandingGrab(m.name));
        const auto v=enemies::book.TrialView(m.spawner,m.ordinal);
        if(v.slot>=Slots||!SameEnemy(m,v,link.host))return;
        if(!link.host&&!m.partnerTarget&&!m.ended){
            const auto verdict=stage_priority::decisions.Find(scope,false,v.key.id,now).verdict;
            if(verdict.winner()==stage_priority::Winner::Partner&&verdict.enemyEpisode==m.episode&&
               verdict.enemyMove==m.name&&verdict.target==hits::Target{m.spawner,m.ordinal,m.guestId,m.hostId}){
                history.Note(m,"guest-copy-preserved-partner",link,0,"host confirmed earlier partner start");return;
            }
        }
        const unsigned victimSeat=m.partnerTarget?0:1;
        auto& retired=retiredPatientAttacks[v.slot][victimSeat];
        const bool down=coop_revive_target::active.load()&&
            coop_revive_target::IsPatient(coop_revive_target::CurrentFrame(now),victimSeat,mem::Player(victimSeat));
        if(!m.ended&&retired.Reject(scope,v.key.id,v.peerId,m.episode,down)){
            if(waitingSolo[v.slot].room==scope&&waitingSolo[v.slot].move.episode==m.episode)waitingSolo[v.slot]={};
            ++coop_revive_target::staleReplays;return;
        }
        if(melee::StandingGrab(m.name)){
            if(!StandingGrabEnabled(v.key.spawner))return;
            // P1's grabs on clickers also carry the two-role presenter stream to
            // the guest. Use one presenter when both signed channels arrive.
            const bool presented=link.host?melee::playerDodges.SupportsBystander(scope):
                infected_archetype::Clicker(v.key.spawner)&&melee::playerDodges.SupportsGrabRoots(scope);
            if(!m.partnerTarget&&presented)return;
        }
        if(m.partnerTarget){if(!link.host)offers[v.slot].Open(v,scope,seen,500,m.name);return;}
        const auto actors=melee::Actors(context,v,1);
        const Pair p{v.key,v.peerId,actors.enemy,actors.player,actors.enemyBody,actors.playerBody};
        if(!Bound(p,1,link,scope,now))return;
        if(melee::playerDodges.SupportsCarry(scope))carry::AttackReceipt(v.slot,scope,seen,p,m);
        if(m.humanAttackerClip&&(link.host==m.humanVictimClip.has_value()||enemy_animation::Family(p.attackerBody)!=2))return;
        if(m.humanAttackerClip&&!m.solo&&!m.ended&&m.serial==m.episode&&!m.phase.index){
            Owner owner{};
            {
                std::lock_guard guard(sourcesLock);
                const auto& local=sources[v.slot];
                if(local.scope==scope&&local.pair.enemy==p.enemy&&local.pair.peer==p.peer&&
                   local.pair.attacker==p.attacker&&local.pair.attackerBody==p.attackerBody&&
                   local.move.humanAttackerClip&&local.move.episode&&!local.move.ended&&!local.move.partnerTarget)
                    owner=local;
            }
            std::array<mem::Handle,4> roles{};
            if(owner.started&&owner.action.instance&&owner.action.generation&&Bound(owner.pair,0,link,scope,now)&&
               HumanController(p.attacker,p.attackerBody)==owner.action&&
               mem::Read(owner.action.instance+0x1108,roles)&&WindupRolesMatch(owner.pair,roles)&&
               HumanController(p.attacker,p.attackerBody)==owner.action){
                const auto order=stage_priority::HumanOpening(seen,owner.started,stage_priority::measuredTransitMs.load());
                if(order==stage_priority::Winner::Partner&&signed_stage::InWindow(seen,now))
                    waitingHumanOpening[v.slot]={m,scope,seen,now};
                if(!retryHuman)history.Note(m,"replica-opening-held",link,0,
                    order==stage_priority::Winner::Partner?"earlier replica awaits physical release":
                    order==stage_priority::Winner::Enemy?"physical human fight started first":"human start order uncertain");
                return;
            }
            if(retryHuman&&!MirrorIsFree(context,p))return;
        }
        auto& pendingSolo=waitingSolo[v.slot];
        if(pendingSolo.room!=scope||pendingSolo.move.episode<m.episode)pendingSolo={};
        if(m.solo){
            const auto edge=SoloEdge::Read(m);
            auto& mirror=mirrors[v.slot];
            if(mirror.episode!=m.episode||mirror.scope!=scope)return;
            if(m.ended){
                pendingSolo.window.End(edge);
            }else{
                if(!mirror.verifiedStage.Same(edge)&&!mirror.verifiedStage.Before(edge)){
                    history.Note(m,"solo-strike-refused",link,0,"signed solo lineage or ordered predecessor differs");return;
                }
                if(!pendingSolo.window.Begin(edge,seen,now)){
                    history.Note(m,"solo-strike-refused",link,0,"original solo deadline or wire order");return;
                }
                pendingSolo.move=m;pendingSolo.room=scope;
            }
            const char* why{};
            const auto result=AdoptSolo(context,link,scope,now,p,m,mirror,why);
            if(result==SoloResult::Wait&&now-pendingSolo.window.first<500){pendingSolo.window.pending=true;return;}
            if(result==SoloResult::Repeat)return;
            const bool matched=result==SoloResult::Adopt||result==SoloResult::Release;
            history.Note(m,matched?(m.ended?"solo-attacker-released":"solo-strike-adopted"):"solo-strike-refused",
                         link,0,why?why:"verified local infected performer");
            melee_trace::Edge(melee_trace::Decision,0x100,m.serial,m.episode,
                {m.hostId,m.guestId,melee_trace::Label(matched?"native":"refused"),melee_trace::Label(why),0},scope);
            return;
        }
        if(link.host){
            if(m.ended&&melee::StalkerStage(m)){
                std::lock_guard lock(hostStalkerLock);auto& prior=hostStalkerPredecessors[v.slot];
                if(prior.scope==scope&&prior.episode==m.episode&&prior.pair==p)prior={};
            }
            auto& stalker=mirrors[v.slot];
            if(melee::StalkerStage(m))waitingStalkerPhases[v.slot].Received(scope,p,m,seen,now,stalker);
            if(stalker.PendingStalkerPhase(scope,p,m)){
                Action live{};const bool read=ReadCurrent(p,live);
                if(stalker.stalkerReceiptEpisode!=m.episode||stalker.stalkerReceiptStage!=m.phase.index){
                    stalker.stalkerReceiptEpisode=m.episode;stalker.stalkerReceiptStage=m.phase.index;
                    history.Note(m,"host-stalker-phase-receipt",link,0,!read?"controller unreadable":
                        !live.instance?"native controller idle":live.name==m.name?"signed stage already live":
                        live.name==m.phase.previous?"signed predecessor live":"different native move active",live.name);
                }
                if(read&&live.instance&&(live.name==m.name||live.name==m.phase.previous)){
                    std::array<mem::Handle,4> roles{};Action checked{};
                    bool rolesMatch=false;
                    if(live.generation&&mem::Read(live.instance+0x1108,roles)){
                        rolesMatch=WindupRolesMatch(p,roles);
                        if(!rolesMatch&&SameHandle(roles[0],p.attacker.handle)&&NoActor(roles[1])&&NoActor(roles[2])&&NoActor(roles[3])){
                            const auto b=enemies::Resolve(context,p.enemy);Id target{};
                            rolesMatch=b&&b.actor==p.attackerBody&&b.generation==p.attacker.handle.generation&&
                                nr_enemy::Adapter(enemies::base,context).Target(b,target)&&target==p.defender.id;
                        }
                    }
                    const bool exact=rolesMatch&&MirrorIsFree(context,p)&&Bound(p,1,link,scope,now)&&ReadCurrent(p,checked)&&checked==live;
                    if(stalker.ObserveStalkerPhase(scope,p,m,live,exact)){
                        NoteAcceptedStage(m,"host-phase",link,p,1,scope,live,"confirmed existing signed stalker continuation",live.name);
                        return;
                    }
                }
            }
            if(m.ended)CheckPendingHostStrike(context,link,scope,v.slot,now,&m);
            else if(PendingHostStrike::InOpening(mirrors[v.slot],scope,p,m)){
                const bool first=pendingHostStrikes[v.slot].Observe(mirrors[v.slot],scope,p,m,seen);
                Action local{};bool readable=false;
                if(first){
                    history.Note(m,"host-received-strike",link,0,"received signed first strike for this windup");
                    readable=ReadCurrent(p,local);
                    history.Note(m,"host-strike-readback",link,0,
                        StrikeReceiptState(m,mirrors[v.slot].action,readable?std::optional{local}:std::nullopt),readable?local.name:0);
                }
                CheckPendingHostStrike(context,link,scope,v.slot,now,nullptr,first,readable?&local:nullptr);
                return;
            }
            if(RecognizeHostStrike(context,link,scope,mirrors[v.slot],p,m))return;
        }
        if(TryIdleHostSwing(context,link,scope,mirrors[v.slot],p,m))return;
        Action witnessedLater{};
        if(!link.host&&!m.humanVictimClip){
            bool firstStrike=false;
            if(m.phase.index&&!m.ended){
                std::lock_guard guard(guestChainsLock);
                auto& chain=guestChains[v.slot];chain.UpdateMirror(scope,mirrors[v.slot]);
                if(chain.PassedFirstStrike(scope,p,m))return;
                firstStrike=chain.TrackHostPhase(scope,p,m,mirrors[v.slot],seen)&&FirstRunnerStrike(m);
                if(firstStrike)
                    history.Note(m,"guest-copy-received-strike",link,0,"received signed first strike for this windup");
            }
            if(firstStrike){
                const auto live=ReadPartnerAttackOnRunner(context,link,scope,p,m);
                if(live.instance){
                    std::lock_guard guard(guestChainsLock);
                    if(guestChains[v.slot].RememberPartnerAttack(scope,p,mirrors[v.slot],m,live))
                        history.Note(m,"guest-copy-partner-attacking-runner",link,0,"partner was attacking this runner at strike receipt",live.name);
                }
            }
            auto signedStrike=m;
            if(m.ended&&m.phase.index==1){
                std::lock_guard guard(guestChainsLock);const auto& chain=guestChains[v.slot];
                if(const Move* pending=chain.PendingFirstStrike(scope,mirrors[v.slot],now,&m))signedStrike=*pending;
            }
            const char* refusal{};
            if(ConfirmGuestRunnerStrike(context,v.slot,p,signedStrike,scope,link,m.ended?&refusal:nullptr)){
                if(!m.ended)return;
            }else if(refusal){
                history.Note(m,"guest-copy-strike-unconfirmed",link,0,refusal,signedStrike.name);
            }
            std::optional<Action> current;Action read{};
            if(m.phase.index&&!m.ended&&ReadCurrent(p,read))current=read;
            if(TryIdleGuestSwing(context,link,scope,v.slot,p,m,current))return;
            std::lock_guard guard(guestChainsLock);
            auto& chain=guestChains[v.slot];auto& mirror=mirrors[v.slot];chain.UpdateMirror(scope,mirror);
            if(chain.scope&&(chain.scope!=scope||m.episode>chain.remote.front().episode))chain.Close();
            if(m.ended)witnessedLater=chain.TakeEnd(scope,p,m,mirror);
            const auto decision=chain.Receive(scope,p,m,current,seen);
            if(decision!=PhaseArrival::Outside){
                if(decision==PhaseArrival::LetChain)history.Note(m,"guest-copy-left-to-chain",link);
                if(decision==PhaseArrival::Different)history.Note(m,"guest-copy-other-phase",link);
                chain.Confirm([&](const Move& signedMove,const Action& action){
                    if(signedMove.runnerReaction)history.Note(signedMove,"guest-copy-native-follow-confirmed",link,0,nullptr,action.name);
                    else if(action==current)NoteAcceptedStage(signedMove,"guest-copy-already-playing",link,p,1,scope,action);
                    else history.Note(signedMove,"guest-copy-already-playing",link);
                });
                chain.UpdateMirror(scope,mirror);return;
            }
        }
        Replay request{link,scope,m,p,context};
        request.previous=mirrors[v.slot].action;
        auto& mirror=mirrors[v.slot];
        const bool alreadyHolding=mirror.pendingEnd.episode!=0;
        Action readback{};
        auto result=mirror.Apply(scope,m,p,[&]{
            const bool attached=melee::StandingGrab(m.name)&&MirrorIsFree(context,p)&&AttachedStandingGrab(p,m.name,request.result);
            if(m.humanVictimClip){
                const auto active=HumanController(p.attacker,p.attackerBody);
                // An independent native copy may already be playing this move. Without
                // signed lineage, a matching name alone cannot adopt or restart it.
                if(!active||(!m.phase.index&&active->instance&&active->name==m.name)){
                    history.Note(m,"guest-copy-waiting",link,0,active?"same native human move active":"human controller unreadable");
                    return Submission{{},true};
                }
            }
            if(!attached)expected.Within(&request,&ReplayOne,&request);
            if(request.physicalWait&&!request.entered&&!request.result.instance)mirror.physicalWaitSerial=m.serial;
            if(request.repairedDefender)history.Note(m,link.host?"host-copy-defender-restored":"guest-copy-defender-restored",link);
            if(request.reboundRole&&request.result.instance)
                history.Note(m,link.host?"host-copy-opening-rebound":"guest-copy-opening-rebound",link,0,request.reboundRole);
            if(request.selectedOtherParticipants&&!request.entered&&request.retryable){
                if(!mirror.waitingForOpeningActors)
                    history.Note(m,link.host?"host-copy-opening-waiting":"guest-copy-opening-waiting",link,0,"different participants selected");
                return Submission{{},true,0,true};
            }
            if(request.result.instance&&m.phase.index&&!Follows(request.result.lineage,request.previous.lineage)){
                history.Note(m,link.host?"host-phase-unconfirmed":"guest-copy-phase-unconfirmed",link);return Submission{{},false};
            }
            if(request.result.instance){
                if(attached){
                    history.Note(m,link.host?"host-grab-already-attached":"guest-grab-already-attached",link);
                    return Submission{request.result,false};
                }
                if(!link.host&&!m.phase.index&&!m.humanVictimClip){
                    std::lock_guard guard(guestChainsLock);guestChains[v.slot].Open(scope,p,m,request.result);
                }
                ++(link.host?nativeStarts:guestCopyStarts);
                const auto event=link.host?(m.phase.index?"host-phase":"host-started"):(m.phase.index?"guest-copy-phase":"guest-copy-started");
                NoteAcceptedStage(m,event,link,p,1,scope,request.result,nullptr,0,request.usedRunnerFrames);
            }else if(!request.retryable){++(link.host?refusedStarts:guestCopyRefusals);history.Note(m,link.host?"host-refused":"guest-copy-refused",link,0,
                    request.refusal?request.refusal:"no matching action commit observed");}
            else history.Note(m,link.host?"host-waiting":"guest-copy-waiting",link);
            const bool timedOpening=!m.phase.index&&(melee::ClickerFrenzy(m.name)||melee::TimedRunnerSwing(m));
            const auto acceptedAt=request.result.instance&&timedOpening?GetTickCount64():0;
            return Submission{request.result,request.retryable,acceptedAt};
        },[&]()->std::optional<Action>{
            if(m.humanAttackerClip)return HumanController(p.attacker,p.attackerBody);
            if(ReadCurrent(p,readback))return readback;
            return std::nullopt;
        },
        [&](Action current){
            enemies::Game game{context};
            const auto defender=melee_query::Read(game,p.defender.id);
            return EndForPair(defender,p.attacker.id,p.defender.id,[&]{
                return Authority(&request)==melee::Playback::PartnerDefender&&MirrorIsFree(context,p)&&AbortExact(p.attacker,p.attackerBody,current,m.humanAttackerClip!=0);
            });
        },witnessedLater,now,reconsiderPhysical);
        if(!m.ended&&melee::StandingGrab(m.name)&&!mirror.closed&&!mirror.grabAttachmentRecorded&&
           mirror.scope==scope&&mirror.episode==m.episode&&mirror.action.instance&&mirror.requestedName==m.name){
            Action attached{};
            if(Bound(p,1,link,scope,now)&&AttachedStandingGrab(p,m.name,attached)&&mirror.action.Matches(attached)){
                mirror.standingStage.Observe(mirror.pair,p,mirror.action,attached);
                mirror.grabAttachmentRecorded=true;
                history.Note(m,link.host?"host-grab-attachment-confirmed":"guest-grab-attachment-confirmed",link);
            }
        }
        if(result==EndResult::OpeningExpired){
            ++(link.host?refusedStarts:guestCopyRefusals);
            history.Note(m,link.host?"host-refused":"guest-copy-refused",link,0,"opening participants did not resolve in time");
        }
        if(result==EndResult::Held&&!alreadyHolding){
            const auto label=melee::TimedRunnerSwing(m)?(link.host?"host-swing-end-held":"guest-swing-end-held"):
                                                      (link.host?"host-frenzy-end-held":"guest-frenzy-end-held");
            history.Note(m,label,link,LocalObservationAge(now,mirror.startedAt));
        }
        if(result==EndResult::NewerKept){++(link.host?newerKept:guestNewerKept);history.Note(m,link.host?"newer-kept":"guest-copy-newer-kept",link,0,nullptr,readback.name);}
        if(!link.host&&m.ended&&melee::StandingGrab(m.name)&&
           (result==EndResult::Ended||result==EndResult::LaterEnded)&&p.attacker.Matches(p.attackerBody)){
            auto old=grabSuccessor.load();
            if(old.scope!=scope||m.episode>old.episode)
                grabSuccessor.store({scope,m.episode,now,0,0,0,p.enemy,p.peer,p.attacker});
        }
        if(result==EndResult::LaterEnded){
            ++guestCopyEnds;history.Note(m,"guest-copy-ended",link,0,"ended a later local phase of the same enemy attack",readback.name);
        }
        if(result==EndResult::Ended){++(link.host?aborted:guestCopyEnds);history.Note(m,link.host?"host-ended":"guest-copy-ended",link);}
        if(result==EndResult::AlreadyEnded)history.Note(m,link.host?"already-ended":"guest-copy-already-ended",link);
        if(result==EndResult::Refused)history.Note(m,link.host?"end-refused":"guest-copy-end-refused",link);
    };
    // A struggle or escape can replace its native action while both actors
    // remain attached. Resolve the current stage before processing its signed end.
    for(auto& mirror:mirrors){
        if(mirror.scope!=scope||mirror.closed||!melee::CanContinueStandingStage(mirror.action.name))continue;
        host_frame::Timer holdCost(host_frame::Part::Hold);
        const auto& p=mirror.pair;
        Action attached{};
        if(!Bound(p,1,link,scope,now)||!AttachedStandingGrab(p,mirror.action.name,attached)||
           (!mirror.action.Matches(attached)&&!MirrorIsFree(context,p))){
            mirror.standingStage.witnessed=false;continue;
        }
        const bool first=!mirror.standingStage.replaced;
        if(!mirror.standingStage.Observe(mirror.pair,p,mirror.action,attached))continue;
        if(!mirror.grabAttachmentRecorded){
            mirror.grabAttachmentRecorded=true;
            history.Note(mirror.signedStage,link.host?"host-grab-attachment-confirmed":"guest-grab-attachment-confirmed",link);
        }
        if(first&&mirror.standingStage.replaced)
            history.Note(mirror.signedStage,link.host?"host-grab-stage-continued":"guest-grab-stage-continued",link);
    }
    // Update the opening before a signed strike or end reads the observer's local action.
    // The guest continuation callback and script receiver must agree on the same opening.
    for(unsigned i=0;i<mirrors.size();++i){
        auto& mirror=mirrors[i];
        if(mirror.scope!=scope||mirror.closed||mirror.stage||!mirror.action.instance||
           !RunnerStrikeFor(mirror.signedStage.name)||mirror.pendingEnd.episode)continue;
        const auto& pair=mirror.pair;
        Action live{};
        if(!Bound(pair,1,link,scope,now)||!ReadCurrent(pair,live)||mirror.action==live||
           ReadWindup(context,pair,1,link,scope,mirror.action,live)!=WindupRead::Following||!MirrorIsFree(context,pair))continue;
        if(!link.host){
            std::lock_guard guard(guestChainsLock);
            auto& chain=guestChains[i];
            if(!chain.FollowOpening(scope,pair,mirror.signedStage,mirror.action,live))continue;
        }
        history.Note(mirror.signedStage,link.host?"host-windup-followed":"guest-copy-windup-followed",link,0,
                     WindupDifference(mirror.action,live),live.name);
        mirror.action=live;
    }
    Move m{};Id seen{};
    contactQueue.Select(scope);
    const auto traceWait=[&](const Move& contact,const char* event,const char* waiting){
        history.Note(contact,event,link,0,nullptr,0,{},{},waiting);
    };
    while(melee::victimRoots.Take(scope,now,m,&seen)){
        if(m.partnerTarget){apply(m,seen);continue;}
        const auto view=enemies::book.TrialView(m.spawner,m.ordinal);
        if(view.slot<Slots&&SameEnemy(m,view,link.host)){
            if((m.ended||(m.solo&&!m.solo->hasDefender))&&melee::playerDodges.SupportsCarry(scope))
                carry::AttackReceipt(view.slot,scope,seen,Pair{},m);
            auto& human=waitingHumanOpening[view.slot];
            if(human.room&&(human.room!=scope||m.serial>=human.move.serial))human={};
            if(!link.host&&stage_priority::decisions.activeScope.load()==scope){
                if(m.ended)priorityStages[view.slot]={};
                else priorityStages[view.slot]={m,scope,seen};
            }
            PresentSwingOrigin(context,link,scope,seen,m,view);
            contactQueue.Receive(view.slot,m,seen,apply,traceWait);
        }
    }
    // Process END before retries. A repeated wire shares the first deadline.
    for(auto& pending:waitingSolo)if(pending.window.pending){
        const auto entry=pending;pending.window.pending=false;
        if(entry.room==scope&&entry.window.Due(now))apply(entry.move,entry.window.first);
        else if(entry.room==scope&&entry.window.tried==now)pending.window.pending=true;
        else if(entry.room==scope)history.Note(entry.move,"solo-strike-refused",link,0,"original solo deadline expired");
    }
    // New wire phases and END get first refusal. While the controller is
    // occupied, check an unsubmitted signed phase on the next script frame.
    for(auto& pending:waitingHumanOpening)if(pending.room&&pending.tried!=now){
        const auto saved=pending;pending={};
        if(saved.room==scope&&signed_stage::InWindow(saved.seen,now))apply(saved.move,saved.seen,false,true);
    }
    if(link.host)for(unsigned slot=0;slot<Slots;++slot){
        auto& pending=waitingStalkerPhases[slot];
        if(pending.Due(scope,now,mirrors[slot])){
            const auto saved=pending;pending.tried=now;
            apply(saved.move,saved.arrival);
        }
    }
    if(!link.host&&stage_priority::decisions.activeScope.load()==scope){
        for(unsigned slot=0;slot<priorityStages.size();++slot){
            auto& pending=priorityStages[slot];
            if(!pending.scope)continue;
            const auto& move=pending.move;
            const auto& mirror=mirrors[slot];
            const bool running=mirror.scope==scope&&!mirror.closed&&mirror.episode==move.episode&&
                mirror.action.instance&&mirror.action.name==move.name;
            // A late verdict can release the same still-running action. Starting
            // an unplayed stage still requires its original playback deadline.
            if(pending.scope!=scope||(!running&&!signed_stage::InWindow(pending.seen,now))){pending={};continue;}
            const auto verdict=stage_priority::decisions.Find(scope,false,move.guestId,now).verdict;
            if(!verdict.wire||pending.tried==verdict.wire||move.episode!=verdict.enemyEpisode||
               move.name!=verdict.enemyMove||verdict.target!=hits::Target{move.spawner,move.ordinal,move.guestId,move.hostId})continue;
            if(verdict.winner()==stage_priority::Winner::Partner&&running){
                auto end=move;end.ended=true;end.contactFrames.reset();apply(end,pending.seen);
            }else if(verdict.winner()==stage_priority::Winner::Enemy&&!running){
                apply(move,pending.seen,true);
            }
            pending.tried=verdict.wire;
        }
    }
    contactQueue.Drain(scope,now,[&](unsigned slot,const Move& contact,const char*& waiting){
        return ReceiveRunnerContact(context,link,scope,now,slot,contact,waiting);
    },apply,[&](const Move& contact,const char* waiting){
        history.Note(contact,link.host?"host-contact-expired":"guest-copy-contact-expired",link,0,
                     "runner contact could not be confirmed before its deadline",0,{},{},waiting);
    },traceWait);
    for(auto& mirror:mirrors)if(mirror.TakeDue(scope,now,m))apply(m,now);
    if(link.host){
        for(unsigned slot=0;slot<Slots;++slot)
            if(pendingHostStrikes[slot].strike.episode&&!pendingHostStrikes[slot].expired)CheckPendingHostStrike(context,link,scope,slot,now);
    }
    if(!link.host){
        // A signed strike can arrive while the local runner is still winding up.
        // Check only waiting first strikes, outside the lock used by the native commit callback.
        struct PendingSwing {unsigned slot;Pair actors;Move strike;};
        std::vector<PendingSwing> waiting;
        {std::lock_guard guard(guestChainsLock);
            for(unsigned i=0;i<guestChains.size();++i){
                const auto& chain=guestChains[i];
                if(const Move* pending=chain.PendingFirstStrike(scope,mirrors[i],now))
                    waiting.push_back({i,chain.pair,*pending});
            }
        }
        for(const auto& item:waiting)ConfirmGuestRunnerStrike(context,item.slot,item.actors,item.strike,scope,link);
    }
    if(!(link.host?hostOwnerStarts:ownerStarts).load(std::memory_order_relaxed))return;
    std::array<unsigned,Slots> pending{};unsigned count{};
    {std::lock_guard guard(sourcesLock);
        for(unsigned i=0;i<sources.size();++i)if(sources[i].move.episode)pending[count++]=i;
    }
    for(unsigned index=0;index<count;++index){
        const auto i=pending[index];Owner snapshot;
        {std::lock_guard guard(sourcesLock);snapshot=sources[i];}
        if(!snapshot.move.episode)continue;
        const auto v=enemies::FindActor(snapshot.pair.attacker);
        auto actors=snapshot.pair;
        const bool sameSession=snapshot.scope==scope&&snapshot.link.host==link.host;
        const char* bindingFailure=sameSession?BindingFailure(actors,0,link,scope,now):"co-op encounter route unavailable";
        if(bindingFailure&&sameSession&&FollowOwnerBody(actors,context,v))bindingFailure=BindingFailure(actors,0,link,scope,now);
        const bool grab=melee::StandingGrab(snapshot.move.name);
        bool movedVictim=false;
        if(bindingFailure&&sameSession&&snapshot.move.name==melee::StandingStruggle&&!snapshot.move.ended){
            auto current=snapshot.pair;
            current.defenderBody=mem::Resolve(current.defender.handle);
            current.attackerBody=mem::Resolve(current.attacker.handle);
            if(current.defenderBody!=snapshot.pair.defenderBody&&!BindingFailure(current,0,link,scope,now)){
                actors=current;bindingFailure=nullptr;movedVictim=true;
            }
        }
        const bool bound=!bindingFailure;
        Action active{},defender{};
        const auto human=bound&&snapshot.move.humanAttackerClip?HumanController(actors.attacker,actors.attackerBody):std::nullopt;
        if(human)active=*human;
        const bool readable=bound&&(snapshot.move.humanAttackerClip?human.has_value():ReadCurrent(actors,active))&&
            (!grab||ReadCurrent(actors.defender,actors.defenderBody,defender));
        const bool checkWindup=readable&&!snapshot.move.ended&&!snapshot.move.phase.index&&
            infected_archetype::Runner(snapshot.pair.enemy.spawner)&&RunnerStrikeFor(snapshot.move.name)&&
            active.name==snapshot.move.name&&snapshot.action!=active;
        const auto windup=checkWindup?ReadWindup(context,actors,0,link,scope,snapshot.action,active):WindupRead::Other;
        const bool sameNamedStrike=readable&&FirstRunnerStrike(snapshot.move)&&active.name==snapshot.move.name&&
                                   snapshot.action!=active;
        const auto replacement=sameNamedStrike
            ?ReadOwnerStrikeReplacement(context,actors,link,scope,snapshot.move,snapshot.action,active):StrikeReplacement::Unverified;
        Move observedSwing{};const char* swingRefusal{};
        bool defenderBound{};Id soloClip{};
        if(readable&&!grab&&!snapshot.move.ended&&melee::victimRoots.SupportsSolo(scope))
            soloClip=SoloClip(actors,active,defenderBound);
        bool sameSolo=false;
        if(soloClip&&active.name==snapshot.move.name){
            const auto& prior=snapshot.action;
            sameSolo=(prior.instance==active.instance&&prior.generation==active.generation)||
                (snapshot.soloClip==soloClip&&active.lineage.Valid()&&
                 (active.lineage==prior.lineage||Follows(active.lineage,prior.lineage)||
                  (!prior.lineage.Valid()&&defenderBound&&now>=snapshot.started&&now-snapshot.started<=500)));
        }
        if(readable&&!grab&&!snapshot.move.ended&&!snapshot.move.phase.index&&
           ConfirmRunnerStrike(context,actors,0,link,scope,snapshot.action,active,&swingRefusal)){
            AdvanceOwner(snapshot.move,snapshot.action,active.lineage,active,observedSwing);
        }
        if(!observedSwing.episode&&soloClip&&snapshot.soloClip&&active.name!=snapshot.move.name&&
           snapshot.move.phase.index<UINT32_MAX&&Follows(active.lineage,snapshot.action.lineage)){
            observedSwing=snapshot.move;observedSwing.phase={melee::RootName(snapshot.move),snapshot.action.name,snapshot.move.phase.index+1};
            observedSwing.name=active.name;observedSwing.contactFrames.reset();observedSwing.runnerReaction=0;observedSwing.alignment=0;
            observedSwing.solo=melee::SoloStrike{soloClip,now,active.lineage.id,active.lineage.step,active.lineage.context,
                snapshot.action.generation,active.generation,actors.attacker.handle.generation,defenderBound};
        }
        std::lock_guard guard(sourcesLock);auto& row=sources[i];
        if(row.scope!=snapshot.scope||row.move.episode!=snapshot.move.episode||row.action!=snapshot.action||row.pair!=snapshot.pair)continue;
        if(row.scope!=scope){row={};continue;}
        if(row.move.ended){EndOwner(row,now);continue;}
        if(movedVictim){
            if(!readable||!SameStandingHold(row,actors,active,defender)){
                EndOwner(row,now,"moved victim did not confirm the original shared hold");continue;
            }
            row.pair=actors;
        }
        if(!bound){
            const bool ordinaryWindup=!row.move.phase.index&&infected_archetype::Runner(row.move.spawner)&&RunnerStrikeFor(row.move.name);
            EndOwner(row,now,(ordinaryWindup||grab)?bindingFailure:"runner or victim binding changed");continue;
        }
        if(!readable){
            row.standingStage.witnessed=false;
            if(FirstRunnerStrike(row.move)&&row.strikeWatch.last!=StrikeReplacement::Confirmed&&
               !row.strikeWatch.Hold(StrikeReplacement::Unverified,now))
                EndOwner(row,now,"runner action unreadable during strike recovery");
            continue;
        }
        if(sameSolo&&!checkWindup){row.soloClip=soloClip;row.action=active;}
        if(checkWindup){
            if(windup==WindupRead::Waiting){
                if(!row.windupAwaitingRead)history.Note(row.move,link.host?"host-owner-windup-waiting":"guest-windup-waiting",
                    link,0,WindupDifference(row.action,active),active.name);
                row.windupAwaitingRead=true;
                continue;
            }
            if(windup!=WindupRead::Following){
                const char* reason=windup==WindupRead::OtherSequence?"windup belongs to a different native sequence":
                    windup==WindupRead::WrongTarget?"windup targeted different participants":"script and native windup names differed";
                EndOwner(row,now,reason,active.name);continue;
            }
            history.Note(row.move,link.host?"host-owner-windup-followed":"guest-windup-followed",link,0,
                         WindupDifference(row.action,active),active.name);
            row.action=active;
        }
        row.windupAwaitingRead=false;
        if(observedSwing.episode){
            // Both script actor IDs and the native successor were checked outside the lock.
            // A concurrent commit already updated this row if the snapshot comparison failed above.
            if(!PublishOwnedSwing(link,scope,now,observedSwing,actors))continue;
            row.move=observedSwing;row.action=active;row.pair=actors;row.last=now;row.soloClip=soloClip;
            if(ContactStrikeStage(observedSwing))row.strikeBegan=now;
            NoteAcceptedStage(observedSwing,link.host?"host-owner-phase":"guest-phase",link,actors,0,scope,active,observedSwing.solo?"observed single-role infected successor":"observed runner advancing from windup to strike",active.name);
            continue;
        }
        const bool attached=!grab||active.Matches(defender);
        if(sameNamedStrike){
            const auto last=row.strikeWatch.last;
            if(row.strikeWatch.Hold(replacement,now)){
                if(last!=replacement)history.Note(row.move,link.host?"host-owner-strike-watched":"guest-strike-watched",link,0,
                    StrikeWatchReason(replacement),active.name);
                row.pair=actors;
                continue;
            }
            if(replacement!=StrikeReplacement::Confirmed){
                EndOwner(row,now,StrikeEndReason(replacement),active.name);
                continue;
            }
            row.action=active;
            if(!row.strikeReplacementReported){
                history.Note(row.move,link.host?"host-owner-strike-followed":"guest-strike-followed",link,0,
                             "same strike sequence step and participants",active.name);
                row.strikeReplacementReported=true;
            }
        }else row.strikeWatch={};
        const bool sameStage=attached&&grab&&FollowOwnerStage(row,actors,active);
        if(!attached||(row.move.humanAttackerClip?row.action!=active:(!sameStage&&!row.action.Matches(active)))){
            const char* reason=swingRefusal?swingRefusal:"runner advanced to a different action";
            if(!attached)reason="runner and victim stopped sharing an action";
            else if(row.move.humanAttackerClip)reason="human attacker controller left the signed allocation";
            else if(active.name==row.move.name)reason="same stage could not be followed on both bodies";
            EndOwner(row,now,reason,active.name);continue;
        }
        row.pair=actors;
        if(!link.host)offers[i].Open(v,scope,now,110,row.move.name);
        if(now>=row.last&&now-row.last>=100&&PublishOwnedSwing(link,scope,now,row.move,actors))row.last=now;
    }
}
inline bool Prepare(std::uintptr_t base){
    if(!expected.Prepare()||!melee::incomingNpc.Prepare())return false;
    melee::standingGrabObserved=&ObserveStandingGrab;
    guest_combat::copiedRunnerContact=&CopiedContactDamage;
    stock=reinterpret_cast<Commit>(base+Pins[2].rva);
    return MH_CreateCallHook(reinterpret_cast<void*>(base+Pins[0].rva),reinterpret_cast<void*>(stock),reinterpret_cast<void*>(&Natural))==MH_OK&&
        MH_CreateCallHook(reinterpret_cast<void*>(base+Pins[1].rva),reinterpret_cast<void*>(stock),reinterpret_cast<void*>(&FromScript))==MH_OK&&
        MH_CreateCallHook(reinterpret_cast<void*>(base+Pins[6].rva),reinterpret_cast<void*>(stock),reinterpret_cast<void*>(&NaturalPhase))==MH_OK;
}
}
