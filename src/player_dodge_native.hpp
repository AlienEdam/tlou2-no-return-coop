#pragma once
#include <memory>
#include "clicker_strike_search.hpp"
#include "finisher_draw_guard.hpp"
#include "paired_corpse_trace.hpp"
#include "grapple_rescue_selection.hpp"
#include "rescue_search_guard.hpp"
#include "melee_strike_guard.hpp"
#include "victim_roots_native.hpp"
#include "melee_arguments.hpp"
#include "player_dodge.hpp"
#include "lib/method6/enemy/melee_align.hpp"
#include "combat_history.hpp"
#include "terminal_tracks.hpp"
#include "bystander_attack_route.hpp"
#include "grab_entry.hpp"
#include "grab_record.hpp"
#include "wound_decisions.hpp"
#include "player_melee_participants.hpp"
#include "player_hit_feedback_native.hpp"
#include "tw_player_native.hpp"
#include "off_guard.hpp"
#include "infected_melee_draw.hpp"
#include "player_dodge_callback.hpp"

namespace standalone::player_dodge {
namespace mem=native_join::native;
namespace vr=victim_roots;
using vr::ReadCurrent;
inline vr::Commit original{};
enum class FinisherController {Playing, LeftAction, MissingActor};
struct FinisherClock {
    bool tracked{};
    Id missingActorAt{},leftActionAt{};
    // Confirm departure on successive samples and date the END from the first confirmed absence.
    std::optional<Id> ReleaseAt(FinisherController sample,Id started,Id now){
        if(!tracked||!started||now<started)return {};
        if(sample==FinisherController::MissingActor){
            if(!missingActorAt)missingActorAt=now;
            if(now<missingActorAt||now-missingActorAt<250)return {};
        }else missingActorAt=0;
        if(sample==FinisherController::Playing){
            leftActionAt=0;
            return now-started>=15000?std::optional{now}:std::nullopt;
        }
        if(!leftActionAt)leftActionAt=now;
        return now>=leftActionAt&&now-leftActionAt>=100?std::optional{leftActionAt}:std::nullopt;
    }
};
struct Owner {
    Id scope{},started{};Move move{};Pair pair{};Action root{},last{};
    bool finisherHeld{};Id unreadableSince{};FinisherClock finisherClock{};
    Id impactDeathAt{};
    bool coverAtDeath{};
    Id observedStageAt{};
};
inline std::mutex ownerLock;
inline Owner owner;
inline std::atomic<bool> observing{};
inline bool OwnsLosingStage(Id scope,const vr::Pair& pair,const stage_priority::Verdict& verdict){
    std::unique_lock lock(ownerLock,std::try_to_lock);
    return lock&&owner.scope==scope&&owner.move.episode==verdict.partnerEpisode&&
        (owner.move.serial==verdict.wire||(verdict.partnerGeneration&&owner.last.generation==verdict.partnerGeneration))&&
        owner.pair.defender==pair.attacker&&owner.pair.defenderBody==pair.attackerBody&&
        owner.pair.attackerBody==mem::Player(0)&&owner.last.instance;
}
inline Mirror mirror; // serialized encounter callback
struct ReturnedDodge {
    Action action{};
    Pair pair{};
    Id startedAt{};
    const char* firstRefusal{};
    bool usedContactFrames{};
};
// The owner's generation identifies a signed player track. Local allocation
// generations are independent, so bind that track to an exact local action.
struct HumanStageStart {
    bool played{},spent{},retry{},uncertain{};
    melee::Performer player{};
    Action local{},priorPlayer{},priorVictim{},priorObserved{};
    bool Blocked()const{return played||spent;}
    bool CanRetry()const{return retry&&!Blocked();}
    bool Earlier(const Action& a)const{
        return a.instance&&(a==priorPlayer||a==priorVictim||a==priorObserved);
    }
    void Uncertain(){
        uncertain=true;
        if(retry)spent=true;
    }
    template<class Track>
    void Observe(const Move& m,bool copy,const std::optional<Action>& current,Track track){
        if(played)return;
        if(!current){Uncertain();return;}
        const auto& a=*current;
        if(!a.instance||a.name!=m.name||Earlier(a))return;
        // A later proof can supply the first tracks during a relocation check.
        const auto& expected=m.performers?m.performers->player:player;
        if(!a.generation||!expected.generation||expected.role||expected.move!=m.name||
           (player.generation&&player!=expected)){
            Uncertain();return;
        }
        // A separate reaction may run across several player attacks. Only a
        // shared action can provide evidence of the player on the target alone.
        if(!copy&&m.performers&&m.performers->infected.generation!=expected.generation)return;
        if(local.instance&&a!=local)return;
        const auto live=track(a);
        if(!live.generation||live.generation!=a.generation||!live.clip){Uncertain();return;}
        if(live.role||live.move!=expected.move||live.clip!=expected.clip)return;
        player=expected;local=a;
        if(copy)played=true;
        else spent=true; // Never reissue a shared action after one-sided removal.
    }
};
inline melee::Performer HumanPlayerTrack(const Pair& p,const Action& a);
struct Replay {
    nr_enemy::Link link{};Id scope{};Move move{};Pair pair{};void* context{};
    Action previous{},result{};Id acceptedAt{};bool entered{},decided{};
    const Id* searchArgs{};player_melee_participants::Copies copied{};bool missingParticipants{},repairedParticipants{};
    void* selectedOpening{};const char* refusal{};bool restoredTarget{},existingEvasion{},existingFinisher{},confirmFlinchImpact{};
    bool usedInfectedFrame{},usedWindupFrames{},confirmedNativeImpact{},usedContactFrames{},confirmedNativeFinisher{};
    Action preceding{}; // Observer's own allocation for the signed free opening.
    ReturnedDodge returnedDodge{};
    bool confirmedReturnedDodge{},confirmedReleasedDodge{};
    Id otherDodgeTarget{};
    bool replacedDodgeTarget{};
    const char* dodgeReplacementRefusal{};
    bool recoveringBinding{};
    Id receivedAt{};
    Action rootPredecessor{};
    const char* flinchPlayback{};
    bool unified{};
    std::optional<infected_melee_frame::ContactFrames> preparedContact{};
    signed_stage::Branch submitBranch{};
    Action submitPlayer{},submitEnemy{};
    std::optional<signed_stage::Decision> changedAtSubmit{};
    bool stalledRoot{},retrying{},scriptCalled{},afterPartnerWait{};
    vr::GuardedStartEvidence startEvidence{};
    paired_body::Correction* placement{};
    bool opensPlacement{};
    bool confirmInPlace{},nativePlayerAttack{},humanTarget{};
    bool* nativeStartIssued{};
    HumanStageStart* humanStart{};
    std::optional<paired_body::Pose> rebasedInputs{};
    paired_body::Plan placementPlan{};
    bool soloReach{};
};
inline r21_enemy_evaluation::FiberValues<Replay> replay;
inline bool ExpectedNativePlayerAttack(const Replay* r,void* args,Id scope,Id name,mem::Handle copy,mem::Handle infected,
                                       std::uintptr_t copyBody,std::uintptr_t infectedBody){
    return r&&r->nativePlayerAttack&&r->unified&&r->link.host&&r->scope==scope&&args&&args==r->selectedOpening&&
        !r->move.ended&&r->move.performers&&melee::ValidPerformers(*r->move.performers,name)&&
        r->move.performers->player.role==0&&r->move.performers->infected.role==1&&r->move.name==name&&
        r->pair.enemy.run==r->link.run&&r->pair.enemy.encounter==r->link.encounter&&r->pair.enemy.spawner==r->move.spawner&&
        r->pair.enemy.occurrence==r->move.ordinal&&r->pair.enemy.id==r->move.hostId&&r->pair.peer==r->move.guestId&&
        r->pair.attacker.handle==copy&&r->pair.defender.handle==infected&&r->pair.attackerBody==copyBody&&
        r->pair.defenderBody==infectedBody;
}
inline const Mirror& NativePredecessor(const Mirror& played,const Replay& r){
    static const Mirror empty{};
    if(!r.unified||(played.scope==r.scope&&played.episode==r.move.episode&&!played.closed&&played.pair==r.pair))
        return played;
    return empty;
}
inline thread_local mem::Resolution defenderResolution{};
inline nr_enemy::View PlayerIdentityBinding(const Pair& p,unsigned seat,const nr_enemy::Link& link,Id scope,Id now,const char** reason=nullptr){
    const auto failed=[&](const char* why){if(reason)*reason=why;return nr_enemy::View{};};
    if(seat>1)return failed("invalid player seat");
    const auto otherPlayer=mem::Player(1-seat);
    if(!otherPlayer)return failed("other seat unavailable");
    if(otherPlayer==p.attackerBody)return failed("attacker is in the other seat");
    if(native_join::practiceProfile)return failed("practice profile");
    if(!melee::SameRoute(link,scope,now))return failed("encounter route changed");
    if(p.enemy.run!=link.run)return failed("target run changed");
    if(p.enemy.encounter!=link.encounter)return failed("target encounter changed");
    using BindingCheck=guest_combat::Actor::BindingCheck;
    static constexpr std::array attackerChecks{"bound","attacker body absent","attacker entity absent","attacker handle resolves to another body",
        "attacker slot unreadable","attacker slot changed","attacker entity unreadable","attacker entity changed","attacker handle changed during readback"};
    static constexpr std::array defenderChecks{"bound","defender body absent","defender entity absent","defender handle resolves to another body",
        "defender slot unreadable","defender slot changed","defender entity unreadable","defender entity changed","defender handle changed during readback"};
    const auto attackerCheck=p.attacker.CheckBinding(p.attackerBody);
    if(attackerCheck!=BindingCheck::Bound)return failed(attackerChecks[static_cast<unsigned>(attackerCheck)]);
    const auto defenderCheck=p.defender.CheckBinding(p.defenderBody,&defenderResolution);
    if(defenderCheck!=BindingCheck::Bound)return failed(defenderChecks[static_cast<unsigned>(defenderCheck)]);
    if(p.attackerBody==p.defenderBody)return failed("performer bodies coincide");
    if(mem::Player(seat)!=p.attackerBody)return failed("attacker no longer occupies the assigned seat");
    if(otherPlayer==p.defenderBody)return failed("defender is the other player");
    if(!p.peer)return failed("missing peer entity");
    if(p.enemy.id!=p.defender.id)return failed("mapped and native defender entities differ");
    const auto v=enemies::FindActor(p.defender);
    if(!v.key)return failed("local roster lookup failed");
    if(v.key!=p.enemy)return failed("local roster key changed");
    if(!v.paired)return failed("roster pair lost");
    if(v.friendly)return failed("target now friendly");
    if(v.peerId!=p.peer)return failed("peer entity changed");
    if(seat&&!animation::OwnedEncounterPartner(mem::Seat(1),p.attackerBody,link.run))return failed("encounter partner lease changed");
    return v;
}
inline std::optional<bool> FinisherTargetKilled(void* context,const Pair& p,const nr_enemy::Link& link,Id scope);
inline bool OwnTerminalDebit(const nr_enemy::View& v,const nr_enemy::Link& link,const Move& m,Id now){
    namespace tf=terminal_finisher;
    if(!finisher_presentation::stageFirst||!link.host||!v.terminalFinisher||!v.alive||v.killed||m.ended||!m.performers)return false;
    const auto l=tf::Identity(guest_combat::Scope(link),{m.spawner,m.ordinal,m.guestId,m.hostId},v);
    const auto c=tf::journal.Get(v.slot,l,v.terminalFinisher);
    const auto& f=c.event.finisher;
    return !c.retired&&c.event.serial&&f.wire==m.serial&&f.episode==m.episode&&f.phase==m.phase.index&&f.move==m.name&&
        f.playerRole==m.performers->player.role&&tf::journal.Match(l,f)==tf::Join::Exact&&
        finisher_presentation::ledger.Pending({l.scope,l.target,l.book,l.generation},m.serial,now,false);
}
inline void (*signedClickerInput)(void*,const nr_enemy::Link&,Id,Id,Id,const Move&){};
inline bool PlayerBound(const Pair& p,unsigned seat,const nr_enemy::Link& link,Id scope,Id now,const Move* stage=nullptr,void* context=nullptr,const char** reason=nullptr){
    const auto refused=[&](const char* why){if(reason)*reason=why;return false;};
    if(reason)*reason=nullptr;
    if(!p.enemy&&!p.defenderBody){
        if(seat>1||p.peer||p.defender.id||native_join::practiceProfile||!melee::SameRoute(link,scope,now))return false;
        const auto partner=mem::Player(1),physical=mem::Player(0);
        return physical&&partner&&partner!=physical&&p.attacker.id&&p.attackerBody==(seat?partner:physical)&&
            p.attacker.Matches(p.attackerBody)&&animation::OwnedEncounterPartner(mem::Seat(1),partner,link.run);
    }
    const auto v=PlayerIdentityBinding(p,seat,link,scope,now,reason);
    if(!v.key)return false;
    if(v.alive&&v.peerAlive)return true;
    if(seat!=1)return refused("physical pair no longer live");
    if(!v.alive)return refused("local target no longer alive");
    if(v.killed)return refused("local target killed");
    if(!v.peerKilled)return refused("peer target no longer alive without terminal credit");
    if(v.peerAlive)return refused("peer target still alive during terminal check");
    if(!stage){
        const auto* running=replay.Any()?replay.Current():nullptr;
        if(!running||running->pair!=p||running->scope!=scope)return refused("no matching terminal replay");
        stage=&running->move;context=running->context;
    }
    if(!context)return refused("terminal replay context unavailable");
    if(OwnTerminalDebit(v,link,*stage,now)&&p.defender.handle.generation==v.observedHostGeneration){
        std::uintptr_t component{};float hp{};
        return (guest_combat::ReadHealth(mem::game,p.defender,p.defenderBody,0,component,hp)&&hp>0&&
                FinisherTargetKilled(context,p,link,scope)==false)||refused("target death or unreadable terminal check");
    }
    if(!infected_finisher_order::observer.AllowsFinal(scope,now,*stage,v,link.host,p.defender))return refused("terminal stage no longer authorized");
    return FinisherTargetKilled(context,p,link,scope)==false||refused("target death or unreadable terminal check");
}
inline std::optional<Action> Current(const Pair& p){
    Action a{};
    if(!ReadCurrent(p,a))return std::nullopt;
    return a;
}
inline std::optional<Action> StageCopy(const Replay& r){
    const auto a=Current(r.pair);
    if(r.humanStart)r.humanStart->Observe(r.move,true,a,[&](const Action& live){return HumanPlayerTrack(r.pair,live);});
    return a;
}
// Jackson's infected pistol-whip also retains its two actors after a peer death.
inline bool PresentationFinisher(Id move){
    return guest_combat::TerminalMove(move)||move==nr_runner::Sid("meatshield-abby-pistol-whip-finisher");
}
inline bool PresentationFinisher(const Move& stage){
    return PresentationFinisher(stage.name)||melee::StalkerIcePick(stage);
}
inline finisher_draw::Key DrawKey(Id scope,const Move& move,const Pair& p){
    return {scope,move.episode,p.attacker.handle.slot,p.defender.handle.slot,
            p.attacker.handle.generation,p.defender.handle.generation};
}
inline std::optional<placement_clock::Match> MatchedFinisherDraw(const finisher_draw::Watch& w,Id actor){
    const auto lease=animation::publishedBinding.load();tw_movement::Locator drawn{};
    if(!lease||lease->partner.slot!=w.key.slot||lease->partner.generation!=w.key.gen||
       !animation::TraceSkeleton(actor,drawn))return {};
    const auto match=tw_state::frames.FinisherDraw(lease->ticket,lease->place,lease->look,w.epoch,tw_movement::NowMs(),drawn);
    return lease==animation::publishedBinding.load()?match:std::nullopt;
}
template<class Sample=decltype(&MatchedFinisherDraw)>
inline void ObserveFinisherDraw(Id actor,Id frame,Id now,Sample sample=MatchedFinisherDraw){
    const auto w=finisher_draw::published.load();
    if(!w.epoch||!actor||!frame||w.key.scope!=enemies::scopeVersion.load())return;
    const mem::Handle handle{w.key.slot,w.key.gen,0};
    if(mem::Seat(1)!=handle||mem::Resolve(handle)!=actor||mem::Player(0)==actor)return;
    const auto match=sample(w,actor);
    if(match&&mem::Resolve(handle)==actor)finisher_draw::Observe(w,frame,now,*match);
}
inline Move returnedFinisherStage{};
inline bool TrackPhysicalFinisher(const Pair& p,const Action& action,const Move& stage={}){
    return (PresentationFinisher(action.name)||(action.name==stage.name&&melee::StalkerIcePick(stage)))&&
           action.instance&&action.generation&&p.enemy&&p.peer&&
           p.attacker.id&&p.defender.id==p.enemy.id&&p.attacker.id!=p.defender.id&&
           p.attackerBody==mem::Player(0)&&p.attacker.Matches(p.attackerBody)&&p.defender.Matches(p.defenderBody)&&
           r20_off_guard::Infected(p.defenderBody)&&tw_player_dodge_root::CurrentDefinition(action);
}
// The native root and later actions in its chain belong to the attacking player.
// Generation checks prevent a recycled allocation from extending the episode.
inline FinisherController ReadFinisherController(const Owner& seen){
    const auto& actor=seen.pair.attacker;
    const auto body=mem::Player(0);
    if(!actor.Matches(body))return FinisherController::MissingActor;
    std::uintptr_t current{},again{};
    std::uint32_t generation{},generationAgain{};
    Id chain{UINT64_MAX},chainAgain{UINT64_MAX};
    bool playing=false;
    if(vr::ReadCurrentInstance(actor,body,current)&&current&&mem::Read(current+0x94,generation)&&generation&&
       mem::Read(current+0xd18,chain)&&vr::ReadCurrentInstance(actor,body,again)&&again==current&&
       mem::Read(current+0x94,generationAgain)&&generationAgain==generation&&mem::Read(current+0xd18,chainAgain)&&chainAgain==chain){
        if(current==seen.last.instance)playing=generation==seen.last.generation;
        else if(current==seen.root.instance)playing=generation==seen.root.generation;
        else playing=seen.root.lineage.Valid()&&chain==seen.root.lineage.id;
    }
    if(mem::Player(0)!=body||!actor.Matches(body))return FinisherController::MissingActor;
    return playing?FinisherController::Playing:FinisherController::LeftAction;
}
inline void WatchPairedVictim(const nr_enemy::Link& link,Id scope,const Pair& p,const Move& m){
    if(!m.episode||m.ended||(!m.witnessedPair&&!m.performers)||!p.defenderBody||
       !p.defender.Matches(p.defenderBody)||!r20_off_guard::Infected(p.defenderBody))return;
    Id rig{};if(!mem::Read(p.defenderBody+0x1c0,rig)||!rig)return;
    paired_corpse::journal.Arm({scope,m.episode,p.defender.id,p.defenderBody,rig,p.defender.handle.slot,
                                p.defender.handle.generation,link.host},GetTickCount64());
}
inline void NoteNativeVictim(const nr_enemy::Link& link,Id scope,unsigned seat,const Pair& p,const Move& m,const Action& action,
                             impact::Row* deferredCamera=nullptr){
    impact::Binding(scope,m.episode,m.serial,m.name,action.instance,action.generation,seat,1,m.ended,deferredCamera);
    if(!m.witnessedPair||m.ended||action.name!=m.name||(link.host?m.guestId:m.hostId)!=p.peer||(link.host?m.hostId:m.guestId)!=p.enemy.id||
       m.spawner!=p.enemy.spawner||m.ordinal!=p.enemy.occurrence)return;
    WatchPairedVictim(link,scope,p,m);
    if(action.instance&&action.generation)
        melee_trace::Edge(melee_trace::Binding,15,0,0,{m.serial,m.episode,action.instance,action.generation,1},scope);
    infected_melee_draw::AdvanceImpact(scope,seat,m,link);
    using Kind=infected_melee_draw::Kind;
    auto kind=Kind::Flinch;
    std::uintptr_t definition{};
    if(PresentationFinisher(m))kind=Kind::Finisher;
    else if(!melee::RecordedInfectedReaction(m.name)){
        definition=tw_player_dodge_root::CurrentDefinition(action);
        if(!infected_melee_draw::ImpactDefinition(definition,m.name))return;
        kind=Kind::Impact;
    }
    infected_melee_draw::Remember({scope,m.episode,seat,p,action,kind,link.host,m.phase.index,definition},m,link);
}
inline constexpr Id NeckSlice=nr_runner::Sid("switchblade-neck-slice-finisher-sync");
static_assert(NeckSlice==melee::FreeSwingNeckSlice);
inline void FollowFreeAttacker(Pair& pair,std::uintptr_t body){
    if(body!=pair.attackerBody&&!pair.enemy&&!pair.defenderBody&&pair.attacker.Matches(body))pair.attackerBody=body;
}
inline bool FreeDefinition(std::uintptr_t definition,Id name){
    Id actual{},kind{};
    return melee::FreeSwingName(name)&&tw_player_dodge_root::PlayerOnlyDefinition(definition)&&
        mem::Read(definition,actual)&&actual==name&&mem::Read(definition+0x10,kind)&&kind==nr_runner::Sid("melee-player-swing-free");
}
inline bool FreeDescriptor(void* args,const vr::Descriptor& d,const Pair& p){
    const auto data=reinterpret_cast<std::uintptr_t>(args);
    std::uintptr_t definition{};std::array<mem::Handle,4> roles{};
    return data&&d.a==p.attackerBody&&!d.b&&p.attacker.Matches(d.a)&&mem::Read(data,definition)&&
        FreeDefinition(definition,d.name)&&mem::Read(data+8,roles)&&vr::SameHandle(roles[0],p.attacker.handle)&&
        vr::NoActor(roles[1])&&vr::NoActor(roles[2])&&vr::NoActor(roles[3]);
}
inline bool AttachedFreeSwing(const Pair& p,const Action& action){
    if(!action.instance||!action.generation||!p.attacker.Matches(p.attackerBody))return false;
    const auto def=tw_player_dodge_root::CurrentDefinition(action);
    const auto verified=[&]{
        std::array<mem::Handle,2> roles{};
        return vr::AcceptedAction(action.instance,action.name)==action&&mem::Read(action.instance+0x1108,roles)&&
            vr::SameHandle(roles[0],p.attacker.handle)&&vr::NoActor(roles[1])&&p.attacker.Matches(p.attackerBody);
    };
    return FreeDefinition(def,action.name)&&verified()&&tw_player_dodge_root::CurrentDefinition(action)==def&&verified();
}

// The Gas Station sprint swing acquires its infected at the neck slice. Use the
// roles on the action stock accepted. A descriptor alone can precede selection.
inline bool AttachedInfectedFinisher(const Pair& p,const Action& action){
    if(!PresentationFinisher(action.name)||!action.instance||!action.generation||!p.enemy||!p.peer||
       !p.attacker.id||p.defender.id!=p.enemy.id||p.attacker.id==p.defender.id||
       !p.attacker.Matches(p.attackerBody)||!p.defender.Matches(p.defenderBody)||
       !r20_off_guard::Infected(p.defenderBody))return false;
    const auto definition=tw_player_dodge_root::CurrentDefinition(action);
    const auto rolesMatch=[&]{
        std::array<mem::Handle,2> roles{};
        return vr::AcceptedAction(action.instance,action.name)==action&&mem::Read(action.instance+0x1108,roles)&&
               vr::SameHandle(roles[0],p.attacker.handle)&&vr::SameHandle(roles[1],p.defender.handle);
    };
    return definition&&rolesMatch()&&p.attacker.Matches(p.attackerBody)&&p.defender.Matches(p.defenderBody)&&
           tw_player_dodge_root::CurrentDefinition(action)==definition&&rolesMatch();
}
inline bool DirectInfectedFinish(Id name){
    return name==NeckSlice||name==melee::BackHeadStabFinisher;
}
// Measure both world-space bodies at the recorded event, even when two phases
// commit during the same game tick. A defender-only flinch must be live on the infected.
template<class Bound,class CurrentAction,class ReadPosition,class Clock>
vr::SwingPositions MeasureMeleeBodies(const nr_enemy::Link& link,const Pair& p,unsigned seat,Id name,const Action& accepted,
                                      Bound bound,CurrentAction current,ReadPosition read,Clock clock,bool impact=false){
    const bool reaction=melee::RecordedInfectedReaction(name);
    const bool finisher=PresentationFinisher(name);
    const bool stabIntro=name==nr_runner::Sid("switchblade-inf-head-stab-stun-finisher");
    if(seat>1||(!reaction&&!finisher&&!impact&&!stabIntro&&!infected_melee_frame::KnifeWindup(name))||!accepted.instance||!accepted.generation||accepted.name!=name||
       !p.enemy||p.enemy.run!=link.run||p.enemy.encounter!=link.encounter||!p.peer||!p.attacker.id||p.defender.id!=p.enemy.id||
       p.attacker.id==p.defender.id||!p.attackerBody||!p.defenderBody||p.attackerBody==p.defenderBody)return {};
    const auto exact=[&]{return bound()&&(current(true)==accepted||(!reaction&&current(false)==accepted));};
    return vr::MeasureBodies(link,seat,p.defenderBody,p.attackerBody,exact,read,clock);
}
inline vr::SwingPositions MeleeBodyPositions(const nr_enemy::Link& link,Id scope,const Pair& p,unsigned seat,Id name,const Action& accepted){
    const auto bound=[&]{
        if(!melee::SameRoute(link,scope,GetTickCount64())||mem::Player(seat)!=p.attackerBody||
           !p.attacker.Matches(p.attackerBody)||!p.defender.Matches(p.defenderBody))return false;
        const auto other=mem::Player(1-seat);
        if(!other||other==p.attackerBody||other==p.defenderBody||
           (seat&&!animation::OwnedEncounterPartner(mem::Seat(1),p.attackerBody,link.run)))return false;
        const auto v=enemies::FindActor(p.defender);
        return v.key==p.enemy&&v.paired&&!v.friendly&&v.peerId==p.peer&&r20_off_guard::Infected(p.defenderBody);
    };
    const auto current=[&](bool enemy){
        Action action{};
        return ReadCurrent(enemy?p.defender:p.attacker,enemy?p.defenderBody:p.attackerBody,action)?action:Action{};
    };
    const bool impact=accepted.instance&&infected_melee_draw::ImpactDefinition(tw_player_dodge_root::CurrentDefinition(accepted),name);
    auto positions=MeasureMeleeBodies(link,p,seat,name,accepted,bound,current,enemies::PlayerPosition,GetTickCount64,impact);
    if(positions.begin&&!link.host){
        const auto host=enemies::GuestRunnerAtMelee(link,p,scope,positions.end);
        if(host&&bound())positions.hostRunner=host;
    }
    return positions;
}
inline bool PhysicalSelection(const Pair& pair,const Action& action,bool requireCommittedDefinition=false){
    if(!action.instance||!action.generation||pair.attackerBody!=mem::Player(0)||!pair.attacker.Matches(pair.attackerBody)||
       !pair.defender.Matches(pair.defenderBody)||pair.defenderBody==mem::Player(1))return false;
    if(requireCommittedDefinition){
        // Both signed ice-pick rows came from the committed allocation. Observe its
        // current pointer and resident definition without refreshing the game resource.
        const auto matches=[&](const guest_combat::Actor& actor,std::uintptr_t body){
            std::uintptr_t selected{};
            return vr::ReadCurrentInstance(actor,body,selected)&&selected==action.instance;
        };
        return (matches(pair.attacker,pair.attackerBody)||matches(pair.defender,pair.defenderBody))&&
               vr::AcceptedAction(action.instance,action.name)==action&&tw_player_dodge_root::CurrentDefinition(action);
    }
    Action infected{};
    return (ReadCurrent(pair.defender,pair.defenderBody,infected)&&infected==action)||Current(pair)==action;
}
// The game can return a new action before either actor's current-action getter
// advances. Its resident definition and enrolled roles identify this exact start.
// On a player-only dodge the third handle remembers the previous defender.
// Both current handles still have to match the signed opening on each read.
inline bool CommittedContact(const Pair& pair,const Action& action,std::uintptr_t definition){
    if(!action.instance||!action.generation||!definition||pair.attackerBody!=mem::Player(0)||pair.defenderBody==mem::Player(1)||
       !pair.attacker.Matches(pair.attackerBody)||!pair.defender.Matches(pair.defenderBody))return false;
    const auto exact=[&]{
        std::array<mem::Handle,3> roles{};
        return vr::AcceptedAction(action.instance,action.name)==action&&tw_player_dodge_root::CurrentDefinition(action)==definition&&
               mem::Read(action.instance+0x1108,roles)&&vr::SameHandle(roles[0],pair.attacker.handle)&&
               vr::SameHandle(roles[1],pair.defender.handle)&&
               (vr::NoActor(roles[2])||(melee::EnemyDirectedDodge(action.name)&&tw_player_dodge_root::PlayerOnlyDefinition(definition)));
    };
    return exact()&&exact();
}
// Use the reference from the exact local allocation that started this stage.
inline std::optional<infected_melee_frame::Frame> InfectedStartFrame(const Pair& pair,const Action& action,const Move& stage={}){
    const bool icePick=action.name==stage.name&&melee::StalkerIcePick(stage);
    if(!action.instance||!action.generation||!r20_off_guard::Infected(pair.defenderBody)||
       (!PresentationFinisher(action.name)&&!icePick&&!melee::RecordedInfectedReaction(action.name)&&
        !infected_melee_draw::ImpactDefinition(tw_player_dodge_root::CurrentDefinition(action),action.name)))return {};
    if(!PhysicalSelection(pair,action,icePick))return {};
    const auto measured=infected_melee_frame::Measured(action.instance,pair.attackerBody,pair.defenderBody);
    if(!measured||!PhysicalSelection(pair,action,icePick))return {};
    return infected_melee_frame::Measured(action.instance,pair.attackerBody,pair.defenderBody)==measured?measured:std::nullopt;
}
inline void ClearOwner(){owner={};observing.store(false,std::memory_order_release);}
inline void RetainOwnerDodge(const nr_enemy::Link& link,Id at,Id move){
    if(tw_player_dodge_root::MovesPlayer(move))
        tw_trace::tape.RetainOwnerDodge(link.hostBoot,link.joinBoot,link.run,at);
}
inline void CaptureKnifeEdge(const nr_enemy::Link&,Id,Id,const Pair&,const Action&,Move&);
inline void GrabWire(bool,Id,const Move&);
inline bool EndOwner(const nr_enemy::Link& link,Id now,melee::Messages& stream=melee::playerDodges,const char* reason=nullptr,
                     std::optional<Id> releasedAt={}){
    auto m=owner.move;m.ended=true;m.partnerRelative.reset();
    m.playedMs=static_cast<std::uint32_t>(std::min<Id>(UINT32_MAX,LocalObservationAge(releasedAt.value_or(now),owner.started)));
    m.knifeEdge.reset();
    if(!releasedAt||LocalObservationAge(now,*releasedAt)<=150)CaptureKnifeEdge(link,owner.scope,now,owner.pair,owner.last,m);
    if(!stream.Publish(owner.scope,now,m,&m.serial))return false;
    GrabWire(true,owner.scope,m);
    infected_melee_draw::RetireSignedEntry(0,owner.scope,m);
    infected_melee_draw::AdvanceImpact(owner.scope,0,m,link);
    HistoryFor(m).Note(m,"owner-ended",link,0,reason,0,{},releasedAt?std::optional{now-*releasedAt}:std::nullopt);
    ClearOwner();return true;
}
inline void ObservePhase(const nr_enemy::Link& link,Id now,const Action& action,melee::Messages& stream=melee::playerDodges,
                         vr::SwingPositions positions={}){
    Move phase{};
    if(!action.instance||owner.last.Matches(action)||!InChain(owner.root,action)||!Next(owner.move,action.name,phase))return;
    if(melee::DodgeCounterStage(phase)&&stream.SupportsDodgeCounterFrames(owner.scope)){
        phase.contactFrames=positions.contactFrames;
        if(!melee::ValidContactFrames(phase))phase.contactFrames.reset();
    }
    if(!stream.Publish(owner.scope,now,phase,&phase.serial))return;
    GrabWire(true,owner.scope,phase);
    if(owner.pair.defenderBody&&r20_off_guard::Infected(owner.pair.defenderBody))
        infected_melee_draw::BindSignedEntry(0,owner.scope,phase,owner.pair,now+500);
    RetainOwnerDodge(link,now,phase.name);
    positions.contactFrames=phase.contactFrames;phase.contactFrames.reset();
    owner.move=phase;owner.last=action;owner.observedStageAt=now;journal.Note(phase,"owner-transitioned",link,0,nullptr,0,positions);
}
inline melee_query::FightReadings ReadFight(void* context,const Pair& p){
    const auto physical=guest_combat::Identify(mem::Player(0));
    enemies::Game game{context};
    return {physical.id,p.attacker.id,p.defender.id,melee_query::Read(game,p.attacker.id),
            melee_query::Read(game,p.defender.id),melee_query::Read(game,physical.id)};
}
inline Occupancy Fight(void* context,const Pair& p){return FightStatus(ReadFight(context,p));}
inline Occupancy NativeStageRoles(const Action& action,const Pair& pair,mem::Handle physical){
    if(!action.instance)return Occupancy::Ready;
    std::array<mem::Handle,4> slots{};
    if(!action.generation||!mem::Read(action.instance+0x1108,slots))return Occupancy::Unknown;
    bool named=false,foreign=false;
    for(const auto slot:slots){
        if(vr::NoActor(slot))continue;
        if(vr::SameHandle(slot,physical))return Occupancy::OtherFight;
        named=true;
        foreign|=!vr::SameHandle(slot,pair.attacker.handle)&&!vr::SameHandle(slot,pair.defender.handle);
    }
    return foreign?Occupancy::AwaitRelease:(named?Occupancy::Ready:Occupancy::Unknown);
}
inline std::optional<Action> StageController(const guest_combat::Actor& actor,std::uintptr_t body);
enum class FlinchStage { Unconfirmed, Playing, StartRoot };
inline bool SignedFlinch(const Mirror& play,const Move& stage,const Pair& pair,Id scope){
    return scope&&play.scope==scope&&!play.closed&&!play.terminal.ended&&play.episode==stage.episode&&
        !stage.ended&&play.pair==pair&&play.IsNextWitnessed(stage)&&stage.serial>play.last.serial&&
        play.victimReactionSerial&&play.victimReactionSerial==play.last.serial&&
        melee::RecordedInfectedReaction(stage.phase.previous)&&play.lastVictimReaction.name==stage.phase.previous&&
        !melee::RecordedInfectedReaction(stage.name);
}
inline bool FlinchRoles(const Action& action,const Pair& pair,bool infected){
    std::array<mem::Handle,4> slots{};
    if(!action.instance||!action.generation||vr::AcceptedAction(action.instance,action.name)!=action||
       !mem::Read(action.instance+0x1108,slots))return false;
    return (vr::SameHandle(slots[0],pair.attacker.handle)||(infected&&vr::NoActor(slots[0])))&&
           (vr::SameHandle(slots[1],pair.defender.handle)||(!infected&&vr::NoActor(slots[1])))&&
           std::all_of(slots.begin()+2,slots.end(),[&](mem::Handle h){
               return vr::NoActor(h)||vr::SameHandle(h,pair.defender.handle);
           });
}
template<class Player,class Infected>
inline FlinchStage FlinchStageFromReadings(const Mirror& play,const Move& stage,const Pair& pair,Id scope,
        const Action& partner,const melee_query::FightReadings& readings,Player player,Infected infected,vr::StageChecks* checks=nullptr){
    const auto common=[&](const char* why){if(checks)checks->Common(why);return FlinchStage::Unconfirmed;};
    if(!SignedFlinch(play,stage,pair,scope))return common("no confirmed signed predecessor flinch");
    if(ReentryFight(readings)!=Occupancy::Ready)return common("participant occupancy not clear");
    if(readings.partner!=pair.attacker.id||readings.infected!=pair.defender.id)return common("signed actors differ");
    if(readings.copy.move!=partner.name||readings.copy.attacker!=pair.attacker.id)return common("partner native attacker or move differs");
    if(readings.enemy.move!=stage.phase.previous)return common("infected move differs from signed flinch");
    if(readings.enemy.defender!=pair.defender.id||(readings.enemy.attacker&&readings.enemy.attacker!=pair.attacker.id))
        return common("infected flinch names different participants");
    const bool playing=partner.name==stage.name;
    const bool priorMove=partner.name==play.last.phase.previous;
    const bool priorOwned=partner==play.flinchParent||partner==play.accepted;
    if(checks){
        checks->a=playing?nullptr:"partner move differs from signed stage";
        checks->b=!priorMove?"partner move differs from signed predecessor":!priorOwned?"predecessor allocation differs":nullptr;
    }
    if(!playing&&!(priorMove&&priorOwned))return FlinchStage::Unconfirmed;
    const auto& prior=play.lastVictimReaction;
    const auto stable=[&]{
        return mem::Player(1)==pair.attackerBody&&pair.attacker.Matches(pair.attackerBody)&&
            pair.defender.Matches(pair.defenderBody)&&r20_off_guard::Infected(pair.defenderBody)&&
            player()==partner&&infected()==prior&&FlinchRoles(partner,pair,false)&&FlinchRoles(prior,pair,true);
    };
    if(!stable()||!stable()){
        if(checks){
            if(!checks->a)checks->a="native flinch roles, allocation or generation changed";
            if(!checks->b)checks->b="native flinch roles, allocation or generation changed";
        }
        return FlinchStage::Unconfirmed;
    }
    return playing?FlinchStage::Playing:FlinchStage::StartRoot;
}
struct FlinchRoot { Action returned{};Id startedAt{};bool soloReach{}; };
// A one-performer swing can clear both target slots when retail starts the
// flinch on the infected. Only the following signed knife impact may use the
// original local actions as its participant evidence.
template<class CurrentPlayer,class CurrentInfected>
inline bool FlinchImpactPair(const Mirror& play,const Move& next,const Pair& p,const Action& player,
                             const melee_query::Reading& first,const melee_query::Reading& second,
                             CurrentPlayer currentPlayer,CurrentInfected currentInfected){
    const auto& flinch=play.lastVictimReaction;
    const auto& swing=play.flinchParent;
    // Brewery and Overlook both branched the first paired impact directly
    // from the attacker's near or far opening after the runner had flinched.
    const bool firstImpact=next.name==nr_runner::Sid("switchblade-light-attack-1-hit-inf")&&FirstKnifeSwing(swing.name);
    const bool impact=firstImpact||next.name==nr_runner::Sid("switchblade-light-attack-2-hit-inf")||
        next.name==nr_runner::Sid("switchblade-light-attack-3-hit-inf")||
        next.name==nr_runner::Sid("switchblade-dodge-back-attack-1-hit-inf");
    if(!impact||!next.serial||next.ended||play.closed||play.terminal.ended||play.pair!=p||
       !play.IsNextWitnessed(next)||!play.flinchSerial||play.last.serial!=play.flinchSerial||
       next.serial<=play.flinchSerial||flinch.name!=next.phase.previous||!melee::RecordedInfectedReaction(flinch.name)||
       !flinch.instance||!flinch.generation||!swing.instance||!swing.generation||!vr::Follows(flinch.lineage,swing.lineage)||
       (player!=swing&&player!=flinch)||!first.valid||first.move!=player.name||
       !second.valid||second.move!=flinch.name||second.defender!=p.defender.id||
       (second.attacker&&second.attacker!=p.attacker.id))return false;
    const auto onPair=[&](mem::Handle h){return vr::NoActor(h)||vr::SameHandle(h,p.attacker.handle)||vr::SameHandle(h,p.defender.handle);};
    const auto matches=[&]{
        if(p.attackerBody!=mem::Player(1)||!p.attacker.Matches(p.attackerBody)||!p.defender.Matches(p.defenderBody)||
           !r20_off_guard::Infected(p.defenderBody)||vr::AcceptedAction(player.instance,player.name)!=player||
           currentPlayer()!=player||currentInfected()!=flinch)return false;
        const auto definition=tw_player_dodge_root::CurrentDefinition(player);
        std::array<mem::Handle,3> slots{};
        if(!definition||!mem::Read(player.instance+0x1108,slots)||!std::all_of(slots.begin(),slots.end(),onPair))return false;
        if(player==flinch)return true; // both actor controllers still identify this same stock allocation
        return first.attacker==p.attacker.id&&!first.defender&&tw_player_dodge_root::PlayerOnlyDefinition(definition)&&
               vr::SameHandle(slots[0],p.attacker.handle)&&
               (vr::NoActor(slots[1])||vr::SameHandle(slots[1],p.defender.handle))&&
               (vr::NoActor(slots[2])||vr::SameHandle(slots[2],p.defender.handle));
    };
    return matches()&&matches();
}
template<class CurrentAction>
inline bool PlayerPairFromReadings(const Mirror& playback,const Pair& p,const Action& action,const Move* next,
                                   Id physical,const melee_query::Reading& first,const melee_query::Reading& second,CurrentAction current,Id* selectedIntro=nullptr){
    if(first.move!=action.name||WhoIsFighting(physical,p.attacker.id,p.defender.id,first,second)!=Occupancy::Ready)return false;
    if(melee_query::Pairs(first,p.attacker.id,p.defender.id)||
       (second.move==action.name&&melee_query::Pairs(second,p.attacker.id,p.defender.id)))return true;
    if(playback.pair!=p||!action.generation)return false;
    const auto definition=tw_player_dodge_root::CurrentDefinition(action);
    const bool independent=playback.accepted!=action&&playback.endRoot!=action;
    // The stock player-only predecessor can detach its target before the
    // defender flinches. Confirm both allocations and retail's retained handle.
    // The accepted victim flinch leaves the same player action as the impact's parent.
    const bool signedParent=next&&next->serial&&!next->ended&&!playback.closed&&!playback.terminal.ended&&
        playback.IsNextWitnessed(*next)&&action.lineage.Valid()&&
        (action.name==next->phase.previous||(playback.flinchSerial&&playback.last.serial==playback.flinchSerial&&
         playback.flinchParent==action&&melee::RecordedInfectedReaction(next->phase.previous)));
    if(signedParent&&first.attacker==p.attacker.id&&!first.defender&&
       mem::Player(1)==p.attackerBody&&p.attacker.Matches(p.attackerBody)&&p.defender.Matches(p.defenderBody)&&
       r20_off_guard::Infected(p.defenderBody)&&definition){
        tw_player_dodge_root::Proof proof{};
        proof.player=p.attacker;proof.enemy=p.defender;proof.action=action;
        proof.releasedTarget=!tw_player_dodge_root::OneAnimatedPlayer(proof,definition);
        const auto matches=[&]{return vr::AcceptedAction(action.instance,action.name)==action&&
            tw_player_dodge_root::CurrentDefinition(action)==definition&&tw_player_dodge_root::OneAnimatedPlayer(proof,definition);};
        if(matches()&&current()==action&&p.attacker.Matches(mem::Player(1))&&p.defender.Matches(p.defenderBody)&&matches())return true;
    }
    if(independent){
        // A finisher intro animates the displayed player and retains a selected
        // enemy. Only a signed flinch and its immediate successor can use it.
        Id kind{};
        if(!next||!playback.AllowsFinisherIntro(*next,action)||first.attacker!=p.attacker.id||first.defender||
           mem::Player(1)!=p.attackerBody||!p.attacker.Matches(p.attackerBody)||!p.defender.Matches(p.defenderBody)||
           !r20_off_guard::Infected(p.defenderBody)||!definition||!mem::Read(definition+0x10,kind)||
           kind!=nr_runner::Sid("melee-player-finisher-with-intro")||vr::AcceptedAction(action.instance,action.name)!=action)return false;
    }
    tw_player_dodge_root::Proof proof{};
    proof.player=p.attacker;proof.enemy=p.defender;proof.action=action;
    if(!tw_player_dodge_root::OneAnimatedPlayer(proof,definition)||current()!=action)return false;
    if(independent){
        if(vr::AcceptedAction(action.instance,action.name)!=action||tw_player_dodge_root::CurrentDefinition(action)!=definition||
           !tw_player_dodge_root::OneAnimatedPlayer(proof,definition)||
           !p.attacker.Matches(mem::Player(1))||!p.defender.Matches(p.defenderBody))return false;
        if(selectedIntro)*selectedIntro=action.name;
    }
    return true;
}
// Retail can start the partner's paired impact before the signed flinch reaches this PC.
template<class CurrentPlayer,class CurrentInfected>
inline bool NativeImpactPair(const Mirror& play,const Pair& p,const Action& impact,const Move& next,
                             const melee_query::Reading& player,const melee_query::Reading& enemy,
                             CurrentPlayer currentPlayer,CurrentInfected currentInfected){
    // An infected's script can release its target before its native impact has ended.
    // Only both controllers holding that exact action can witness an empty script row.
    const bool released=enemy.valid&&!enemy.move&&!enemy.attacker&&!enemy.defender;
    if(play.closed||play.terminal.ended||play.pair!=p||play.scope!=enemies::scopeVersion.load()||
       next.ended||!play.IsNextWitnessed(next)||next.serial<=play.last.serial||
       !impact.instance||!impact.generation||!impact.lineage.Valid()||player.move!=impact.name||
       player.attacker!=p.attacker.id||(!released&&(!enemy.move||enemy.defender!=p.defender.id)))return false;
    const bool receivingFlinch=melee::RecordedInfectedReaction(next.name);
    const bool confirmingImpact=next.name==impact.name;
    const bool continuingImpact=play.accepted==impact&&play.last.name==impact.name;
    if(continuingImpact?confirmingImpact:(!receivingFlinch&&!confirmingImpact))return false;
    const bool fromFlinch=play.flinchSerial&&play.last.serial==play.flinchSerial&&
        play.lastVictimReaction.name==next.phase.previous&&play.flinchParent.instance&&
        (play.flinchParent==impact||vr::Follows(impact.lineage,play.flinchParent.lineage));
    if(!continuingImpact&&!fromFlinch&&(!play.accepted.instance||!vr::Follows(impact.lineage,play.accepted.lineage)))return false;
    const auto definition=tw_player_dodge_root::CurrentDefinition(impact);
    if(!infected_melee_draw::ImpactDefinition(definition,impact.name))return false;
    const Action reaction=currentInfected();
    if(!reaction.instance||!reaction.generation||(released?reaction!=impact:reaction.name!=enemy.move))return false;
    if(reaction!=impact){
        if(!melee::RecordedInfectedReaction(reaction.name))return false;
        if(continuingImpact||fromFlinch){
            if(reaction!=play.lastVictimReaction)return false;
        }else if(!receivingFlinch||(!vr::Follows(reaction.lineage,impact.lineage)&&
                                   !vr::Follows(reaction.lineage,play.accepted.lineage)))return false;
    }
    const auto matches=[&]{
        if(p.attackerBody!=mem::Player(1)||!p.attacker.Matches(p.attackerBody)||!p.defender.Matches(p.defenderBody)||
           !r20_off_guard::Infected(p.defenderBody)||currentPlayer()!=impact||currentInfected()!=reaction||
           vr::AcceptedAction(impact.instance,impact.name)!=impact||tw_player_dodge_root::CurrentDefinition(impact)!=definition)
            return false;
        std::array<mem::Handle,3> roles{};
        if(released){
            mem::Handle fourth{};
            if(!mem::Read(impact.instance+0x1138,fourth)||!vr::NoActor(fourth))return false;
        }
        if(!mem::Read(impact.instance+0x1108,roles)||!vr::SameHandle(roles[0],p.attacker.handle)||
           !vr::SameHandle(roles[1],p.defender.handle)||!vr::NoActor(roles[2]))return false;
        if(reaction==impact)return true;
        return vr::AcceptedAction(reaction.instance,reaction.name)==reaction&&tw_player_dodge_root::CurrentDefinition(reaction)&&
            mem::Read(reaction.instance+0x1108,roles)&&(vr::NoActor(roles[0])||vr::SameHandle(roles[0],p.attacker.handle))&&
            vr::SameHandle(roles[1],p.defender.handle)&&vr::NoActor(roles[2]);
    };
    return matches()&&matches();
}
// A signed phase can arrive after stock has already selected the partner's
// finisher. The approach animates the player alone and retains the target.
// The synchronized finish also plays on the infected's controller.
enum class FinisherTracks { Unknown, Player, Both };
inline FinisherTracks ActiveFinisherTracks(std::uintptr_t definition,Id move){
    Id declared{},kind{};
    std::array<std::uintptr_t,3> tracks{};
    std::uintptr_t expanded{};
    if(!definition||!mem::Read(definition,declared)||declared!=move||!mem::Read(definition+0x10,kind)||
       !mem::Read(definition+0x68,tracks)||!tracks[0]||tracks[2]||!mem::Read(definition+0x120,expanded)||expanded)
        return FinisherTracks::Unknown;
    if(!tracks[1]&&(kind==nr_runner::Sid("melee-player-finisher-with-intro")||
       (kind==0xb6d73fb92e9916a3ULL&&move==nr_runner::Sid("fist-low-cover-head-smash-finisher"))))
        return FinisherTracks::Player;
    if(tracks[1]&&kind==0x48ffce15e363641bULL&&PresentationFinisher(move))return FinisherTracks::Both;
    return FinisherTracks::Unknown;
}
inline bool FinisherStage(Id move,std::uintptr_t definition){
    return PresentationFinisher(move)||ActiveFinisherTracks(definition,move)==FinisherTracks::Player;
}
inline bool SignedFinisher(Id name){
    return PresentationFinisher(name)||name==nr_runner::Sid("switchblade-chest-finisher")||
           name==nr_runner::Sid("switchblade-left-neck-slice-finisher")||
           name==nr_runner::Sid("switchblade-inf-head-stab-stun-finisher")||
           name==nr_runner::Sid("fist-stun-throw-finisher")||
           name==nr_runner::Sid("fist-low-cover-head-smash-finisher");
}
inline bool CompetingFinisher(const Action& current,const Move& incoming){
    if(!current.instance||current.name==incoming.name||!SignedFinisher(incoming.name))return false;
    const auto definition=tw_player_dodge_root::CurrentDefinition(current);
    if(!FinisherStage(current.name,definition))return false;
    // A signed terminal phase can continue its own already accepted intro.
    return incoming.phase.previous!=current.name||ActiveFinisherTracks(definition,current.name)!=FinisherTracks::Player;
}
template<class CurrentPlayer,class CurrentInfected>
inline bool PlayingFinisherPair(const Mirror& play,const Pair& p,const Action& action,const Move& next,
                                const melee_query::Reading& first,const melee_query::Reading& second,
                                CurrentPlayer current,CurrentInfected infected){
    if(!play.scope||play.scope!=enemies::scopeVersion.load()||play.closed||play.terminal.ended||play.pair!=p||
       next.ended||!play.IsNextWitnessed(next)||!next.serial||next.serial<=play.last.serial||
       next.name!=action.name||!action.instance||!action.generation||!action.lineage.Valid()||
       !p.enemy||p.enemy.id!=p.defender.id||!p.peer||first.move!=action.name||
       first.attacker!=p.attacker.id||first.defender||second.attacker||
       (second.move?(second.move!=action.name||second.defender!=p.defender.id):second.defender!=0))return false;
    const auto definition=tw_player_dodge_root::CurrentDefinition(action);
    const auto shape=ActiveFinisherTracks(definition,action.name);
    if(shape==FinisherTracks::Unknown||(shape==FinisherTracks::Both&&!second.move))return false;
    const auto matches=[&]{
        std::array<mem::Handle,4> roles{};
        return mem::Player(1)==p.attackerBody&&mem::Player(0)!=p.defenderBody&&p.attacker.Matches(p.attackerBody)&&
            p.defender.Matches(p.defenderBody)&&r20_off_guard::Infected(p.defenderBody)&&current()==action&&
            infected()==(second.move?action:Action{})&&vr::AcceptedAction(action.instance,action.name)==action&&
            tw_player_dodge_root::CurrentDefinition(action)==definition&&ActiveFinisherTracks(definition,action.name)==shape&&
            mem::Read(action.instance+0x1108,roles)&&vr::SameHandle(roles[0],p.attacker.handle)&&
            vr::SameHandle(roles[1],p.defender.handle)&&vr::NoActor(roles[2])&&vr::NoActor(roles[3]);
    };
    return matches()&&matches();
}
template<class CurrentPlayer,class CurrentInfected>
inline bool StagePair(const Mirror& play,const Pair& p,const Action& action,const Move* next,Id physical,
                      const melee_query::Reading& first,const melee_query::Reading& second,CurrentPlayer current,
                      CurrentInfected infected,Id* selectedIntro=nullptr,bool* usedFlinch=nullptr,bool* usedNativeImpact=nullptr,
                      bool* usedNativeFinisher=nullptr){
    if(next&&r20_off_guard::Infected(p.defenderBody)&&CompetingFinisher(action,*next))return false;
    if(next&&action.instance&&next->name==action.name&&play.last.name==action.name&&play.accepted==action&&
       ActiveFinisherTracks(tw_player_dodge_root::CurrentDefinition(action),action.name)!=FinisherTracks::Unknown)return false;
    if(PlayerPairFromReadings(play,p,action,next,physical,first,second,current,selectedIntro))return true;
    if(!next||WhoIsFighting(physical,p.attacker.id,p.defender.id,first,second)!=Occupancy::Ready)return false;
    if(FlinchImpactPair(play,*next,p,action,first,second,current,infected)){
        if(usedFlinch)*usedFlinch=true;
        return true;
    }
    if(PlayingFinisherPair(play,p,action,*next,first,second,current,infected)){
        if(usedNativeFinisher)*usedNativeFinisher=true;
        return true;
    }
    if(!NativeImpactPair(play,p,action,*next,first,second,current,infected))return false;
    if(usedNativeImpact)*usedNativeImpact=true;
    return true;
}
inline const char* TargetReadingDetail(const melee_query::Reading& player,const melee_query::Reading& infected,const Action& current){
    if(!player.valid||!infected.valid)return "participant script reading unavailable";
    if(player.move!=current.name)return "partner script move differs from its native action";
    if(!infected.move)return "infected script reports no active action";
    if(infected.move!=current.name)return "infected script reports a different move from the partner";
    return "both scripts report the move but their target pair is unconfirmed";
}
inline bool ExactPlayerPair(void* context,const Pair& p,const Action& action,const Move* next=nullptr,Id* selectedIntro=nullptr,bool* usedFlinch=nullptr,bool* usedNativeImpact=nullptr,bool* usedNativeFinisher=nullptr,const char** targetDetail=nullptr,melee_query::Reading* infectedAtRefusal=nullptr){
    enemies::Game game{context};
    const auto physical=guest_combat::Identify(mem::Player(0));
    const auto first=melee_query::Read(game,p.attacker.id),second=melee_query::Read(game,p.defender.id);
    const auto* request=replay.Any()?replay.Current():nullptr;
    const auto& played=request&&request->pair==p?NativePredecessor(mirror,*request):mirror;
    const bool paired=StagePair(played,p,action,next,physical.id,first,second,[&]{return Current(p);},[&]{
        Action infected{};return ReadCurrent(p.defender,p.defenderBody,infected)?infected:Action{};
    },selectedIntro,usedFlinch,usedNativeImpact,usedNativeFinisher);
    if(targetDetail)*targetDetail=paired?nullptr:TargetReadingDetail(first,second,action);
    if(infectedAtRefusal)*infectedAtRefusal=paired?melee_query::Reading{}:second;
    return paired;
}
inline bool ReactionRoles(const melee_query::Reading& npc,const Pair& pair,const Action& live,const Action& submitted){
    if(!npc.valid||npc.move!=live.name)return false;
    if(melee_query::Pairs(npc,pair.attacker.id,pair.defender.id))return true;
    // The just-accepted stock descriptor identified both actors. A defender-only animation
    // can then report just the infected. Recover that association only on the exact action.
    return live.instance&&live.generation&&live==submitted&&pair.attacker.id&&pair.defender.id&&
           pair.attacker.id!=pair.defender.id&&!npc.attacker&&npc.defender==pair.defender.id;
}
inline Action VictimPlayingReaction(void* context,const Pair& p,Id name,const Action& submitted={}){
    Action before{},after{};
    if(!ReadCurrent(p.defender,p.defenderBody,before)||!before.instance||!before.generation||before.name!=name)return {};
    enemies::Game game{context};
    const auto npc=melee_query::Read(game,p.defender.id);
    if(!ReactionRoles(npc,p,before,submitted)||
       !ReadCurrent(p.defender,p.defenderBody,after)||after!=before)return {};
    return before;
}
#include "stalled_infected_stage.inl"
#include "guarded_start_retry.inl"
#include "prior_signed_release.inl"
inline bool SignedSubmissionAllowed(Replay& r);
inline bool Allowed(Replay& r){
    if(r.retrying&&RetryFailure(r))return false;
    if(r.receivedAt&&LocalObservationAge(GetTickCount64(),r.receivedAt)>500)return false;
    const auto& p=r.pair;
    if(melee::FreeSwing(r.move)){
        if(!PlayerBound(p,1,r.link,r.scope,GetTickCount64()))return false;
        const auto live=Current(p);
        return live&&(!live->instance||(live->name==r.move.name&&AttachedFreeSwing(p,*live)));
    }
    if((r.recoveringBinding&&!infected_melee_frame::ContactActorsInReach(p.attackerBody,p.defenderBody))||
       !PlayerBound(p,1,r.link,r.scope,GetTickCount64())||
       !melee_arguments::Match(mem::game,p.attacker.id,p.attackerBody,p.attacker.handle.generation,
                               p.defender.id,p.defenderBody,p.defender.handle.generation))return false;
    if(r.unified)return SignedSubmissionAllowed(r);
    return Fight(r.context,p)==Occupancy::Ready&&(!r.receivedAt||signed_stage::InWindow(r.receivedAt,GetTickCount64()));
}
// The authored target selector may supply or replace the descriptor's defender.
// Confirm the handles that stock actually attached after its successful start.
enum class DodgeTargetState { Decided, Unavailable, Released };
struct DodgeSelection {
    guest_combat::Actor enemy{};
    const char* refusal{};
    DodgeTargetState state{DodgeTargetState::Decided};
    Id otherLocalId{}; // Diagnostic only. This actor never inherits the signed enemy's action.
};
inline DodgeSelection InspectDodgeTarget(const Action& action,const guest_combat::Actor& player,std::uintptr_t body,
                                        const guest_combat::Actor* expected=nullptr){
    if(!action.instance||!action.generation||!melee::EnemyDirectedDodge(action.name))return {{},"dodge action unavailable"};
    if(!player.Matches(body))return {{},"dodge player binding changed"};
    const auto def=tw_player_dodge_root::CurrentDefinition(action);
    if(!def)return {{},"dodge definition unavailable",DodgeTargetState::Unavailable};
    if(!tw_player_dodge_root::PlayerOnlyDefinition(def))return {{},"dodge single-performer definition unconfirmed"};
    struct Roles {mem::Handle attacker,defender;};
    static_assert(sizeof(Roles)==32);
    const auto read=[&](Roles& roles){
        std::uint32_t gen{};
        if(!mem::Read(action.instance+0x94,gen)||gen!=action.generation||!mem::Read(action.instance+0x1108,roles))return false;
        roles.attacker.reserved=roles.defender.reserved=0;
        return true;
    };
    Roles first{},last{};
    if(!read(first))return {{},"dodge generation or participant read failed"};
    if(first.attacker!=player.handle)return {{},"dodge selected another attacker"};
    if(first.defender==first.attacker)return {{},"dodge selected its attacker as target"};
    if(!first.defender.slot&&!first.defender.generation){
        // Only the observer has an expected target. A former target can explain
        // a refusal, but cannot authorize a new action or a position write.
        mem::Handle previous{};
        const bool havePrevious=expected&&mem::Read(action.instance+0x1128,previous);
        if(havePrevious&&vr::SameHandle(previous,expected->handle)&&
           expected->Matches(mem::Resolve(previous))&&read(last)&&last.attacker==first.attacker&&
           last.defender==first.defender&&tw_player_dodge_root::CurrentDefinition(action)==def)
            return {{},"dodge released the expected target",DodgeTargetState::Released};
        return {{},"dodge has no current target",havePrevious&&vr::NoActor(previous)?
            DodgeTargetState::Unavailable:DodgeTargetState::Decided};
    }
    const auto target=mem::Resolve(first.defender);
    if(!target)return {{},"dodge target handle unavailable"};
    const auto enemy=guest_combat::Identify(target);
    if(!enemy.id||enemy.handle!=first.defender||!enemy.Matches(target))return {{},"dodge target identity unconfirmed"};
    if(!read(last)||last.attacker!=first.attacker||last.defender!=first.defender||!player.Matches(body)||
       tw_player_dodge_root::CurrentDefinition(action)!=def)return {{},"dodge selection changed while checking target"};
    if(expected&&enemy!=*expected)return {{},"dodge selected a different live target",DodgeTargetState::Decided,enemy.id};
    return {enemy};
}
inline guest_combat::Actor SelectedDodgeEnemy(const Action& action,const guest_combat::Actor& player,std::uintptr_t body){
    return InspectDodgeTarget(action,player,body).enemy;
}
inline std::atomic<Id> dodgeTargetsReplaced{},dodgeTargetReplacementRefusals{};
inline std::atomic<const char*> lastDodgeTargetReplacementRefusal{};
inline bool SignedHumanTarget(std::uintptr_t body,Id scope);
inline bool HumanDodgeTargetsPhysical(const Action& enemy,mem::Handle physical){
    if(!enemy.instance)return false;
    std::array<mem::Handle,4> roles{};
    return !mem::Read(enemy.instance+0x1108,roles)||
        std::any_of(roles.begin(),roles.end(),[&](auto role){return vr::SameHandle(role,physical);});
}
template<class FindLocal,class ReadAction>
const char* SignedDodgeTargetRefusal(const Pair& p,std::uintptr_t physical,FindLocal findLocal,ReadAction readAction,Id humanScope=0){
    if(!p.defender.Matches(p.defenderBody))return "signed dodge target binding changed";
    if(!physical||p.attackerBody!=mem::Player(1)||p.attackerBody==physical)
        return "signed dodge attacker is not the partner copy";
    const auto signedEnemy=findLocal(p.defender.id);
    if(!signedEnemy.AdmitsBody(p.defender.id,p.defender.handle.slot,p.defender.handle.generation)||
       !signedEnemy.key||signedEnemy.key!=p.enemy||!signedEnemy.paired||signedEnemy.peerId!=p.peer||
       !signedEnemy.alive||signedEnemy.killed||!signedEnemy.peerAlive||signedEnemy.friendly||
       p.defenderBody==physical||p.defenderBody==p.attackerBody||(!r20_off_guard::Infected(p.defenderBody)&&!SignedHumanTarget(p.defenderBody,humanScope)))
        return "signed dodge target is not a mapped live infected";
    if(!infected_melee_frame::ContactActorsInReach(p.attackerBody,p.defenderBody))
        return "signed dodge target is out of reach";
    Action physicalAction{},signedAction{};
    const auto player=guest_combat::Identify(physical);
    if(!readAction(player,physical,physicalAction)||!readAction(p.defender,p.defenderBody,signedAction)||
       vr::SharesNativeAction(physicalAction,signedAction)||
       (SignedHumanTarget(p.defenderBody,humanScope)&&HumanDodgeTargetsPhysical(signedAction,player.handle))||
       (physicalAction.instance&&signedAction.instance&&
        (!physicalAction.lineage.Valid()||!signedAction.lineage.Valid()))||
       mem::Player(0)!=physical||mem::Player(1)!=p.attackerBody||
       !player.Matches(physical)||!p.attacker.Matches(p.attackerBody)||!p.defender.Matches(p.defenderBody))
        return "signed infected has a physical or unconfirmed local action";
    return nullptr;
}
inline constexpr char DodgeTargetReplaced[]="signed dodge target replaced a different live target";

// Correct only the selector's exact returned descriptor for an authored
// single-performer dodge. Keep stock's handle padding and its original output.
template<class FindLocal,class ReadAction>
inline bool CompleteDodgeTarget(Replay& r,void* args,const vr::Descriptor& d,vr::OpeningAction& local,
                                FindLocal findLocal,ReadAction readAction){
    const bool replace=!vr::NoActor(d.defender);
    const auto decline=[&](const char* reason){
        if(replace)r.dodgeReplacementRefusal=reason;
        return false;
    };
    if(!args||args!=r.selectedOpening||r.entered||r.previous.instance||r.move.phase.index||!r.move.witnessedPair||
       !melee::EnemyDirectedDodge(r.move.name)||d.name!=r.move.name||
       !vr::SameHandle(d.attacker,r.pair.attacker.handle)||d.a!=r.pair.attackerBody||
       !r.pair.attacker.Matches(d.a)||!mem::Read(reinterpret_cast<std::uintptr_t>(args),local)||
       !tw_player_dodge_root::PlayerOnlyDefinition(local.definition))return decline("dodge opening descriptor unconfirmed");
    const auto saved=vr::ReadDescriptor(&local,true);
    if(saved.name!=d.name||saved.a!=d.a||saved.b!=d.b||!vr::SameHandle(saved.attacker,d.attacker)||
       !vr::SameHandle(saved.defender,d.defender)||!vr::NoActor(local.actors[2])||!vr::NoActor(local.actors[3]))
        return decline("dodge descriptor participants changed");
    vr::Lineage branch{};std::memcpy(&branch,reinterpret_cast<const std::byte*>(&local)+0x3c0,sizeof(branch));
    if(branch.Valid())return decline("dodge descriptor has a branch");
    const auto& p=r.pair;
    if(!p.defender.Matches(p.defenderBody))return decline("signed dodge target binding changed");
    if(replace){
        const auto physical=mem::Player(0);
        const auto foreign=guest_combat::Identify(d.b);
        const auto other=findLocal(foreign.id);
        const auto humanScope=r.link.host?r.scope:0;
        const bool humanAlternative=SignedHumanTarget(p.defenderBody,humanScope)&&SignedHumanTarget(d.b,humanScope)&&
            other.paired&&other.peerId&&other.peerAlive&&!other.peerKilled;
        if(!physical||d.a!=mem::Player(1)||!d.b||d.b==physical||d.b==d.a||d.b==p.defenderBody||
           !foreign.Matches(d.b)||!vr::SameHandle(foreign.handle,d.defender)||(!r20_off_guard::Infected(d.b)&&!humanAlternative)||
           !other.key||other.key.id!=foreign.id||other.key.run!=r.link.run||other.key.encounter!=r.link.encounter||
           !other.alive||other.killed||other.friendly)return decline("selected dodge target is not a different live infected");
        if(const auto reason=SignedDodgeTargetRefusal(p,physical,findLocal,readAction,humanScope))return decline(reason);
        Action physicalAction{},foreignAction{},partnerAction{};
        const auto player=guest_combat::Identify(physical);
        if(!readAction(player,physical,physicalAction)||!readAction(foreign,d.b,foreignAction)||
           !readAction(p.attacker,d.a,partnerAction)||!vr::SeparatePhysicalAction(physicalAction,foreignAction,partnerAction)||
           (humanAlternative&&HumanDodgeTargetsPhysical(foreignAction,player.handle))||
           mem::Player(0)!=physical||!player.Matches(physical)||!foreign.Matches(d.b))
            return decline("selected infected has a shared or unconfirmed local action");
    }
    const auto assign=[&](mem::Handle& handle){
        handle.slot=p.defender.handle.slot;handle.generation=p.defender.handle.generation;
    };
    auto* bytes=reinterpret_cast<std::byte*>(&local);
    for(auto offset:{0xf0,0x108,0x118,0x330}){
        mem::Handle other{};std::memcpy(&other,bytes+offset,sizeof(other));
        if(replace&&vr::SameHandle(other,d.defender)){
            assign(other);std::memcpy(bytes+offset,&other,sizeof(other));
        }else if(!vr::NoActor(other)&&!vr::SameHandle(other,p.attacker.handle)&&!vr::SameHandle(other,p.defender.handle))
            return decline("dodge descriptor has a third cached actor");
    }
    assign(local.actors[1]);
    r.replacedDodgeTarget=replace;
    return true;
}
inline bool CompleteDodgeTarget(Replay& r,void* args,const vr::Descriptor& d,vr::OpeningAction& local){
    return CompleteDodgeTarget(r,args,d,local,&enemies::FindLocal,
        [](const guest_combat::Actor& actor,std::uintptr_t body,Action& action){return ReadCurrent(actor,body,action);});
}
inline bool SoleSelectedEvasion(const Pair& p,const Action& selected){
    if(!selected.generation||p.attackerBody==p.defenderBody||!p.defender.Matches(p.defenderBody)||
       SelectedDodgeEnemy(selected,p.attacker,p.attackerBody)!=p.defender)return false;
    const auto seen=tw_player_paired::detail::Observe(mem::game,p.attackerBody);
    tw_player_dodge_root::Proof proof{};proof.player=p.attacker;proof.enemy=p.defender;proof.actor=p.attackerBody;
    proof.defender=p.defenderBody;proof.action=selected;proof.generation=selected.generation;
    return tw_player_dodge_root::Binding(seen,proof,tw_player_dodge_root::CurrentDefinition(selected))==
           tw_player_dodge_root::Participants::ActionHandles&&seen==tw_player_paired::detail::Observe(mem::game,p.attackerBody);
}
// Stock can release an infected before the signed start returns. Only the
// actual returned action can use its former target. A locally discovered
// action with the same name still requires a current target.
inline DodgeSelection ReturnedDodgeTarget(const Pair& p,const Action& action){
    auto selection=InspectDodgeTarget(action,p.attacker,p.attackerBody,&p.defender);
    if(selection.state!=DodgeTargetState::Released)return selection;
    const auto physical=mem::Player(0);
    if(!physical||p.attackerBody!=mem::Player(1)||p.attackerBody==physical||p.defenderBody==physical||
       !r20_off_guard::Infected(p.defenderBody)||!p.defender.Matches(p.defenderBody))return selection;
    tw_player_dodge_root::Proof proof{};
    proof.player=p.attacker;proof.enemy=p.defender;proof.actor=p.attackerBody;proof.defender=p.defenderBody;
    proof.action=action;proof.generation=action.generation;proof.releasedTarget=true;
    const auto seen=tw_player_paired::detail::Observe(mem::game,p.attackerBody);
    const auto def=tw_player_dodge_root::CurrentDefinition(action);
    if(tw_player_dodge_root::Binding(seen,proof,def)==tw_player_dodge_root::Participants::IndependentSolo&&
       seen==tw_player_paired::detail::Observe(mem::game,p.attackerBody)&&tw_player_dodge_root::OneAnimatedPlayer(proof,def)&&
       tw_player_dodge_root::CurrentDefinition(action)==def&&mem::Player(0)==physical&&mem::Player(1)==p.attackerBody&&
       p.attacker.Matches(p.attackerBody)&&p.defender.Matches(p.defenderBody))
        return {p.defender,nullptr,DodgeTargetState::Released};
    return selection;
}
inline void ConfirmCommittedAction(Replay& r,const Action& action,bool fromSelection,Id committedAt){
    r.decided=true;
    const bool opening=!r.move.phase.index&&!r.previous.instance&&r.move.witnessedPair&&melee::EnemyDirectedDodge(action.name);
    DodgeSelection selection{};
    if(opening&&fromSelection)selection=ReturnedDodgeTarget(r.pair,action);
    else if(melee::EnemyDirectedDodge(action.name))selection=InspectDodgeTarget(action,r.pair.attacker,r.pair.attackerBody,&r.pair.defender);
    if(selection.refusal){
        r.refusal=selection.refusal;
        r.otherDodgeTarget=selection.otherLocalId;
        if(opening&&fromSelection&&action.instance&&action.generation&&selection.state==DodgeTargetState::Unavailable&&
           r20_off_guard::Infected(r.pair.defenderBody)){
            r.returnedDodge={action,r.pair,committedAt,selection.refusal};
            r.decided=false;
        }
    }else{
        r.result=action;r.acceptedAt=committedAt;r.confirmedReleasedDodge=selection.state==DodgeTargetState::Released;
    }
}
template<class Read> inline void RecheckReturnedDodge(Replay& r,const ReturnedDodge& saved,Id now,Read current){
    r.decided=true;r.refusal=saved.firstRefusal;
    if(saved.pair!=r.pair||!saved.startedAt||now<saved.startedAt||now-saved.startedAt>180||
       !saved.action.instance||!saved.action.generation||saved.action.name!=r.move.name)return;
    const auto live=current();
    if(!live||!live->instance){r.decided=false;return;}
    if(*live!=saved.action){r.refusal="partner moved on from the returned dodge";return;}
    const auto selection=ReturnedDodgeTarget(r.pair,saved.action);
    if(selection.refusal){
        r.otherDodgeTarget=selection.otherLocalId;
        r.refusal=selection.refusal;r.decided=selection.state!=DodgeTargetState::Unavailable;return;
    }
    if(current()!=live){r.refusal="partner changed action while confirming dodge";return;}
    r.result=saved.action;r.acceptedAt=saved.startedAt;r.refusal=nullptr;
    r.usedContactFrames=saved.usedContactFrames;
    r.confirmedReturnedDodge=true;r.confirmedReleasedDodge=selection.state==DodgeTargetState::Released;
}
template<class Submit,class Read>
inline bool SubmitOrConfirmReturned(Replay& r,ReturnedDodge& pending,bool successor,Id now,Submit submit,Read current){
    bool queued=false;
    if(pending.action.instance)RecheckReturnedDodge(r,pending,now,current);
    else{
        submit();
        if(r.returnedDodge.action.instance){
            pending=r.returnedDodge;pending.usedContactFrames=r.usedContactFrames;queued=true;
        }
    }
    if(pending.action.instance&&!r.decided&&successor)r.decided=true;
    return queued;
}
template<class Read,class Attached,class Stock>
std::uintptr_t StartAfterFree(void* args,const Action& parent,Read current,Attached attached,Stock stock){
    if(!parent.instance||!parent.lineage.Valid()||current()!=parent||!attached(parent))return stock();
    const auto exact=[&]()->std::optional<Action>{
        const auto live=current();return live==parent&&attached(parent)?live:std::nullopt;
    };
    return vr::CommitPhase(reinterpret_cast<std::uintptr_t>(args),parent,exact,stock);
}
template<class Bound,class Stock,class Clock>
std::uintptr_t CommitFreeSelection(Replay& request,void* args,Bound bound,Stock stock,Clock clock){
    const auto d=vr::ReadDescriptor(args,true);
    if(request.entered||!args||args!=request.selectedOpening||!melee::FreeSwing(request.move)||
       d.name!=request.move.name||!FreeDescriptor(args,d,request.pair)||!bound()){
        request.refusal="free swing selection or attacker changed";request.decided=true;return 0;
    }
    request.entered=request.decided=true;
    const auto value=stock();
    const auto action=vr::AcceptedAction(value,d.name);
    if(bound()&&AttachedFreeSwing(request.pair,action)){
        request.result=action;request.acceptedAt=clock();
    }else request.refusal="native free swing did not retain its sole attacker";
    return value;
}
// Only the stock script constructor can consume this replay. Other native starts, including
// actions scheduled on the same worker, continue through the common stock entry.
inline bool CopyWindupDescriptor(void* args,void* selected,const Move& move,const Pair& pair,
                                 std::uintptr_t physical,vr::OpeningAction& local){
    return args&&args==selected&&melee::ValidWindup(move)&&mem::Read(reinterpret_cast<std::uintptr_t>(args),local)&&
        infected_melee_frame::SetWindupOnCopy(reinterpret_cast<std::uintptr_t>(&local),*move.windupFrames,
            pair.attackerBody,pair.defenderBody,physical);
}
inline bool CopyContactDescriptor(void* args,void* selected,const Move& move,const Pair& pair,
                                  std::uintptr_t physical,vr::OpeningAction& local){
    if(!args||args!=selected||!melee::ValidContactFrames(move)||
       !mem::Read(reinterpret_cast<std::uintptr_t>(args),local))return false;
    const auto d=vr::ReadDescriptor(&local,true,0,melee::PlayerLedContactPair(move)?move.name:0);
    if(d.name!=move.name||d.a!=pair.attackerBody||d.b!=pair.defenderBody||
       !vr::SameHandle(d.attacker,pair.attacker.handle)||!vr::SameHandle(d.defender,pair.defender.handle)||
       !vr::NoActor(local.actors[2])||!vr::NoActor(local.actors[3]))return false;
    return infected_melee_frame::PlaceContactFrames(std::as_writable_bytes(std::span{&local,1}),
        *move.contactFrames,pair.attackerBody,pair.defenderBody,physical);
}
inline bool SharedOwnerContact(const Replay& r);
template<class Bound,class Stock>
std::uintptr_t StartContact(Replay& r,void* input,Bound bound,Stock stock,void* chosen=nullptr){
    vr::OpeningAction local{};
    // The selector may omit the dodge target. Preserve the identity of its
    // original output while using the local descriptor with the completed role.
    void* args=chosen?chosen:input;
    Move inputs=r.move;
    if(r.unified)inputs.contactFrames=r.preparedContact;
    if(!CopyContactDescriptor(args,input==r.selectedOpening?args:nullptr,inputs,r.pair,mem::Player(0),local)){
        if(r.placementPlan.ownerFrame||SharedOwnerContact(r)){r.refusal="signed pair contact descriptor changed";return 0;}
        return stock(args);
    }
    if(!bound())return 0;
    const auto result=stock(&local);
    r.usedContactFrames=result!=0;
    return result;
}
inline const char* DodgeCallbackProof(const Replay& r,void* source,void* descriptor){
    vr::OpeningAction opening{};
    if(!source||source!=r.selectedOpening||!descriptor||
       !mem::Read(reinterpret_cast<std::uintptr_t>(descriptor),opening)||
       !tw_player_dodge_root::PlayerOnlyDefinition(opening.definition)||
       !vr::SameHandle(opening.actors[0],r.pair.attacker.handle)||
       !vr::SameHandle(opening.actors[1],r.pair.defender.handle)||
       !vr::NoActor(opening.actors[2])||!vr::NoActor(opening.actors[3]))
        return "dodge callback descriptor unconfirmed";
    const auto d=vr::ReadDescriptor(&opening,true);
    if(d.name!=r.move.name||d.a!=r.pair.attackerBody||d.b!=r.pair.defenderBody)
        return "dodge callback signed participants changed";
    return SignedDodgeTargetRefusal(r.pair,mem::Player(0),&enemies::FindLocal,
        [](const guest_combat::Actor& actor,std::uintptr_t body,Action& action){return ReadCurrent(actor,body,action);},
        r.link.host?r.scope:0);
}
#include "signed_native_performers.inl"
#include "grab_selection.inl"
inline void AcceptCaptive(Id scope,const Pair& p,const Move& m){
    if(!m.ended&&m.witnessedPair&&!m.npcAttacks&&!InfectedFirst(m)&&
       guest_combat::InfectedHealthTarget(mem::game,p.defenderBody)&&melee::playerDodges.SupportsCarry(scope))
        carry::accepted=carry::Record(scope,p,m,false);
}
inline bool ReadPlacementBody(std::uintptr_t body,paired_body::Pose& out){
    tw_movement::Locator world{};
    if(!body||!animation::TraceBody(body,world))return false;
    out={{world.position[0],world.position[1],world.position[2],1.f},world.rotation};
    return r97_commands::ValidRoot(out);
}
#include "runner_knife_edge.inl"
inline bool ScriptCommit(void* args,std::uintptr_t& value){
    auto* r=replay.Any()?const_cast<Replay*>(replay.Current()):nullptr;
    if(!r)return false;
    if(r->entered){
        if(melee::FreeSwing(r->move)&&args==r->selectedOpening){value=0;return true;}
        return false;
    }
    const auto saved=GetLastError();
    if(melee::FreeSwing(r->move)){
        auto after=saved;
        value=CommitFreeSelection(*r,args,[&]{
            if(!PlayerBound(r->pair,1,r->link,r->scope,GetTickCount64()))return false;
            if(r->entered)return true;
            const auto live=Current(r->pair);return live&&!live->instance;
        },
            [&]{SetLastError(saved);const auto v=original(args);after=GetLastError();return v;},GetTickCount64);
        SetLastError(after);return true;
    }
    void* const sourceArgs=args;
    const bool fromSelection=args&&args==r->selectedOpening;
    const auto grab=SelectGrab(args,r->scope,r->link.host,false,&r->move);
    const Id debitFinisher=melee::DebitFinisher(r->move)&&
        DebitFinisherTarget(r->pair.defenderBody,r->unified&&r->link.host,r->scope)?r->move.name:0;
    if(r->move.performers){
        if(const auto why=ReadyPerformers(*r,args)){
            if(grab.watch.record)grab_record::journal.Note(grab.watch,{"clip checks",why});
            r->refusal=why;r->decided=true;value=0;SetLastError(saved);return true;
        }
    }
    const auto ordered=NativeOrder(r->pair,InfectedFirst(r->move));
    const auto chosenName=InfectedFirst(r->move)?r->move.performers->infected.move:r->move.name;
    auto d=vr::ReadDescriptor(args,true,debitFinisher,r->move.performers?chosenName:0);
    std::optional<vr::OpeningAction> selected;
    if(fromSelection&&d.b!=r->pair.defenderBody&&melee::EnemyDirectedDodge(r->move.name)&&
       CompleteDodgeTarget(*r,args,d,selected.emplace())){
        args=&*selected;d=vr::ReadDescriptor(args,true);r->restoredTarget=!r->replacedDodgeTarget;
    }
    if(d.a!=ordered.attackerBody||d.b!=ordered.defenderBody||d.name!=chosenName||!Allowed(*r)){
        if(r->replacedDodgeTarget)r->dodgeReplacementRefusal="signed dodge pair changed before commit";
        r->replacedDodgeTarget=false;
        r->refusal=r->dodgeReplacementRefusal?r->dodgeReplacementRefusal:"selected move or participants did not match";
        value=0;SetLastError(saved);return true;
    }
    // An out-of-contact evasion can animate only the partner. Verify the
    // actual descriptor after selection, before passing it to the constructor.
    if(r->soloReach){
        std::uintptr_t definition{};
        if(!mem::Read(reinterpret_cast<std::uintptr_t>(args),definition)||
           !tw_player_dodge_root::PlayerOnlyDefinition(definition)){
            r->refusal="dodge requires a verified player-only track";r->decided=true;
            value=0;SetLastError(saved);return true;
        }
    }
    if((r->confirmFlinchImpact||r->confirmedNativeImpact)&&!ExactPlayerPair(r->context,r->pair,r->previous,&r->move)){
        value=0;SetLastError(saved);return true;
    }
    // The stock selector can make another selection recursively. Only its own
    // exact returned descriptor may start this signed windup with the owner's frames.
    bool placedWindup=false;
    if(r->move.windupFrames&&(r20_off_guard::Infected(r->pair.defenderBody)||
       (r->link.host&&enemy_animation::Family(r->pair.defenderBody)==2&&melee::victimRoots.SupportsHumanMelee(r->scope)))&&
       CopyWindupDescriptor(args,r->selectedOpening,r->move,r->pair,mem::Player(0),selected.emplace())){
        if(!Allowed(*r)){value=0;SetLastError(saved);return true;}
        args=&*selected;placedWindup=true;
    }
    r->entered=true;auto after=saved;
    const auto call=[&]{r->decided=true;
        const auto stock=[&](void* chosen){
            dodge_callback::Opening opening{};
            const bool signedDodge=r->move.witnessedPair&&!r->move.phase.index&&!r->previous.instance&&
                melee::EnemyDirectedDodge(r->move.name);
            if(signedDodge){
                const auto reason=dodge_callback::ready?DodgeCallbackProof(*r,sourceArgs,chosen):"dodge callback hooks unavailable";
                if(reason)dodge_callback::Refuse(reason);
                else opening={chosen,r->pair.attackerBody,r->pair.defenderBody,&r->pair,[](const void* binding){
                    const auto& pair=*static_cast<const Pair*>(binding);
                    return mem::Player(1)==pair.attackerBody&&mem::Player(0)!=pair.attackerBody&&
                        pair.attacker.Matches(pair.attackerBody)&&pair.defender.Matches(pair.defenderBody);
                }};
            }
            SetLastError(saved);
            if(r->retrying&&RetryFailure(*r))return std::uintptr_t{};
            const auto result=dodge_callback::CallStock(opening.descriptor?&opening:nullptr,[&]{
                r->startEvidence.constructorCalled=true;
                human_melee_trace::Inbound incoming(r->move,human_melee_trace::PlayerStages,r->link,r->pair.attackerBody,r->pair.defenderBody);
                return human_melee_trace::Constructor(chosen,original);
            });
            after=GetLastError();
            r->startEvidence.constructorReturned=result!=0;
            if(opening.eventRetargets)
                HistoryFor(r->move).Note(r->move,"copy-dodge-authored-retarget-in-scope",r->link);
            return result;
        };
        if(r->move.contactFrames&&(r20_off_guard::Infected(r->pair.defenderBody)||
           HumanPlayerContact(r->pair.defenderBody,r->scope,r->move.name,r->link.host&&melee::PlayerLedContactPair(r->move))))return StartContact(*r,sourceArgs,[&]{return Allowed(*r);},stock,args);
        const auto result=stock(args);r->usedWindupFrames=placedWindup&&result;return result;};
    if(r->preceding.instance&&!r->previous.instance&&!fromSelection){r->refusal="finisher search output changed";value=0;}
    else if(r->preceding.instance&&!r->previous.instance)value=StartAfterFree(args,r->preceding,[&]{return StageCopy(*r);},
        [&](const Action& a){return AttachedFreeSwing(r->pair,a);},call);
    else if(!r->previous.instance)value=call();
    else if(r->previous.lineage.Valid())value=vr::CommitPhase(reinterpret_cast<std::uintptr_t>(args),r->previous,
        [&]{return StageCopy(*r);},call);
    else if(r->previous.generation&&NativePredecessor(mirror,*r).accepted==r->previous&&StageCopy(*r)==r->previous&&
            ExactPlayerPair(r->context,r->pair,r->previous))value=call();
    else value=0;
    if(value){
        const auto action=vr::AcceptedAction(value,d.name);
        GrabReturn(grab,value);
        if(r->move.performers&&!r->unified){
            const auto local=ObservePerformers(r->pair,action,1);
            if(!local||!SameLocalPerformers(*r->move.performers,*local)){
                r->decided=true;r->refusal="returned native performer pair unconfirmed";SetLastError(after);return true;
            }
        }
        ConfirmCommittedAction(*r,action,fromSelection,GetTickCount64());
        RememberGrab(*r,grab);
    }else{GrabReturn(grab,0);r->refusal="matched native action did not start";}
    SetLastError(after);return true;
}
// Stock can relocate both controllers' shared action without starting a stage.
// The current observation has already verified both handles, roles and clips.
inline bool RebindOwnerAction(Owner& seen,const Action& live,const std::optional<melee::NativePair>& pair){
    const auto& last=seen.last;
    const auto& m=seen.move;
    if(!m.episode||m.ended||!m.witnessedPair||!pair||m.performers!=pair||
       !last.instance||!live.instance||last.instance==live.instance||!live.lineage.Valid()||
       last.lineage!=live.lineage||last.name!=live.name||m.name!=live.name||
       !live.generation||last.generation!=live.generation||
       pair->player.role!=0||pair->infected.role!=1||pair->player.move!=live.name||pair->infected.move!=live.name||
       pair->player.generation!=live.generation||pair->infected.generation!=live.generation)return false;
    if(seen.root==last)seen.root=live;
    seen.last=live;
    return true;
}
inline void ObserveCommittedOwner(const nr_enemy::Link& link,Id scope,Id committedAt,const Pair& pair,
                                 const nr_enemy::View& v,const Action& action,const vr::Lineage& selected,melee::Messages& stream=melee::playerDodges,
                                 const vr::SwingPositions& positions={},Move* debitStage=nullptr){
    bool sharedAllocation{};
    const auto performers=!link.host&&stream.SupportsNativePairs(scope)?ObservePerformers(pair,action,0,nullptr,scope,&sharedAllocation):std::nullopt;
    // Copy only the accepted change here. Publish after releasing ownerLock,
    // including on the existing same-stage early returns.
    struct Receipt {
        wd::SharedAction action{};
        impact::Row camera{};
        ~Receipt(){
            if(action.address)action.Publish();
            if(camera.cast.action)camera_history::Capture(camera,false,false,camera.site==impact::Site::Release);
        }
    } receipt;
    std::lock_guard lock(ownerLock);
    if(owner.scope!=scope)ClearOwner();
    const bool sameBodies=owner.pair==pair;
    const bool same=sameBodies||(owner.move.episode&&owner.pair.enemy==pair.enemy&&owner.pair.peer==pair.peer&&
        owner.pair.attacker==pair.attacker&&owner.pair.defender==pair.defender);
    const bool place=performers&&stream.SupportsBodyPlacement(scope);
    const auto bound=[&]{
        return !link.host&&PlayerBound(pair,0,link,scope,GetTickCount64())&&ObservePerformers(pair,action,0,nullptr,scope)==performers;
    };
    std::optional<paired_body::Pose> sourceInfected;
    const auto relative=[&](const Move& stage,bool continuation)->std::optional<paired_body::Anchor>{
        if(!place)return {};
        // A repeated authored stage can advance its native allocation. Both
        // controllers must have signed the same roles on the next lineage step.
        if(continuation&&sameBodies&&owner.move.partnerRelative&&owner.move.performers&&
           melee::SamePerformerTracks(*owner.move.performers,*performers)&&
           (owner.move.performers==performers||vr::Follows(action.lineage,owner.last.lineage)))
            return owner.move.partnerRelative;
        paired_body::Pose basis{};
        const auto pose=paired_body::Measure(pair.attackerBody,pair.defenderBody,ReadPlacementBody,bound,&basis);
        if(!pose)return {};
        sourceInfected=basis;
        return paired_body::Anchor{*pose,stage.phase.index,pair.attacker.handle.generation,pair.defender.handle.generation};
    };
    // A constructor can return before the two native tracks become readable.
    // Keep its world inputs with that allocation until the signed performer sample arrives.
    struct InputWitness {Id scope{},tick{};Pair pair{};Action action{};infected_melee_frame::ContactFrames frames{};};
    static InputWitness witness; // protected by ownerLock
    auto reportedPositions=positions;
    const bool catalogued=melee::PlayerMeleeName(action.name);
    const bool extended=!link.host&&!catalogued&&stream.SupportsPairedContact(scope)&&SignedPerformerTarget(pair.defenderBody,scope);
    if(extended&&positions.contactFrames)
        witness={scope,committedAt,pair,action,*positions.contactFrames};
    const auto publish=[&](Move& outgoing,Id* serial){
        const bool ownerContact=extended&&!melee::StalkerIcePick(outgoing);
        if(!catalogued&&!ownerContact&&outgoing.contactFrames){
            // Keep the legacy fallback when the peer cannot receive these inputs.
            if(!melee::StalkerIcePick(outgoing))return Id{};
            outgoing.contactFrames.reset();
        }
        if(ownerContact){
            outgoing.contactFrames.reset();
            if(melee::PlayerLedContactPair(outgoing)&&outgoing.partnerRelative&&witness.scope==scope&&
               witness.pair==pair&&witness.action==action&&signed_stage::InWindow(witness.tick,committedAt))
                outgoing.contactFrames=witness.frames;
            reportedPositions.contactFrames=outgoing.contactFrames;
        }
        // The lethal debit can be the first witness of this stock constructor.
        // Its committed reference is still on the physical player's action.
        if(melee::StalkerIcePick(outgoing)){
            if(outgoing.contactFrames&&!melee::ValidContactFrames(outgoing))outgoing.contactFrames.reset();
            if(!outgoing.startFrame&&stream.SupportsInfectedFrames(scope))
                outgoing.startFrame=InfectedStartFrame(pair,action,outgoing);
        }
        if(outgoing.partnerRelative&&(outgoing.startFrame||outgoing.windupFrames||outgoing.contactFrames)){
            if(!sourceInfected){
                paired_body::Pose basis{};
                if(paired_body::Measure(pair.attackerBody,pair.defenderBody,ReadPlacementBody,bound,&basis))sourceInfected=basis;
                else if(melee::StalkerIcePick(outgoing)&&!outgoing.windupFrames&&!outgoing.contactFrames)outgoing.startFrame.reset();
                else return Id{};
            }
            outgoing.inputBasis=sourceInfected;
        }
        if(melee::StalkerIcePick(outgoing))reportedPositions.startFrame=outgoing.startFrame;
        CaptureKnifeEdge(link,scope,committedAt,pair,action,outgoing);
        if(!link.host)outgoing.nativeStart=stage_priority::births.At(scope,action.instance,action.generation);
        const auto episode=stream.Publish(scope,committedAt,outgoing,serial);
        if(episode&&serial&&*serial&&grab_record::journal.mask.load()){
            auto signedMove=outgoing;signedMove.episode=episode;signedMove.serial=*serial;
            GrabWire(true,scope,signedMove);
        }
        if(episode&&serial&&*serial&&human_melee_trace::enabled.load(std::memory_order_relaxed)){
            auto signedMove=outgoing;signedMove.episode=episode;signedMove.serial=*serial;
            human_melee_trace::Sign(signedMove,action.instance,pair.attackerBody);
        }
        if(episode&&serial&&*serial&&pair.defenderBody&&r20_off_guard::Infected(pair.defenderBody)&&PlayerBound(pair,0,link,scope,committedAt)){
            auto signedMove=outgoing;
            signedMove.serial=*serial;signedMove.episode=episode;
            infected_melee_draw::BindSignedEntry(0,scope,signedMove,pair,committedAt+500);
        }
        return episode;
    };
    const auto previous=owner.last.instance;
    const bool rebound=same&&RebindOwnerAction(owner,action,performers);
    if(rebound&&sharedAllocation)receipt.action=wd::SharedAction::From(previous,action,pair.attacker,pair.attackerBody,
        pair.defender,pair.defenderBody,performers->player.clip,performers->infected.clip);
    if(same&&!sameBodies&&!rebound)owner.move.partnerRelative.reset();
    if(same)owner.pair=pair; // Stock can relocate an actor while retaining its verified handle and entity ID.
    const Id originalAt=owner.observedStageAt?owner.observedStageAt:owner.started;
    const bool newPerformer=owner.move.partnerRelative&&owner.move.performers!=performers;
    const bool firstProof=same&&place&&owner.last==action&&(newPerformer||signed_stage::InWindow(originalAt,committedAt))&&
        (!owner.move.partnerRelative||owner.move.performers!=performers);
    if(same&&owner.last==action&&(!firstProof||owner.move.witnessedPair)){
        // A constructor can publish before both controllers expose the pair.
        // Sign its first stable body sample as a successor of that exact stage.
        if(firstProof&&owner.move.phase.index<UINT32_MAX){
            auto next=owner.move;
            next.phase={melee::RootName(owner.move),next.name,next.phase.index+1};
            next.precedingSwing=0;next.performers=performers;next.partnerRelative=relative(next,false);
            if(next.partnerRelative&&!newPerformer)next.partnerRelative->proofOf=owner.move.serial;
            if(next.partnerRelative&&publish(next,&next.serial)){
                owner.move=next;
                if(!owner.finisherClock.tracked&&melee::StalkerIcePick(next))
                    owner.finisherClock.tracked=TrackPhysicalFinisher(pair,action,next);
                if(newPerformer)owner.observedStageAt=committedAt;
                playerMeleeJournal.Note(next,"owner-paired-body-verified",link,0,nullptr,0,reportedPositions);
            }
        }
        if(debitStage)*debitStage=owner.move;
        return;
    }
    if(same&&!debitStage&&!firstProof&&(owner.last.Matches(action)||owner.root.Matches(action))&&
       !(place&&owner.last.generation!=action.generation))return;
    if(debitStage&&same&&owner.root==action&&owner.move.witnessedPair){
        *debitStage=melee::ActionOf(v,link,action.name,false,false);
        debitStage->serial=debitStage->episode=owner.move.episode;debitStage->witnessedPair=true;
        return;
    }
    Move phase{};
    if(same&&NextPlayerMelee(owner.move,owner.root,owner.last,action,selected,phase,performers)){
        phase.partnerRelative=relative(phase,true);
        auto outgoing=phase;outgoing.startFrame=positions.startFrame;outgoing.windupFrames=positions.windupFrames;
        outgoing.contactFrames=positions.contactFrames;
        if(publish(outgoing,&phase.serial)){
            RetainOwnerDodge(link,committedAt,phase.name);
            owner.move=phase;owner.last=action;owner.finisherHeld=false;owner.unreadableSince=0;owner.impactDeathAt=0;owner.coverAtDeath=false;
            owner.observedStageAt=committedAt;
            owner.finisherClock={TrackPhysicalFinisher(pair,action,phase)};
            outgoing.serial=phase.serial;
            NoteNativeVictim(link,scope,0,pair,outgoing,action,&receipt.camera);
            if(debitStage)*debitStage=phase;
            playerMeleeJournal.Note(phase,"owner-transitioned",link,0,nullptr,0,reportedPositions);
        }
    }else if(!place&&same&&owner.move.episode&&!owner.move.witnessedPair&&action.name!=melee::PlayerDodgeRoot&&InChain(owner.root,action)){
        ObservePhase(link,committedAt,action,stream,positions);
    }else{
        const bool opening=action.name==melee::PlayerDodgeRoot||
            (melee::PlayerMeleeName(action.name)&&!melee::DodgeDirection(action.name)&&action.name!=melee::DodgeBackCounter&&
             (!selected.Valid()||!selected.step));
        // The first selected enemy has its own episode and duration. Carry the
        // earlier opening only when stock selected the next step of that action.
        const bool lateTarget=!opening&&DirectInfectedFinish(action.name)&&selected.Valid()&&selected.step&&selected==action.lineage&&
            !(same&&owner.move.episode&&InChain(owner.root,action))&&AttachedInfectedFinisher(pair,action);
        if(!opening&&!lateTarget&&!debitStage&&!performers)return;
        const bool handoff=lateTarget&&action.name==NeckSlice&&melee::FreeSwing(owner.move)&&owner.pair.attacker==pair.attacker&&
            vr::Follows(action.lineage,owner.last.lineage);
        if(handoff||!owner.move.episode||EndOwner(link,committedAt,stream)){
            auto m=melee::ActionOf(v,link,action.name,false,false);m.witnessedPair=action.name!=melee::PlayerDodgeRoot;
            if(performers){m.performers=performers;m.witnessedPair=true;}
            m.partnerRelative=relative(m,false);
            if(handoff)m.precedingSwing=owner.move.episode;
            auto outgoing=m;outgoing.startFrame=positions.startFrame;outgoing.contactFrames=positions.contactFrames;
            m.episode=publish(outgoing,&m.serial);
            if(m.episode){
                RetainOwnerDodge(link,committedAt,m.name);
                owner={scope,committedAt,m,pair,action,action};
                owner.finisherClock.tracked=TrackPhysicalFinisher(pair,action,m);observing=true;
                outgoing.episode=m.episode;outgoing.serial=m.serial;
                NoteNativeVictim(link,scope,0,pair,outgoing,action,&receipt.camera);
                if(debitStage)*debitStage=m;
                HistoryFor(m).Note(m,"owner-started",link,0,debitStage?"physical melee debit identified the paired move":handoff?"infected selected during signed free swing":lateTarget?"first paired stage was the infected finisher":nullptr,0,reportedPositions);
            }
        }
    }
}
inline std::optional<Action> PhysicalDebitAction(const Pair& pair){
    const auto body=pair.attackerBody;
    if(body!=mem::Player(0)||!pair.attacker.Matches(body))return {};
    const auto observed=tw_player_paired::detail::Observe(mem::game,body);
    const auto instance=observed.action.live;
    std::uintptr_t definition{};Id move{};
    if(!instance||!observed.action.generation||!mem::Read(instance+0xe90,definition)||!definition||!mem::Read(definition,move)||!move)return {};
    const auto action=vr::AcceptedAction(instance,move);
    if(action.generation!=observed.action.generation||tw_player_dodge_root::CurrentDefinition(action)!=definition||
       tw_player_paired::detail::Observe(mem::game,body).action!=observed.action||
       body!=mem::Player(0)||!pair.attacker.Matches(body))return {};
    return action;
}
// The dispatch is authenticated against the physical attacker's seat before stock can retire the victim.
inline void ObservePhysicalDebit(guest_combat::EffectiveContact& hit,Id now,bool lethal){
    auto& sample=hit.ownerAction;
    const auto link=enemies::CurrentLink();
    const Id scope=enemies::scopeVersion.load();
    const auto body=mem::Player(0);
    const Pair actors{hit.copy.key,hit.copy.hostId,hit.local,hit.copy.actor,body,hit.victim};
    if(link.host||guest_combat::Scope(link)!=hit.scope||!melee::SameRoute(link,scope,now)||
       hit.projectile||hit.source!=hit.local.handle||native_join::practiceProfile||!r20_off_guard::Infected(hit.victim)||
       !hit.local.Matches(body)||!hit.copy.actor.Matches(hit.victim))return;
    const auto view=PlayerIdentityBinding(actors,0,link,scope,now);
    if(!view.key||view.key!=hit.copy.key||view.peerId!=hit.copy.hostId)return;
    if(!lethal){
        sample.scope=scope;sample.reason="physical action unavailable";
        const auto action=PhysicalDebitAction(actors);
        if(!action||!action->instance)return;
        sample.action=*action;
        const auto performers=melee::playerDodges.SupportsNativePairs(scope)?ObservePerformers(actors,*action,0):std::nullopt;
        const bool registered=performers||melee::PlayerMeleeName(action->name)||(guest_combat::TerminalMove(action->name)&&melee::playerDodges.SupportsDebitFinishers(scope));
        if(!view.alive||!view.peerAlive||!registered||melee::EnemyDirectedDodge(action->name)||
           melee::RecordedInfectedReaction(action->name)||action->name==melee::PlayerDodgeRoot){
            sample.reason="owner move outside paired melee catalogue";return;
        }
        sample.paired=(performers||CommittedContact(actors,*action,tw_player_dodge_root::CurrentDefinition(*action)))&&PhysicalDebitAction(actors)==action;
        sample.reason=sample.paired?"paired owner action observed":"native action does not name both hit actors";
        if(sample.paired&&hit.rawAmount<hit.initialHealth){
            std::lock_guard lock(ownerLock);
            if(owner.scope==scope&&owner.pair==actors&&owner.last==*action&&owner.move.episode&&owner.move.serial){
                sample.episode=owner.move.episode;sample.phase=owner.move.phase.index;sample.serial=owner.move.serial;
                sample.root=owner.move.phase.root;sample.previous=owner.move.phase.previous;
                sample.playerRole=owner.move.performers?owner.move.performers->player.role:2;
            }
        }
    }
    // A verified attack can be signed before the native debit returns. Its damage remains independently measured.
    if(sample.scope==scope&&sample.paired&&!sample.episode&&(lethal||hit.rawAmount>=hit.initialHealth)){
        Move stage{};
        ObserveCommittedOwner(link,scope,now,actors,view,sample.action,sample.action.lineage,melee::playerDodges,{},&stage);
        sample.episode=stage.episode;sample.phase=stage.phase.index;sample.root=stage.phase.root;
        sample.previous=stage.phase.previous;sample.serial=stage.serial;
        sample.playerRole=stage.performers?stage.performers->player.role:2;
        sample.reason=stage.episode?"signed physical melee stage":"physical stage could not be queued";
    }
    if(lethal){
        auto observed=melee::ActionOf(view,link,sample.action.name,false,false);
        observed.episode=sample.episode;observed.serial=sample.serial;observed.phase={sample.root,sample.previous,sample.phase};
        playerMeleeJournal.Note(observed,"owner-lethal-debit",link,0,sample.reason?sample.reason:"physical action unavailable",sample.action.name);
    }
}
template<class Stock,class Clock,class Find,class Bound>
std::uintptr_t CommitOwner(void* args,const vr::Descriptor& d,const nr_enemy::Link& link,Id scope,Stock stock,Clock clock,Find find,Bound bound,
                           melee::Messages& stream=melee::playerDodges){
    if(!d.a||d.a!=mem::Player(0))return stock();
    if(d.name==melee::BackHeadStabFinisher&&!stream.SupportsBackHeadStab(scope))return stock();
    const bool authored=melee::EnemyDirectedDodge(d.name);
    const bool free=!authored&&!d.b&&melee::FreeSwingName(d.name)&&stream.SupportsFreeSwing(scope);
    if(!authored&&!d.b&&!free)return stock();
    const auto attacker=guest_combat::Identify(d.a);
    if(!attacker.id)return stock();
    nr_enemy::View view{};Pair pair{};
    if(free){
        pair.attacker=attacker;pair.attackerBody=d.a;
        if(!FreeDescriptor(args,d,pair)||!bound(pair,clock()))return stock();
        const auto result=stock();
        const auto action=vr::AcceptedAction(result,d.name);
        const auto at=clock();
        if(!bound(pair,at)||!AttachedFreeSwing(pair,action))return result;
        std::lock_guard lock(ownerLock);
        if(owner.scope!=scope)ClearOwner();
        if(melee::FreeSwing(owner.move))FollowFreeAttacker(owner.pair,pair.attackerBody);
        if(owner.move.episode&&owner.pair==pair&&owner.last==action)return result;
        if(owner.move.episode&&!EndOwner(link,at,stream))return result;
        Move move{};move.name=d.name;move.episode=stream.Publish(scope,at,move,&move.serial);
        if(move.episode){
            owner={scope,at,move,pair,action,action};observing=true;
            playerMeleeJournal.Note(move,"owner-free-swing-started",link);
        }
        return result;
    }
    if(!authored){
        const auto defender=guest_combat::Identify(d.b);view=find(defender.id);
        pair={view.key,view.peerId,attacker,defender,d.a,d.b};
        if(!bound(pair,clock()))return stock();
    }
    vr::Lineage selected{};
    mem::Read(reinterpret_cast<std::uintptr_t>(args)+0x3c0,selected);
    // Capture the inputs before stock consumes them. An owner must subsequently
    // confirm the allocation against the physical player's current move.
    std::optional<infected_melee_frame::WindupFrames> windup;
    std::optional<infected_melee_frame::ContactFrames> contacts;
    std::uintptr_t contactDefinition{};
    // The signed dodge target may be chosen by stock during the call. Save
    // the two original inputs now and verify them against the returned actors.
    const char* dodgeInputs=nullptr;
    if(authored&&(!selected.Valid()||!selected.step)){
        dodgeInputs="peer lacks dodge inputs";
        if(stream.SupportsDodgeFrames(scope)){
            dodgeInputs="original locators unavailable";
            if(mem::Read(reinterpret_cast<std::uintptr_t>(args),contactDefinition))
                contacts=infected_melee_frame::ReadContactInputs(reinterpret_cast<std::uintptr_t>(args));
        }
    }
    else if(infected_melee_frame::KnifeWindup(d.name)&&stream.SupportsWindupFrames(scope)&&(r20_off_guard::Infected(pair.defenderBody)||
            (!link.host&&enemy_animation::Family(pair.defenderBody)==2&&melee::victimRoots.SupportsHumanMelee(scope))))
        windup=infected_melee_frame::ReadWindup(reinterpret_cast<std::uintptr_t>(args),pair.attackerBody,pair.defenderBody);
    else if(!authored&&!infected_melee_frame::KnifeWindup(d.name)&&
            (d.name==melee::DodgeBackCounter?stream.SupportsDodgeCounterFrames(scope):stream.SupportsContactFrames(scope))&&
            mem::Read(reinterpret_cast<std::uintptr_t>(args),contactDefinition)){
        const auto descriptor=reinterpret_cast<std::uintptr_t>(args);
        if(r20_off_guard::Infected(pair.defenderBody))
            contacts=infected_melee_frame::ReadContactFrames(descriptor,pair.attackerBody,pair.defenderBody);
        else if(HumanPlayerContact(pair.defenderBody,scope,d.name,!link.host&&stream.SupportsPairedContact(scope)))
            contacts=infected_melee_frame::ReadHumanContactFrames(descriptor,pair.attackerBody,pair.defenderBody);
    }
    const auto result=stock();
    if(!result)return result;
    const auto action=vr::AcceptedAction(result,d.name);
    if(d.name==melee::BackHeadStabFinisher&&!AttachedInfectedFinisher(pair,action))return result;
    if(authored){
        const auto defender=SelectedDodgeEnemy(action,attacker,d.a);
        if(!defender.id)return result;
        view=find(defender.id);
        pair={view.key,view.peerId,attacker,defender,d.a,mem::Resolve(defender.handle)};
        if(contacts){
            if(!vr::NoActor(d.defender)&&!vr::SameHandle(d.defender,defender.handle))
                dodgeInputs="initial target differs";
            else if(!r20_off_guard::Infected(pair.defenderBody)&&(link.host||!SignedHumanTarget(pair.defenderBody,scope)))
                dodgeInputs="selected target outside negotiated dodge route";
            else if(!infected_melee_frame::ContactInputsMatchActors(*contacts,pair.attackerBody,pair.defenderBody))
                dodgeInputs="locators outside actor bounds";
            else dodgeInputs=nullptr;
            if(dodgeInputs)contacts.reset();
        }
    }
    const auto committedAt=clock();
    if(bound(pair,committedAt)&&(!authored||SelectedDodgeEnemy(action,attacker,d.a)==pair.defender)){
        melee_trace::Track(0,pair.attackerBody,pair.attacker.id,pair.attacker.handle.generation,action.instance,action.generation);
        melee_trace::Track(2,pair.defenderBody,pair.defender.id,pair.defender.handle.generation);
        auto positions=MeleeBodyPositions(link,scope,pair,0,d.name,action);
        if(windup&&action.instance&&action.generation&&pair.attackerBody==mem::Player(0)&&
           Current(pair)==action&&pair.defender.Matches(pair.defenderBody))positions.windupFrames=windup;
        if(contacts&&action.name==d.name&&CommittedContact(pair,action,contactDefinition))positions.contactFrames=contacts;
        if(authored&&(!selected.Valid()||!selected.step))positions.dodgeInputEvidence=positions.contactFrames?
            "original inputs confirmed":dodgeInputs?dodgeInputs:"returned action or actors changed";
        if(stream.SupportsInfectedFrames(scope))positions.startFrame=InfectedStartFrame(pair,action);
        ObserveCommittedOwner(link,scope,committedAt,pair,view,action,selected,stream,positions);
    }
    return result;
}
#include "pending_finisher_intro.inl"
inline void (*soloBirth)(void*,std::uintptr_t){};
inline std::uintptr_t CommitImplementation(void* args){
    const auto saved=GetLastError();auto after=saved;
    const auto stock=[&]{SetLastError(saved);const auto result=human_melee_trace::Constructor(args,original);after=GetLastError();return result;};
    if(native_join::practiceProfile){SetLastError(saved);return original(args);}
    if(!enemies::worldActive.load()){
        // Solo uses the direct constructor. The paired wrapper also runs contest and successor logic.
        SetLastError(saved);
        const auto result=original(args);
        if(result&&soloBirth){
            const auto error=GetLastError();
            soloBirth(args,result);
            SetLastError(error);
        }
        return result;
    }
    // The existing shared stock commit already covers all native selectors.
    // Its failed-selection result releases the caller without creating an action.
    if(engaged::selectionGate){
        melee_trace::ErrorState preserve;
        if(engaged::selectionGate(reinterpret_cast<Id>(args)))return 0;
    }
    if(BlockPendingIntro(args)){SetLastError(saved);return 0;}
    auto d=vr::ReadDescriptor(args,true);
    const auto scope=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();
    if(!d.a&&!link.host&&melee::playerDodges.SupportsNativePairs(scope)){
        std::uintptr_t def{};Id name{};
        if(mem::Read(reinterpret_cast<std::uintptr_t>(args),def)&&mem::Read(def,name))
            d=vr::ReadDescriptor(args,true,0,name);
        if(!d.b||d.b==mem::Player(1)||(!r20_off_guard::Infected(d.b)&&
           !(melee::playerDodges.SupportsPairedContact(scope)&&SignedHumanTarget(d.b,scope))))d={};
    }
    if(!d.a||d.a!=mem::Player(0)){
        human_melee_trace::Declined("player owner selector requires the physical player first");
        SetLastError(saved);return human_melee_trace::Constructor(args,original);
    }
    if(shield_trace::enabled&&d.b){
        melee_trace::ErrorState preserve;
        const auto target=guest_combat::Identify(d.b);
        if(target.handle.slot==d.defender.slot&&target.handle.generation==d.defender.generation)
            shield_trace::Mark(shield_trace::Selected,target,GetTickCount64(),0,d.name);
    }
    const auto grab=SelectGrab(args,scope,link.host,true);
    const auto result=CommitOwner(args,d,link,scope,stock,[]{return GetTickCount64();},enemies::FindLocal,
        [&](const Pair& pair,Id at){return PlayerBound(pair,0,link,scope,at);});
    GrabReturn(grab,result);
    SetLastError(after);return result;
}
inline std::uintptr_t __fastcall Commit(void* args){
    const auto sprintPress=grapple_rescue::SprintAtMoveEntry(args);
    human_melee_trace::Selection trace(human_melee_trace::Route::Direct,args);
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::Commit,mt::Word(args),0,0,0,_ReturnAddress(),mt::Active(mt::Commit)?(mt::SelectedSubject(mt::Word(args))):-1);
    mt::Chosen(edge,mt::Word(args));
    const auto result=deadly_bite::Construct(args,&CommitImplementation);
    if(args&&!native_join::practiceProfile){
        melee_trace::ErrorState preserve;
        std::array<mem::Handle,2> seats{};
        Id def{},move{};
        const auto at=reinterpret_cast<Id>(args);
        if(mem::Read(at+8,seats)&&vr::SameHandle(seats[0],mem::Seat(0))&&mem::Read(at,def)&&def&&mem::Read(def,move)){
            const auto a=guest_combat::Identify(mem::Resolve(seats[0])),b=guest_combat::Identify(mem::Resolve(seats[1]));
            unsigned generation{};
            if(result)mem::Read(result+0x94,generation);
            if(a.id&&b.id)carry::attempt.store({enemies::scopeVersion.load(),GetTickCount64(),a.id,a.handle.generation,
                b.id,b.handle.generation,move,generation,result!=0});
        }
    }
    if(grapple_rescue::observePhysicalCommit)grapple_rescue::observePhysicalCommit(args,result,sprintPress);
    return edge.Result(result);
}
using FindMove=r24_melee_owner::FindFn;
inline FindMove originalPlayerFind{};
namespace participants=player_melee_participants;
struct Continuation {
    std::uintptr_t params{},action{};
    nr_enemy::Link link{};Id scope{};Pair pair{};
    participants::Copies copied{};participants::State state{participants::State::Unavailable};
    participants::PartnerRole role{participants::PartnerRole::Attacker};
};
inline r21_enemy_evaluation::FiberValues<Continuation> continuations;
inline std::atomic<Id> continuationsRepaired{},continuationsRefused{},deadTargetContinuations{};
inline void Copied(std::uintptr_t row,std::uintptr_t source){
    grapple_rescue::search::AfterCopy(row);
    if(vr::expected.Any()){
        auto* enemy=const_cast<vr::Replay*>(vr::expected.Current());
        if(enemy&&enemy->copied.row==row)enemy->copied.source=source;
    }
    if(continuations.Any()){
        auto* c=const_cast<Continuation*>(continuations.Current());
        if(c&&c->copied.row==row)c->copied.source=source;
    }
    if(!replay.Any())return;
    auto* r=const_cast<Replay*>(replay.Current());
    if(r&&r->copied.row==row)r->copied.source=source;
}
template<class Bound,class Prepare,class Find>
std::optional<std::uint8_t> FindForInfected(vr::Replay& enemy,void* params,void* output,Bound bound,Prepare prepare,Find find){
    const auto error=GetLastError();
    const auto at=reinterpret_cast<std::uintptr_t>(params);
    if(!participants::OwnScriptArgs(at,enemy.searchArgs)){SetLastError(error);return {};}
    if(enemy.searchSample)enemy.searchSample->argument=infected_melee_frame::ReadWorldInput(enemy.searchArgs[3]);
    enemy.searchArgs=nullptr;enemy.preparedOpening=nullptr;enemy.framedSelection=nullptr;
    const auto status=participants::PreparePair(at,enemy.pair,enemy.move.name,enemy.copied,bound,prepare,
                                                participants::PartnerRole::Defender);
    enemy.repairedDefender=status==participants::State::Repaired;
    if(status==participants::State::Unavailable)enemy.refusal=enemy.copied.refusal;
    else if(auto* sample=enemy.searchSample){
        const auto rows=participants::Roles(at+0x40);
        const auto offset=participants::snapshot::LocatorOffset;
        if(rows.attacker)sample->attackerRow=infected_melee_frame::ReadWorldInput(rows.attacker+offset);
        if(rows.defender)sample->defenderRow=infected_melee_frame::ReadWorldInput(rows.defender+offset);
    }
    SetLastError(error);
    if(status==participants::State::Unavailable)return std::uint8_t{0};
    const auto chosen=find(params,output);
    if(enemy.searchSample)enemy.searchSample->selected=chosen!=0;
    if(!chosen)enemy.refusal="native move search declined the prepared participants";
    else if(output&&!enemy.entered)enemy.refusal="native move search returned a selection without a matching commit";
    if(chosen&&output&&(vr::OwnerOpening(enemy.move,enemy.idleSwing!=nullptr)||melee::ValidRunnerInputFrames(enemy.move)))
        enemy.preparedOpening=output;
    // R159: any other signed stage with both owner inputs. The r157 single-start guard
    // stays limited to the prepared openings and first strikes above.
    else if(chosen&&output&&melee::UsableNpcInputFrames(enemy.move))enemy.framedSelection=output;
    return chosen;
}
// A script search that is not our replay. Without its attacker there is no move to
// start: answer "no move", which the script accepts from every search.
inline std::uint8_t FindScriptMove(void* params,void* output){
    namespace search=grapple_rescue::search;
    const auto error=GetLastError();
    const auto at=reinterpret_cast<std::uintptr_t>(params);
    const auto* rescue=grapple_rescue::ThisSelection();
    // A rescue restores its helper itself.
    if(!at||!search::stockAttackerRow||(rescue&&rescue->searchList==at+0x40)){
        SetLastError(error);return originalPlayerFind(params,output);
    }
    const auto isPartner=[](std::uintptr_t actor){return actor&&actor==mem::Player(1)&&actor!=mem::Player(0);};
    if(participants::PreparationLosesPartner(at,search::stockAttackerRow,isPartner,r24_melee_owner::originalPrepare)){
        ++grapple_rescue::scriptPartnerSearchesDeclined;SetLastError(error);return 0;
    }
    SetLastError(error);return originalPlayerFind(params,output);
}
inline std::uint8_t FindPlayerMoveImplementation(void* params,void* output){
    namespace parts=player_melee_participants;
    if(vr::expected.Any()){
        auto* enemy=const_cast<vr::Replay*>(vr::expected.Current());
        if(enemy){
            auto found=FindForInfected(*enemy,params,output,[&]{return vr::Authority(enemy)==melee::Playback::PartnerDefender;},
                                       r24_melee_owner::originalPrepare,originalPlayerFind);
            if(found)return *found;
        }
    }
    if(!replay.Any())return FindScriptMove(params,output);
    const auto error=GetLastError();auto* r=const_cast<Replay*>(replay.Current());
    const auto at=reinterpret_cast<std::uintptr_t>(params);
    if(!r||!parts::OwnScriptArgs(at,r->searchArgs)){
        SetLastError(error);return FindScriptMove(params,output);
    }
    r->searchArgs=nullptr; // A nested script call owns a different argument array.
    const auto ordered=NativeOrder(r->pair,InfectedFirst(r->move));
    const auto selectedName=InfectedFirst(r->move)?r->move.performers->infected.move:r->move.name;
    const auto status=parts::PreparePair(at,ordered,selectedName,r->copied,
        [&]{return PlayerBound(r->pair,1,r->link,r->scope,GetTickCount64());},r24_melee_owner::originalPrepare,
        melee::FreeSwing(r->move)?parts::PartnerRole::SoleAttacker:InfectedFirst(r->move)?parts::PartnerRole::Defender:parts::PartnerRole::Attacker);
    r->missingParticipants=status==parts::State::Unavailable;r->repairedParticipants=status==parts::State::Repaired;
    SetLastError(error);
    if(r->missingParticipants)return 0;
    const auto found=originalPlayerFind(params,output);
    if(found&&output&&(r->move.performers||melee::FreeSwing(r->move)||r->move.precedingSwing||r->move.windupFrames||r->move.contactFrames||
       (!r->move.phase.index&&r->move.witnessedPair&&melee::EnemyDirectedDodge(r->move.name))))r->selectedOpening=output;
    if(!found)r->refusal=r->move.performers?"signed definitions or clips unavailable to the native selector":"native move search declined the prepared participants";
    return found;
}
inline std::uint8_t __fastcall FindPlayerMove(void* params,void* output){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::ScriptFind,mt::Word(params),mt::Word(output),0,0,_ReturnAddress(),mt::Active(mt::ScriptFind)?(mt::SearchSubject(mt::Word(params))):-1);
    mt::SearchInputs(edge,mt::Word(params));
    auto* rescue=grapple_rescue::ThisSelection();
    const bool own=rescue&&!rescue->entered&&participants::OwnScriptArgs(mt::Word(params),rescue->args);
    if(own)rescue->searched=rescue->entered=true;
    // A nested script cursor must not inherit the outer rescue's final-read guard.
    grapple_rescue::search::ScopedList nested(own?nullptr:rescue,0);
    auto result=own?grapple_rescue::search::Find(*rescue,params,output,&FindPlayerMoveImplementation):
                    FindPlayerMoveImplementation(params,output);
    if(own){
        mt::ErrorState preserve;
        rescue->entered=false;
        rescue->witness.found=result!=0;
        rescue->witness.after=grapple_rescue::search::Roles(*rescue,participants::Roles(mt::Word(params)+0x40));
        if(result&&grapple_rescue::Selected(*rescue,output)){
            rescue->selected=output;
            if(rescue->selectedEntry)rescue->selectedEntry(rescue->binding,rescue->attempt);
        }else result=0;
    }
    namespace successor=grapple_rescue::successors;
    if(const auto* solo=successor::victimScript.Any()?successor::victimScript.Current():nullptr;
       solo&&participants::OwnScriptArgs(mt::Word(params),solo->arguments)){
        mt::ErrorState preserve;solo->searched=true;
        if(result){
            solo->check.gate=grapple_rescue::VictimDescriptor(solo->check,solo->cast,solo->move,output);
            if(solo->check.gate)result=0;
            else solo->selected=output;
        }
    }
    if(result)mt::Chosen(edge,mt::Word(output));
    return edge.Result(result);
}
inline void __fastcall PrepareContinuation(void* raw){
    auto& c=*static_cast<Continuation*>(raw);
    const auto bound=[&]{
        const auto* tick=player_feedback::activeAction.Current();
        return continuations.Current()==&c&&tick&&tick->action==c.action&&
            participants::OwnContinuation(c.params,c.action)&&PlayerBound(c.pair,1,c.link,c.scope,GetTickCount64());
    };
    c.state=participants::PreparePair(c.params,c.pair,0,c.copied,bound,r24_melee_owner::originalPrepare,c.role);
}
inline bool ConfirmedContinuationDeath(const Continuation& c){
    const auto& p=c.pair;
    const auto v=enemies::FindActor(p.defender);
    if(!v.key||v.key!=p.enemy||!p.peer||v.peerId!=p.peer||!v.paired||v.friendly||
       !((v.peerKilled&&!v.peerAlive)||(v.killed&&!v.alive)))return false;
    // A late movement packet cannot revive a target. Match the active run and the two
    // seats even if the last motion update is too old to start another live move.
    const auto link=enemies::channel.Raw();
    if(native_join::practiceProfile||!enemies::worldActive.load()||!native_join::shared.actorAllowed.load()||
       enemies::scopeVersion.load()!=c.scope||!link.enabled||!link.connected||!link.hostBoot||!link.joinBoot||
       link.host!=c.link.host||!link.Same(c.link)||link.run!=v.key.run||link.encounter!=v.key.encounter)return false;
    const auto binding=animation::publishedBinding.load();
    if(!binding||binding->place.start!=link.run||binding->local!=mem::Seat(0)||binding->partner!=mem::Seat(1))return false;
    const auto physical=mem::Resolve(binding->local);
    return physical&&physical!=p.attackerBody&&physical!=p.defenderBody&&mem::Resolve(binding->partner)==p.attackerBody&&
        p.attackerBody!=p.defenderBody&&p.attacker.Matches(p.attackerBody)&&p.defender.Matches(p.defenderBody);
}
inline bool FreeContinuationOwner(Continuation& c);
inline std::atomic<Id> unsignedInfectedFinishersDeferred{};
inline constexpr char SignedFinisherWait[]="infected finisher deferred to the signed player phase";

template<class Bound>
inline bool DeferInfectedFinisher(void* output,const Pair& p,Bound bound){
    if(!output||p.attackerBody!=mem::Player(1)||p.attackerBody==mem::Player(0)||
       p.defenderBody==mem::Player(0)||!r20_off_guard::Infected(p.defenderBody))return false;
    const auto at=reinterpret_cast<std::uintptr_t>(output);
    std::uintptr_t definition{};
    std::array<mem::Handle,4> roles{};
    if(!mem::Read(at,definition)||!mem::Read(at+8,roles)||!vr::SameHandle(roles[0],p.attacker.handle)||
       (!vr::NoActor(roles[1])&&!vr::SameHandle(roles[1],p.defender.handle))||
       !vr::NoActor(roles[2])||!vr::NoActor(roles[3]))return false;
    Id move{};
    return definition&&mem::Read(definition,move)&&melee::PlayerMeleeName(move)&&FinisherStage(move,definition)&&bound()&&
           p.attacker.Matches(mem::Player(1))&&p.defender.Matches(p.defenderBody);
}
inline std::uint8_t FindContinuationImplementation(void* params,void* output){
    const auto saved=GetLastError();
    const auto stock=[&]()->std::uint8_t{
        if(!participants::CanSelectSoloContinuation(reinterpret_cast<std::uintptr_t>(params),r24_melee_owner::originalPrepare)){
            ++continuationsRefused;SetLastError(saved);return 0;
        }
        SetLastError(saved);return originalPlayerFind(params,output);
    };
    const auto* tick=player_feedback::activeAction.Any()?player_feedback::activeAction.Current():nullptr;
    const auto at=reinterpret_cast<std::uintptr_t>(params);
    if(!tick||!participants::OwnContinuation(at,tick->action))return stock();
    Continuation solo{at,tick->action};
    if(FreeContinuationOwner(solo)){
        // Stock preparation can clear the only actor before the selector reads it.
        // This also runs inside a signed opening, before the first tick returns.
        solo.role=participants::PartnerRole::SoleAttacker;
        continuations.Within(&solo,&PrepareContinuation,&solo);
        if(solo.state==participants::State::Unavailable){++continuationsRefused;SetLastError(saved);return 0;}
        if(solo.state==participants::State::Repaired)++continuationsRepaired;
        const auto found=stock();const auto after=GetLastError();
        if(!found||!output){SetLastError(after);return found;}
        std::array<mem::Handle,4> roles{};
        const bool sameSolo=mem::Read(reinterpret_cast<std::uintptr_t>(output)+8,roles)&&
            roles[0].generation==solo.pair.attacker.handle.generation&&mem::Resolve(roles[0])==solo.pair.attackerBody&&vr::NoActor(roles[1])&&vr::NoActor(roles[2])&&vr::NoActor(roles[3])&&
            PlayerBound(solo.pair,1,solo.link,solo.scope,GetTickCount64());
        SetLastError(after);return sameSolo?found:0;
    }
    const auto rows=participants::Roles(at+0x40);
    const auto partner=mem::Player(1);
    mem::Handle attack{},target{};
    if(!partner||!rows.attacker||!mem::Read(rows.attacker+participants::snapshot::HandleOffset,attack)||
       mem::Resolve(attack)!=partner||!mem::Read(rows.defender+participants::snapshot::HandleOffset,target))return stock();
    const auto enemy=mem::Resolve(target);
    if(!enemy||enemy==partner||enemy==mem::Player(0))return stock();
    const auto attacker=guest_combat::Identify(partner),defender=guest_combat::Identify(enemy);
    const auto view=enemies::FindActor(defender);
    Continuation c{at,tick->action,enemies::CurrentLink(),enemies::scopeVersion.load(),{view.key,view.peerId,attacker,defender,partner,enemy}};
    if(!PlayerBound(c.pair,1,c.link,c.scope,GetTickCount64())){
        if(!ConfirmedContinuationDeath(c))return stock();
        ++deadTargetContinuations;SetLastError(saved);return 0;
    }
    // The stock caller copied these two identities from its action. Preparation can replace the private
    // attacker row with an empty partner snapshot, even when the outer search already succeeded.
    continuations.Within(&c,&PrepareContinuation,&c);
    if(c.state==participants::State::Unavailable){++continuationsRefused;SetLastError(saved);return 0;}
    if(c.state==participants::State::Repaired)++continuationsRepaired;
    const auto found=stock();const auto after=GetLastError();
    if(found&&DeferInfectedFinisher(output,c.pair,[&]{
        const auto* live=player_feedback::activeAction.Current();
        return live&&live->action==c.action&&participants::OwnContinuation(at,c.action)&&PlayerBound(c.pair,1,c.link,c.scope,GetTickCount64());
    })){
        ++unsignedInfectedFinishersDeferred;
        // The action tick can run off the encounter callback. Only journal
        // a replay that this fiber itself owns; the status count covers other ticks.
        const auto* signedRequest=replay.Any()?replay.Current():nullptr;
        if(signedRequest&&signedRequest->scope==c.scope&&signedRequest->pair==c.pair)
            playerMeleeJournal.Note(signedRequest->move,"copy-finisher-deferred",c.link,0,SignedFinisherWait);
        SetLastError(after);return 0;
    }
    SetLastError(after);return found;
}
inline std::uint8_t __fastcall FindContinuation(void* params,void* output){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::AutoFind,mt::Word(params),mt::Word(output),0,0,_ReturnAddress(),mt::Active(mt::AutoFind)?(mt::SearchSubject(mt::Word(params))):-1);
    mt::SearchInputs(edge,mt::Word(params));
    const auto result=FindContinuationImplementation(params,output);
    if(result)mt::Chosen(edge,mt::Word(output));
    return edge.Result(result);
}
template<class Read,class Bound,class Clock>
inline bool AdoptPlayingFinisher(Replay& r,Read read,Bound bound,Clock clock){
    if(r.previous.instance||r.move.phase.index||!r.move.witnessedPair||!PresentationFinisher(r.move.name))return false;
    const auto live=read();
    if(!live||live->name!=r.move.name||!AttachedInfectedFinisher(r.pair,*live)||!bound()||read()!=live)return false;
    r.result=*live;r.entered=r.decided=r.existingFinisher=true;r.acceptedAt=clock();
    return true;
}
inline void __fastcall Submit(void* raw){
    auto& r=*static_cast<Replay*>(raw);
    if(replay.Current()!=&r||!r17_perception::CanUseProcessManager(mem::game)||!r15_context::OwnsIdleFrame()||!Allowed(r))return;
    if(melee::FreeSwing(r.move)){
        const auto live=Current(r.pair);
        if(!live)return;
        if(live->instance){
            if(live->name==r.move.name&&*live!=mirror.previousFree&&AttachedFreeSwing(r.pair,*live)&&Current(r.pair)==live){
                r.entered=r.decided=true;r.result=*live;r.acceptedAt=GetTickCount64();
            }
            return;
        }
    }
    if(!r.move.performers&&AdoptPlayingFinisher(r,[&]{return StageCopy(r);},[&]{return Allowed(r);},GetTickCount64))return;
    if(!r.previous.instance&&SignedFinisher(r.move.name)&&r20_off_guard::Infected(r.pair.defenderBody)){
        const auto active=StageCopy(r);
        if(!active||CompetingFinisher(*active,r.move)||
           (active->instance&&active->name==r.move.name))return;
    }
    if(!r.previous.instance&&!r.move.phase.index&&r.move.witnessedPair&&melee::EnemyDirectedDodge(r.move.name)){
        const auto live=StageCopy(r);
        if(live&&live->name==r.move.name&&SoleSelectedEvasion(r.pair,*live)&&Allowed(r)&&StageCopy(r)==live){
            r.result=*live;r.entered=r.decided=r.existingEvasion=true;r.acceptedAt=GetTickCount64();return;
        }
    }
    if(!InfectedFirst(r.move)&&!melee::EnemyDirectedDodge(r.move.name)){
        if(const auto* reason=melee_strike_guard::CheckCopy(r.pair.attacker.handle,r.pair.attackerBody)){
            r.refusal=reason;r.decided=false;return;
        }
    }
    enemies::Game game{r.context};
    const auto ordered=NativeOrder(r.pair,InfectedFirst(r.move));
    const auto locatorCaller=_ReturnAddress();
    const auto frame=[&]{
        melee_trace::Call locatorTrace(melee_trace::ObjectLocator,ordered.attackerBody,ordered.attacker.id,0,0,locatorCaller);
        return locatorTrace.Result(game.Call(encounter_join_pin::ObjectLocator,1,&ordered.attacker.id));
    }();
    if(!frame||game.Faulted()||!Allowed(r))return;
    constexpr encounter_start_pin::Target start{"start-melee-action",0xe79ec0,40,0x716ef03ff791eac9ULL};
    const std::array<Id,8> args{ordered.attacker.id,ordered.defender.id,InfectedFirst(r.move)?r.move.performers->infected.move:r.move.name,frame,0,0,0,0};
    const auto source=r.move.witnessedPair&&!r.move.ended&&r.move.startFrame&&r20_off_guard::Infected(r.pair.defenderBody)?
                      r.move.startFrame:std::nullopt;
    DWORD stockError{};
    if(!infected_melee_frame::StartCopy(frame,r.pair.attackerBody,r.pair.defenderBody,mem::Player(0),source,r.usedInfectedFrame,
        [&]{return Allowed(r);},[&]{
            if((r.humanStart&&r.humanStart->Blocked())||!melee_strike_guard::ClaimStart(r.nativeStartIssued)){
                r.refusal="waiting for the issued signed stage to appear on its controller";return;
            }
            r.searchArgs=args.data();
            r.scriptCalled=true;
            melee_trace::Call startTrace(melee_trace::NativeStart,ordered.attackerBody,args[0],args[1],args[2],_ReturnAddress());
            startTrace.Data(melee_trace::Order,r.move.serial,r.move.episode,r.move.phase.previous,r.move.phase.index,r.move.name,3);
            r.startEvidence.scriptResult=startTrace.Result(game.Call(start,args.size(),args.data()));
            stockError=GetLastError();r.startEvidence.scriptFault=game.Faulted();r.searchArgs=nullptr;
        }))return;
    SetLastError(stockError);
    if(r.repairedParticipants)HistoryFor(r.move).Note(r.move,"copy-attacker-restored",r.link);
    if(r.restoredTarget)HistoryFor(r.move).Note(r.move,"copy-dodge-target-restored",r.link);
    if(r.replacedDodgeTarget){
        ++dodgeTargetsReplaced;
        HistoryFor(r.move).Note(r.move,"copy-dodge-target-replaced",r.link,0,DodgeTargetReplaced);
    }
    if(r.dodgeReplacementRefusal){
        ++dodgeTargetReplacementRefusals;
        lastDodgeTargetReplacementRefusal=r.dodgeReplacementRefusal;
        HistoryFor(r.move).Note(r.move,"copy-dodge-target-replacement-refused",r.link,0,r.dodgeReplacementRefusal);
    }
    if(!r.missingParticipants&&!r.entered&&!game.Faulted())r.decided=true; // The native script can reject its inputs before the common commit.
    if(r.decided&&!r.result.instance&&!r.refusal)r.refusal="script returned before the common constructor";
}
struct ContactLease {nr_enemy::Link link{};Id scope{},until{};Pair pair{};Action root{};bool exact{};};
inline std::mutex contactLock;
inline ContactLease lease;
using ImpactRootMode=tw_player_root_owner::RootMode;
struct PartnerImpact {
    Id session{};
    infected_melee_draw::Proof proof{};
    ImpactRootMode mode{ImpactRootMode::Blocked};
    bool afterDeath{};
    bool operator==(const PartnerImpact&)const=default;
};
inline PartnerImpact partnerImpact;
inline Id nextImpactEpoch{},impactUntil{};
inline std::atomic<Id> impactEpoch{};

inline ImpactRootMode PartnerImpactMode(std::uintptr_t definition,Id name){
    Id type{},declared{};
    if(!infected_melee_draw::ImpactDefinition(definition,name)||!mem::Read(definition,declared)||
       declared!=name||!mem::Read(definition+0x10,type))return ImpactRootMode::Blocked;
    if(name==nr_runner::Sid("switchblade-light-attack-1-hit-inf")||name==nr_runner::Sid("switchblade-light-attack-2-hit-inf")||
       name==nr_runner::Sid("switchblade-light-attack-3-hit-inf")||name==nr_runner::Sid("switchblade-light-attack-4-hit-inf"))
        return type==nr_runner::Sid("melee-player-synced-hit")?ImpactRootMode::KnifeImpact:ImpactRootMode::Blocked;
    return type==infected_melee_draw::ContextualImpactKind?ImpactRootMode::CoverImpact:ImpactRootMode::Blocked;
}

// Only the displayed attacker's world position follows the owner. Both authored
// tracks, the infected's local controller and all damage still run in stock.
inline PartnerImpact SelectedPartnerImpact(const nr_enemy::Link& link,const Mirror& copy,const Action* current){
    const auto& m=copy.last;
    const auto& p=copy.pair;
    if(!current||copy.closed||copy.terminal.ended||!copy.scope||!m.episode||m.episode!=copy.episode||
       !link.connected||!link.enabled||p.enemy.run!=link.run||p.enemy.encounter!=link.encounter||
       !melee::ValidContactFrames(m)||current->name!=m.name||!copy.accepted.instance||
       copy.accepted.name!=m.name||!copy.OwnsCopy(*current)||!p.enemy||!p.peer||
       (link.host?m.hostId:m.guestId)!=p.enemy.id||(link.host?m.guestId:m.hostId)!=p.peer||
       p.enemy.spawner!=m.spawner||p.enemy.occurrence!=m.ordinal||p.defender.id!=p.enemy.id||
       p.attacker.id==p.defender.id||!r20_off_guard::Infected(p.defenderBody))return {};
    const auto def=tw_player_dodge_root::CurrentDefinition(copy.accepted);
    const auto mode=PartnerImpactMode(def,m.name);
    if(mode==ImpactRootMode::Blocked)return {};
    const auto session=tw_player_native::publicSession.load(std::memory_order_acquire);
    if(!session||session->host!=link.hostBoot||session->guest!=link.joinBoot)return {};
    return {session->serial,{copy.scope,m.episode,1,p,copy.accepted,infected_melee_draw::Kind::Impact,link.host,m.phase.index,def},mode};
}
inline bool AttachedPartnerImpact(const infected_melee_draw::Proof& p,bool allowReplacement){
    const auto actor=p.pair.attackerBody;
    const auto local=mem::Player(0);
    const auto enemy=p.pair.defenderBody;
    if(!enemies::worldActive.load()||p.scope!=enemies::scopeVersion.load()||!native_join::shared.actorAllowed.load()||
       p.seat!=1||!actor||!local||local==actor||local==enemy||mem::Player(1)!=actor)return false;
    const auto physical=tw_player_paired::detail::Observe(mem::game,local,true);
    if(physical.state==tw_player_paired::State::Unverified)return false;
    const auto action=infected_melee_draw::CurrentHandle(mem::game,enemy);
    if(!action.generation||physical.action.live==mem::Resolve(action)||
       std::any_of(physical.rows.begin(),physical.rows.end(),[&](const auto& row){
           return row.process.live==actor||row.process.live==enemy;
       }))return false;
    if(!infected_melee_draw::Attached(mem::game,p,enemy,allowReplacement)||!native_join::shared.actorAllowed.load()||
       !enemies::worldActive.load()||p.scope!=enemies::scopeVersion.load()||
       mem::Player(0)!=local||physical!=tw_player_paired::detail::Observe(mem::game,local,true)||
       !vr::SameHandle(action,infected_melee_draw::CurrentHandle(mem::game,enemy)))return false;
    return true;
}
inline tw_player_root_owner::RootAccess PartnerImpactRoot(std::uintptr_t actor,Id now,Id session,bool held=true) noexcept{
    const auto epoch=impactEpoch.load(std::memory_order_acquire);
    if(!epoch)return {};
    PartnerImpact copy{};
    {
        std::unique_lock guard(contactLock,std::try_to_lock);
        if(!guard||impactEpoch.load()!=epoch||partnerImpact.session!=session||now>=impactUntil||
           (!held&&!partnerImpact.afterDeath))return {};
        copy=partnerImpact;
    }
    if(actor!=copy.proof.pair.attackerBody||!AttachedPartnerImpact(copy.proof,!copy.afterDeath)||
       PartnerImpactMode(copy.proof.impactDefinition,copy.proof.action.name)!=copy.mode||
       impactEpoch.load(std::memory_order_acquire)!=epoch)return {};
    return {copy.mode,epoch,{},copy.afterDeath};
}
inline std::atomic<std::uintptr_t> targetBody{};
inline std::atomic<std::uintptr_t> freeInstance{};
inline bool HasPartnerLease(){return targetBody.load()||freeInstance.load()||impactEpoch.load();}
inline bool OwnsFreeTick(std::uintptr_t instance,Id now){
    if(!instance||instance!=freeInstance.load(std::memory_order_acquire))return false;
    ContactLease snapshot;{std::lock_guard lock(contactLock);snapshot=lease;}
    return snapshot.until>=now&&!snapshot.pair.enemy&&snapshot.root.instance==instance&&
        PlayerBound(snapshot.pair,1,snapshot.link,snapshot.scope,now)&&AttachedFreeSwing(snapshot.pair,snapshot.root)&&
        Current(snapshot.pair)==snapshot.root;
}
inline bool FreeContinuationOwner(Continuation& c){
    const auto* opening=replay.Any()?replay.Current():nullptr;
    if(opening&&opening->entered&&opening->selectedOpening&&melee::FreeSwing(opening->move)){
        const auto row=participants::Roles(c.params+0x40,true).attacker;
        mem::Handle input{};
        if(row&&mem::Read(row+participants::snapshot::HandleOffset,input)&&
           (input.slot==opening->pair.attacker.handle.slot||vr::NoActor(input)||
            participants::Owned(row,opening->pair.attacker,opening->pair.attackerBody))){
            c.pair=opening->pair;c.link=opening->link;c.scope=opening->scope;return true;
        }
    }
    if(!c.action||freeInstance.load(std::memory_order_acquire)!=c.action)return false;
    ContactLease observed;
    {std::lock_guard guard(contactLock);observed=lease;}
    if(observed.root.instance!=c.action||observed.pair.enemy||!AttachedFreeSwing(observed.pair,observed.root)||
       Current(observed.pair)!=observed.root||freeInstance.load(std::memory_order_acquire)!=c.action)return false;
    c.pair=observed.pair;c.link=observed.link;c.scope=observed.scope;return true;
}
inline bool NativeSoloPose(std::uintptr_t actor,Id now) noexcept{
    if(!tw_player_dodge_root::activeEpoch.load(std::memory_order_acquire))return false;
    const auto access=tw_player_root_owner::Access(actor,now);
    return access.mode==tw_player_root_owner::RootMode::ContextualDodge&&
           access.dodge.participants==tw_player_dodge_root::Participants::IndependentSolo;
}
inline void PublishDodgePosition(const nr_enemy::Link& link,Id now,const Action& current,bool strict,bool solo){
    const auto session=tw_player_native::publicSession.load(std::memory_order_acquire);
    std::uint32_t generation{};
    if((strict||solo)&&session&&session->host==link.hostBoot&&session->guest==link.joinBoot&&
       mem::Read(current.instance+0x94,generation)&&generation&&generation==current.generation){
        const auto& p=mirror.pair;
        tw_player_dodge_root::Update({session->serial,mirror.scope,mirror.episode,&enemies::scopeVersion,&enemies::worldActive,
                                     p.attacker,p.defender,p.attackerBody,p.defenderBody,current,generation,!strict,solo},now+180);
        if(solo)r97_players::soloDodgePose.store(&NativeSoloPose,std::memory_order_release);
        return;
    }
    tw_player_dodge_root::ClearNarrow();
}
inline void SetLease(const nr_enemy::Link& link,Id now,bool active,const Action* current=nullptr,
                     const PartnerImpact& closingImpact={}){
    const auto body=active?mirror.pair.attackerBody:0;
    const auto impact=active?SelectedPartnerImpact(link,mirror,current):closingImpact;
    {std::lock_guard lock(contactLock);
        impactUntil=impact.session?now+180:0;
        if(impact!=partnerImpact){
            partnerImpact=impact;
            impactEpoch.store(impact.session?++nextImpactEpoch:0,std::memory_order_release);
        }
        lease=active?ContactLease{link,mirror.scope,now+180,mirror.pair,mirror.closed?mirror.accepted:mirror.root,mirror.closed}:ContactLease{};
        targetBody.store(active?mirror.pair.defenderBody:0,std::memory_order_release);
        freeInstance.store(active&&melee::FreeSwing(mirror.last)?mirror.accepted.instance:0,std::memory_order_release);
    }
    // A solo presentation still needs the partner pose and replica damage
    // filter. Its selected target never yields navigation to this dodge.
    const bool claimEnemy=active&&!mirror.playerOnlyDodge;
    melee::dodgeEnemyUntil.store(0);
    melee::dodgeEnemyScope.store(claimEnemy?mirror.scope:0);melee::dodgeEnemy.store(claimEnemy?mirror.pair.enemy.id:0);
    if(claimEnemy)melee::dodgeEnemyUntil.store(now+180);
    r97_players::dodgeBody.store(body);r97_players::dodgeUntil.store(active?now+180:0);
    if(active&&current&&!melee::FreeSwing(mirror.last))PublishDodgePosition(link,now,*current,mirror.MovesLocator(*current),mirror.SoloEvasion(*current,now));
    else tw_player_dodge_root::Clear();
}
inline void RefreshOwnerDodgeWorld(const nr_enemy::Link& link,Id now,const std::optional<Action>& local){
    if(mirror.OwnerEvasionActive(now)){
        const auto session=tw_player_native::publicSession.load(std::memory_order_acquire);
        const auto& p=mirror.pair;
        if(session&&session->host==link.hostBoot&&session->guest==link.joinBoot&&
           p.attacker.id&&p.defender.id&&p.attacker.id!=p.defender.id&&p.enemy.id==p.defender.id&&p.peer){
            const auto remaining=1501-(now-mirror.signedEvasionAt);
            tw_player_dodge_world::Offer({session->serial,mirror.scope,mirror.episode,melee::RootName(mirror.last),mirror.last.name,
                &enemies::scopeVersion,&enemies::worldActive,p.attacker,p.defender,p.attackerBody,p.defenderBody,mirror.accepted,
                local.value_or(Action{}),mirror.last.serial},
                now+std::min<Id>(180,remaining));
            return;
        }
    }
    using End=tw_player_dodge_world::End;
    const auto why=mirror.terminal.ended?End::OwnerEnded:mirror.witnessedLocatorEnded?End::OwnerSuccessor:
                   (mirror.signedEvasionAt&&now>=mirror.signedEvasionAt&&now-mirror.signedEvasionAt>1500)?End::Expired:End::BindingLost;
    tw_player_dodge_world::RecordEnd(mirror.scope,mirror.episode,now,why);
    tw_player_dodge_world::Clear();
}
template<class Find>
bool FreeSwingContactTarget(std::uintptr_t event,std::uintptr_t victim,Find find){
    if(!event||!victim||victim==mem::Player(0)||victim==mem::Player(1))return false;
    mem::Handle source{};std::uint32_t kind{};float amount{};std::uintptr_t component{};
    if(!mem::Read(event+8,source)||!source.slot||!vr::SameHandle(source,mem::Seat(1))||!mem::Read(event+0x18,kind)||kind!=1||
       !mem::Read(event+0x40,amount)||!std::isfinite(amount)||amount<=0||!mem::Read(victim+0x610,component)||
       !component||component==guest_combat::issuingComponent)return false;
    const auto target=guest_combat::Identify(victim);
    if(!target.id||target.id==enemies::applyingHostHealth)return false;
    const auto v=find(target.id);
    return v.key&&v.key.id==target.id&&!v.friendly&&v.AdmitsBody(target.id,target.handle.slot,target.handle.generation)&&target.Matches(victim);
}
inline bool FreeReplicaContact(std::uintptr_t event,std::uintptr_t victim,Id now){
    const auto* pending=replay.Any()?replay.Current():nullptr;
    const bool selecting=pending&&pending->entered&&melee::FreeSwing(pending->move);
    const auto instance=freeInstance.load(std::memory_order_acquire);
    if((!selecting&&!instance)||!FreeSwingContactTarget(event,victim,enemies::FindLocal))return false;
    return (selecting&&PlayerBound(pending->pair,1,pending->link,pending->scope,now))||OwnsFreeTick(instance,now);
}
inline bool ReplicaContact(std::uintptr_t event,std::uintptr_t victim,Id now){
    const auto* pending=replay.Any()?replay.Current():nullptr;
    if((!pending||!pending->entered||pending->pair.defenderBody!=victim)&&targetBody.load(std::memory_order_acquire)!=victim)return false;
    if(!event||!victim)return false;
    mem::Handle source{};std::uint32_t attack{};float amount{};std::uintptr_t component{};
    if(!mem::Read(event+8,source)||!mem::Read(event+0x18,attack)||!mem::Read(event+0x40,amount)||!mem::Read(victim+0x610,component))return false;
    source.reserved=0;
    if(!source.slot||source!=mem::Seat(1))return false;
    const auto owns=[&](const Pair& p){return OwnsMeleeContact(p,source,victim,enemies::applyingHostHealth,component,guest_combat::issuingComponent,attack,amount);};
    if(pending&&pending->entered&&owns(pending->pair)&&PlayerBound(pending->pair,1,pending->link,pending->scope,now))return true;
    ContactLease snapshot;{std::lock_guard lock(contactLock);snapshot=lease;}
    if(!snapshot.scope||snapshot.until<now||!owns(snapshot.pair)||
       !PlayerBound(snapshot.pair,1,snapshot.link,snapshot.scope,now))return false;
    const auto live=Current(snapshot.pair);
    return live&&SameContactAction(snapshot.root,*live,snapshot.exact);
}
enum class OwnerAttachment {Released,Attached,Unreadable,Cover,Impact};
inline bool SameDeadMeleePair(const Move& m,const Pair& p,const nr_enemy::View& v,bool host){
    if(!v.key||v.key!=p.enemy||!v.paired||v.friendly||v.alive==v.killed||v.peerAlive==v.peerKilled||
       (!v.killed&&!v.peerKilled)||!p.peer||v.peerId!=p.peer||!p.attacker.id||p.attacker.id==p.defender.id||
       p.defender.id!=v.key.id||m.spawner!=v.key.spawner||m.ordinal!=v.key.occurrence)return false;
    return (host?m.hostId:m.guestId)==v.key.id&&(host?m.guestId:m.hostId)==p.peer&&
           m.episode&&!m.ended&&m.witnessedPair&&!m.npcAttacks;
}
inline bool FinisherDeath(const Move& m,const Pair& p,const nr_enemy::View& v,bool host){
    return PresentationFinisher(m)&&SameDeadMeleePair(m,p,v,host);
}
// The Shipyard HUD counted this runner while the physical player was still in
// contact. Let an already selected native pair finish while both controllers
// still identify its original action. This only controls the signed END.
inline OwnerAttachment PhysicalImpactAfterDeath(const Owner& seen,const nr_enemy::View& view,const nr_enemy::Link& link,Id scope){
    namespace draw=infected_melee_draw;
    const auto& p=seen.pair;
    const auto& m=seen.move;
    if(scope!=seen.scope||!SameDeadMeleePair(m,p,view,link.host))return OwnerAttachment::Released;
    const auto proof=draw::RecordedImpact(scope,0,link,m,p,seen.last);
    Id kind{};
    if(!proof||!draw::Attached(mem::game,*proof,p.defenderBody,false)||!mem::Read(proof->impactDefinition+0x10,kind))
        return OwnerAttachment::Released;
    return kind==draw::ContextualImpactKind?OwnerAttachment::Cover:OwnerAttachment::Impact;
}

// A reported enemy death can arrive while the physical player's native finisher still owns
// one of the two bodies. This read-only path can retain an existing END. It cannot send a start.
template<class Infected,class ReadAction,class ReadRoles,class SameBinding>
OwnerAttachment ReadOwnerFinisher(const Owner& seen,const nr_enemy::View& v,bool host,
                                  Infected infected,ReadAction action,ReadRoles roles,SameBinding bound){
    const auto& p=seen.pair;const auto& m=seen.move;
    if(!FinisherDeath(m,p,v,host)||!seen.last.instance||!seen.last.generation||seen.last.name!=m.name||!infected())
        return OwnerAttachment::Released;
    const auto player=action(false),enemy=action(true);
    if(player&&enemy&&*player!=seen.last&&*enemy!=seen.last)return OwnerAttachment::Released;
    const auto attacker=roles(p.attacker.id),defender=roles(p.defender.id);
    const auto competing=[&](const melee_query::Reading& r){
        return r.valid&&r.move&&((r.attacker&&r.attacker!=p.attacker.id)||(r.defender&&r.defender!=p.defender.id));
    };
    if(competing(attacker)||competing(defender))return OwnerAttachment::Released;
    if(!attacker.valid||!defender.valid)return OwnerAttachment::Unreadable;
    const auto matches=[&](const melee_query::Reading& r){
        return melee::Participants(r,m.name,p.attacker.id,p.defender.id);
    };
    const bool onPlayer=player&&*player==seen.last&&matches(attacker);
    const bool onEnemy=enemy&&*enemy==seen.last&&matches(defender);
    if(!onPlayer&&!onEnemy){
        if((!player&&matches(attacker))||(!enemy&&matches(defender)))return OwnerAttachment::Unreadable;
        return OwnerAttachment::Released;
    }
    const auto checked=action(!onPlayer);
    if(!bound())return OwnerAttachment::Released;
    if(!checked)return OwnerAttachment::Unreadable;
    return *checked==seen.last?OwnerAttachment::Attached:OwnerAttachment::Released;
}
inline void FinishOwnerPoll(const Owner& seen,const nr_enemy::Link& link,Id scope,Id now,bool bound,
                            const std::optional<Action>& active,OwnerAttachment attachment,
                            melee::Messages& stream=melee::playerDodges,bool locallyDead=false){
    std::lock_guard lock(ownerLock);
    if(owner.scope!=seen.scope||owner.move.episode!=seen.move.episode||owner.last!=seen.last)return;
    if(owner.scope!=scope){ClearOwner();return;}
    const bool cover=attachment==OwnerAttachment::Cover;
    if(attachment==OwnerAttachment::Impact||(cover&&
       (!owner.impactDeathAt||(now>=owner.impactDeathAt&&now-owner.impactDeathAt<2000)))){
        if(!owner.impactDeathAt){
            owner.impactDeathAt=now;owner.coverAtDeath=cover;
            HistoryFor(owner.move).Note(owner.move,cover?"owner-cover-contact-held-after-death":"owner-impact-held-after-death",link);
        }
        return;
    }
    if(attachment==OwnerAttachment::Attached){
        owner.pair=seen.pair;owner.unreadableSince=0;
        if(!owner.finisherHeld){
            owner.finisherHeld=true;
            HistoryFor(owner.move).Note(owner.move,locallyDead?"owner-finisher-held-after-local-death":"owner-finisher-held-after-peer-death",link);
        }
        return;
    }
    if(attachment==OwnerAttachment::Unreadable&&owner.finisherHeld){
        if(!owner.unreadableSince)owner.unreadableSince=now;
        if(now>=owner.unreadableSince&&now-owner.unreadableSince<nr_enemy::LinkFreshMs)return;
    }
    if(!bound||(active&&!InChain(owner.root,*active))){
        const char* reason=owner.impactDeathAt?(cover?"cover contact reached the post-death limit":
                           owner.coverAtDeath?"physical cover contact no longer verified":"physical impact no longer attached"):
                           owner.finisherHeld?"local finisher attachment no longer verified":
                           bound?"physical player left the action":"live pair no longer bound";
        EndOwner(link,now,stream,reason);return;
    }
    if(seen.move.witnessedPair)owner.pair=seen.pair;
    else if(active)ObservePhase(link,now,*active,stream);
}
inline void PollPhysicalFinisher(const Owner& seen,const nr_enemy::Link& link,Id scope,Id now,melee::Messages& stream){
    const auto sample=ReadFinisherController(seen);
    const auto row=!seen.finisherHeld&&sample==FinisherController::Playing?enemies::FindActor(seen.pair.defender):nr_enemy::View{};
    std::lock_guard guard(ownerLock);
    if(owner.scope!=seen.scope||owner.move.episode!=seen.move.episode||owner.last!=seen.last)return;
    if(owner.scope!=scope){ClearOwner();return;}
    if(!owner.finisherHeld&&FinisherDeath(owner.move,owner.pair,row,link.host)){
        owner.finisherHeld=true;
        HistoryFor(owner.move).Note(owner.move,row.killed?"owner-finisher-held-after-local-death":"owner-finisher-held-after-peer-death",link);
    }
    if(const auto end=owner.finisherClock.ReleaseAt(sample,owner.started,now)){
        const auto reason=sample==FinisherController::Playing?"physical finisher tracking limit":
            sample==FinisherController::MissingActor?"physical finisher attacker unavailable":"physical finisher release confirmed";
        EndOwner(link,now,stream,reason,end);
    }
}
inline void PollOwner(void* context,const nr_enemy::Link& link,Id scope,Id now){
    if(!observing.load(std::memory_order_acquire))return;
    Owner seen;{std::lock_guard lock(ownerLock);seen=owner;}
    if(!seen.move.episode)return;
    if(seen.finisherClock.tracked){
        PollPhysicalFinisher(seen,link,scope,now,melee::playerDodges);return;
    }
    if(melee::FreeSwing(seen.move)){
        FollowFreeAttacker(seen.pair,mem::Player(0));
        const bool bound=seen.scope==scope&&PlayerBound(seen.pair,0,link,scope,now);
        const auto live=bound?Current(seen.pair):std::optional<Action>{};
        if(bound&&(!live||(*live==seen.last&&AttachedFreeSwing(seen.pair,*live))))return;
        std::lock_guard lock(ownerLock);
        if(owner.scope==seen.scope&&owner.move.episode==seen.move.episode&&owner.last==seen.last){
            if(scope==seen.scope)EndOwner(link,now,melee::playerDodges,"physical player left the free swing");
            else ClearOwner();
        }
        return;
    }
    const auto relocated=mem::Player(0);
    if(seen.move.witnessedPair&&seen.pair.attacker.Matches(relocated))seen.pair.attackerBody=relocated;
    if(seen.move.witnessedPair){
        const auto defender=mem::Resolve(seen.pair.defender.handle);
        if(defender!=seen.pair.defenderBody&&seen.pair.defender.Matches(defender))seen.pair.defenderBody=defender;
    }
    const auto& p=seen.pair;
    const auto binding=seen.scope==scope?PlayerIdentityBinding(p,0,link,scope,now):nr_enemy::View{};
    const bool bothLive=binding.alive&&binding.peerAlive;
    const auto active=bothLive?Current(p):std::optional<Action>{};
    auto attachment=OwnerAttachment::Released;
    if(FinisherDeath(seen.move,p,binding,link.host)){
        enemies::Game game{context};
        attachment=ReadOwnerFinisher(seen,binding,link.host,[&]{return r20_off_guard::Infected(p.defenderBody);},
            [&](bool enemy)->std::optional<Action>{
                Action a{};
                if(!ReadCurrent(enemy?p.defender:p.attacker,enemy?p.defenderBody:p.attackerBody,a))return {};
                return a;
            },[&](Id id){return melee_query::Read(game,id);},[&]{
                return FinisherDeath(seen.move,p,PlayerIdentityBinding(p,0,link,scope,GetTickCount64()),link.host);
            });
    }else if(!bothLive)attachment=PhysicalImpactAfterDeath(seen,binding,link,scope);
    FinishOwnerPoll(seen,link,scope,now,bothLive,active,attachment,melee::playerDodges,binding.killed);
}
inline std::optional<bool> FinisherTargetKilled(void* context,const Pair& p,const nr_enemy::Link& link,Id scope){
    const auto same=[&]{
        if(!melee::SameRoute(link,scope,GetTickCount64())||!p.attacker.Matches(mem::Player(1))||
           !p.defender.Matches(p.defenderBody)||p.defender.id!=p.enemy.id)return false;
        const auto v=enemies::FindActor(p.defender);
        return v.key&&v.key==p.enemy&&v.paired&&!v.friendly&&v.peerId==p.peer;
    };
    if(!same())return {};
    enemies::Game game{context};
    const auto life=game.ReadEnemyLife(p.enemy.id);
    if(game.Faulted()||life.alive==life.killed||!same())return {};
    return life.killed;
}
// A peer death can precede the signed final. Retain the authenticated episode
// cursor while its observer body still lives. This grants no native action or placement.
inline bool AwaitingLiveFinisher(void* context,const nr_enemy::Link& link,Id scope,Id now,const Move& m,const Pair& p){
    const auto view=PlayerIdentityBinding(p,1,link,scope,now);
    return infected_finisher_order::observer.AwaitingSuccessor(scope,now,m,view,link.host,p.defender)&&
           FinisherTargetKilled(context,p,link,scope)==false;
}
inline const char* FinisherLifeResult(std::optional<bool> before,std::optional<bool> after){
    if(!before||!after)return "life read incomplete";
    if(*before)return *after?"already dead before submit":"life readings disagree";
    return *after?"became dead during submit":"alive before and after submit";
}
#include "signed_stage_native.inl"
struct HumanStageAction;
struct Waiting {
    Move move;Id arrival;bool missingParticipants{};const char* reason{};Action preceding{};Id unpairedPlayerMove{};
    bool checkedImpact{};ReturnedDodge returnedDodge{};const char* targetDetail{};melee_query::Reading infectedAtRefusal{};
    nr_enemy::Link link{};vr::StageChecks checks{};
    bool retryUsed{},deferredRetry{},priorChecked{},priorReported{},signedStage{};
    const char* priorFailure{};Id priorEpisode{};
    signed_stage::Trace trace{};FlinchRoot submitted{};StageBranch submittedAs{};Action nativeParent{};
    melee::StageOrder first{};
    struct {Id scope{};Pair pair{};Move first{};Id arrival{};bool human{},host{};} binding{};
    struct Controllers {
        bool sampled{};
        Action player{},enemy{};
        bool Matches(const Action& copy,const Action& target,bool allowClear=false)const{
            return !sampled||((copy==player||(allowClear&&copy==Action{}))&&
                              (target==enemy||(allowClear&&target==Action{})));
        }
    } controllers{};
    bool observeOnly{};
    bool opensPlacement{};
    bystander::AttackChoice attackRoute{};
    bool nativeStartIssued{};
    Id releaseObservedWire{};
    const char* countedWait{};
    bool copyRelocated{};
    std::shared_ptr<HumanStageAction> humanAction{};
};
#include "signed_stage_playback.inl"
// The opening may have played with only the player attached. Keep the ordered
// two-role follow-up separate from native playback. Only a live shield can use it.
struct CaptiveStages {
    std::array<carry::Receipt,32> rows{};
    void Note(const Mirror& play,const ReceivedStage& stage,bool host){
        const auto& m=stage.move;
        const auto& root=play.last;
        if(!stage.scope||play.scope!=stage.scope||play.closed||play.terminal.ended||play.pair!=stage.pair||
           !play.accepted.instance||!play.accepted.generation||play.accepted.name!=root.name||
           !play.lastSignedPlayback||play.lastSignedPlayback!=root.serial||root.serial!=play.episode||root.episode!=play.episode||
           root.ended||root.phase.index||!root.witnessedPair||root.performers||!melee::SameVictimEpisode(root,m)||
           !m.phase.index||m.serial<=root.serial||m.ended||!melee::ValidPlayerMelee(m)||InfectedFirst(m))return;
        // Only the guest sends the controller tracks and both source body generations.
        if(host&&(!m.performers||!m.partnerRelative||!m.partnerRelative->ValidFor(m.phase.index)||
           terminal_tracks::Matches({m.performers->player.clip,m.performers->infected.clip})))return;
        rows[m.serial%rows.size()]=carry::Record(stage.scope,stage.pair,m,false);
    }
    const carry::Receipt* Find(Id scope,const carry::Start& s)const{
        const auto& r=rows[s.wire%rows.size()];
        return r.npc.scope==scope&&r.Matches(s)?&r:nullptr;
    }
};
inline CaptiveStages captiveStages;
inline std::deque<Waiting> waiting;
inline Id receiverScope{};
inline void SampleQueueDepth(Id scope,Id now){
    auto load=melee::playerDodges.IncomingLoad(scope);
    if(receiverScope==scope)for(const auto& h:waiting){
        ++load.depth;
        if(!load.oldest||h.arrival<load.oldest)load.oldest=h.arrival;
    }
    host_frame::current->row.queueDepth=load.depth;
    host_frame::current->row.oldestAge=load.oldest?LocalObservationAge(now,load.oldest):0;
    host_frame::current->row.incomingPeak=load.peakIncoming;
    host_frame::current->row.preScriptExpiries=load.expiries;
    host_frame::current->row.maxExpiredAge=load.maxExpiredAge;
}
inline bool MergeWaiting(Waiting& h,const Move& next,melee::StageOrder first,Id now){
    // A returned allocation owns its readback until it settles or expires.
    if(h.nativeStartIssued||h.submitted.returned.instance||h.returnedDodge.action.instance||h.trace.placement.issued||h.trace.placement.verified)return false;
    const auto old=h.move;
    if(!melee::MergeSamples(h.move,h.first,h.arrival,next,first,now))return false;
    if(finisher_presentation::stageFirst)finisher_presentation::ledger.Inherit(guest_combat::Scope(h.link),next.serial,h.arrival);
    melee::NoteCoalesced(h.link,old,h.arrival,now,h.trace);
    h.checkedImpact=false;
    return true;
}
// Death can reach the roster before the owner's END. The original actor
// handles and accepted stage can settle that episode without starting another.
template<class Binding>
inline bool RefreshDeadMelee(Mirror& copy,Id scope,const nr_enemy::Link& link,Binding binding,
                             std::optional<infected_melee_draw::Proof>* impact=nullptr){
    if(!scope||copy.scope!=scope||copy.closed||!copy.episode||copy.last.episode!=copy.episode||
       !copy.accepted.instance||!copy.accepted.generation||copy.accepted.name!=copy.last.name)return false;
    auto pair=copy.pair;
    pair.attackerBody=mem::Player(1);pair.defenderBody=mem::Resolve(pair.defender.handle);
    if(!pair.attacker.Matches(pair.attackerBody)||!pair.defender.Matches(pair.defenderBody)||
       !r20_off_guard::Infected(pair.defenderBody)||!SameDeadMeleePair(copy.last,pair,binding(pair),link.host))return false;
    if(!PresentationFinisher(copy.last)){
        const auto proof=infected_melee_draw::RecordedImpact(scope,1,link,copy.last,pair,copy.accepted);
        if(!proof)return false;
        if(impact)*impact=proof;
    }else if(impact)impact->reset();
    copy.pair=pair;return true;
}
inline bool DeadMelee(const nr_enemy::Link& link,Id scope,Id now,std::optional<infected_melee_draw::Proof>* impact=nullptr){
    return RefreshDeadMelee(mirror,scope,link,[&](const Pair& p){return PlayerIdentityBinding(p,1,link,scope,now);},impact);
}
template<class AttachedPair>
inline bool AcceptDeadMeleeEnd(Mirror& copy,Id scope,const Move& next,const nr_enemy::View& v,bool host,bool fresh,AttachedPair attached){
    return fresh&&next.ended&&copy.scope==scope&&next.episode==copy.episode&&
           SameDeadMeleePair(copy.last,copy.pair,v,host)&&melee::SameVictimEpisode(copy.last,next)&&
           copy.last.phase==next.phase&&copy.last.name==next.name&&attached()&&copy.End(scope,next,copy.pair);
}
template<class Read,class Cancel> inline Result FinishDeadMelee(Mirror& copy,Id now,Read read,Cancel cancel){
    if(copy.closed||!copy.terminal.ended)return Result::Ignore;
    const auto current=read();
    if(!current)return Result::Wait;
    if(current->instance&&*current!=copy.accepted){copy.closed=true;return Result::Newer;}
    return copy.Finish(now,[&]{return current;},cancel);
}
inline void SetClosingImpact(const nr_enemy::Link& link,Id now,const std::optional<infected_melee_draw::Proof>& proof){
    PartnerImpact display{};
    if(proof&&AttachedPartnerImpact(*proof,false)){
        const auto mode=PartnerImpactMode(proof->impactDefinition,proof->action.name);
        const auto session=tw_player_native::publicSession.load(std::memory_order_acquire);
        if(mode!=ImpactRootMode::Blocked&&session&&session->host==link.hostBoot&&session->guest==link.joinBoot)
            display={session->serial,*proof,mode,true};
    }
    // A surviving action may position the displayed partner. It has no
    // authority to issue another hit, postpone a kill, or own the infected.
    if(display.session||HasPartnerLease())SetLease(link,now,false,nullptr,display);
}
template<class Refresh,class Read,class Fight,class Abort>
inline bool ServiceDeadMelee(const nr_enemy::Link& link,Id now,Refresh refresh,Read read,Fight fight,Abort abort){
    std::optional<infected_melee_draw::Proof> impact;
    if(!refresh(&impact))return false;
    SetClosingImpact(link,now,impact);
    const bool held=mirror.notedHold;
    const auto result=FinishDeadMelee(mirror,now,[&]{return read(mirror.pair);},[&](const Action& exact){
        const auto& p=mirror.pair;
        if(!refresh(nullptr))return false;
        const auto occupied=fight(p);
        const bool owned=impact?(occupied!=Occupancy::OtherFight&&AttachedPartnerImpact(*impact,false)):
                                 (occupied==Occupancy::Ready&&AttachedInfectedFinisher(p,exact));
        return owned&&abort(p,exact);
    });
    if(mirror.closed&&impactEpoch.load())SetLease(link,now,false);
    if(result!=Result::Wait&&result!=Result::Ignore&&!(result==Result::Held&&held))
        playerMeleeJournal.Note(mirror.terminal,Name(result),link,LocalObservationAge(now,mirror.startedAt),
                                impact?"signed impact end after enemy death":"signed finisher end after enemy death");
    return true;
}
// A living copy can still be evaluating its own attack after the signed victim dies.
struct TailProgress {
    Id scope{},episode{},clip{},progressAt{};Action action{};float phase{};
    bool Advances(Id room,Id ep,const Action& allocated,Id track,float value,Id now){
        if(!room||!ep||!track||!allocated.instance||!std::isfinite(value)||value<0||value>=1)return false;
        if(room!=scope||ep!=episode||allocated!=action||track!=clip){
            *this={room,ep,track,now,allocated,value};return true;
        }
        if(value<phase)return false;
        if(value>phase){phase=value;progressAt=now;}
        return now>=progressAt&&now-progressAt<180;
    }
};
inline TailProgress survivor;
inline TailProgress releasedTail;
inline Move survivorSigned;
inline void TraceSurvivor(const Move& m,Id scope,const char* event,Id clip){
    if(m.serial&&m.episode&&scope)melee_trace::Edge(melee_trace::Decision,0x101,m.serial,m.episode,
        {m.hostId,m.guestId,melee_trace::Label(event),melee_trace::Label("observed player attacker layer"),clip},scope);
}
inline bool (*survivingClip)(void*,const Pair&,const Action&,Id&,float&){};
inline void (*returnSurvivor)(Id,std::uintptr_t){};
inline bool MaintainDeadMelee(void* context,const nr_enemy::Link& link,Id scope,Id now){
    const auto& p=mirror.pair;
    const auto view=enemies::book.TrialView(p.enemy.spawner,p.enemy.occurrence);
    const bool same=scope&&scope==mirror.scope&&link.Fresh(now)&&mirror.episode==mirror.last.episode&&
        !mirror.closed&&mirror.last.witnessedPair&&SameDeadMeleePair(mirror.last,p,view,link.host)&&
        p.attackerBody==mem::Player(1)&&p.attacker.Matches(p.attackerBody);
    Id clip{};float phase{};
    if(same&&survivingClip&&Fight(context,p)!=Occupancy::OtherFight&&
       survivingClip(context,p,mirror.accepted,clip,phase)&&
       !(releasedTail.scope==scope&&releasedTail.episode==mirror.episode&&releasedTail.action==mirror.accepted&&releasedTail.clip==clip)&&
       survivor.Advances(scope,mirror.episode,mirror.accepted,clip,phase,now)){
        if(survivorSigned.serial!=mirror.last.serial||survivorSigned.episode!=mirror.episode){
            survivorSigned=mirror.last;TraceSurvivor(survivorSigned,scope,"native attacker tail",clip);
        }
        if(targetBody.load()||HasPartnerLease())SetLease(link,now,false);
        r97_players::dodgeBody.store(p.attackerBody);r97_players::dodgeUntil.store(now+180);
        return true;
    }
    if(survivor.scope){
        if(survivor.scope==scope&&p.attackerBody==mem::Player(1)&&p.attacker.Matches(p.attackerBody)&&returnSurvivor)
            returnSurvivor(scope,p.attackerBody);
        TraceSurvivor(survivorSigned,survivor.scope,"attacker tail handback",survivor.clip);
        survivorSigned={};releasedTail=survivor;survivor={};
    }
    return ServiceDeadMelee(link,now,[&](std::optional<infected_melee_draw::Proof>* impact){
        return DeadMelee(link,scope,GetTickCount64(),impact);
    },[](const Pair& p){return Current(p);},[&](const Pair& p){return Fight(context,p);},
      [](const Pair& p,const Action& exact){return vr::AbortExact(p.attacker,p.attackerBody,exact);});
}
// The observer refreshes a lease from the locally running action on every
// encounter script tick, including ticks without a new signed packet.
template<class Bound,class Read,class Fight,class Paired,class Cancel,class AfterDeath=std::nullptr_t>
inline void MaintainObserver(const nr_enemy::Link& link,Id now,Bound bound,Read read,Fight fight,Paired paired,Cancel cancel,AfterDeath afterDeath=nullptr,const char* const* lostReason=nullptr){
    if(melee::FreeSwing(mirror.last)){
        FollowFreeAttacker(mirror.pair,mem::Player(1));
        auto& p=mirror.pair;
        const auto current=bound(p)?read(p):std::optional<Action>{};
        const bool attached=current&&*current==mirror.accepted&&AttachedFreeSwing(p,*current);
        if(attached&&!mirror.closed)SetLease(link,now,true);
        else if(HasPartnerLease())SetLease(link,now,false);
        if(mirror.closed||!mirror.terminal.ended)return;
        const bool held=mirror.notedHold;
        const auto result=mirror.Finish(now,[&]{return current;},[&](Action exact){
            return attached&&bound(p)&&read(p)==exact&&AttachedFreeSwing(p,exact)&&cancel(p,exact);
        });
        if(result!=Result::Ignore&&result!=Result::Wait&&!(result==Result::Held&&held))
            HistoryFor(mirror.terminal).Note(mirror.terminal,Name(result),link,LocalObservationAge(now,mirror.startedAt));
        if(mirror.closed)SetLease(link,now,false);
        return;
    }
    if(freeInstance.load())SetLease(link,now,false);
    if(!mirror.accepted.instance){
        if(HasPartnerLease())SetLease(link,now,false);
        // A stock script can decline to start the same evasion that the local
        // player controller already selected. Its independent solo proof owns
        // position only. It cannot claim a hit, cancel an action or hold a target.
        if(mirror.signedEvasionAt&&!mirror.closed&&!mirror.terminal.ended&&!mirror.witnessedLocatorEnded&&
           now>=mirror.signedEvasionAt&&now-mirror.signedEvasionAt<=1500&&bound(mirror.pair)){
            const auto live=read(mirror.pair);
            if(live&&fight(mirror.pair)==Occupancy::Ready){
                if(mirror.SoloEvasion(*live,now)&&SoleSelectedEvasion(mirror.pair,*live)){
                    if(!mirror.independentlySeen.instance)mirror.independentlySeen=*live;
                    PublishDodgePosition(link,now,*live,false,true);
                }else tw_player_dodge_root::ClearNarrow();
                RefreshOwnerDodgeWorld(link,now,live);return;
            }
        }
        if(mirror.independentlySeen.instance)mirror.signedEvasionAt=0;
        tw_player_dodge_root::Clear();return;
    }
    if(mirror.closed&&(!mirror.last.witnessedPair||!mirror.terminal.ended)){if(HasPartnerLease())SetLease(link,now,false);return;}
    if(mirror.last.witnessedPair){
        const auto relocated=mem::Player(1);
        if(mirror.pair.attacker.Matches(relocated))mirror.pair.attackerBody=relocated;
    }
    if(!bound(mirror.pair)){
        if constexpr(!std::is_same_v<AfterDeath,std::nullptr_t>){if(afterDeath())return;}
        tw_player_dodge_world::RecordEnd(mirror.scope,mirror.episode,now,tw_player_dodge_world::End::BindingLost);
        HistoryFor(mirror.last).Note(mirror.last,"copy-binding-lost",link,0,lostReason?*lostReason:nullptr);
        mirror.closed=true;mirror.bindingInterrupted=!mirror.terminal.ended;mirror.accepted={};SetLease(link,now,false);return;
    }
    const auto current=read(mirror.pair);
    const auto retainsContact=[&]{return current&&mirror.OwnsCopy(*current)&&
        (!mirror.closed||(fight(mirror.pair)==Occupancy::Ready&&paired(mirror.pair,*current)));};
    if(retainsContact()&&(mirror.last.witnessedPair||current->name==melee::PlayerDodgeRoot||melee::DodgeDirection(current->name)||current->name==melee::DodgeBackCounter))
        SetLease(link,now,true,&*current);
    else if(HasPartnerLease())SetLease(link,now,false);
    // Hand the signed owner the unpaired player's world position independently
    // of whether the local melee controller kept its contact or attacker row.
    RefreshOwnerDodgeWorld(link,now,current);
    if(mirror.closed||!mirror.terminal.ended)return;
    const bool alreadyHeld=mirror.notedHold;
    if(current&&(mirror.accepted.Matches(*current)||(mirror.last.witnessedPair&&InChain(mirror.endRoot,*current)))&&
       fight(mirror.pair)==Occupancy::OtherFight){
        mirror.closed=true;SetLease(link,now,false);
        HistoryFor(mirror.terminal).Note(mirror.terminal,Name(Result::Newer),link,LocalObservationAge(now,mirror.startedAt));return;
    }
    const auto result=mirror.Finish(now,[&]{return current;},[&](Action exact){
        return fight(mirror.pair)==Occupancy::Ready&&
            (!mirror.last.witnessedPair||mirror.accepted.Matches(exact)||paired(mirror.pair,exact))&&
            cancel(mirror.pair,exact);
    });
    if(result!=Result::Ignore&&result!=Result::Wait&&!(result==Result::Held&&alreadyHeld))
        HistoryFor(mirror.terminal).Note(mirror.terminal,Name(result),link,LocalObservationAge(now,mirror.startedAt));
    if(mirror.closed)SetLease(link,now,result==Result::Newer&&retainsContact());
}
// Keep the original bound handle on the serialized script thread. A failed memory
// read is inconclusive. Only a readable empty slot, a new generation or the native
// retirement flag closes the observation.
struct WatchedStageTarget {lethal_timing::Row row{};mem::Handle handle{};};
inline std::array<WatchedStageTarget,128> watchedStageTargets{};
inline void SampleStageTeardown(const nr_enemy::Link& link,Id now){
    host_frame::Timer cost(host_frame::Part::Journal191);
    const auto route=guest_combat::Scope(link);
    for(auto& watch:watchedStageTargets){
        if(!watch.handle.slot)continue;
        if(watch.row.route!=route){watch={};continue;}
        std::uintptr_t object{},check{};
        if(!mem::Read(watch.handle.slot+8,object))continue;
        if(object){
            std::uint32_t generation{};std::uint8_t flags{};
            if(!mem::Read(object+0x94,generation)||!mem::Read(object+0xc,flags)||
               (generation==watch.handle.generation&&!(flags&1)))continue;
        }
        if(!mem::Read(watch.handle.slot+8,check)||object!=check)continue;
        auto row=watch.row;row.event=lethal_timing::Event::Retired;row.tick=now;
        lethal_timing::history.Add(row);watch={};
    }
}
inline void NoteStageArrival(const nr_enemy::Link& link,const Move& m,Id arrival,const nr_enemy::View& v,const melee::ActorPair& pair){
    host_frame::Timer cost(host_frame::Part::Journal191);
    lethal_timing::Row row{lethal_timing::Event::Stage,guest_combat::Scope(link),
        {m.spawner,m.ordinal,m.guestId,m.hostId},arrival,m.serial,m.name,m.episode,m.phase.index};
    if(v.key&&v.key.id==m.hostId&&v.peerId==m.guestId&&v.slot<watchedStageTargets.size()){
        if(pair.enemy.id==m.hostId&&pair.enemy.Matches(pair.enemyBody)&&r20_off_guard::Infected(pair.enemyBody)){
            melee_trace::Track(2,pair.enemyBody,pair.enemy.id,pair.enemy.handle.generation);
            row.generation=pair.enemy.handle.generation;
            watchedStageTargets[v.slot]={row,pair.enemy.handle};
        }
    }
    lethal_timing::history.Add(row);
}
inline void Collect(void* context,Id now,bool held,bool checkTeardown=true){
    if(native_join::practiceProfile||held||!context||!r15_context::OwnsIdleFrame())return;
    const auto link=enemies::CurrentLink();const auto scope=enemies::scopeVersion.load();
    if(!melee::SameRoute(link,scope,now))return;
    if(receiverScope!=scope){
        for(auto& old:waiting){
            if(old.signedStage||(!old.move.ended&&old.move.spawner&&!old.checkedImpact))RecordStage(old,{StageBranch::Preserve,"encounter changed"},now,"preserved");
            HistoryFor(old.move).Note(old.move,"copy-ignored",old.link,0,"encounter changed");
        }
        receivedStage={};unplayedStage={};bystander::attackRoutes.Reset(scope);
        waiting.clear();mirror={};priorSignedPair={};SetLease(link,now,false);receiverScope=scope;}
    if(link.host&&checkTeardown)SampleStageTeardown(link,now);
    Move m{};Id seen{};melee::StageOrder first{};
    if(link.host)bystander::attackRoutes.episodes.Begin(link.hostBoot,link.joinBoot,link.run);
    bool playerAttacks=true;
    while(waiting.size()<32&&melee::playerDodges.Take(scope,now,m,&seen,&first,&playerAttacks)){
        camera_history::Stage(camera_history::Kind::Wire,scope,link,m,now,seen);
        GrabWire(false,scope,m);
        auto& grab=grabPlayback.pending;
        if(grab.scope==scope&&grab.Repeat(m))grab.move=m;
        if(link.host&&signedClickerInput&&!m.ended&&infected_archetype::Clicker(m.spawner))
            signedClickerInput(context,link,scope,now,seen,m);
        if(m.knifeEdge)PresentKnifeEdge(context,link,scope,seen,m);
        const auto choice=link.host&&melee::playerDodges.SupportsBystander(scope)?
            bystander::attackRoutes.Receive(scope,m,first,playerAttacks,melee_trace::alternate.load()):bystander::AttackChoice{};
        if(link.host&&choice.playerRole>=0)melee_trace::Edge(melee_trace::Route,static_cast<melee_trace::H>(choice.Bystander()),
            0,0,{m.serial,m.episode,m.hostId,m.guestId,static_cast<Id>(choice.playerRole)},scope);
        const bool merged=link.host&&m.performers&&!waiting.empty()&&MergeWaiting(waiting.back(),m,first,now);
        if(!merged){
            auto& item=waiting.emplace_back();
            item.move=m;item.arrival=seen;item.link=link;item.first=first;
        }
        auto& queued=waiting.back();
        queued.attackRoute=choice;
        if(choice.mode>=0){
            queued.trace.attackMode=choice.mode;queued.trace.playerRole=choice.playerRole;
            queued.trace.route=choice.Bystander()?"bystander":"native signed";
        }
        const bool recordArrival=link.host&&!m.ended&&m.spawner&&(m.witnessedPair||m.performers);
        const bool expected=infected_finisher_order::ExpectedFinal(m)!=0;
        if(!recordArrival&&!expected)continue;
        host_frame::Timer arrivalCost(host_frame::Part::Journal191,recordArrival&&!expected);
        const auto v=enemies::book.TrialView(m.spawner,m.ordinal);
        const bool final=expected&&infected_finisher_order::LiveReceiver(m,v,link.host);
        const bool watch=recordArrival&&v.key&&v.key.id==m.hostId&&v.peerId==m.guestId&&v.slot<watchedStageTargets.size();
        // A duplicate waiting sample can retain its arrival without a second
        // actor lookup. Any finisher reservation still requires live bindings.
        const auto a=((watch&&!merged)||final)?melee::Actors(context,v,1):melee::ActorPair{};
        if(recordArrival)NoteStageArrival(link,m,seen,v,a);
        if(final&&a.Live(1)&&r20_off_guard::Infected(a.enemyBody)&&
           animation::OwnedEncounterPartner(mem::Seat(1),a.playerBody,link.run))
            infected_finisher_order::observer.Receive(scope,waiting.back().arrival,m,v,link.host,a.enemy,waiting.back().first);
    }
}
template<class Bound,class FightReady,class Read,class Roles,class End,class Release>
inline bool HandbackFinisher(Mirror& play,Id scope,Id now,bool host,Bound bound,FightReady ready,Read read,Roles roles,End end,Release release){
    const auto key=DrawKey(scope,play.last,play.pair);
    if(!key.episode||play.closed||!play.accepted.instance||!finisher_draw::Confirmed(key,now))return false;
    auto live=play.pair;live.attackerBody=mem::Resolve(live.attacker.handle);
    if(!live.attackerBody||mem::Seat(1)!=live.attacker.handle||live.attackerBody==mem::Player(0)||
       !bound(live)||!ready(live)||read(live)!=play.accepted||!roles(live,play.accepted)||
       mem::Resolve(live.attacker.handle)!=live.attackerBody||!end(live,play.accepted))return false;
    play.pair=live;finisher_draw::returned=key;returnedFinisherStage=play.last;
    ++finisher_draw::handbacks[host];play.closed=true;play.accepted={};release();return true;
}
struct PendingDeathVictim {
    Id scope{},wire{},at{};Action attacker{};Pair pair{};finisher_presentation::Key key{};
};
inline PendingDeathVictim pendingDeathVictim{};
inline finisher_presentation::BindingRoute SignedVictimBinding(const Action& accepted,const Action& enemy,const Action& verified){
    using Route=finisher_presentation::BindingRoute;
    if(!accepted.instance||!accepted.generation||!enemy.instance||!enemy.generation)return Route::None;
    if(verified.instance)return verified==enemy?Route::Allocation:Route::None;
    if(accepted.instance==enemy.instance)return accepted==enemy?Route::Allocation:Route::None;
    return accepted.lineage.Valid()&&enemy.lineage==accepted.lineage?Route::Lineage:Route::None;
}
// A confirmed player start can precede publication on the NPC controller. Recheck only
// that signed stage on the script thread, bounded by its original acceptance time.
inline void BindDeathVictim(void* context,const nr_enemy::Link& link,Id scope,const Move& m,Id now){
    const auto& job=pendingDeathVictim;
    if(!job.wire)return;
    if(!finisher_presentation::ownsDeath||job.scope!=scope||m.serial!=job.wire||mirror.closed||
       mirror.scope!=scope||mirror.episode!=m.episode||mirror.pair!=job.pair||job.key.scope!=guest_combat::Scope(link)||
       now<job.at||now-job.at>500){
        finisher_presentation::ledger.LostVictim(job.key,job.wire,now,
            now>=job.at&&now-job.at>500?"signed victim controller did not publish":"signed stage ended before victim publication");
        pendingDeathVictim={};return;
    }
    const auto& p=job.pair;const auto v=enemies::FindActor(p.defender);
    if(v.key!=p.enemy||!v.paired||v.friendly||v.peerId!=p.peer||p.attacker.handle!=mem::Seat(1)||
       !p.attacker.Matches(p.attackerBody)||!p.defender.Matches(p.defenderBody))return;
    const auto attacker=StageController(p.attacker,p.attackerBody),victim=StageController(p.defender,p.defenderBody);
    if(!attacker||!victim)return;
    if(*attacker!=job.attacker){
        finisher_presentation::ledger.LostVictim(job.key,job.wire,now,"signed attacker changed before victim publication");
        pendingDeathVictim={};return;
    }
    const Action verified=mirror.confirmedPairSerial==m.serial?mirror.confirmedPairEnemy:Action{};
    const auto route=SignedVictimBinding(job.attacker,*victim,verified);
    if(route==finisher_presentation::BindingRoute::None)return;
    std::array<mem::Handle,4> roles{};Id clip{},expected{};
    if(!mem::Read(victim->instance+0x1108,roles)||!vr::SameHandle(roles[0],p.attacker.handle)||
       !vr::SameHandle(roles[1],p.defender.handle)||!vr::NoActor(roles[2])||!vr::NoActor(roles[3])||
       !vr::RoleClip(tw_player_dodge_root::CurrentDefinition(*victim),1,clip))return;
    if(m.performers)expected=m.performers->infected.clip;
    else if(!vr::RoleClip(tw_player_dodge_root::CurrentDefinition(*attacker),1,expected))return;
    if(clip!=expected)return;
    std::uintptr_t component{};float hp{};
    const float seconds=bystander::clips::Script{mem::game,context}.Seconds(p.defender.id,clip);
    if(!(seconds>0&&std::isfinite(seconds)&&seconds<3600)||
       !guest_combat::ReadHealth(mem::game,p.defender,p.defenderBody,0,component,hp)||hp<=0||
       StageController(p.defender,p.defenderBody)!=victim||StageController(p.attacker,p.attackerBody)!=attacker)return;
    const auto definition=tw_player_dodge_root::CurrentDefinition(*victim);
    Id partnerClip{};
    vr::RoleClip(definition,0,partnerClip);
    finisher_presentation::ledger.Started(job.key,m.episode,m.serial,m.name,{victim->instance,p.defender.handle.slot,
        victim->name,clip,job.at,Id(std::ceil(seconds*1000)),victim->generation,component,p.defenderBody,victim->lineage,
        definition,p.attacker.handle.slot,partnerClip,p.attacker.handle.generation},route);
    pendingDeathVictim={};
}
inline void Script(void* context,Id now,bool held){
    if(held||native_join::practiceProfile){tw_player_dodge_world::Clear();return;}
    if(!context||!r15_context::OwnsIdleFrame())return;
    const auto link=enemies::CurrentLink();const auto scope=enemies::scopeVersion.load();
    if(!melee::SameRoute(link,scope,now)){tw_player_dodge_world::Clear();return;}
    Collect(context,now,held,false);
    host_frame::Measure(host_frame::Part::Owner,[&]{PollOwner(context,link,scope,now);});
    if(!link.host&&melee::playerDodges.SupportsNativePairs(scope)){
        const auto body=mem::Player(0);const auto actor=guest_combat::Identify(body);
        const auto live=StageController(actor,body);
        std::array<mem::Handle,2> slots{};
        if(live&&live->instance&&mem::Read(live->instance+0x1108,slots)){
            const auto target=vr::SameHandle(slots[1],actor.handle)?slots[0]:slots[1];
            const auto enemy=mem::Resolve(target);
            const auto defender=guest_combat::Identify(enemy);
            const auto view=defender.id?enemies::FindActor(defender):nr_enemy::View{};
            const Pair pair{view.key,view.peerId,actor,defender,body,enemy};
            if(view.alive&&view.peerAlive&&PlayerBound(pair,0,link,scope,now)&&ObservePerformers(pair,*live,0,nullptr,scope))
                ObserveCommittedOwner(link,scope,now,pair,view,*live,live->lineage);
        }
    }
    if(pendingDeathVictim.wire)BindDeathVictim(context,link,scope,mirror.last,now);
    const char* lostReason=nullptr;
    const auto stillBound=[&](Pair& p){
        if(PlayerBound(p,1,link,scope,now,nullptr,nullptr,&lostReason))return true;
        if(!lostReason||std::string_view(lostReason)!="defender handle resolves to another body"||
           !mirror.lastSignedPlayback)return false;
        auto fresh=p;
        fresh.defenderBody=mem::Resolve(p.defender.handle);
        if(!RefreshPlayingDefender(mirror,scope,fresh,[&]{
            return LiveSignedDefender(context,link,scope,mirror.last,fresh)&&Fight(context,fresh)==Occupancy::Ready;
        }))return false;
        p=fresh;return true;
    };
    if(!mirror.closed&&mirror.scope==scope&&mirror.accepted.instance){
        const auto& m=mirror.last;
        const auto w=engaged::state.Find(scope,link.host,link.host?m.hostId:m.guestId,now);
        if(!w.hold&&w.terminal&&w.ownerHost==link.host&&w.target==hits::Target{m.spawner,m.ordinal,m.guestId,m.hostId}){
            // Stock may already have replaced the pair. Release only our old
            // copy controller when the same accepted allocation is still live.
            auto p=mirror.pair;
            p.attackerBody=mem::Resolve(p.attacker.handle);
            p.defenderBody=mem::Resolve(p.defender.handle);
            if(p.defenderBody&&p.defender.Matches(p.defenderBody)&&
               p.attackerBody&&p.attackerBody==mem::Player(1)&&p.attacker.Matches(p.attackerBody)&&
               Current(p)==mirror.accepted)EndPartnerAction(p,mirror.accepted);
            mirror.closed=true;mirror.accepted={};SetLease(link,now,false);
            tw_player_dodge_world::Clear();tw_player_dodge_root::Clear();
        }
    }
    HandbackFinisher(mirror,scope,now,link.host,stillBound,
        [&](const Pair& p){return r20_off_guard::Infected(p.defenderBody)&&Fight(context,p)==Occupancy::Ready;},
        Current,[&](const Pair& p,const Action& a){return NativeStageRoles(a,p,mem::Seat(0))==Occupancy::Ready;},
        EndPartnerAction,[&]{
            SetLease(link,now,false);tw_player_dodge_world::Clear();tw_player_dodge_root::Clear();
            camera_history::Stage(camera_history::Kind::Handback,scope,link,mirror.last,now,now);
            HistoryFor(mirror.last).Note(mirror.last,"copy-owner-stream",link,0,"confirmed drawn finisher mismatch");
        });
    for(std::size_t index=0;index<waiting.size();){
        auto& head=waiting[index];
        const auto& next=head.move;
        const auto observeRelease=[&]{
            if(!finisher_release::enabled.load(std::memory_order_relaxed)||head.releaseObservedWire==next.serial)return;
            head.releaseObservedWire=next.serial;
            bystander::Stage stage{};
            stage.action=next.episode;stage.stage=next.phase.index;stage.move=next.name;
            stage.target=bystander::SignedTarget(next);stage.ticket.playerWire=next.serial;stage.victim=1;
            if(next.performers){
                stage.ticket.generation={next.performers->player.generation,next.performers->infected.generation};
                stage.clips={next.performers->player.clip,next.performers->infected.clip};
            }
            const bool finisher=!head.attackRoute.Bystander()&&next.witnessedPair&&!next.npcAttacks&&!next.partnerTarget&&
                next.episode&&next.serial&&stage.target&&PresentationFinisher(next);
            const bool fresh=LocalObservationAge(now,head.arrival)<=500;
            finisher_release::Actor partner{};
            if(finisher&&fresh){
                const auto body=mem::Player(1);
                const auto actor=guest_combat::Identify(body);
                if(actor.Matches(body)&&animation::OwnedEncounterPartner(actor.handle,body,link.run))partner={body,actor.handle,actor.id};
            }
            finisher_release::tracker.StageSeen({scope,next.serial,stage,partner,{},head.arrival},next.ended,finisher,fresh);
        };
        if(!next.ended)observeRelease();
        if(next.ended)infected_melee_draw::RetireSignedEntry(1,scope,next);
        host_frame::Timer holdCost(host_frame::Part::Hold,InfectedFirst(next));
        const auto consume=[&](bool validEnd=true){
            if(next.ended&&validEnd){
                observeRelease();
                if(link.host&&next.spawner)stage_priority::decisions.PlayerEnded(scope,
                    {next.spawner,next.ordinal,next.guestId,next.hostId},next.episode,next.serial,
                    next.phase.index,next.name,melee::RootName(next));
            }
            if(next.ended&&validEnd&&head.attackRoute.mode>=0&&!head.attackRoute.Bystander()){
                head.trace.orderChecked=true;head.trace.lastReceivedSerial=receivedStage.scope==scope?receivedStage.move.serial:0;
                head.trace.lastPlayedSerial=mirror.scope==scope?mirror.lastSignedPlayback:0;
                head.trace.writer="no stage write";
                signed_stage::history.Put(link,next,head.arrival,now,head.trace,"signed END","native signed END service");
            }
            if((finisher_presentation::stageFirst||finisher_presentation::ownsDeath)&&!next.ended)
                finisher_presentation::ledger.Decide(guest_combat::Scope(link),next.serial,GetTickCount64(),false,
                    head.reason?head.reason:"queue consumed without confirmed native playback");
            melee::playerDodges.FinishPlayerStage(scope,next.serial);waiting.erase(waiting.begin()+index);
        };
        const auto arrival=head.arrival;
        if(!head.checkedImpact){
            infected_melee_draw::AdvanceImpact(scope,1,next,link);
            head.checkedImpact=true;
        }
        if(melee::FreeSwing(next)){
            const auto body=mem::Player(1);
            Pair actor{};actor.attacker=guest_combat::Identify(body);actor.attackerBody=body;
            if(melee::FreeSwing(mirror.last))FollowFreeAttacker(mirror.pair,body);
            if(LocalObservationAge(now,arrival)<=500&&PlayerBound(actor,1,link,scope,now)){
                if(next.ended){
                    const auto reason=mirror.IgnoreReason(next,actor);
                    const bool accepted=mirror.End(scope,next,actor);
                    playerMeleeJournal.Note(next,accepted?"copy-end-received":"copy-ignored",link,0,accepted?nullptr:reason);
                }
                else{
                    Replay request{link,scope,next,actor,context};
                    request.nativeStartIssued=&head.nativeStartIssued;
                    const auto result=mirror.FreeOpening(scope,now,next,actor,[&]{return Current(actor);},
                        [&](const Action& action){return AttachedFreeSwing(actor,action);},[&]{
                            replay.Within(&request,&Submit,&request);return vr::Submission{request.result,!request.decided};
                        },[&]{return request.acceptedAt;});
                    if(result==Result::Wait&&index+1==waiting.size())break;
                    if(result==Result::Started||result==Result::AlreadyPlaying)SetLease(link,now,true);
                    if(result==Result::Ignore)playerMeleeJournal.Note(next,"copy-ignored",link,0,mirror.IgnoreReason(next,actor));
                    else playerMeleeJournal.Note(next,result==Result::Started?"copy-free-swing-started":
                        result==Result::Wait?"copy-free-swing-superseded":Name(result),link,0,request.refusal);
                }
            }else if(LocalObservationAge(now,arrival)<=500&&index+1==waiting.size())break;
            else playerMeleeJournal.Note(next,LocalObservationAge(now,arrival)>500?"delivery-expired":"copy-free-swing-unavailable",link,0,"free swing has no bound player");
            consume();continue;
        }
        const auto v=enemies::book.TrialView(next.spawner,next.ordinal);
        const bool finalCandidate=!next.ended&&infected_finisher_order::ExpectedFinal(next)==next.name&&
                             infected_finisher_order::LiveReceiver(next,v,link.host);
        const bool peerFinished=v.peerKilled&&!v.peerAlive&&next.witnessedPair&&
                                infected_finisher_order::LiveReceiver(next,v,link.host);
        const bool ownDebit=OwnTerminalDebit(v,link,next,now);
        const bool same=ownDebit||vr::SameEnemy(next,v,link.host)||finalCandidate||peerFinished;
        const auto a=same?melee::Actors(context,v,1):melee::ActorPair{};
        const Pair p{v.key,v.peerId,a.player,a.enemy,a.playerBody,a.enemyBody};
        if(!next.ended&&!peerFinished&&!ownDebit&&same&&
           (melee::RecordedInfectedReaction(next.name)||SignedFinisher(next.name))){
            const bool finisher=SignedFinisher(next.name);
            const bool lethal=finalCandidate||(next.performers&&terminal_tracks::Matches(
                {next.performers->player.clip,next.performers->infected.clip}));
            const hits::Target target{next.spawner,next.ordinal,next.guestId,next.hostId};
            bool partnerFirst=false;
            if(link.host&&p.defenderBody&&p.attackerBody&&melee::playerDodges.SupportsStagePriority(scope)){
                const auto localBody=mem::Player(0);
                const auto physical=guest_combat::Identify(localBody);
                const auto action=StageController(p.defender,p.defenderBody);
                melee_query::Reading current{};
                if(action&&action->instance&&physical.id&&NativeReading(*action,p,physical,current)&&
                   current.attacker==p.defender.id&&current.defender==physical.id&&
                   StageController(p.defender,p.defenderBody)==action&&PlayerBound(p,1,link,scope,now,&next,context)){
                    const auto priority=CompetingStart(link,scope,next,p,physical,*action,now);
                    partnerFirst=priority.winner()==stage_priority::Winner::Partner;
                }
            }
            const bool blocked=guest_combat::paired_hit::OutsideGrab(p.defenderBody,!link.host)||
                (!partnerFirst&&engaged::SignedStageBlocked(scope,link.host,v.key.id,now,next.serial,next.name,
                target,finisher?engaged::Input::Finisher:engaged::Input::Melee,finisher||melee::SignedMeleeFlinch(next),lethal));
            if(blocked){
                engaged::RefusedStage(scope,next.serial,target);
                head.reason="host engagement preserved";RecordStage(head,{StageBranch::Preserve,head.reason},now,"preserved");
                consume();continue;
            }
        }
        const bool mayFinish=finalCandidate&&a.enemyBody&&r20_off_guard::Infected(a.enemyBody);
        const bool fresh=LocalObservationAge(now,arrival)<=500;
        const char* bindingFailure=nullptr;
        const bool bound=same&&PlayerBound(p,1,link,scope,now,&next,context,&bindingFailure);
        if(bindingFailure&&std::string_view(bindingFailure)=="defender handle resolves to another body"){
            head.trace.predicate=defenderResolution.predicate;head.trace.expectedBody=p.defenderBody;
            head.trace.expectedGeneration=p.defender.handle.generation;head.trace.resolvedBody=defenderResolution.body;
            head.trace.resolvedGeneration=defenderResolution.generation;
            head.trace.previousEpisode=mirror.last.episode;head.trace.previousIndex=mirror.last.phase.index;
            head.trace.previousSerial=mirror.last.serial;head.trace.previousMove=mirror.last.name;
        }
        // Hosts can receive extended two-track starts. In the other direction
        // keep to the existing catalogue of player-led human contacts.
        const bool humanStage=same&&next.witnessedPair&&(link.host||(!next.performers&&!next.partnerRelative&&
            !melee::EnemyDirectedDodge(next.name)&&melee::PlayerMeleeName(next.name)))&&SignedHumanTarget(p.defenderBody,scope);
        if(head.binding.human&&bound&&!humanStage){
            HistoryFor(next).Note(next,"copy-ignored",link,0,"bound human stage lost target proof");
            consume(false);continue;
        }
        if(next.ended&&humanStage&&fresh&&bound)FollowHumanEnd(receivedStage,scope,next,p,
            [&]{return LiveSignedDefender(context,link,scope,next,p);});
        if(next.ended&&receivedStage.scope==scope&&receivedStage.human&&receivedStage.move.episode==next.episode&&
           (!humanStage||!CurrentHumanEnd(receivedStage,scope,next,p))){
            HistoryFor(next).Note(next,"copy-ignored",link,0,"END differs from latest bound human stage");
            consume(false);continue;
        }
        if(!next.ended&&melee::ValidPlayerAction(next)&&!melee::FreeSwing(next)&&
           ((humanStage&&next.witnessedPair)||(p.defenderBody&&r20_off_guard::Infected(p.defenderBody))||
            (mirror.episode==next.episode&&mirror.pair.defenderBody&&p.enemy==mirror.pair.enemy&&
             mirror.pair.defender.Matches(mirror.pair.defenderBody)&&r20_off_guard::Infected(mirror.pair.defenderBody))||
            next.performers))head.signedStage=true;
        if(fresh&&bound&&head.signedStage&&!humanStage&&!next.ended){
            WatchPairedVictim(link,scope,p,next);
            infected_melee_draw::BindSignedEntry(1,scope,next,p,arrival+500);
        }
        if(!humanStage&&head.attackRoute.Bystander()){
            const auto presented=bystander::Enemy(p.defenderBody);
            const bool sameTarget=presented&&presented->scope==scope&&presented->stage.target==bystander::SignedTarget(next);
            const bool sameBystanderTracks=sameTarget&&next.performers&&presented->playerMove==next.performers->player.move&&
                presented->enemyMove==next.performers->infected.move&&presented->clips[0]==next.performers->player.clip&&
                presented->clips[1]==next.performers->infected.clip;
            if(infected_finisher_order::ExpectedFinal(next)&&!next.ended){
                if(!sameBystanderTracks&&LocalObservationAge(now,arrival)<=500&&index+1==waiting.size())break;
                infected_finisher_order::observer.Decided(scope,now,next,sameBystanderTracks&&presented->writer==bystander::Writer::Authored);
            }
            const auto prior=receivedStage.scope==scope?receivedStage.move.serial:0;
            if(fresh&&bound&&bystanderSignedOrder.load(std::memory_order_relaxed)){
                if(ReceiveBystanderStage(receivedStage,scope,head,p)){
                    ++bystanderReceipts;head.trace.receivedPredecessorSerial=next.episode==next.serial?0:prior;
                    AcceptCaptive(scope,p,next);
                }
                if(mirror.PresentedElsewhere(scope,next,p))++bystanderOrderAdvances;
            }
            head.trace.orderChecked=true;head.trace.lastReceivedSerial=receivedStage.scope==scope?receivedStage.move.serial:0;
            head.trace.lastPlayedSerial=mirror.scope==scope?mirror.lastSignedPlayback:0;
            const auto firstWire=head.first.serial?head.first.serial:next.serial;
            if(sameTarget&&presented->stage.ticket.playerWire>=firstWire&&presented->stage.ticket.playerWire<=next.serial)
                head.trace.writer=presented->writer==bystander::Writer::Authored?"authored-pair":"P2-stream";
            signed_stage::history.Put(link,next,arrival,now,head.trace,"bystander routed","signed bystander presentation");
            HistoryFor(next).Note(next,next.ended?"copy-end-received":"copy-authored-stage",link,0,"signed bystander presentation");
            consume();continue;
        }
        if(bound&&melee::DebitFinisher(next)&&!DebitFinisherTarget(p.defenderBody,link.host,scope)){
            playerMeleeJournal.Note(next,"copy-ignored",link,0,"unsupported debit finisher target");
            consume();continue;
        }
        if(!bound&&AcceptDeadMeleeEnd(mirror,scope,next,v,link.host,fresh,[&]{return DeadMelee(link,scope,now);})){
            const char* event=PresentationFinisher(next)?"copy-finisher-end-after-death":"copy-impact-end-after-death";
            playerMeleeJournal.Note(next,event,link,LocalObservationAge(now,mirror.startedAt));
            consume();continue;
        }
        if(bound&&!head.signedStage&&!humanStage&&(!next.ended||!r20_off_guard::Infected(p.defenderBody))&&
           mirror.episode==next.episode&&next.witnessedPair&&mirror.pair.attacker==p.attacker&&
           mirror.pair.defender==p.defender&&mirror.pair.enemy==p.enemy&&mirror.pair.peer==p.peer)mirror.pair=p;
        if(!bound&&peerFinished&&index+1<waiting.size()&&MayYieldToSuccessor(next,waiting[index+1].move)&&
           LocalObservationAge(now,waiting[index+1].arrival)<=500&&AwaitingLiveFinisher(context,link,scope,now,next,p)){
            if(!head.signedStage&&mirror.episode==next.episode&&mirror.pair.attacker==p.attacker&&mirror.pair.defender==p.defender&&
               mirror.pair.enemy==p.enemy&&mirror.pair.peer==p.peer)mirror.pair=p;
            if(head.signedStage||mirror.ExpireWitnessedPhase(scope,next,p)){
                SetLease(link,now,false);
                if(head.signedStage){
                    RecordStage(head,{StageBranch::Preserve,"peer death preceded the queued finisher"},now,"preserved");
                    unplayedStage={scope,next,head.binding.pair};
                }
                vr::SwingPositions evidence{};
                evidence.stageChecks=head.checks.WithFallback("peer death preceded the queued finisher");
                playerMeleeJournal.Note(next,"copy-phase-superseded-unplayed",link,0,"peer death preceded the queued finisher",0,evidence);
                consume();continue;
            }
        }
        if(next.ended&&same&&ReceiveStreamEnd(mirror,scope,next,p)){
            HistoryFor(next).Note(next,"copy-end-received",link);
            tw_player_dodge_world::RecordEnd(scope,next.episode,now,tw_player_dodge_world::End::OwnerEnded);
            consume();continue;
        }
        if(fresh&&bound){
            if(!head.priorChecked&&!next.ended&&next.witnessedPair&&!next.phase.index&&next.episode>mirror.episode){
                head.priorChecked=true;head.priorEpisode=mirror.episode;
                head.priorFailure=PriorOpeningFailure(mirror,scope,next,p);
                priorSignedPair=PriorForOpening(mirror,scope,next,p);
            }
            if(next.ended){
                const bool signedTarget=humanStage||r20_off_guard::Infected(p.defenderBody);
                const auto verifyEnd=[&]{
                    return LiveSignedDefender(context,link,scope,next,p)&&signed_stage::InWindow(arrival,GetTickCount64());
                };
                if(signedTarget&&index&&PendingSignedEnd(waiting[index-1],scope,next,p,verifyEnd)){++index;continue;}
                const auto reason=mirror.IgnoreReason(next,p);
                if(signedTarget?EndSignedInfected(mirror,scope,next,p,verifyEnd):mirror.End(scope,next,p)){
                    if(humanStage&&CurrentHumanEnd(receivedStage,scope,next,p))receivedStage.move=next;
                    HistoryFor(next).Note(next,"copy-end-received",link);
                    tw_player_dodge_world::RecordEnd(scope,next.episode,now,tw_player_dodge_world::End::OwnerEnded);
                    tw_player_dodge_root::Clear();
                }else{
                    if(signedTarget&&EndOfUnplayedEpisode(receivedStage,mirror,scope,next,p)){
                        if(humanStage)receivedStage.move=next;
                        HistoryFor(next).Note(next,"copy-end-unplayed",link,0,"no native start for received episode");
                    }else HistoryFor(next).Note(next,"copy-ignored",link,0,reason);
                    if(mirror.closed)tw_player_dodge_world::Clear();
                }
            }
            else if(next.witnessedPair||head.signedStage){
                Replay request{link,scope,next,p,context};
                request.humanTarget=humanStage;
                request.nativePlayerAttack=humanStage||head.attackRoute.NativePair();
                if(next.precedingSwing&&mirror.episode==next.precedingSwing&&melee::FreeSwing(mirror.last)&&
                   mirror.pair.attacker==p.attacker&&mirror.accepted.instance&&AttachedFreeSwing(p,mirror.accepted)&&Current(p)==mirror.accepted)
                    head.preceding=mirror.accepted;
                request.receivedAt=arrival;request.preceding=head.preceding;request.unified=head.signedStage;
                if(next.partnerRelative)request.placement=&head.trace.placement;
                Id selectedIntro{};
                head.targetDetail=nullptr;head.infectedAtRefusal={};
                const auto start=[&](Action previous){
                    const bool checkLife=PresentationFinisher(next)&&r20_off_guard::Infected(p.defenderBody);
                    const auto before=checkLife?FinisherTargetKilled(context,p,link,scope):std::optional<bool>{};
                    if(mayFinish&&before!=false)return vr::Submission{{},true};
                    request.nativeStartIssued=&head.nativeStartIssued;
                    request.previous=previous;
                    const bool successor=index+1<waiting.size()&&melee::SameVictimEpisode(next,waiting[index+1].move)&&
                        waiting[index+1].move.serial>next.serial&&(waiting[index+1].move.ended||waiting[index+1].move.phase.index>next.phase.index);
                    if(SubmitOrConfirmReturned(request,head.returnedDodge,successor,GetTickCount64(),
                        [&]{
                            const auto call=[&]{
                                if(head.nativeStartIssued){
                                    request.refusal="waiting for the issued signed stage to appear on its controller";return;
                                }
                                replay.Within(&request,&Submit,&request);
                            };
                            if(!r20_off_guard::Infected(p.defenderBody)){call();return;}
                            if(request.unified){
                                call();
                                if(request.startEvidence.constructorCalled&&!request.startEvidence.constructorReturned&&
                                   !request.startEvidence.scriptFault&&!request.result.instance&&!request.returnedDodge.action.instance)
                                    request.decided=false;
                                return;
                            }
                            if(head.deferredRetry){
                                if(head.retryUsed||RetryFailure(request))return;
                                request.retrying=true;call();
                                if(request.scriptCalled){
                                    head.retryUsed=true;NoteGuardedStart(request,request.result.instance?"deferred retry returned an action":"deferred retry returned no action");
                                    if(!request.result.instance&&!request.returnedDodge.action.instance)request.decided=true;
                                }
                                return;
                            }
                            GuardedRootStart(request,head.retryUsed,call,[&]{return RetryFailure(request);},
                                [&](const char* why){NoteGuardedStart(request,why);});
                            if(!head.retryUsed&&!request.previous.instance&&request.scriptCalled&&request.entered&&request.decided&&
                               !request.result.instance&&!request.returnedDodge.action.instance&&request.startEvidence.constructorCalled&&
                               !request.startEvidence.constructorReturned&&!request.startEvidence.scriptFault&&melee::playerDodges.CurrentPlayerStage(scope,next.serial)){
                                const auto sample=InspectStage(request);
                                if(sample.decision.branch==StageBranch::Wait){
                                    head.deferredRetry=true;request.decided=false;
                                    RecordStage(head,sample.decision,GetTickCount64(),"waited");
                                }
                            }
                        },[&]{return StageCopy(request);}))
                        playerMeleeJournal.Note(next,"copy-dodge-target-pending",link,0,request.refusal);
                    if(checkLife&&!request.existingFinisher&&request.result.instance&&request.result.name==next.name){
                        const auto after=FinisherTargetKilled(context,p,link,scope);
                        playerMeleeJournal.Note(next,"copy-finisher-stock-life",link,0,FinisherLifeResult(before,after));
                    }
                    head.missingParticipants|=request.missingParticipants;
                    return vr::Submission{request.result,!request.decided};
                };
                Result result{};
                if(request.unified){
                    const auto first=melee::FirstSample(next,head.first);
                    auto skipped=unplayedStage;
                    if(!humanStage&&!head.binding.scope&&first.phase.index&&!SignedPredecessor(receivedStage.move,first)&&
                       !SignedPredecessor(mirror.last,first)&&!SignedSuccessor(skipped.move,first)){
                        const auto expired=melee::playerDodges.ExpiredPlayerPredecessor(scope,first);
                        if(expired.serial)skipped={scope,expired,{}};
                    }
                    if(!PrepareSignedStage(mirror,head,request,receivedStage,skipped)){
                        const bool superseded=head.trace.predicate==ConfirmedSuccessor;
                        RecordStage(head,{StageBranch::Preserve,superseded?ConfirmedSuccessor:"signed phase order or actor identity changed"},
                                    now,"preserved",nullptr,head.trace.predicate);
                        result=RejectedStage(head);
                    }else if(request.nativePlayerAttack&&
                             (bystander::Enemy(p.defenderBody)||bystander::Copy(p.attackerBody))){
                        melee_trace::Control(melee_trace::Lease,0,next.episode,next.serial,head.arrival);
                        RecordStage(head,{StageBranch::Wait,"awaiting bystander lease release"},now,"waited");
                        ++index;continue;
                    }else{
                        head.trace.admission.Passed("awaiting bystander lease release",now);
                        // PrepareSignedStage has checked the signed predecessor and both bindings.
                        if(!humanStage&&next.phase.index&&receivedStage.move.serial==next.serial&&
                           !mirror.last.performers&&!mirror.last.phase.index&&
                           mirror.episode==next.episode&&melee::playerDodges.SupportsCarry(scope)&&
                           guest_combat::InfectedHealthTarget(mem::game,p.defenderBody))
                            captiveStages.Note(mirror,receivedStage,link.host);
                        request.opensPlacement=head.opensPlacement;
                        request.receivedAt=head.arrival;
                        result=PlaySignedStage(mirror,head,request,[&](const Action& action){
                            auto sample=InspectStage(request,action);
                            if(!sample.rolesVerified&&sample.decision.branch==StageBranch::Wait)ObserveWaitRoles(sample,request);
                            if(std::string_view(sample.decision.reason)=="defender handle resolves to another body"){
                                head.trace.predicate=defenderResolution.predicate;
                                head.trace.expectedBody=p.defenderBody;head.trace.resolvedBody=defenderResolution.body;
                                head.trace.expectedGeneration=p.defender.handle.generation;
                                head.trace.resolvedGeneration=defenderResolution.generation;
                            }
                            return sample;
                        },start,
                            GetTickCount64,[&](const StageSample& s){PriorEndWhileWaiting(head,request,s);});
                    }
                }else{
                    result=mirror.PlayerMelee(scope,now,next,p,[&]{return Current(p);},[&]{return Fight(context,p);},
                        [&](const Action& action){
                            const bool paired=ExactPlayerPair(context,p,action,&next,&selectedIntro,&request.confirmFlinchImpact,
                                &request.confirmedNativeImpact,&request.confirmedNativeFinisher,&head.targetDetail,&head.infectedAtRefusal);
                            head.unpairedPlayerMove=paired?0:action.name;
                            return paired;
                        },start,[&]{return request.acceptedAt;},&tw_player_dodge_root::Clear,
                        [&]{return VictimPlayingReaction(context,p,next.name,request.result);},&head.reason);
                }
                if(result==Result::Wait){
                    if(request.unified){++index;continue;}
                    if(index+1<waiting.size()&&head.reason&&std::string_view(head.reason)=="current partner action has no confirmed target pair"&&
                       MayYieldToSuccessor(next,waiting[index+1].move)&&LocalObservationAge(now,waiting[index+1].arrival)<=500&&
                       mirror.ExpireWitnessedPhase(scope,next,p)){
                        tw_player_dodge_root::Clear();
                        vr::SwingPositions evidence{};
                        evidence.stageChecks=head.checks.WithFallback(head.reason);
                        playerMeleeJournal.Note(next,"copy-phase-superseded-unplayed",link,0,head.reason,head.unpairedPlayerMove,evidence,{},head.targetDetail,{},head.infectedAtRefusal);
                        consume();continue;
                    }
                    break;
                }
                const bool confirmed=result==Result::Started||result==Result::Advanced||result==Result::AlreadyPlaying||result==Result::FreshPhase;
                if(confirmed&&request.unified)GrabReadback(next,scope,true,"signed readback",GetTickCount64());
                if(confirmed&&mirror.accepted.instance&&mirror.accepted.generation&&mirror.episode==next.episode&&
                   mirror.last.serial==next.serial&&PairRoles(mirror.accepted,p))AcceptCaptive(scope,p,next);
                if(head.signedStage&&(finisher_presentation::stageFirst||finisher_presentation::ownsDeath)){
                    finisher_presentation::ledger.Decide(guest_combat::Scope(link),next.serial,GetTickCount64(),
                        confirmed&&mirror.accepted.instance,head.reason?head.reason:(request.refusal?request.refusal:Name(result)),ownDebit);
                }
                if(result==Result::Superseded)playerMeleeJournal.Note(next,Name(result),link,0,ConfirmedSuccessor);
                else if(result==Result::Ignore)playerMeleeJournal.Note(next,"copy-ignored",link,0,
                    head.signedStage&&head.trace.predicate?head.trace.predicate:mirror.IgnoreReason(next,p));
                else{
                    Action played{};
                    if(result==Result::VictimStarted||result==Result::VictimReacting)played=mirror.lastVictimReaction;
                    else if(result==Result::Started||result==Result::Advanced||result==Result::AlreadyPlaying||result==Result::FreshPhase)
                        played=mirror.accepted;
                    if(link.host&&result==Result::VictimStarted&&mirror.victimReactionSerial==next.serial&&v.slot<vr::mirrors.size())
                        vr::mirrors[v.slot].RememberCopiedFlinch(scope,next,p,played,now);
                    auto positions=MeleeBodyPositions(link,scope,p,1,next.name,played);
                    positions.startFrame=next.startFrame;positions.usedInCopy=request.usedInfectedFrame&&!request.usedContactFrames;
                    positions.windupFrames=next.windupFrames;positions.usedWindupFrames=request.usedWindupFrames;
                    positions.contactFrames=next.contactFrames;positions.usedContactFrames=request.usedContactFrames;
                    if(result==Result::Occupied)positions.occupancy=ReadFight(context,p);
                    if(result==Result::Refused)positions.otherDodgeTarget=request.otherDodgeTarget;
                    if(mayFinish&&(played.instance||result==Result::Refused||result==Result::Occupied)){
                        const bool attached=played.instance&&AttachedInfectedFinisher(p,played);
                        infected_finisher_order::observer.Decided(scope,now,next,attached);
                        if(attached)playerMeleeJournal.Note(next,"copy-finisher-before-death",link);
                    }
                    if(played.instance&&finisher_presentation::ownsDeath&&confirmed&&next.witnessedPair&&!next.npcAttacks&&
                       (!next.performers||(next.performers->infected.role==1&&next.performers->player.role==0))&&
                       r20_off_guard::Infected(p.defenderBody)){
                        if(pendingDeathVictim.wire&&pendingDeathVictim.wire!=next.serial)
                            finisher_presentation::ledger.LostVictim(pendingDeathVictim.key,pendingDeathVictim.wire,now,
                                "signed victim stage superseded before publication");
                        pendingDeathVictim={scope,next.serial,GetTickCount64(),played,p,
                            {guest_combat::Scope(link),{next.spawner,next.ordinal,next.guestId,next.hostId},v.key.book,p.defender.handle.generation}};
                        finisher_presentation::ledger.AwaitVictim(pendingDeathVictim.key,next.episode,next.serial,next.name,pendingDeathVictim.at);
                        BindDeathVictim(context,link,scope,next,pendingDeathVictim.at);
                    }
                    if(played.instance)NoteNativeVictim(link,scope,1,p,next,played);
                    const char* event=request.unified&&head.trace.last.branch==StageBranch::Expired?"copy-phase-expired-unplayed":Name(result);
                    HistoryFor(next).Note(next,event,link,0,
                        request.existingFinisher?"identical live infected finisher":request.existingEvasion?"identical live single-performer evasion":
                        result==Result::Occupied?(head.reason?head.reason:"other native fight"):result==Result::Refused?(request.refusal?request.refusal:"native selection refused"):request.confirmedReturnedDodge?"confirmed target on the original returned dodge":
                        request.confirmedReleasedDodge?"returned dodge retained the signed target as its previous target":
                        request.confirmedNativeFinisher&&result==Result::AlreadyPlaying?"running finisher retained both participants":
                         request.confirmedNativeImpact&&played.instance?"native impact retained both participants":
                        request.confirmFlinchImpact&&played.instance?"same infected still playing the preceding flinch":
                        selectedIntro&&played.instance?"partner's native finisher intro":request.flinchPlayback,
                        played.instance?selectedIntro:0,positions);
                }
            }
            else{
                Replay request{link,scope,next,p,context};
                const auto result=mirror.StartOrAdvance(scope,now,next,p,[&]{return Current(p);},[&](Action previous){
                    request.previous=previous;replay.Within(&request,&Submit,&request);
                    head.missingParticipants|=request.missingParticipants;return request.result;
                },[&]{return request.acceptedAt;},&tw_player_dodge_root::Clear);
                if(result==Result::Wait)break;
                if(result==Result::Ignore)journal.Note(next,"copy-ignored",link,0,mirror.IgnoreReason(next,p));
                else{
                    vr::SwingPositions positions{};
                    positions.contactFrames=next.contactFrames;positions.usedContactFrames=request.usedContactFrames;
                    journal.Note(next,Name(result),link,0,nullptr,0,positions);
                }
            }
        }else if(head.signedStage){
            if(head.trace.orderChecked){
                head.trace.lastReceivedSerial=receivedStage.scope==scope?receivedStage.move.serial:0;
                head.trace.lastPlayedSerial=mirror.scope==scope?mirror.lastSignedPlayback:0;
            }
            if(!fresh&&head.binding.scope==scope&&mirror.scope==scope&&mirror.episode==next.episode&&
               mirror.pair==head.binding.pair&&mirror.lastSignedPlayback>next.serial){
                RecordStage(head,{StageBranch::Preserve,ConfirmedSuccessor},GetTickCount64(),"preserved");
                HistoryFor(next).Note(next,Name(Result::Superseded),link,0,ConfirmedSuccessor);
                consume();continue;
            }
            const auto* why=!fresh?"original stage deadline expired":bindingFailure?bindingFailure:"signed target no longer live or mapped";
            const auto branch=fresh?StageBranch::Preserve:StageBranch::Expired;
            RecordStage(head,{branch,why},GetTickCount64(),signed_stage::Name(branch));
            unplayedStage={scope,next,head.binding.scope?head.binding.pair:bound?p:Pair{}};
            HistoryFor(next).Note(next,fresh?"enemy-no-longer-live":"copy-phase-expired-unplayed",link,0,why);
        }else if(fresh&&!(next.witnessedPair&&v.key&&(v.killed||!v.alive)))break;
        else if(!fresh&&bound&&(mirror.ExpireWitnessedPhase(scope,next,p)||
                (r20_off_guard::Infected(p.defenderBody)&&mirror.SkipInterrupted(scope,next,p)))){
            tw_player_dodge_root::Clear();
            vr::SwingPositions evidence{};
            const char* why=head.missingParticipants?"partner search unavailable":head.reason?head.reason:"original stage deadline expired";
            evidence.stageChecks=head.checks.WithFallback(why);
            playerMeleeJournal.Note(next,"copy-phase-expired-unplayed",link,0,why,
                                    head.missingParticipants?0:head.unpairedPlayerMove,evidence,{},head.missingParticipants?nullptr:head.targetDetail,{},head.infectedAtRefusal);
        }else{
            if(!next.ended&&next.spawner&&!a.enemyBody){
                const auto branch=fresh?StageBranch::Preserve:StageBranch::Expired;
                RecordStage(head,{branch,bindingFailure?bindingFailure:"target binding unavailable before script playback"},now,signed_stage::Name(branch));
                unplayedStage={scope,next,{}};
            }
            HistoryFor(next).Note(next,fresh?"enemy-no-longer-live":(head.missingParticipants?"copy-participants-expired":"delivery-expired"),link,0,head.reason);
        }
        consume();
    }
    if(mirror.closed||!mirror.accepted.instance||finisher_draw::published.load().key!=DrawKey(scope,mirror.last,mirror.pair))
        finisher_draw::published.store({});
    MaintainObserver(link,now,stillBound,Current,
        [&](const Pair& p){return Fight(context,p);},[&](const Pair& p,const Action& a){return ExactPlayerPair(context,p,a);},
        EndPartnerAction,
        [&]{
            if(MaintainDeadMelee(context,link,scope,now))return true;
            if(!AwaitingLiveFinisher(context,link,scope,now,mirror.last,mirror.pair))return false;
            SetLease(link,now,false);
            return true;
        },&lostReason);
    infected_melee_draw::SampleCover(link,scope,now);
}
inline void PrepareDodgeCallback(std::uintptr_t base,std::string_view imageHash){
    using namespace dodge_callback;
    if(!VerifySites(imageHash,[base](auto rva,auto& bytes){return mem::Read(base+rva,bytes);})){
        Refuse("dodge callback retail image or site mismatch");
        return;
    }
    const auto ptr=[base](auto rva){return reinterpret_cast<void*>(base+rva);};
    typeCheck=reinterpret_cast<TypeCheck>(ptr(MergeCallee));
    makeHandle=reinterpret_cast<MakeHandle>(ptr(EventCallee));
    if(MH_CreateCallHook(ptr(MergeCall),ptr(MergeCallee),reinterpret_cast<void*>(&NrSignedDodgeTypeCheckEntry))!=MH_OK){
        Refuse("dodge callback call hook refused");
        return;
    }
    if(MH_CreateCallHook(ptr(EventCall),ptr(EventCallee),reinterpret_cast<void*>(&NrObserveDodgeEventEntry))!=MH_OK){
        MH_RemoveHook(ptr(MergeCall));
        Refuse("dodge authored event call hook refused");
        return;
    }
    ready=true;
}
inline bool Prepare(std::uintptr_t base,std::string_view imageHash){
    if(!replay.Prepare()||!continuations.Prepare()||MH_CreateHook(reinterpret_cast<void*>(base+vr::Pins[2].rva),reinterpret_cast<void*>(&Commit),
        reinterpret_cast<void**>(&original))!=MH_OK)return false;
    originalPlayerFind=reinterpret_cast<FindMove>(base+r24_melee_owner::Pins[1].rva);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+player_melee_participants::Pins[0].rva),
        reinterpret_cast<void*>(originalPlayerFind),reinterpret_cast<void*>(&FindPlayerMove))!=MH_OK)return false;
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+participants::Pins[6].rva),
        reinterpret_cast<void*>(originalPlayerFind),reinterpret_cast<void*>(&FindContinuation))!=MH_OK)return false;
    if(!grapple_rescue::search::Prepare(base))return false;
    clicker_strike_search::attackerGate=&grapple_rescue::search::GuardSearch;
    r25_defender_snapshot::observeCopy=&Copied;
    if(std::all_of(std::begin(infected_melee_draw::Pins),std::end(infected_melee_draw::Pins),
                   [base](const auto& pin){return enemies::Matches(base,pin);})){
        if(tw_player_paired::Verify(base)){
            enemy_motion::readMotionPair=&guest_combat::paired_hit::MotionParticipants;
            guest_combat::observeDebitAction=&ObservePhysicalDebit;
            guest_combat::physicalFinisher=&guest_combat::PhysicalFinisher;
            enemies::readClickerPerformer.store(&infected_melee_draw::ClickerPerformerFor);
            enemies::readEntryStamps.store(&infected_melee_draw::EntryStampsFor);
            enemies::readClickerOpening.store(&infected_melee_draw::SoloClickerOpening);
            enemy_animation::selectionPresentation=&enemies::SelectionPresentation;
            enemies::readPhysicalAction.store(&infected_melee_draw::PhysicalAction,std::memory_order_release);
            enemies::readIndependentRunner.store(&infected_melee_draw::IndependentRunner,std::memory_order_release);
            enemies::readRootController.store(&infected_melee_draw::OrdinaryRootController,std::memory_order_release);
            enemies::host_root::dogController.store(&infected_melee_draw::DogController,std::memory_order_release);
            enemies::host_root::controller.store(&infected_melee_draw::HostRootController,std::memory_order_release);
            host_timing::nativeInfected=+[](std::uintptr_t actor,Id id,unsigned generation){
                namespace root=enemies::host_root;
                root::Body body{};root::Map map{};bool ordinary{},terminal{},timingUnknown{};
                if(root::ForActor(actor,body,map)&&map.actor==actor&&map.id==id&&map.generation==generation){
                    const auto control=root::Inspect(body,map,GetTickCount64(),&ordinary,&terminal,nullptr,&timingUnknown);
                    if(root::Acquired(control)||terminal||control==root::Owner::Dead)return true;
                    if(control==root::Owner::Ordinary)return !ordinary&&!timingUnknown;
                }
                return infected_melee_draw::HostRootController(actor,id,generation).reason==enemy_motion::RootAuthority::Participant;
            };
            enemies::readSetterNavigation.store(&infected_melee_draw::SetterNavigation);
            enemies::readNavigationAction.store(&infected_melee_draw::NavigationForSpawner,std::memory_order_release);
            tw_player_root_owner::readPartnerImpact.store(&PartnerImpactRoot,std::memory_order_release);
        }
        r97_commands::nativeVictimPose.store(&infected_melee_draw::Owns,std::memory_order_release);
        r97_commands::evaluatedVictim.store(&infected_melee_draw::Evaluated,std::memory_order_release);
    }
    PrepareDodgeCallback(base,imageHash);
    vr::expectedNativePlayerAttack=[](void* args,Id scope,Id name,mem::Handle copy,mem::Handle infected,std::uintptr_t a,std::uintptr_t b){
        return ExpectedNativePlayerAttack(replay.Any()?replay.Current():nullptr,args,scope,name,copy,infected,a,b);
    };
    vr::playerDodgeScript=&ScriptCommit;guest_combat::replicaDodgeContact=&ReplicaContact;
    guest_combat::replicaFreeContact=&FreeReplicaContact;return true;
}
}
