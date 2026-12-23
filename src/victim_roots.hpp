#pragma once
#include "native_melee_action.hpp"
#include "melee.hpp"
#include "guest_hit_owners.hpp"
#include "melee_query.hpp"
#include "runner_guest_position.hpp"
#include "swing_search.hpp"

namespace standalone::victim_roots {
using r97_melee::Id;
using r97_melee::Move;
constexpr Id IdleTell=0xc9d58241e8868cbfULL;
using runner_swing::RunningSwingEntry;
using runner_swing::RunnerSwing;
using runner_swing::RunnerSwings;
using runner_swing::RunnerStrikeFor;
constexpr Id StandingTell=0x2c2148bb41be6b7eULL;
// The r240 rollout enables the established standing roles on clickers. The
// shared observation and replay still have to prove the actors and the move.
inline bool StandingGrabEnabled(Id spawner){
    const auto kind=infected_archetype::registry.Find(spawner);
    return kind==infected_archetype::Kind::Runner||kind==infected_archetype::Kind::Clicker;
}
struct Pair {
    nr_enemy::Key enemy{};
    Id peer{};
    guest_combat::Actor attacker{},defender{};
    std::uintptr_t attackerBody{},defenderBody{};
    bool operator==(const Pair&)const=default;
};
// A signed standing grab can end when the player reverses the two roles.
struct GrabSuccessor {
    Id scope{},episode{},ended{},action{},clip{},deadline{};
    nr_enemy::Key enemy{};
    Id peer{};
    guest_combat::Actor victim{};
    bool Same(Id s,const nr_enemy::Key& key,Id remote,const guest_combat::Actor& actor)const{
        return s&&scope==s&&enemy==key&&peer==remote&&victim==actor;
    }
    bool Waiting(Id now)const{return ended&&now>=ended&&now-ended<500&&!action;}
    bool Playing(Id now)const{return action&&ended<=now&&now<deadline;}
    bool HoldDeath(Id now,bool sameMeleeContact,std::optional<float> phase)const{
        return sameMeleeContact&&(Waiting(now)||(Playing(now)&&(!phase||*phase<1.f)));
    }
    template<class Submit> bool Start(Id now,Id next,Id victimClip,float seconds,float phase,
                                      std::optional<float> currentPhase,Submit submit){
        if(!Waiting(now)||!next||!victimClip||!std::isfinite(seconds)||seconds<=0||seconds>30||
           !std::isfinite(phase)||phase<0||phase>=1)return false;
        const float shown=currentPhase.value_or(phase);
        if(!std::isfinite(shown)||shown<0||shown>=1||(!currentPhase&&!submit()))return false;
        action=next;clip=victimClip;deadline=now+static_cast<Id>(1000.f*seconds*(1.f-shown))+100;
        return true;
    }
};
inline std::atomic<GrabSuccessor> grabSuccessor{};
struct OwnerReversal { Id scope{},at{},move{};Pair pair{}; };
inline std::atomic<OwnerReversal> ownerReversal{};
inline bool SameEnemy(const Move& move,const nr_enemy::View& v,bool host){
    return v.key&&v.paired&&v.alive&&v.peerAlive&&!v.friendly&&move.spawner==v.key.spawner&&move.ordinal==v.key.occurrence&&
        (host?move.hostId:move.guestId)==v.key.id&&(host?move.guestId:move.hostId)==v.peerId;
}
inline bool SameParticipants(Pair& recorded,const Pair& observed){
    if(recorded==observed)return true;
    if(!recorded.enemy||!recorded.peer||!recorded.attackerBody||recorded.attackerBody==observed.attackerBody||
       recorded.enemy!=observed.enemy||recorded.peer!=observed.peer||recorded.defender!=observed.defender||
       recorded.defenderBody!=observed.defenderBody||recorded.attacker.id!=recorded.enemy.id||
       observed.attacker.id!=recorded.enemy.id||recorded.attacker.handle.generation!=observed.attacker.handle.generation||
       !observed.attacker.Matches(observed.attackerBody))return false;
    const auto previous=guest_combat::native::Resolve(recorded.attacker.handle);
    if(previous!=observed.attackerBody&&recorded.attacker.Matches(previous))return false;
    recorded=observed;return true;
}
enum class Route {Stock,LocalGuest,LocalHost,HostOffer,RemoteGuest};
inline Route RouteFor(bool host,std::uintptr_t target,std::uintptr_t local,std::uintptr_t partner){
    if(!target||!local||!partner||local==partner)return Route::Stock;
    if(target==partner)return host?Route::HostOffer:Route::RemoteGuest;
    if(target==local)return host?Route::LocalHost:Route::LocalGuest;
    return Route::Stock;
}
inline bool MayMirrorAttack(const melee_query::Reading& npc,const melee_query::Reading& physical,
                            Id enemy,Id local,Id partner){
    if(!partner||partner==local||partner==enemy)return false;
    const auto relation=melee_query::DeathRelation(npc,physical,enemy,local,partner);
    return relation==encounter_join::MeleeAtDeath::Free||relation==encounter_join::MeleeAtDeath::ReplicaPair;
}
// Called only after the descriptor has been bound to this encounter and both actors.
template<class Stock,class Offer,class Observe>
std::uintptr_t CommitForVictim(bool offerOnly,Stock stock,Offer offer,Observe observe){
    if(offerOnly){offer();return 0;}
    const auto instance=stock();
    if(instance)observe(instance);
    return instance;
}
// Both bodies must share the old action before a replacement allocation can
// continue its struggle or escape. A failed observation breaks that chain of evidence.
struct StandingStageContinuity {
    bool witnessed{},replaced{};
    bool Observe(const Pair& priorPair,const Pair& currentPair,Action& prior,const Action& attached){
        if(priorPair!=currentPair||!prior.instance||!r97_melee::CanContinueStandingStage(prior.name)||
           !attached.instance||attached.name!=prior.name){
            witnessed=false;return false;
        }
        if(!prior.Matches(attached)){
            if(!witnessed)return false;
            replaced=true;
        }
        prior=attached;witnessed=true;return true;
    }
};
inline bool AdvanceOwner(const Move& before,const Action& prior,const Lineage& selected,const Action& committed,Move& next){
    if(r97_melee::StandingGrab(before.name)||r97_melee::StandingGrab(committed.name))return false;
    if(r97_melee::ClickerFrenzy(before.name)||r97_melee::ClickerFrenzy(committed.name))return false;
    if(!before.episode||before.ended||!prior.instance||!committed.instance||before.name!=prior.name||
       (bool(before.humanAttackerClip)!=bool(next.humanAttackerClip)||(!next.humanAttackerClip&&!r97_melee::VictimRootMove(committed.name)&&!stalker_swings::ComboTell(committed.name)))||before.phase.index==UINT32_MAX||
       !Follows(selected,prior.lineage)||committed.lineage!=selected)return false;
    const auto humanClip=next.humanAttackerClip;
    const auto victimClip=next.humanVictimClip;
    next=before;next.humanAttackerClip=humanClip;next.humanVictimClip=victimClip;next.phase={r97_melee::RootName(before),prior.name,before.phase.index+1};next.name=committed.name;
    next.runnerReaction=0;
    next.contactFrames.reset();
    return !r97_melee::StalkerTellInPhase(next)||r97_melee::StalkerStage(next);
}
inline bool HumanOpeningFromContinuation(Move& move,const Action& committed,Id clip,
                                         const std::optional<infected_melee_frame::ContactFrames>& inputs){
    if(!clip||!committed.instance||!committed.generation||!inputs||move.episode||move.ended||
       move.phase.index||move.humanAttackerClip!=clip||move.name!=committed.name)return false;
    move.contactFrames=inputs;
    return r97_melee::ValidVictimPhase(move);
}
inline bool CanStartHostSwingFromIdle(const Move& move){
    return r97_melee::TimedRunnerSwing(move)||(r97_melee::StalkerStage(move)&&
           stalker_swings::RecordedIdle(r97_melee::RootName(move),move.phase.index,move.phase.previous,move.name));
}
inline bool RunnerWindupToStrike(Id prior,Id next){
    return next&&(RunnerStrikeFor(prior)==next||r97_melee::NativeWindupFor(prior,next));
}
struct WindupAtSelection {
    Id episode{};
    Action live{};
    static bool NeedsRead(const Move& move,const Action& opening,Id strike){
        return move.episode&&!move.ended&&move.npcAttacks&&!move.partnerTarget&&!move.witnessedPair&&
               infected_archetype::Runner(move.spawner)&&move.phase==r97_melee::AttackPhase{}&&
               move.name==opening.name&&opening.instance&&opening.generation&&!opening.lineage.Valid()&&
               strike&&RunnerStrikeFor(opening.name)==strike;
    }
    bool Advance(const Move& move,const Action& recorded,const Lineage& selected,const Action& accepted,Move& next)const{
        // The game can assign the opening a sequence after our last script tick.
        // Its original action allocation must still be current immediately before the stock selection.
        return episode&&episode==move.episode&&NeedsRead(move,recorded,accepted.name)&&
               live.instance==recorded.instance&&live.generation==recorded.generation&&live.name==recorded.name&&
               AdvanceOwner(move,live,selected,accepted,next);
    }
};
inline bool FirstRunnerStrike(const Move& move){
    return !move.ended&&move.phase.index==1&&r97_melee::TimedRunnerSwing(move)&&r97_melee::ValidVictimPhase(move)&&
           RunnerStrikeFor(move.phase.root)==move.name&&move.phase.previous==move.phase.root;
}
enum class StrikeReplacement { Confirmed, SameSequence, SamePair, SequenceChanged, TargetChanged, OtherMove, BindingLost, Unverified };
inline bool SameStrikeStep(const Move& move,const Action& prior,const Action& live){
    return FirstRunnerStrike(move)&&prior.instance&&live.instance&&prior.name==move.name&&live.name==move.name&&
           prior.lineage.Valid()&&prior.lineage==live.lineage;
}
inline StrikeReplacement CompareStrikeReplacement(const Move& move,const Action& prior,const Action& live,
                                                  const melee_query::Reading& npc,Id attacker,Id victim){
    if(!FirstRunnerStrike(move)||!prior.instance||prior.name!=move.name||!attacker||!victim||attacker==victim)
        return StrikeReplacement::BindingLost;
    if(!live.instance||live.name!=move.name||(npc.valid&&npc.move&&npc.move!=move.name))
        return StrikeReplacement::OtherMove;
    if(prior.lineage.Valid()&&live.lineage.Valid()&&prior.lineage!=live.lineage)return StrikeReplacement::SequenceChanged;
    if(npc.valid&&npc.move&&((npc.attacker&&npc.attacker!=attacker)||(npc.defender&&npc.defender!=victim)))
        return StrikeReplacement::TargetChanged;
    const bool sequence=SameStrikeStep(move,prior,live);
    const bool pair=npc.valid&&npc.move==move.name&&npc.attacker==attacker&&npc.defender==victim;
    if(sequence)return pair?StrikeReplacement::Confirmed:StrikeReplacement::SameSequence;
    if(pair&&(live.generation||live.lineage.Valid()))return StrikeReplacement::SamePair;
    return StrikeReplacement::Unverified;
}
// Keep the last fully confirmed action as the parent of any contact. A partially
// observed recovery can postpone END, but never adopts an allocation or sends a hit.
struct StrikeWatch {
    StrikeReplacement last{StrikeReplacement::Confirmed};
    Id uncertainSince{};
    bool Hold(StrikeReplacement state,Id now){
        last=state;
        if(state!=StrikeReplacement::Unverified){
            uncertainSince=0;
            return state==StrikeReplacement::SameSequence||state==StrikeReplacement::SamePair;
        }
        if(!now)return false;
        if(!uncertainSince)uncertainSince=now;
        // One regular 100 ms refresh interval to re-read an entirely ambiguous sample.
        return now>=uncertainSince&&now-uncertainSince<100;
    }
};
inline const char* StrikeWatchReason(StrikeReplacement state){
    if(state==StrikeReplacement::SameSequence)return "same native strike step on the bound runner";
    if(state==StrikeReplacement::SamePair)return "same native strike with both physical participants";
    return "waiting for sequence or participants on the current strike";
}
inline const char* StrikeEndReason(StrikeReplacement state){
    switch(state){
        case StrikeReplacement::BindingLost:return "runner or victim binding changed";
        case StrikeReplacement::OtherMove:return "runner advanced to a different action";
        case StrikeReplacement::SequenceChanged:return "same strike name on a different native sequence or step";
        case StrikeReplacement::TargetChanged:return "same strike name on different participants";
        default:return "same strike name without a verified replacement action";
    }
}
enum class WindupRead {Other,Following,Waiting,WrongTarget,OtherSequence};
inline bool SameHostWindup(const Action& prior,const Action& live){
    if(!prior.instance||!live.instance||prior.name!=live.name||!live.lineage.Valid())return false;
    if(prior.lineage.Valid())return prior.lineage==live.lineage||Follows(live.lineage,prior.lineage);
    // Retail can assign a sequence after the opening constructor returns.
    return prior.instance==live.instance&&prior.generation&&prior.generation==live.generation;
}
// A dodge can leave the physical player free. Read the attacker's own named move and target.
inline WindupRead CompareWindup(const Action& prior,const Action& live,const melee_query::Reading& npc,Id attacker,Id defender){
    if(!prior.instance||!live.instance||!RunnerStrikeFor(prior.name)||live.name!=prior.name)return WindupRead::Other;
    if(!npc.valid||!npc.move)return WindupRead::Waiting;
    if(npc.move!=live.name)return WindupRead::Other;
    if(!attacker||!defender||attacker==defender)return WindupRead::WrongTarget;
    if((npc.attacker&&npc.attacker!=attacker)||(npc.defender&&npc.defender!=defender))return WindupRead::WrongTarget;
    if(!npc.attacker||!npc.defender)return WindupRead::Waiting;
    if(!live.lineage.Valid())return WindupRead::Waiting;
    if(prior.lineage.Valid()&&live.lineage!=prior.lineage&&!Follows(live.lineage,prior.lineage))return WindupRead::OtherSequence;
    return WindupRead::Following;
}
template<class ReadRoles>
WindupRead ObserverWindup(const Action& prior,const Action& live,const melee_query::Reading& npc,
                          Id attacker,Id defender,ReadRoles matchesRoles,bool& usedRoles){
    usedRoles=false;
    const auto script=CompareWindup(prior,live,npc,attacker,defender);
    if(script!=WindupRead::Waiting||!npc.valid||!attacker||!defender||attacker==defender||
       !live.generation||!SameHostWindup(prior,live)||!matchesRoles())return script;
    // The runner can still hold the selected target while its script exposes no participants.
    usedRoles=true;
    return WindupRead::Following;
}
inline const char* WindupDifference(const Action& prior,const Action& live){
    if(prior.instance!=live.instance)
        return prior.lineage==live.lineage?"windup instance changed":"windup instance and sequence changed";
    return "windup sequence changed";
}
inline bool NextRunnerStrike(const Action& prior,const Action& live){
    return prior.instance&&live.instance&&Follows(live.lineage,prior.lineage)&&RunnerWindupToStrike(prior.name,live.name);
}
struct Submission {
    Action action{};bool retryable{};Id acceptedAt{};bool waitingForOpeningActors{};
    bool unavailableBeforeSearch{};
};
enum class EndResult {Unrelated,AlreadyEnded,NewerKept,Ended,Refused,LaterEnded,Held,OpeningExpired};
template<class Cancel>
EndResult EndForPair(const melee_query::Reading& defender,Id attacker,Id victim,Cancel cancel){
    if(!attacker||!victim||attacker==victim||!defender.valid)return EndResult::Refused;
    if(defender.move){
        if(!defender.attacker)return EndResult::Refused;
        if(defender.attacker!=attacker||(defender.defender&&defender.defender!=victim))return EndResult::NewerKept;
    }
    return cancel()?EndResult::Ended:EndResult::Refused;
}
struct HostStalkerPredecessor {
    Id scope{},episode{},at{};
    Pair pair{};
    Action action{};
    Id root{};unsigned stage{};
    bool OwnsTell(Id version,const Pair& actors,Id name,const Action& live,Id now)const{
        return version&&scope==version&&episode&&now>=at&&now-at<=2000&&actors==pair&&
            action.instance&&action.generation&&action.generation==live.generation&&action.Matches(live)&&
            stalker_swings::ComboTell(name)&&stalker_swings::Matches(root,stage+1,action.name,name);
    }
};
struct HostRoot {
    Id scope{},episode{},attemptSerial{},requestedName{},stagePrevious{};
    Pair pair{};
    Action action{};
    bool closed{},retryable{};
    std::uint32_t stage{},attemptStage{};
    Id startedAt{};
    Move pendingEnd{};
    Action pendingAction{};
    Id openingSeenAt{},physicalWaitSerial{};
    bool waitingForOpeningActors{};
    bool grabAttachmentRecorded{};
    StandingStageContinuity standingStage{};
    Move signedStage{};
    // signedStage may only be a received opening. Capture any verified stock
    // move, including ordinary solo windups outside the timed runner catalogue.
    SoloEdge verifiedStage{};
    bool originalSwingEnded{};
    Id loggedStalkerFirstStrike{};
    Id stalkerReceiptEpisode{};unsigned stalkerReceiptStage{};
    // The player and infected channels number their events independently. Retain
    // the native flinch we actually started against this specific stalker tell.
    Action copiedStalkerFlinch{};
    Id copiedDuringEpisode{},copiedDuringTell{},copiedAt{};
    bool RememberCopiedFlinch(Id version,const Move& player,const Pair& hit,const Action& played,Id now){
        if(!now||!version||scope!=version||!episode||closed||pendingEnd.episode||signedStage.ended||
           !r97_melee::StalkerStage(signedStage)||!stalker_swings::ComboTell(signedStage.name)||
           action.name!=signedStage.name||!action.instance||player.ended||player.npcAttacks||
           !player.episode||!player.serial||!r97_melee::RecordedInfectedReaction(player.name)||
           played.name!=player.name||!played.instance||!played.generation||
           player.hostId!=pair.enemy.id||player.guestId!=pair.peer||player.spawner!=pair.enemy.spawner||
           player.ordinal!=pair.enemy.occurrence||hit.enemy!=pair.enemy||hit.peer!=pair.peer||
           hit.attacker!=pair.defender||hit.defender!=pair.attacker||
           hit.attackerBody!=pair.defenderBody||hit.defenderBody!=pair.attackerBody)return false;
        copiedStalkerFlinch=played;copiedDuringEpisode=episode;copiedDuringTell=signedStage.serial;copiedAt=now;
        return true;
    }
    bool PendingStalkerPhase(Id version,const Pair& actors,const Move& m)const{
        return version&&version==scope&&episode==m.episode&&episode&&!closed&&!pendingEnd.episode&&
            !m.ended&&r97_melee::StalkerStage(m)&&r97_melee::ValidVictimPhase(m)&&pair==actors&&
            m.hostId==actors.enemy.id&&m.guestId==actors.peer&&m.spawner==actors.enemy.spawner&&m.ordinal==actors.enemy.occurrence&&
            action.instance&&m.phase.index&&m.phase.index==stage+1&&m.phase.previous==action.name&&
            signedStage.name==action.name&&!signedStage.ended&&signedStage.phase.index==stage&&
            m.serial>signedStage.serial&&r97_melee::SameVictimEpisode(signedStage,m);
    }
    template<class Free,class Release>
    bool YieldCopiedFlinch(Id version,const Pair& actors,const Move& swing,const Action& live,Id now,Free free,Release release){
        if(!copiedStalkerFlinch.Matches(live)||!live.generation||live.generation!=copiedStalkerFlinch.generation||
           !PendingStalkerPhase(version,actors,swing)||copiedDuringEpisode!=episode||
           copiedDuringTell!=signedStage.serial||!stalker_swings::ComboTell(signedStage.name)||
           stalker_swings::ComboSwing(signedStage.name)!=swing.name||!CanStartHostSwingFromIdle(swing)||
           now<copiedAt||now-copiedAt>1500||!free())return false;
        copiedStalkerFlinch={};
        return release(live);
    }
    // A native continuation may already be running, or the engine may have filled
    // the predecessor's sequence since it returned from its original constructor.
    bool ObserveStalkerPhase(Id version,const Pair& actors,const Move& m,const Action& live,bool sameRoles){
        if(!sameRoles||!PendingStalkerPhase(version,actors,m)||!live.instance||!live.generation||!live.lineage.Valid())return false;
        if(live.name==m.name&&Follows(live.lineage,action.lineage)){
            verifiedStage=SoloEdge::Read(m);action=live;signedStage=m;stage=attemptStage=m.phase.index;stagePrevious=m.phase.previous;
            attemptSerial=m.serial;retryable=false;return true;
        }
        if(live.name==action.name&&((live.instance==action.instance&&live.generation==action.generation&&action.Matches(live))||
           (action.lineage.Valid()&&live.lineage==action.lineage)))action=live;
        return false;
    }
    bool FirstStalkerReceipt(Id version,const Pair& actors,const Move& move){
        if(!version||scope!=version||!episode||episode!=move.episode||loggedStalkerFirstStrike==episode||
           closed||move.ended||pair!=actors||move.phase.index!=1||!r97_melee::StalkerStage(move)||
           !r97_melee::SameVictimEpisode(signedStage,move))return false;
        loggedStalkerFirstStrike=episode;return true;
    }
    bool ReceivedFirstStrike(Id version,const Pair& actors,const Move& move)const{
        return version&&scope==version&&!closed&&!pendingEnd.episode&&!stage&&episode&&episode==move.episode&&
               pair==actors&&FirstRunnerStrike(move)&&r97_melee::SameVictimEpisode(signedStage,move)&&
               !signedStage.ended&&signedStage.phase==r97_melee::AttackPhase{}&&signedStage.name==move.phase.previous&&
               requestedName==move.phase.root&&move.serial>signedStage.serial&&
               (!action.instance||action.name==signedStage.name)&&actors.enemy.id==move.hostId&&
               actors.peer==move.guestId&&actors.enemy.spawner==move.spawner&&actors.enemy.occurrence==move.ordinal;
    }
    template<class Inspect>
    bool AgreeWithPlayingSwing(Id version,const Move& move,const Pair& actors,Inspect inspect){
        if(version!=scope||!episode||closed||pendingEnd.episode||stage||move.episode!=episode||move.ended||
           !move.npcAttacks||move.partnerTarget||move.witnessedPair||!r97_melee::ValidVictimPhase(move)||
           move.hostId!=actors.enemy.id||move.guestId!=actors.peer||move.spawner!=actors.enemy.spawner||move.ordinal!=actors.enemy.occurrence||
           move.phase.index!=1||move.phase.root!=requestedName||move.phase.previous!=action.name||
           !action.instance||!RunnerWindupToStrike(action.name,move.name)||pair!=actors)return false;
        const auto live=inspect(action);
        if(!live||live->name!=move.name||!NextRunnerStrike(action,*live))return false;
        action=*live;stage=attemptStage=move.phase.index;stagePrevious=move.phase.previous;
        attemptSerial=move.serial;retryable=false;signedStage=move;verifiedStage=SoloEdge::Read(move);
        return true;
    }
    // A signed phase can arrive while its predecessor is still playing or after it ended.
    template<class Start>
    bool StartHostPhase(Id version,const Move& move,const Pair& actors,const Action& current,Start start){
        const bool continuing=current.instance!=0;
        if(continuing&&(!FirstRunnerStrike(move)||!SameHostWindup(action,current)))return false;
        const bool missedOpening=!action.instance;
        if(missedOpening&&(continuing||!ReceivedFirstStrike(version,actors,move)||move.serial<=attemptSerial))return false;
        if(!version||version!=scope||!episode||closed||pendingEnd.episode||
           pair!=actors||actors.enemy.id!=move.hostId||actors.peer!=move.guestId||
           actors.enemy.spawner!=move.spawner||actors.enemy.occurrence!=move.ordinal||
           move.ended||!CanStartHostSwingFromIdle(move)||!r97_melee::ValidVictimPhase(move)||
           !r97_melee::SameVictimEpisode(signedStage,move)||episode!=move.episode||
           signedStage.phase.index!=stage||(!missedOpening&&signedStage.name!=action.name)||signedStage.ended||
           requestedName!=r97_melee::RootName(move)||move.serial<=signedStage.serial||
           stage==UINT32_MAX||move.phase.index!=stage+1||move.phase.previous!=signedStage.name||
           (attemptStage==move.phase.index&&(!retryable||move.serial<=attemptSerial)))return false;
        const auto previous=action;
        const auto priorAttempt=attemptStage;
        const auto priorSerial=attemptSerial;
        const bool wasRetryable=retryable;
        attemptStage=move.phase.index;attemptSerial=move.serial;retryable=false;
        const Submission result=start();
        // Stock may yield. Commit the result only to the same, still-open phase.
        if(scope!=version||episode!=move.episode||closed||pendingEnd.episode||pair!=actors||action!=previous||
           attemptStage!=move.phase.index||attemptSerial!=move.serial||stage+1!=move.phase.index)return true;
        if(continuing&&!result.action.instance&&result.retryable){
            // Search never entered stock. The same signed strike can still start from idle.
            attemptStage=priorAttempt;attemptSerial=priorSerial;retryable=wasRetryable;
            return true;
        }
        retryable=!result.action.instance&&result.retryable;
        if(result.action.instance&&result.action.name==move.name&&(!continuing||Follows(result.action.lineage,current.lineage))){
            verifiedStage=SoloEdge::Read(move);action=result.action;signedStage=move;stage=move.phase.index;stagePrevious=move.phase.previous;
            originalSwingEnded=!continuing;
        }
        return true;
    }
    template<class Start>
    bool StartIdleHostPhase(Id version,const Move& move,const Pair& actors,const std::optional<Action>& current,Start start){
        return current&&!current->instance&&StartHostPhase(version,move,actors,*current,start);
    }
    bool OpeningRetryExpired(Id now)const{
        return waitingForOpeningActors&&(now<openingSeenAt||now-openingSeenAt>500);
    }
    bool TakeDue(Id version,Id now,Move& due){
        if(!pendingEnd.episode)return false;
        if(version!=scope){pendingEnd={};pendingAction={};return false;}
        const auto elapsed=standalone::LocalObservationAge(now,startedAt);
        if(elapsed<pendingEnd.playedMs)return false;
        if(elapsed-pendingEnd.playedMs>500){
            if(r97_melee::TimedRunnerSwing(pendingEnd))closed=true;
            pendingEnd={};pendingAction={};return false;
        }
        due=pendingEnd;return true;
    }
    // Remember a terminal message even when its opening expired on the way here.
    template<class Start,class Current,class Cancel>
    EndResult Apply(Id version,const Move& move,const Pair& actors,Start start,Current current,Cancel cancel,const Action& witnessedLater={},Id now=0,bool reconsiderPhysical=false){
        if(!version||!move.episode||!r97_melee::ValidVictimPhase(move))return EndResult::Unrelated;
        if(scope!=version)*this={version};
        if(move.episode<episode)return EndResult::Unrelated;
        const bool opening=move.episode>episode;
        if(opening){
            if(move.phase.index&&!move.ended)return EndResult::Unrelated;
            verifiedStage={};episode=move.episode;requestedName=r97_melee::RootName(move);pair=actors;action={};
            copiedStalkerFlinch={};
            closed=move.ended;retryable=false;stage=attemptStage=0;attemptSerial=stagePrevious=startedAt=0;pendingEnd={};pendingAction={};
            openingSeenAt=now;waitingForOpeningActors=false;grabAttachmentRecorded=false;standingStage={};originalSwingEnded=false;
            signedStage=(r97_melee::CanContinueStandingStage(move.name)||RunnerStrikeFor(move.name)||r97_melee::StalkerStage(move))&&!move.ended?move:Move{};
        }
        if(closed||r97_melee::RootName(move)!=requestedName||move.phase.index<stage||
           (move.phase.index==stage&&stagePrevious!=move.phase.previous)||!SameParticipants(pair,actors))return EndResult::Unrelated;
        if(pendingEnd.episode&&(!move.ended||!r97_melee::SameSignedMove(move,pendingEnd)||move.playedMs!=pendingEnd.playedMs))
            return EndResult::Unrelated;
        if(!move.ended){
            const bool advancing=move.phase.index>stage;
            if(advancing){
                if(!action.instance||stage==UINT32_MAX||move.phase.index!=stage+1||move.phase.previous!=action.name)return EndResult::Unrelated;
                const std::optional<Action> live=current();
                if(!live||!action.Matches(*live))return EndResult::Unrelated;
            }
            const bool firstAttempt=opening||(advancing&&attemptStage!=move.phase.index);
            const bool reconsider=reconsiderPhysical&&physicalWaitSerial==move.serial&&attemptSerial==move.serial&&
                attemptStage==move.phase.index&&!closed;
            if(firstAttempt||reconsider||(attemptStage==move.phase.index&&retryable&&move.serial>attemptSerial)){
                physicalWaitSerial=0;
                if(!move.phase.index&&OpeningRetryExpired(now)){
                    retryable=waitingForOpeningActors=false;
                    attemptSerial=move.serial;
                    return EndResult::OpeningExpired;
                }
                const auto previous=action;
                const Submission result=start();
                retryable=result.retryable&&!result.action.instance;attemptSerial=move.serial;attemptStage=move.phase.index;
                if(!retryable)waitingForOpeningActors=false;
                else if(result.waitingForOpeningActors)waitingForOpeningActors=true;
                if(result.action.instance&&result.action.name==move.name&&(!advancing||Follows(result.action.lineage,previous.lineage))){
                    verifiedStage=SoloEdge::Read(move);action=result.action;stage=move.phase.index;stagePrevious=move.phase.previous;
                    if(r97_melee::TimedRunnerSwing(move)||r97_melee::StalkerStage(move))signedStage=move;
                    if(!advancing&&(r97_melee::ClickerFrenzy(move.name)||r97_melee::TimedRunnerSwing(move)))
                        startedAt=result.acceptedAt?result.acceptedAt:now;
                }
            }
            return EndResult::Unrelated;
        }
        if(stage==move.phase.index&&action.instance&&move.name!=action.name)return EndResult::Unrelated;
        const auto heldAction=pendingAction;
        closed=true;pendingEnd={};pendingAction={};
        if(!action.instance)return EndResult::Unrelated;
        const std::optional<Action> observed=current();
        if(!observed)return EndResult::Refused;
        if(!observed->instance)return EndResult::AlreadyEnded;
        // The original NPC action was already over when this PC started a later phase afresh.
        if(originalSwingEnded)return EndResult::NewerKept;
        if(heldAction.instance&&!heldAction.Matches(*observed))return EndResult::NewerKept;
        const bool lastSigned=action.Matches(*observed);
        const Action& candidate=lastSigned?action:(heldAction.instance?heldAction:witnessedLater);
        if(!lastSigned){
            const auto& last=action.lineage;
            const auto& later=candidate.lineage;
            if(!candidate.Matches(*observed)||!last.Valid()||!later.Valid()||later.id!=last.id||
               later.context!=last.context||later.step<=last.step)return EndResult::NewerKept;
        }
        if(move.playedMs&&(r97_melee::ClickerFrenzy(move.name)||r97_melee::TimedRunnerSwing(move))){
            if(!startedAt||!now)return EndResult::Refused;
            if(standalone::LocalObservationAge(now,startedAt)<move.playedMs){
                closed=false;pendingEnd=move;pendingAction=candidate;return EndResult::Held;
            }
        }
        const auto result=cancel(candidate);
        return !lastSigned&&result==EndResult::Ended?EndResult::LaterEnded:result;
    }
};
// Keep the received first strike while the observer finishes the matching windup.
// A terminal record may trigger a last readback, but cannot supply a missing start.
struct PendingHostStrike {
    Move strike{};
    Pair actors{};
    Id scope{},firstSeen{},checkedAt{};
    bool triedWindup{},expired{},sawNamedStrike{};
    Id deferredWindupAt{};
    static bool InOpening(const HostRoot& mirror,Id version,const Pair& pair,const Move& move){
        return mirror.ReceivedFirstStrike(version,pair,move);
    }
    bool Observe(const HostRoot& mirror,Id version,const Pair& pair,const Move& move,Id seen){
        if(!seen||!InOpening(mirror,version,pair,move))return false;
        if(scope==version&&actors==pair&&r97_melee::SameSignedMove(strike,move)){
            if(move.serial>strike.serial)strike=move;
            return false;
        }
        *this={move,pair,version,seen,0};return true;
    }
    bool WatchPlayingStrike(const HostRoot& mirror,Id version,const Pair& pair,const Move& move,const Action& live){
        if(sawNamedStrike||expired||scope!=version||actors!=pair||!live.instance||live.name!=move.name||
           !r97_melee::SameSignedMove(strike,move)||!InOpening(mirror,version,pair,move))return false;
        sawNamedStrike=true;
        return true;
    }
    bool CanReplay()const{return !expired&&!sawNamedStrike;}
    std::optional<Move> Pending(const HostRoot& mirror,Id version,const Pair& pair,Id now,const Move* end=nullptr){
        if(!strike.episode)return {};
        if(scope!=version||actors!=pair||!InOpening(mirror,version,pair,strike)){
            *this={};return {};
        }
        if(now<firstSeen||now-firstSeen>500)expired=true;
        if(expired)return {};
        if(end&&(!end->ended||end->serial<=strike.serial||!r97_melee::SameSignedMove(strike,*end)))return {};
        if(checkedAt==now)return {};
        checkedAt=now;return strike;
    }
    template<class Verify,class Start>
    bool ContinueWindup(HostRoot& mirror,Id version,const Pair& pair,const Move& move,const Action& live,Verify verify,Start start){
        if(!CanReplay()||triedWindup||(deferredWindupAt&&checkedAt<=deferredWindupAt)||
           scope!=version||actors!=pair||!live.instance||live.name!=mirror.action.name||
           move!=strike||!InOpening(mirror,version,pair,move)||!verify(mirror.action,live))return false;
        // Stock can yield. Keep this reservation tied to the opening that made it.
        const Move submitted=move;
        const Pair participants=pair;
        const auto opening=mirror.action;
        const Id tick=checkedAt,receipt=firstSeen;
        return mirror.StartHostPhase(version,submitted,participants,live,[&]{
            triedWindup=true;
            const auto outcome=start(live);
            if(outcome.unavailableBeforeSearch&&outcome.retryable&&!outcome.action.instance&&
               tick&&!deferredWindupAt&&firstSeen==receipt&&scope==version&&actors==participants&&
               CanReplay()&&strike==submitted&&mirror.action==opening&&InOpening(mirror,version,participants,submitted)){
                deferredWindupAt=tick;
                triedWindup=false;
            }
            return outcome;
        });
    }
};
inline const char* StrikeReceiptState(const Move& strike,const Action& opening,const std::optional<Action>& current){
    if(!current)return "local action unreadable";
    if(!opening.instance)return current->instance?"opening unplayed, runner busy":"opening unplayed, runner idle";
    if(!current->instance)return "runner idle";
    if(current->name==opening.name)return *current==opening?"same windup action":"another instance or step of the windup";
    return current->name==strike.name?"strike name visible":"different native move";
}
struct GuestWindow {
    nr_enemy::Key key{};
    Id peer{},scope{},through{},move{};
    void Open(const nr_enemy::View& view,Id version,Id now,Id duration,Id name=0){
        key=view.key;peer=view.peerId;scope=version;through=now+duration;move=name;
    }
    bool OpenFor(const nr_enemy::View& view,Id version,Id now)const{
        return scope==version&&through&&now<=through&&key==view.key&&peer==view.peerId;
    }
};
struct GuestTarget {
    GuestWindow local{},host{};Id proofRevision{};
    guest_combat::Actor npc{},guest{},partner{};
    void Observe(const nr_enemy::View& view,Id version,Id now,const guest_combat::Actor& enemy,
                 const std::array<guest_combat::Actor,2>& players,bool localSelected,Id ownerExpires,Id revision){
        *this={};npc=enemy;guest=players[0];partner=players[1];
        if(localSelected)local.Open(view,version,now,250);
        if(revision&&ownerExpires>now){host.Open(view,version,now,ownerExpires-now-1);proofRevision=revision;}
    }
    bool Recent(const nr_enemy::View& view,Id version,Id now,Id currentRevision)const{
        return local.OpenFor(view,version,now)||(proofRevision&&proofRevision==currentRevision&&host.OpenFor(view,version,now));
    }
};
inline bool WantsLocal(const nr_enemy::View& view,Id fightingEnemy,bool runner,bool offered,bool selectedGuest=false){
    return offered||selectedGuest||(fightingEnemy&&view.key.id==fightingEnemy&&runner);
}
template<class ReadTarget>
bool OfferedMoveTargetsGuest(bool offered,Id move,Id guest,ReadTarget readTarget){
    Id target{};
    return offered&&guest&&(r97_melee::RunnerTaunt(move)||r97_melee::ClickerFrenzy(move))&&readTarget(target)&&target==guest;
}
// A clicker can select a stock attack in reach while the ordinary writer keeps presenting it.
inline bool ClickerSelection(bool inReach,bool addressedOffer,bool namedTarget,bool committed){
    return committed||(inReach&&(addressedOffer||namedTarget));
}
inline bool CanYield(const nr_enemy::Link& link,const nr_enemy::View& v,bool practice,Id now,bool inReach,bool interested){
    return !practice&&!link.host&&link.Fresh(now)&&v.key&&v.key.run==link.run&&v.key.encounter==link.encounter&&
        v.alive&&v.peerAlive&&v.paired&&!v.friendly&&v.peerId&&inReach&&interested;
}
inline constexpr std::size_t Slots=128;
inline std::array<GuestTarget,Slots> targets{};
inline std::array<GuestWindow,Slots> offers{}; // accessed on the serialized encounter script callback
inline std::atomic<Id> proposals{},declinedHost{},nativeStarts{},refusedStarts{},ownerStarts{},ownerEnds{},aborted{},newerKept{},guestYields{};
struct StageChecks {
    const char *a{}, *b{}, *c{};
    void Common(const char* reason){a=b=reason;}
    StageChecks WithFallback(const char* reason)const{
        return {a?a:reason,b?b:reason,c?c:reason};
    }
};
struct GuardedStartEvidence {
    Id scriptResult{},partnerMove{},enemyMove{};
    unsigned partnerGeneration{},enemyGeneration{};
    bool scriptFault{},constructorCalled{},constructorReturned{},partnerRead{},enemyRead{},retry{};
};
struct SwingPositions {
    Id begin{}, end{};
    unsigned seat{};
    std::array<float,3> enemy{}, player{};
    std::optional<infected_melee_frame::Frame> startFrame{};
    bool usedInCopy{};
    std::optional<runner_guest_position::AtSwing> hostRunner{};
    std::optional<infected_melee_frame::WindupFrames> windupFrames{};
    bool usedWindupFrames{};
    std::optional<infected_melee_frame::ContactFrames> contactFrames{};
    bool usedContactFrames{};
    const char* dodgeInputEvidence{};
    Id otherDodgeTarget{};
    std::optional<melee_query::FightReadings> occupancy{};
    StageChecks stageChecks{};
    std::optional<GuardedStartEvidence> guardedStart{};
    Id priorEpisode{},priorTarget{};unsigned priorGeneration{};
    struct StrikeReach {
        float limit{};
        std::optional<double> distance{};
        const char* source{};
        const char* cancel{};
        std::optional<bool> queued{};
        const char* predecessor{};
    };
    std::optional<StrikeReach> strikeReach{};
};

inline SwingPositions::StrikeReach MeasureStrikeReach(const SwingPositions& bodies,std::optional<float> stockLimit){
    const bool authored=stockLimit&&std::isfinite(*stockLimit)&&*stockLimit>0.f;
    SwingPositions::StrikeReach reach{authored?(std::min)(*stockLimit,3.f):3.f,{},
        !authored?"3 m fallback":*stockLimit>3.f?"3 m maximum":"stock move"};
    if(bodies.begin){
        double squared{};
        for(unsigned i=0;i<3;++i){
            const double delta=static_cast<double>(bodies.enemy[i])-bodies.player[i];
            squared+=delta*delta;
        }
        if(std::isfinite(squared))reach.distance=std::sqrt(squared);
    }
    return reach;
}
inline bool OutsideStrikeReach(const SwingPositions::StrikeReach& reach){
    return reach.distance&&*reach.distance>reach.limit;
}

template<class BoundActors, class ReadPosition, class Clock>
SwingPositions MeasureBodies(const nr_enemy::Link& link,unsigned seat,std::uintptr_t enemy,std::uintptr_t player,
                            BoundActors bound,ReadPosition read,Clock clock){
    SwingPositions sample{};
    sample.begin=clock();
    sample.seat=seat;
    if(!sample.begin||!link.Fresh(sample.begin)||!bound()||
       !read(enemy,sample.enemy)||!read(player,sample.player)||!bound())return {};
    sample.end=clock();
    if(sample.end<sample.begin||!link.Fresh(sample.end))return {};
    for(unsigned i=0;i<3;++i)
        if(!std::isfinite(sample.enemy[i])||!std::isfinite(sample.player[i]))return {};
    return sample;
}

template<class BoundActors, class ReadPosition, class Clock>
SwingPositions MeasureSwingBodies(const Move& move, const Pair& pair, const nr_enemy::Link& link, unsigned seat,
                                 BoundActors bound, ReadPosition read, Clock clock) {
    const bool opening = move.phase==r97_melee::AttackPhase{};
    const bool runner = infected_archetype::Runner(move.spawner) &&
                        ((opening && RunnerStrikeFor(move.name)) || FirstRunnerStrike(move));
    const bool stalker = opening && infected_archetype::Stalker(move.spawner) && stalker_swings::FirstStrike(move.name);
    if (seat>1 || !move.npcAttacks || move.partnerTarget || move.ended || !move.episode ||
        (!runner && !stalker) ||
        !pair.enemy || !pair.peer ||
        !pair.attackerBody || !pair.defenderBody || pair.attackerBody==pair.defenderBody ||
        !pair.defender.id || pair.defender.id==pair.attacker.id || pair.attacker.id!=pair.enemy.id ||
        pair.enemy.run!=link.run || pair.enemy.encounter!=link.encounter ||
        pair.enemy.spawner!=move.spawner || pair.enemy.occurrence!=move.ordinal ||
        pair.enemy.id!=(link.host?move.hostId:move.guestId) || pair.peer!=(link.host?move.guestId:move.hostId))
        return {};
    return MeasureBodies(link,seat,pair.attackerBody,pair.defenderBody,bound,read,clock);
}

template<class BoundActors, class ReadPosition, class Clock>
SwingPositions MeasureSwing(const Move& move, const Pair& pair, const nr_enemy::Link& link, unsigned seat,
                           const Action& accepted, BoundActors bound, ReadPosition read, Clock clock) {
    if(!accepted.instance || accepted.name!=move.name)return {};
    return MeasureSwingBodies(move,pair,link,seat,bound,read,clock);
}

struct Entry {Id serial{},episode{},hostId{},guestId{},move{};const char* event{};r97_melee::AttackPhase phase{};Id hostBoot{},guestBoot{},spawner{};std::uint32_t run{},encounter{};unsigned ordinal{};bool host{};std::uint32_t playedMs{};Id copyMs{};const char* reason{};Id localMove{},tick{},reaction{};SwingPositions positions{};Id precedingSwing{};std::optional<Id> releaseDelayMs{};const char* targetDetail{};std::optional<bool> contactQueued{};melee_query::Reading infectedAtRefusal{};Id wireSerial{};};
enum class HistoryKind {All,Standing,Ordinary};
class History {
    std::mutex lock_;
    std::array<Entry,64> entries_{};
    std::array<Entry,32> grabs_{};
    std::array<Entry,256> ordinary_{};
    Id next_{},grabCount_{},ordinaryCount_{};
    bool playerMelee_{};
public:
    explicit History(bool playerMelee=false):playerMelee_(playerMelee){}
    void Note(const Move& m,const char* event,const nr_enemy::Link& link,Id copyMs=0,const char* reason=nullptr,Id localMove=0,
              const SwingPositions& positions={},std::optional<Id> releaseDelayMs={},const char* targetDetail=nullptr,
              std::optional<bool> contactQueued={},melee_query::Reading infectedAtRefusal={}){
        std::lock_guard guard(lock_);const auto serial=++next_;
        // The dedicated player-melee journal uses its larger existing ring for
        // both directions. A long sequence otherwise loses its opening evidence.
        auto recent=playerMelee_?std::span<Entry>(ordinary_):std::span<Entry>(entries_);
        auto& entry=recent[(serial-1)%recent.size()];
        entry={serial,m.episode,m.hostId,m.guestId,m.name,event,m.phase,
            link.hostBoot,link.joinBoot,m.spawner,link.run,link.encounter,m.ordinal,link.host,m.playedMs,copyMs,reason,localMove,GetTickCount64(),m.runnerReaction,positions,m.precedingSwing,releaseDelayMs,targetDetail,contactQueued,infectedAtRefusal,m.serial};
        if(playerMelee_)return;
        if(r97_melee::StandingGrab(m.name))grabs_[grabCount_++%grabs_.size()]=entry;
        else if(m.npcAttacks&&!m.partnerTarget&&(r97_melee::OrdinaryNpcAttack(m.name)||r97_melee::TimedRunnerSwing(m)||r97_melee::StalkerStage(m)||r97_melee::ClickerFrenzy(m.name)))
            ordinary_[ordinaryCount_++%ordinary_.size()]=entry;
    }
    std::string Json(HistoryKind kind=HistoryKind::All){
        std::vector<Entry> snapshot;
        {
            std::lock_guard guard(lock_);
            auto rows=playerMelee_?std::span<const Entry>(ordinary_):std::span<const Entry>(entries_);
            Id count=next_;
            if(kind==HistoryKind::Standing){rows=grabs_;count=grabCount_;}
            if(kind==HistoryKind::Ordinary){rows=ordinary_;count=ordinaryCount_;}
            const Id size=(std::min)(count,static_cast<Id>(rows.size()));
            snapshot.reserve(static_cast<std::size_t>(size));
            for(Id i=count-size;i<count;++i)snapshot.push_back(rows[i%rows.size()]);
        }
        std::string json="[";
        for(const auto& e:snapshot){
            if(json.size()>1)json+=",";
            json+="{\"serial\":"+std::to_string(e.serial)+",\"tick\":"+std::to_string(e.tick)+",\"episode\":"+std::to_string(e.episode)+
                ",\"hostBoot\":"+std::to_string(e.hostBoot)+",\"guestBoot\":"+std::to_string(e.guestBoot)+
                ",\"run\":"+std::to_string(e.run)+",\"encounter\":"+std::to_string(e.encounter)+
                ",\"spawner\":"+std::to_string(e.spawner)+",\"occurrence\":"+std::to_string(e.ordinal)+",\"host\":"+(e.host?"true":"false")+
                ",\"hostId\":"+std::to_string(e.hostId)+",\"guestId\":"+std::to_string(e.guestId)+
                ",\"ownerPlayedMs\":"+std::to_string(e.playedMs)+",\"copyPlayedMs\":"+std::to_string(e.copyMs)+
                ",\"move\":\""+std::to_string(e.move)+"\",\"phase\":"+std::to_string(e.phase.index)+
                ",\"rootMove\":\""+std::to_string(e.phase.index?e.phase.root:e.move)+"\",\"previousMove\":\""+std::to_string(e.phase.previous)+
                "\",\"event\":\""+e.event+"\"";
            if(e.wireSerial)json+=",\"wireSerial\":"+std::to_string(e.wireSerial);
            if(e.reason)json+=",\"reason\":\""+std::string(e.reason)+"\"";
            if(e.positions.strikeReach){
                const auto& reach=*e.positions.strikeReach;
                json+=",\"strikeReach\":{\"metres\":"+std::to_string(reach.limit)+",\"source\":\""+reach.source+
                    "\",\"distanceMetres\":"+(reach.distance?std::to_string(*reach.distance):"null");
                if(reach.predecessor)json+=",\"predecessor\":\""+std::string(reach.predecessor)+"\"";
                if(reach.cancel)json+=",\"nativeCancel\":\""+std::string(reach.cancel)+"\"";
                if(reach.queued)json+=std::string(",\"signedEndQueued\":")+(*reach.queued?"true":"false");
                json+="}";
            }
            if(e.targetDetail)json+=",\"targetEvidence\":\""+std::string(e.targetDetail)+"\"";
            if(e.targetDetail&&e.infectedAtRefusal.valid){
                const auto& reading=e.infectedAtRefusal;
                json+=",\"infectedScriptAtRefusal\":{\"move\":\""+std::to_string(reading.move)+"\",\"attacker\":\""+
                    std::to_string(reading.attacker)+"\",\"defender\":\""+std::to_string(reading.defender)+"\"}";
            }
            if(e.positions.priorEpisode)
                json+=",\"priorSignedRelease\":{\"episode\":"+std::to_string(e.positions.priorEpisode)+",\"target\":\""+
                      std::to_string(e.positions.priorTarget)+"\",\"generation\":"+std::to_string(e.positions.priorGeneration)+"}";
            if(e.positions.guardedStart){
                const auto& sample=*e.positions.guardedStart;
                const auto flag=[](bool v){return v?"true":"false";};
                json+=",\"guardedStart\":{\"scriptResult\":\""+std::to_string(sample.scriptResult)+"\",\"scriptFault\":"+flag(sample.scriptFault)+
                    ",\"constructorCalled\":"+flag(sample.constructorCalled)+",\"constructorReturnedAction\":"+flag(sample.constructorReturned)+
                    ",\"retry\":"+flag(sample.retry)+",\"partnerRead\":"+flag(sample.partnerRead)+",\"partnerMove\":\""+std::to_string(sample.partnerMove)+
                    "\",\"partnerGeneration\":"+std::to_string(sample.partnerGeneration)+",\"infectedRead\":"+flag(sample.enemyRead)+
                    ",\"infectedMove\":\""+std::to_string(sample.enemyMove)+"\",\"infectedGeneration\":"+std::to_string(sample.enemyGeneration)+"}";
            }
            const auto& cases=e.positions.stageChecks;
            if(cases.a&&cases.b&&cases.c)
                json+=",\"stageChecks\":{\"A\":\""+std::string(cases.a)+"\",\"B\":\""+cases.b+"\",\"C\":\""+cases.c+"\"}";
            if(e.positions.occupancy){
                const auto& r=*e.positions.occupancy;
                const auto reading=[](const melee_query::Reading& a){
                    return std::string("{\"valid\":")+(a.valid?"true":"false")+",\"move\":\""+std::to_string(a.move)+
                        "\",\"attacker\":\""+std::to_string(a.attacker)+"\",\"defender\":\""+std::to_string(a.defender)+"\"}";
                };
                json+=",\"fightOccupancy\":{\"physicalId\":\""+std::to_string(r.physical)+"\",\"partnerId\":\""+
                    std::to_string(r.partner)+"\",\"infectedId\":\""+std::to_string(r.infected)+"\",\"physical\":"+reading(r.local)+
                    ",\"partner\":"+reading(r.copy)+",\"infected\":"+reading(r.enemy)+"}";
            }
            if(e.positions.dodgeInputEvidence)json+=",\"dodgeInputEvidence\":\""+std::string(e.positions.dodgeInputEvidence)+"\"";
            if(e.positions.otherDodgeTarget)json+=",\"dodgeSelectedOtherLocalId\":"+std::to_string(e.positions.otherDodgeTarget);
            if(e.contactQueued)json+=*e.contactQueued?",\"contactQueued\":true":",\"contactQueued\":false";
            if(e.releaseDelayMs)json+=",\"ownerReleaseDelayMs\":"+std::to_string(*e.releaseDelayMs);
            if(e.precedingSwing)json+=",\"precedingSwing\":"+std::to_string(e.precedingSwing);
            if(e.localMove)json+=",\"localMove\":\""+std::to_string(e.localMove)+"\"";
            if(e.reaction)json+=",\"runnerReaction\":\""+std::to_string(e.reaction)+"\"";
            if(infected_archetype::Runner(e.spawner)&&e.phase.index==1&&e.phase.root==e.phase.previous&&
               runner_swing::RunnerStrikeFor(e.phase.root)==e.move&&e.positions.contactFrames)
                json+=",\"runnerStrikeInputs\":true";
            if(const auto& frames=e.positions.contactFrames){
                const auto pose=[](const nr_enemy::Pose& p){
                    std::string result="[";
                    for(float x:p.position)result+=std::to_string(x)+",";
                    for(unsigned j=0;j<4;++j){if(j)result+=",";result+=std::to_string(p.rotation[j]);}
                    return result+"]";
                };
                json+=",\"infectedContactFrames\":{\"primary\":"+pose(frames->primary)+",\"secondary\":"+pose(frames->secondary)+
                      ",\"usedInCopy\":"+(e.positions.usedContactFrames?"true}":"false}");
            }
            if(const auto& frames=e.positions.windupFrames){
                const auto pose=[](const infected_melee_frame::Frame& f){
                    return "["+std::to_string(f.position[0])+","+std::to_string(f.position[1])+","+
                        std::to_string(f.position[2])+","+std::to_string(f.yaw)+"]";
                };
                json+=",\"knifeWindupFrames\":{\"primary\":"+pose(frames->first)+",\"secondary\":"+pose(frames->second)+
                      ",\"usedInCopy\":"+(e.positions.usedWindupFrames?"true}":"false}");
            }
            if(const auto& f=e.positions.startFrame){
                json+=",\"infectedStartFrame\":{\"position\":["+std::to_string(f->position[0])+","+std::to_string(f->position[1])+","+
                      std::to_string(f->position[2])+"],\"yaw\":"+std::to_string(f->yaw)+",\"usedInCopy\":"+(e.positions.usedInCopy?"true}":"false}");
            }
            if(e.positions.begin){
                const auto xyz=[](const std::array<float,3>& p){
                    return "["+std::to_string(p[0])+","+std::to_string(p[1])+","+std::to_string(p[2])+"]";
                };
                const auto& p=e.positions;
                json+=playerMelee_?",\"meleeBodyPositions\":{":",\"swingBodyPositions\":{";
                json+="\"begin\":"+std::to_string(p.begin)+",\"end\":"+std::to_string(p.end)+
                      ",\"seat\":"+std::to_string(p.seat)+",\"enemy\":"+xyz(p.enemy)+",\"player\":"+xyz(p.player)+"}";
                if(const auto& sample=p.hostRunner){
                    json+=playerMelee_?",\"guestRunnerAtPlayerMelee\":{":",\"guestRunnerAtSwing\":{";
                    json+="\"hostPosition\":"+xyz(sample->host)+",\"hostSequence\":"+
                          std::to_string(sample->sequence)+",\"ageMs\":"+std::to_string(sample->age);
                    if(const auto& n=sample->navigation){
                        json+=",\"recentGuestNavigation\":{\"at\":"+std::to_string(n->at)+
                              ",\"motionSequence\":"+std::to_string(n->sequence)+",\"action\":\""+
                              (n->action==runner_guest_position::Action::Swing?"solo swing":"chase")+
                              "\",\"stock\":"+xyz(n->stock)+",\"wire\":"+xyz(n->host)+",\"output\":"+xyz(n->output)+"}";
                    }
                    if(sample->checked){
                        using Result=runner_guest_position::Outcome;
                        const auto outcome=sample->last.outcome;
                        json+=",\"guestAICheckMsAgo\":"+std::to_string(sample->checkAge)+
                              ",\"guestAIResult\":\""+runner_guest_position::Name(outcome)+"\"";
                        const auto& decision=sample->last;
                        if(decision.motionSequence)
                            json+=",\"checkedHostSequence\":"+std::to_string(decision.motionSequence)+
                                  ",\"frameToReadMs\":"+std::to_string(decision.frameToReadMs)+
                                  ",\"arrivalAfterFrameMs\":"+std::to_string(decision.arrivalAfterFrameMs);
                        if(outcome==Result::Following||outcome==Result::Corrected||outcome==Result::Outside||outcome==Result::Refused)
                            json+=",\"beforeM\":"+std::to_string(sample->last.before)+",\"afterM\":"+std::to_string(sample->last.after);
                    }
                    json+="}";
                }
            }
            json+="}";
        }
        return json+"]";
    }
    std::string Json(bool onlyGrabs){return Json(onlyGrabs?HistoryKind::Standing:HistoryKind::All);}
};
inline History history;
// Count bound opening descriptors since process start, separately from repeated AI target samples.
inline std::atomic<Id> localWindupRequests{},localWindupAccepts{},localWindupDeclines{},partnerWindupRequests{};
inline std::atomic<Id> hostOwnerStarts{},hostOwnerEnds{},guestCopyStarts{},guestCopyRefusals{},guestCopyEnds{},guestNewerKept{};
// R159 generic stage inputs: captured by the owner, and placed by this PC on its own copy of a stage.
inline std::atomic<Id> genericOpeningInputs{},genericPhaseInputs{},genericInputsPlaced{},genericInputsUnplaced{};
inline std::string Stats(){
    return std::string("{\"hostOffers\":")+std::to_string(proposals.load())+",\"competingHostStartsBlocked\":"+std::to_string(declinedHost.load())+
        ",\"observedGuestStarts\":"+std::to_string(ownerStarts.load())+",\"observedGuestEnds\":"+std::to_string(ownerEnds.load())+
        ",\"hostNativeStarts\":"+std::to_string(nativeStarts.load())+",\"hostNativeRefusals\":"+std::to_string(refusedStarts.load())+
        ",\"hostRootsCancelled\":"+std::to_string(aborted.load())+",\"newerMovesPreserved\":"+std::to_string(newerKept.load())+
        ",\"observedHostStarts\":"+std::to_string(hostOwnerStarts.load())+",\"observedHostEnds\":"+std::to_string(hostOwnerEnds.load())+
        ",\"guestNativeStarts\":"+std::to_string(guestCopyStarts.load())+",\"guestNativeRefusals\":"+std::to_string(guestCopyRefusals.load())+
        ",\"guestRootsCancelled\":"+std::to_string(guestCopyEnds.load())+",\"guestNewerMovesPreserved\":"+std::to_string(guestNewerKept.load())+
        ",\"guestAIHandoffs\":"+std::to_string(guestYields.load())+",\"standingGrabHistory\":"+history.Json(true)+
        ",\"runnerWindupRequests\":{\"physicalPlayer\":"+std::to_string(localWindupRequests.load())+
        ",\"stockAccepted\":"+std::to_string(localWindupAccepts.load())+",\"stockDeclined\":"+std::to_string(localWindupDeclines.load())+
        ",\"partnerReplica\":"+std::to_string(partnerWindupRequests.load())+"}"+
        ",\"stageInputs\":{\"ownerOpenings\":"+std::to_string(genericOpeningInputs.load())+
        ",\"ownerPhases\":"+std::to_string(genericPhaseInputs.load())+",\"placed\":"+std::to_string(genericInputsPlaced.load())+
        ",\"unplaced\":"+std::to_string(genericInputsUnplaced.load())+"}"+
        ",\"swingSearch\":"+swing_search::history.Json()+",\"ordinaryAttackHistory\":"+history.Json(HistoryKind::Ordinary)+",\"history\":"+history.Json()+"}";
}
}
