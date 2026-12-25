#pragma once
#include "finisher_lookup.hpp"
#include "player_dodge_native.hpp"
#include "shield_state.hpp"
#include "clicker_strike_search.hpp"
#include "status_writer.hpp"
#include "bystander_clips.hpp"
#include "paired_down_tracks.hpp"
#include "pair_reference.hpp"
#include "bystander_performers.hpp"
#include "bystander_lease.hpp"
#include "terminal_tracks.hpp"
#include "finisher_presentation.hpp"
#include "finisher_victim_hold.hpp"
#include "knife_chain_placement.hpp"
#include "bystander_wire.hpp"
#include "bystander_combat.hpp"
#include "paired_phase_evidence.hpp"
#include "enemy_stun.hpp"
#include "wound_native_stun.hpp"
#include "stun_watch.hpp"
#include "knee_playback.hpp"
#include "stun_follow.hpp"
#include "shield_state.hpp"
#include "hostage.hpp"
#include "clicker_wound_playback.hpp"
#include "gunshot_draw_watch.hpp"
#include <sstream>

namespace standalone::bystander::native {
inline nr_enemy::Link traceKillLink{};
inline Id traceOwnerPublished{};
inline void (*traceHandback)(Id,const Stage&,Id){};
inline void (*traceKillStage)(const nr_enemy::Link&,Id,const Frame&,bool){};
namespace pd=player_dodge;
namespace vr=victim_roots;
// r220 (GOAL 62): copy hand-backs armed when native animation released the copy's root.
inline std::atomic<Id> nativeRootReturns{},nativeRootRearms{};
namespace melee=r97_melee;
using Pair=pd::Pair;
using Action=vr::Action;

struct Source {
    Frame last{};
    Pair actors{};
    Action player{},enemy{};
    Id start{},rootAt{};
    MoveReference reference{};
    PlacedPhases lastPlaced{};
    std::array<Id,2> definitionClips{};
    bool hostOwned{};
};
inline Source source;
struct ReleasedPair {
    Id scope{},wire{};
    guest_combat::Actor victim{},npc{};
    Action player{},enemy{};
};
inline ReleasedPair releasedPair; // VM only
inline ReleasedPair retiredPair;
// The health receipt alone cannot identify the owner's move at an unsigned kill.
struct CaptureGate {
    Id scope{},move{},generation{},playerWire{};
    mem::Handle other{};
    unsigned playerRole{};
    const char* reason{};
    bool operator==(const CaptureGate&)const=default;
};
struct CaptureGateRow {
    CaptureGate gate{};
    Id first{},last{},otherId{},playerClip{},otherClip{};
};
inline std::mutex captureGateLock;
inline std::array<CaptureGateRow,256> captureGates{};
inline Id captureGateCount{};
inline std::atomic<Id> captureGateDrops{};
inline void NoteCaptureGate(CaptureGate gate,const Action& player,Id now){
    if(!gate.other.slot||vr::NoActor(gate.other)||!player.instance)return;
    std::unique_lock lock(captureGateLock,std::try_to_lock);
    if(!lock){++captureGateDrops;return;}
    if(captureGateCount){
        auto& last=captureGates[(captureGateCount-1)%captureGates.size()];
        if(last.gate==gate){last.last=now;return;}
    }
    auto& row=captureGates[captureGateCount++%captureGates.size()];
    row={gate,now,now};
    const auto body=mem::Resolve(gate.other);
    const auto other=guest_combat::Identify(body);
    if(vr::SameHandle(other.handle,gate.other))row.otherId=other.id;
    if(const auto def=tw_player_dodge_root::CurrentDefinition(player)){
        pd::RoleClip(def,gate.playerRole,row.playerClip);
        pd::RoleClip(def,1-gate.playerRole,row.otherClip);
    }
}
inline std::string CaptureGateStatus(){
    decltype(captureGates) rows;
    Id count{};
    {std::lock_guard lock(captureGateLock);rows=captureGates;count=captureGateCount;}
    std::ostringstream out;
    out<<"{\"total\":"<<count<<",\"dropped\":"<<captureGateDrops.load()<<",\"rows\":[";
    const auto start=count>rows.size()?count-rows.size():0;
    for(auto i=start;i<count;++i){
        const auto& r=rows[i%rows.size()];const auto& g=r.gate;
        if(i!=start)out<<',';
        out<<"{\"scope\":"<<g.scope<<",\"firstTick\":"<<r.first<<",\"lastTick\":"<<r.last
           <<",\"move\":"<<g.move<<",\"actionGeneration\":"<<g.generation<<",\"playerRole\":"<<g.playerRole
           <<",\"otherId\":"<<r.otherId<<",\"otherGeneration\":"<<g.other.generation<<",\"playerWire\":"<<g.playerWire
           <<",\"playerClip\":"<<r.playerClip<<",\"otherClip\":"<<r.otherClip<<",\"reason\":\""<<g.reason<<"\"}";
    }
    return out.str()+"]}";
}
inline std::array<std::atomic<std::uintptr_t>,2> ownerBodies{};
inline void ClearSource(){source={};ownerBodies[0]=0;ownerBodies[1]=0;}
inline Id sourceSequence{},scriptScope{};
inline evidence::Bodies Traced(const Pair& p){
    return {{{p.attackerBody,p.attacker.id,p.attacker.handle.slot,p.attacker.handle.generation},
             {p.defenderBody,p.defender.id,p.defender.handle.slot,p.defender.handle.generation}}};
}
inline evidence::Bodies Traced(const Lease* prior,Id scope,const Stage& stage){
    if(!prior||prior->scope!=scope||prior->action!=stage.action||prior->stage.target!=stage.target)return {};
    return {{{prior->copy,prior->copyId,prior->playerHandle.slot,prior->playerHandle.generation},
             {prior->infected,prior->enemyId,prior->infectedHandle.slot,prior->infectedHandle.generation}}};
}
inline Id InfectedWire(const Pair& p,const Action& enemy,Id scope){
    if(!enemy.instance)return 0;
    std::unique_lock lock(vr::sourcesLock,std::try_to_lock);
    if(lock)for(const auto& row:vr::sources){
        if(row.scope==scope&&row.action==enemy&&row.pair.enemy==p.enemy&&row.pair.peer==p.peer&&
           row.pair.attacker==p.defender&&row.pair.defender==p.attacker&&!row.move.ended)return row.move.serial;
    }
    return 0;
}
// The signed runner field carries the root actually displayed by P2. Check the
// native identity on both sides of the read, including the skeleton allocation.
inline bool Displayed(const guest_combat::Actor& actor,std::uintptr_t body,Pose& out){
    tw_movement::Locator root{};
    if(!actor.Matches(body)||!animation::TraceSkeleton(body,root)||!actor.Matches(body))return false;
    out={{root.position[0],root.position[1],root.position[2],1},root.rotation};
    return ValidPose(out);
}
// A missing signed track may still have a locally registered layer. Read only
// the exact current actor and slot. This never authorizes a second performer.
inline Id ExitClip(const guest_combat::Actor& actor,std::uintptr_t body,const Action& live,Id signedClip){
    if(signedClip||!live.instance)return signedClip;
    std::array<mem::Handle,4> slots{};
    if(!actor.Matches(body)||!mem::Read(live.instance+0x1108,slots)||!vr::NoActor(slots[2])||!vr::NoActor(slots[3]))return 0;
    for(unsigned i=0;i<2;++i)if(vr::SameHandle(slots[i],actor.handle)){
        const auto def=tw_player_dodge_root::CurrentDefinition(live);Id clip{};
        if(pd::RoleClip(def,i,clip)&&actor.Matches(body)&&pd::StageController(actor,body)==live&&
           tw_player_dodge_root::CurrentDefinition(live)==def)return clip;
    }
    return 0;
}
struct FinisherVisual {
    Id scope{},episode{},wire{},since{},through{},clip{};
    std::uintptr_t body{};
    guest_combat::Actor actor{};
    nr_enemy::Key enemy{};
    Id peer{};
    clicker_pose::Sample layer{};
    Id layerAt{};
    Action ownerAction{};
};
inline std::atomic<std::shared_ptr<const FinisherVisual>> finisherVisual;
// Script thread only. The enemy can die and release its layer before the
// physical player releases theirs. Retain the last observation's original time.
struct FinisherSample {Id scope{},wire{},at{};Target target{};Id move{},clip{};clicker_pose::Sample layer{};};
inline FinisherSample finisherSample;
// Script owns the melee mirror. Publish its visual identity only after the
// same signed stage has actually started on this copy while the victim is live.
inline void UpdateFinisherVisual(void* context,Id now,bool held){
    const auto prior=finisherVisual.load();
    const auto& m=pd::mirror;
    const auto& stage=m.last;
    const auto& p=m.pair;
    const auto scope=enemies::scopeVersion.load();
    const auto clear=[&]{if(prior)finisherVisual.store({});};
    if(prior&&!held&&context&&scope&&scope==m.scope&&scope==prior->scope&&m.episode==prior->episode&&
       (m.terminal.ended||stage.ended)&&prior->ownerAction.instance&&p.enemy==prior->enemy&&p.peer==prior->peer&&
       p.attacker==prior->actor&&p.attackerBody==prior->body&&p.attackerBody==mem::Player(1)&&p.attackerBody!=mem::Player(0)&&
       prior->actor.Matches(prior->body)&&melee::SameRoute(enemies::CurrentLink(),scope,now)&&now>=prior->since&&now-prior->since<30000){
        if(!r15_context::OwnsIdleFrame())return;
        const auto action=pd::StageController(prior->actor,prior->body);
        if(action&&*action==prior->ownerAction&&pd::Fight(context,p)!=pd::Occupancy::OtherFight&&
           ExitClip(prior->actor,prior->body,*action,0)==prior->clip){
            const clips::Script game{mem::game,context};
            const auto phase=game.CurrentPhase(prior->actor.id,prior->clip);
            if(phase&&*phase>=0.f&&*phase<1.f&&prior->layer.Valid()){
                auto live=*prior;live.layer.phase=*phase;live.layerAt=now;live.through=now+150;
                finisherVisual.store(std::make_shared<const FinisherVisual>(live));return;
            }
        }
    }
    if(held||!context||!scope||scope!=m.scope||!m.episode||m.episode!=stage.episode||
       m.terminal.ended||stage.ended||!stage.witnessedPair||stage.npcAttacks||!stage.serial||
       !(stage.performers&&melee::ValidPerformers(*stage.performers,stage.name)&&
         terminal_tracks::Matches({stage.performers->player.clip,stage.performers->infected.clip}))||!p.attackerBody){clear();return;}
    if(!r15_context::OwnsIdleFrame())return;
    const auto link=enemies::CurrentLink();
    if(!melee::SameRoute(link,scope,now)||p.attackerBody!=mem::Player(1)||
       !p.attacker.Matches(p.attackerBody)||p.attackerBody==mem::Player(0)){clear();return;}
    const auto view=enemies::book.TrialView(p.enemy.spawner,p.enemy.occurrence);
    if(view.key!=p.enemy||view.peerId!=p.peer||!view.paired||view.friendly||
       stage.spawner!=p.enemy.spawner||stage.ordinal!=p.enemy.occurrence||
       (link.host?stage.hostId:stage.guestId)!=p.enemy.id||(link.host?stage.guestId:stage.hostId)!=p.peer){clear();return;}
    const bool same=prior&&prior->scope==scope&&prior->episode==m.episode&&prior->wire==stage.serial&&
                    prior->body==p.attackerBody&&prior->actor==p.attacker&&prior->enemy==p.enemy&&prior->peer==p.peer;
    const auto live=pd::StageController(p.attacker,p.attackerBody);
    const auto& sample=finisherSample;
    const bool matching=sample.scope==scope&&sample.wire==stage.serial&&sample.move==stage.name&&
        sample.target==Target{stage.spawner,stage.hostId,stage.guestId,stage.ordinal}&&
        sample.clip&&(!stage.performers||(melee::ValidPerformers(*stage.performers,stage.name)&&
        stage.performers->player.role==0&&stage.performers->player.clip==sample.clip));
    const bool measured=matching&&clicker_pose::PhaseAt(sample.layer,sample.at,now)>=0&&
        (same||now-sample.at<=SampleLife(static_cast<Id>(tw_state::frames.oneWayMs.load())));
    const bool dead=pd::FinisherDeath(stage,p,view,link.host);
    if(!live||(!same&&!measured&&m.lastSignedPlayback!=stage.serial)){clear();return;}
    const bool retained=same&&clicker_pose::PhaseAt(prior->layer,prior->layerAt,now)>=0.f;
    auto copyMove=clicker_pose::CopyMove::Other;
    if(!live->instance||tw_player_paired::Ordinary(p.attackerBody))copyMove=clicker_pose::CopyMove::Ordinary;
    else if(*live==m.accepted||(live->name==stage.name&&pd::ExactPlayerPair(context,p,*live)))
        copyMove=clicker_pose::CopyMove::SamePair;
    if(!clicker_pose::FinisherActive(m.terminal.ended||stage.ended,pd::Fight(context,p)==pd::Occupancy::OtherFight,
       m.closed,copyMove,same,dead,retained||measured)){clear();return;}
    Id clip=same?prior->clip:0;
    if(measured&&(!clip||clip==sample.clip))clip=sample.clip;
    if(!clip){
        if(!live->instance||!view.alive||!view.peerAlive||!pd::PlayerBound(p,1,link,scope,now)||
           !pd::ExactPlayerPair(context,p,*live)){clear();return;}
        clip=ExitClip(p.attacker,p.attackerBody,*live,0);
        if(!clip||(stage.performers&&(!melee::ValidPerformers(*stage.performers,stage.name)||
           stage.performers->player.clip!=clip||stage.performers->player.role!=0))){clear();return;}
    }else if(!(view.alive&&view.peerAlive)&&!dead){clear();return;}
    const auto since=same?prior->since:now;
    if(now<since||now-since>30000){clear();return;}
    auto layer=same?prior->layer:clicker_pose::Sample{};
    auto layerAt=same?prior->layerAt:Id{};
    if(measured&&sample.clip==clip&&sample.at>=layerAt){layer=sample.layer;layerAt=sample.at;}
    if(!layerAt&&live->instance&&*live==m.accepted&&view.alive&&view.peerAlive&&
       pd::ExactPlayerPair(context,p,*live)){
        const clips::Script game{mem::game,context};
        const auto phase=game.CurrentPhase(p.attacker.id,clip);
        if(phase){
            const clicker_pose::Sample observed{*phase,game.Seconds(p.attacker.id,clip)};
            if(observed.Valid()){layer=observed;layerAt=now;}
        }
    }
    if(layerAt&&clicker_pose::PhaseAt(layer,layerAt,now)<0){clear();return;}
    if(same&&layerAt==prior->layerAt&&prior->through>now+90)return;
    finisherVisual.store(std::make_shared<const FinisherVisual>(FinisherVisual{scope,m.episode,stage.serial,
        since,now+150,clip,p.attackerBody,p.attacker,p.enemy,p.peer,layer,layerAt,live->instance?*live:(same?prior->ownerAction:Action{})}));
}
inline bool PerformerFor(std::uintptr_t body,Id now,clicker_pose::Demand& demand){
    if(body&&leasedCopy.load()==body){
        const auto l=drawing.load();
        if(l&&(l->sharedStandingLayer||(!StandingVictimPair(l->stage)&&HasGrabRig(*l,body,now)))&&infected_archetype::Clicker(l->stage.target.spawner)&&
           Copy(body)&&drawing.load()==l){
            demand={clicker_pose::Role::GrabbedPlayer,l->clips[0],0,l->ownerGrabPhase,l->stage.seconds[0],
                    l->scope,l->action,l->stage.stage,l->measuredPlayerLayer,l->sharedStandingLayer};
            return true;
        }
    }
    const auto f=finisherVisual.load();
    if(!f||f->body!=body||now>f->through||!scopeLive||!scopeLive(f->scope)||
       mem::Seat(1)!=f->actor.handle||mem::Player(0)==body||!f->actor.Matches(body))return false;
    const auto phase=clicker_pose::PhaseAt(f->layer,f->layerAt,now);
    demand={clicker_pose::Role::Finisher,f->clip,f->since,phase,f->layer.seconds,
            f->scope,f->episode,f->wire,phase>=0};
    return true;
}
inline LayerPhases SampleDisplayed(const clips::Script& game,const Stage& s,const Pair& p,
                                   const Action& player,const Action& enemy,Id now,PlacedPhases& placed,unsigned* readRoles=nullptr){
    if(readRoles)*readRoles=0;
    unsigned mask=0;
    LayerPhases layers=MissingLayers;
    const auto frame=ordinary_transition::Frame();auto sampled=placed;
    for(unsigned i=0;i<2;++i){
        const auto& actor=i?p.defender:p.attacker;const auto body=i?p.defenderBody:p.attackerBody;
        const auto& live=i?enemy:player;Pose shown{};
        if(!actor.Matches(body)||pd::StageController(actor,body)!=live)continue;
        const auto clip=ExitClip(actor,body,live,s.clips[i]);
        const auto phase=clip?game.CurrentPhase(actor.id,clip):std::nullopt;
        if(!Displayed(actor,body,shown)||pd::StageController(actor,body)!=live)continue;
        layers[i]=phase.value_or(-1.f);
        // A stream with no layer still has a placement. Keep an earlier phase
        // only when its caller has retained this exact native move and actor.
        const auto usable=clip?clip:placed.clip[i];
        sampled.Observe(i,now,usable,layers[i],shown);
        mask|=1u<<i;
    }
    if(ordinary_transition::Frame()!=frame)return MissingLayers;
    sampled.sampledFrame=frame;placed=sampled;
    if(readRoles)*readRoles=mask;
    return layers;
}
inline void RememberHostVictim(const nr_enemy::Link& link,Id scope,Id now,const Stage& s,
                               const Pair& pair,finisher_presentation::ShownBy writer){
    namespace fp=finisher_presentation;
    if(link.host||!link.Fresh(now)||s.victim!=1||!terminal_tracks::Matches(s.clips)||
       scope!=enemies::scopeVersion.load()||!pair.defender.Matches(pair.defenderBody)||
       !fp::visibleVictim||!fp::visibleVictim(pair.defenderBody))return;
    const auto row=enemies::FindActor(pair.defender);
    if(!row.paired||!row.alive||row.friendly||row.key!=pair.enemy||row.key.id!=s.target.guest||
       row.peerId!=s.target.host||row.key.spawner!=s.target.spawner||row.key.occurrence!=s.target.occurrence||
       row.key.run!=link.run||row.key.encounter!=link.encounter)return;
    fp::ledger.Presented(row.slot,{guest_combat::Scope(link),
        {s.target.spawner,s.target.occurrence,s.target.guest,s.target.host},row.key.book,pair.defender.handle.generation},now,writer);
}
inline bool MeasuredMeleeStage(const melee::Move& m,Id scope){
    if(m.ended||!melee::ValidPlayerMelee(m)||melee::EnemyDirectedDodge(m.name)||pd::PresentationFinisher(m))return false;
    if(infected_archetype::Stalker(m.spawner))return m.phase.index!=0;
    return pd::RunnerKnifeStage(m)&&melee::victimRoots.SupportsRunnerStagePlacement(scope);
}
inline std::atomic<Id> measuredFromCompletedDraw{},measuredFromDisplayedRoles{},missingTerminalAnchor{};
inline std::atomic<Id> stalkerOwnerRoots{},stalkerDivergentEntries{},stalkerCorrectionRefusals{},stalkerRootsPlaced{};
struct RefusedStalkerEntry {Id scope{},action{},stage{};Target target{};};
inline RefusedStalkerEntry refusedStalker;
inline bool OwnerGrabRoots(const Stage& s,bool guestOwned){
    const auto kind=infected_archetype::registry.Find(s.target.spawner);
    return UsesOwnerGrabRoots(s,kind==infected_archetype::Kind::Clicker,guestOwned&&kind==infected_archetype::Kind::Stalker);
}
inline std::atomic<Id> escapeOwnerSamples{},escapeDifferentHeading{},escapeBothReadBack{},escapeEndAnchors{},guestRunnerClipUnavailable{};
inline bool RunnerEscape(const Stage& s){return StandingEscapePair(s)&&infected_archetype::Runner(s.target.spawner);}
inline void (*watchRunnerFinish)(void*,const nr_enemy::Link&,Id,Id,const Frame&,bool){};
inline void MeasureTerminal(Frame& f,Id scope,Id now,const Pair& pair,const PlacedPhases& shown,
                            const LayerPhases& phases,unsigned measured,bool registered){
    f.terminalRoles.reset();f.anchorEvidence=nullptr;
    if(!f.move.solved)return;
    if(RunnerEscape(f.move)){
        if(melee::playerDodges.SupportsEscapeRoots(scope)&&UseDisplayedTerminal(f,shown,phases,measured,registered)){
            f.anchorEvidence="displayed standing escape roles";++escapeOwnerSamples;
        }
        return;
    }
    if(f.move.victim!=1||!terminal_tracks::Matches(f.move.clips))return;
    f.terminalRoles=evidence::journal.OwnerMeasurement(scope,now,f,Traced(pair));
    if(ValidTerminalMeasurement(f)){f.anchorEvidence="completed owner draw";++measuredFromCompletedDraw;return;}
    f.terminalRoles.reset();
    if(UseDisplayedTerminal(f,shown,phases,measured,registered)){
        f.anchorEvidence="displayed owner roles";++measuredFromDisplayedRoles;return;
    }
    f.anchorEvidence=!registered?"native roles unconfirmed":measured!=3?"role read incomplete":
        !shown.sampledFrame?"no common frame":shown.clip!=f.move.clips?"role clips differ":
        !shown.locator[0]||!shown.locator[1]?"role locator unavailable":
        phases[0]<0.f?"player layer unavailable":phases[1]<0.f?"infected layer unavailable":"invalid owner measurement";
    ++missingTerminalAnchor;
}
#include "paired_down_publish.inl"
inline void EndSource(const clips::Script& game,Id scope,Id now){
    if(!source.last.sequence)return;
    auto end=source.last;end.sequence=++sourceSequence;end.released=true;end.grabbedPlayer.reset();end.playerLayer={};
    end.elapsed=float(now-source.start)/1000;
    Pose lastRoot{};
    auto sampled=source.rootAt;
    const auto a=pd::StageController(source.actors.attacker,source.actors.attackerBody);
    const auto b=pd::StageController(source.actors.defender,source.actors.defenderBody);
    const bool same=a&&b&&(!a->instance||*a==source.player)&&(!b->instance||*b==source.enemy);
    if(same&&Displayed(source.actors.defender,source.actors.defenderBody,lastRoot)&&
       pd::StageController(source.actors.defender,source.actors.defenderBody)==b){end.infected=lastRoot;sampled=now;}
    auto phases=MissingLayers;
    unsigned mask{};
    if(same)phases=SampleDisplayed(game,end.move,source.actors,*a,*b,now,source.lastPlaced,&mask);
    end.terminalRoles.reset();end.anchorEvidence="release binding changed";if(same)MeasureTerminal(end,scope,now,source.actors,source.lastPlaced,phases,mask,*a==source.player&&*b==source.enemy);
    if(!same&&end.move.victim==1&&terminal_tracks::Matches(end.move.clips)&&
       source.actors.attacker.Matches(source.actors.attackerBody)&&source.actors.defender.Matches(source.actors.defenderBody)){
        // Stock can retire the allocation on the lethal debit before END.
        end.terminalRoles=evidence::journal.OwnerMeasurement(scope,now,end,Traced(source.actors));
        if(ValidTerminalMeasurement(end)){
            sampled=source.rootAt;
            end.anchorEvidence="last completed finisher draw";
        }else if(now>=source.rootAt&&RetainFinisherEndpoint(end,source.last,now-source.rootAt)){
            sampled=source.rootAt;
            end.anchorEvidence="last registered finisher draw";
        }
    }
    if(RunnerEscape(end.move)&&now>=source.rootAt&&RetainEscapeRelease(end,source.last,same,now-source.rootAt)){
        // The native controllers can clear before END. Carry the last measured render with its original age and wire.
        sampled=source.rootAt;end.anchorEvidence="last registered escape draw";
    }
    if(end.referencePhases&&!UpdateReferenceEnd(*end.referencePhases,same,mask==3&&source.lastPlaced.clip==end.move.clips,phases))
        sampled=source.rootAt; // Retention keeps its observation age, and a different cast invalidates both phases.
    if(watchRunnerFinish)watchRunnerFinish(game.context,enemies::channel.Raw(),scope,now,end,true);
    if(traceKillStage)traceKillStage(traceKillLink,scope,end,false);
    PublishEnd(scope,sampled,end);
    evidence::journal.Writer(scope,now,end,true,Traced(source.actors),"native owner","signed release",-1,false,phases,source.lastPlaced,0u);
    ClearSource();
}
// All four roles are read from the owner's current native controller, before
// asking either clip for its authored channels. An unreadable clip can thus
// still carry the signed runner stream. No move catalogue is involved.
inline void Owner(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now){
    if(paired_down::enabled&&PublishHeld(scope,now))return;
    const auto body=mem::Player(0);const auto physical=guest_combat::Identify(body);
    const auto player=pd::StageController(physical,body);
    if(!player)return;
    if(link.host&&!player->instance&&!source.last.sequence)return;
    if(paired_down::Shared(scope)&&retiredPair.scope==scope){
        if(retiredPair.victim==physical&&retiredPair.player==*player)return;
        retiredPair={};
    }
    std::array<mem::Handle,4> roles{};
    if(player->instance&&!mem::Read(player->instance+0x1108,roles))return;
    if(!vr::NoActor(roles[2])||!vr::NoActor(roles[3])){
        EndSource(game,scope,now);return;
    }
    // A committed one-role opening can name its victim in the signed melee
    // ticket before the defender joins the controller (r208 P225.0/.1).
    // This authorizes only the runner stream. Two halves still require the
    // existing ordered handles and corroborating native allocations.
    Pair signedPair{};Id playerWire{};Action signedAction{};std::optional<melee::Move> chainMove;
    {
        std::unique_lock lock(pd::ownerLock,std::try_to_lock);
        if(!lock)return;
        const auto& owner=pd::owner;
        if(owner.scope==scope&&owner.last.instance&&owner.last.generation&&(owner.last==*player||!player->instance)&&
           owner.pair.attacker==physical&&owner.pair.attackerBody==body&&
           owner.move.serial&&!owner.move.ended&&owner.move.spawner==owner.pair.enemy.spawner&&
           owner.move.ordinal==owner.pair.enemy.occurrence&&
           (link.host?owner.move.hostId:owner.move.guestId)==owner.pair.enemy.id&&
           (link.host?owner.move.guestId:owner.move.hostId)==owner.pair.peer){
            signedPair=owner.pair;playerWire=owner.move.serial;signedAction=owner.last;
            if(MeasuredMeleeStage(owner.move,scope))chainMove=owner.move;
        }
    }
    // Leave ordinary human traffic untouched. After a missed check the
    // observer can request the same measured pair used by signed chains.
    bool supplement=false;
    if(!chainMove&&playerWire&&player->instance&&*player==signedAction&&melee::playerDodges.GrabFrameRequested(scope,playerWire)){
        const auto choice=pd::ShieldDefinition(tw_player_dodge_root::CurrentDefinition(*player),
                                               enemy_animation::Family(signedPair.defenderBody)==2);
        std::unique_lock lock(pd::ownerLock,std::try_to_lock);
        if(lock&&pd::owner.scope==scope&&pd::owner.move.serial==playerWire&&pd::owner.pair==signedPair&&
           pd::owner.last==signedAction&&choice.Matches(pd::owner.move,!link.host)){
            chainMove=pd::owner.move;supplement=true;
        }
    }
    bool chain=false;
    if(chainMove&&melee::playerDodges.SupportsChainPlacement(scope)){
        const auto tracks=chainMove->performers?chainMove->performers:
            link.host?pd::ObservePerformers(signedPair,signedAction,0,nullptr,supplement?scope:0):std::nullopt;
        chain=tracks&&ChainRoles(*chainMove,*tracks);
    }
    const bool physicalFirst=vr::SameHandle(roles[0],physical.handle);
    const bool physicalSecond=vr::SameHandle(roles[1],physical.handle);
    if(!physicalFirst&&!physicalSecond&&
       (!playerWire||!vr::NoActor(roles[0])||!vr::NoActor(roles[1]))){EndSource(game,scope,now);return;}
    // Some escape definitions lose both native slots one tick before the move ends.
    // Its signed allocation can retain the previously witnessed role for exactly that pair.
    const bool retainedGrab=!physicalFirst&&!physicalSecond&&playerWire&&source.last.sequence&&
        source.last.move.victim==0&&source.actors==signedPair&&source.player==signedAction&&
        infected_archetype::Clicker(source.last.move.target.spawner);
    const bool first=!physicalSecond&&!retainedGrab;
    if(!first&&coop_revive_target::active.load()&&
       coop_revive_target::IsPatient(coop_revive_target::CurrentFrame(now),0,body)){
        EndSource(game,scope,now);return;
    }
    Id hostAttackerClip{},hostVictimClip{};
    const auto hostDef=link.host&&physicalFirst?tw_player_dodge_root::CurrentDefinition(*player):0;
    const bool terminalTracks=hostDef&&pd::RoleClip(hostDef,0,hostAttackerClip)&&pd::RoleClip(hostDef,1,hostVictimClip)&&
        terminal_tracks::Matches({hostAttackerClip,hostVictimClip});
    const bool wantsReference=melee::playerDodges.PeerWantsReference(scope);
    const bool hostFinish=link.host&&physicalFirst&&(terminalTracks||(playerWire&&pd::PresentationFinisher(player->name)))&&
                          melee::playerDodges.SupportsPlayerLayer(scope);
    const auto refuseHost=[&](const char* reason){
        const unsigned role=first?0u:1u;
        NoteCaptureGate({scope,player->name,player->generation,playerWire,roles[1-role],role,reason},*player,now);
        EndSource(game,scope,now);
    };
    if(link.host&&!wantsReference&&!physicalSecond&&!retainedGrab&&!hostFinish&&!(physicalFirst&&chain)){
        refuseHost("physical attack outside signed capture routes");return;
    }
    auto other=roles[first?1:0];
    if(vr::NoActor(other)&&playerWire)other=signedPair.defender.handle;
    if(vr::NoActor(other)){EndSource(game,scope,now);return;}
    const auto infected=mem::Resolve(other);const auto enemy=guest_combat::Identify(infected);
    if(!enemy.id||!vr::SameHandle(other,enemy.handle))return;
    const bool negotiatedGrab=physicalSecond&&paired_down::Shared(scope);
    const bool humanEntry=supplement&&chain&&physicalFirst&&signedPair.defenderBody==infected&&
        pd::SignedHumanTarget(infected,scope)&&melee::victimRoots.SupportsHumanPairs(scope);
    if(!r20_off_guard::Infected(infected)&&!humanEntry){EndSource(game,scope,now);return;}
    const auto v=enemies::FindActor(enemy);
    const Pair actors{v.key,v.peerId,physical,enemy,body,infected};
    const bool hostEscape=link.host&&physicalSecond&&infected_archetype::Runner(v.key.spawner)&&
        (player->name==melee::EllieStandingEscape||player->name==melee::AbbyStandingEscape)&&melee::playerDodges.SupportsEscapeRoots(scope);
    if(!negotiatedGrab&&link.host&&!wantsReference&&!terminalTracks&&!infected_archetype::Clicker(v.key.spawner)&&!hostEscape&&!(chain&&signedPair==actors)){
        refuseHost("no terminal tracks or supported hold or signed chain");return;
    }
    if(playerWire&&signedPair!=actors)playerWire=0;
    if(!wantsReference&&hostFinish&&!terminalTracks&&!playerWire){EndSource(game,scope,now);return;}
    // Stock posts zero HP on the same tick as the reversal. The host can
    // still measure the original, registered victim during the dying clip.
    const auto captureBound=[&](Id at){
        if(!terminalTracks)return pd::PlayerBound(actors,0,link,scope,at);
        const auto view=pd::PlayerIdentityBinding(actors,0,link,scope,at);
        if(!view.key)return false;
        if(view.alive&&view.peerAlive)return true;
        const auto reversal=vr::ownerReversal.load();
        return view.killed&&reversal.scope==scope&&reversal.move==player->name&&
            reversal.at<=at&&at-reversal.at<=4000&&reversal.pair.enemy==actors.enemy&&
            reversal.pair.peer==actors.peer&&reversal.pair.attacker==enemy&&reversal.pair.defender==physical;
    };
    if(!captureBound(now)){
        if(link.host){
            const unsigned role=first?0u:1u;
            NoteCaptureGate({scope,player->name,player->generation,playerWire,other,role,
                v.killed||v.peerKilled?"owner target already killed":"owner pair binding unavailable"},*player,now);
        }
        if(v.key&&(v.killed||v.peerKilled))EndSource(game,scope,now);
        return;
    }
    const Action& move=player->instance?*player:signedAction;
    const auto observedEnemy=pd::StageController(enemy,infected);
    const auto enemyController=observedEnemy.value_or(Action{});
    melee_trace::Track(0,body,physical.id,physical.handle.generation,move.instance,move.generation);
    melee_trace::Track(2,infected,enemy.id,enemy.handle.generation,enemyController.instance,enemyController.generation);
    const auto* otherAction=&enemyController;
    const auto ordered=pd::NativeOrder(actors,!first);
    const bool orderedRoles=pd::PairRoles(*player,ordered);
    if(!orderedRoles&&!playerWire){EndSource(game,scope,now);return;}
    Id playerClip{},enemyClip{};const unsigned playerRole=first?0u:1u;
    const auto def=player->instance?tw_player_dodge_root::CurrentDefinition(*player):0;
    const bool pairedEnemy=orderedRoles&&otherAction->instance&&pd::PairRoles(*otherAction,ordered)&&
        (*player==*otherAction||(player->lineage.Valid()&&player->lineage==otherAction->lineage));
    RoleEvidence roleInfo{};
    roleInfo.tracks[0]=DefinitionTrack(def,playerRole,playerClip);
    Id authoredOther{};
    roleInfo.tracks[1]=DefinitionTrack(def,1-playerRole,authoredOther);
    if(!pairedEnemy&&!playerWire&&!authoredOther&&
       (!source.last.sequence||source.actors.defender!=enemy||source.actors.attacker!=physical)){
        EndSource(game,scope,now);return;
    }
    const auto enemyDef=pairedEnemy?tw_player_dodge_root::CurrentDefinition(*otherAction):0;
    if(negotiatedGrab&&pairedEnemy){
        pd::RoleClip(def,playerRole,playerClip);
        pd::RoleClip(enemyDef,1-playerRole,enemyClip);
    }else if(pairedEnemy)pd::RoleClip(enemyDef,1-playerRole,enemyClip);
    if(humanEntry){
        if(!pairedEnemy||!vr::HumanRoleClip(def,0,playerClip)||!vr::HumanRoleClip(enemyDef,1,enemyClip))return;
        roleInfo.tracks[0]=roleInfo.tracks[1]=TrackState::Authored;
    }
    // One native allocation can already have registered both physical performers
    // before the infected exposes that allocation through its own controller.
    const std::array<ActorRow,2> nativeRows{{
        {ordered.attackerBody,ordered.attacker.id,ordered.attacker.handle.slot,ordered.attacker.handle.generation},
        {ordered.defenderBody,ordered.defender.id,ordered.defender.handle.slot,ordered.defender.handle.generation}}};
    tw_player_paired::detail::Observation observation{};
    bool registered=false;
    const bool sharedAction=!otherAction->instance||*otherAction==*player;
    const auto linkedTrack=[&]{
        if(!observedEnemy||!otherAction->instance||!player->lineage.Valid()||player->lineage!=otherAction->lineage)return false;
        std::array<mem::Handle,4> occupied{};Id actualClip{};
        const auto currentDef=tw_player_dodge_root::CurrentDefinition(*otherAction);
        return mem::Read(otherAction->instance+0x1108,occupied)&&vr::SameHandle(occupied[1-playerRole],enemy.handle)&&
            (vr::NoActor(occupied[playerRole])||vr::SameHandle(occupied[playerRole],physical.handle))&&
            vr::NoActor(occupied[2])&&vr::NoActor(occupied[3])&&pd::RoleClip(currentDef,1-playerRole,actualClip)&&
            actualClip==authoredOther;
    };
    const bool registrationOrder=pd::PairRoles(*player,ordered)||(playerWire&&CompatibleSlots(roles,nativeRows));
    if(!enemyClip&&observedEnemy&&registrationOrder&&playerClip&&authoredOther&&(sharedAction||linkedTrack())){
        observation=tw_player_paired::detail::Observe(mem::game,body,true);
        registered=RegisteredPair(observation,*player,nativeRows);
        if(registered)enemyClip=authoredOther;
    }
    const bool tracks=(pairedEnemy||registered)&&playerClip&&enemyClip;
    if(tracks)roleInfo.proof=registered?RoleProof::RegisteredRows:RoleProof::SeparateControllers;
    else if(roleInfo.tracks[1]==TrackState::Authored)roleInfo.proof=RoleProof::Waiting;
    else if(playerRole==0&&roleInfo.tracks[0]==TrackState::Authored&&roleInfo.tracks[1]==TrackState::Empty&&
            tw_player_dodge_root::PlayerOnlyDefinition(def))roleInfo.proof=RoleProof::OneRole;
    const Action& performer=registered&&sharedAction?*player:*otherAction;
    Roots roots{};
    if(!pd::ReadPlacementBody(body,roots[0])||!pd::ReadPlacementBody(infected,roots[1])||
       pd::StageController(physical,body)!=player||pd::StageController(enemy,infected)!=observedEnemy)return;
    const Target target{v.key.spawner,link.host?v.key.id:v.peerId,link.host?v.peerId:v.key.id,v.key.occurrence};
    if(source.last.sequence&&(source.last.move.target!=target||source.actors.attacker!=physical||source.actors.defender!=enemy||
       (RunnerEscape(source.last.move)&&source.player!=move)))
        EndSource(game,scope,now);
    // Read loss can still carry a fresh ordinary runner sample. It cannot create
    // a new native allocation or authorize the previous infected clip.
    const bool retainIdentity=!observedEnemy&&source.last.sequence&&source.actors==actors&&MoveReference::SameMove(source.player,move);
    const Action& referenceEnemy=retainIdentity?source.enemy:performer;
    auto f=source.last;f.grabbedPlayer.reset();f.playerLayer={};auto& stage=f.move;
    const bool opening=!f.sequence;
    const std::array<Id,2> clips{playerClip,enemyClip};
    const bool change=opening||source.player!=move||source.enemy!=referenceEnemy||stage.enemyMove!=performer.name||stage.clips!=clips||
        stage.victim!=(first?1u:0u)||stage.roles!=roleInfo;
    f.sequence=++sourceSequence;f.infected=roots[1];
    const std::array<Id,2> entities{physical.id,enemy.id};
    auto reference=source.reference;auto start=source.start;
    const auto wasReady=stage.solved;
    auto lastPlaced=source.lastPlaced;
    const bool registrationContinues=registered&&source.actors==actors&&MoveReference::SameMove(source.player,move)&&
        stage.roles.proof==RoleProof::Waiting&&source.definitionClips==std::array<Id,2>{playerClip,authoredOther}&&
        (!source.enemy.instance||MoveReference::SameMove(source.enemy,referenceEnemy));
    const bool sameGrab=!opening&&!first&&stage.victim==0&&source.actors==actors&&stage.target==target&&
        infected_archetype::Clicker(target.spawner)&&source.reference.world&&
        (orderedRoles||registered)&&source.last.move.action;
    const bool referenceChanged=reference.Select(move,referenceEnemy,sameGrab);
    if(opening||referenceChanged)stage.ticket.referencePhase=-1.f;
    if(opening||!MoveReference::SameMove(source.player,move)||(!registrationContinues&&!MoveReference::SameMove(source.enemy,referenceEnemy))){
        lastPlaced={};
        stage.ticket.allocation=f.sequence;
    }
    stage.ticket.generation={move.generation,performer.generation};
    stage.ticket.playerWire=playerWire;stage.ticket.infectedWire=InfectedWire(actors,*otherAction,scope);
    if(change){
        if(opening)stage.action=f.sequence;
        stage.reference=reference.world.value_or(Pose{});
        stage.target=target;stage.stage=f.sequence;stage.move=move.name;stage.enemyMove=performer.name;stage.roles=roleInfo;
        stage.clips=clips;stage.victim=first?1:0;stage.seconds={};stage.solved=false;
        stage.ticket.observedVictimPhase=-1.f;start=now;
    }
    // A duration, controller layer or align channel can become readable on
    // the next game frame. Promote recovery as a new acknowledged stage edge.
    if(tracks&&!stage.solved){
        for(unsigned i=0;i<2;++i)stage.seconds[i]=game.Seconds(entities[i],stage.clips[i]);
        const unsigned victim=stage.victim,attacker=1-victim;
        const auto vphase=game.CurrentPhase(entities[victim],stage.clips[victim]);
        const auto aphase=game.CurrentPhase(entities[attacker],stage.clips[attacker]);
        if(Duration(stage.seconds[victim])&&Duration(stage.seconds[attacker])&&(vphase||aphase)){
            const float elapsed=aphase?*aphase*stage.seconds[attacker]:*vphase*stage.seconds[victim];
            start=now-(std::min)(now,static_cast<Id>(elapsed*1000.f));
            stage.ticket.observedVictimPhase=vphase?*vphase:Phase(elapsed,stage.seconds[victim]);
            stage.solved=SamplePlacedReference(reference,roots[victim],stage.ticket.observedVictimPhase,stage.seconds[victim],
                stage.ticket.referencePhase,[&](float phase,Pose& offset){
                    return game.Aligned(entities[victim],stage.clips[victim],{},phase,offset);
                });
            stage.reference=reference.world.value_or(Pose{});
        }else if(!vphase&&!aphase)stage.seconds[victim]=0;
    }
    const bool promoted=!change&&!wasReady&&stage.solved;
    if(promoted)stage.stage=f.sequence;
    if(!captureBound(GetTickCount64())||pd::StageController(physical,body)!=player||
       pd::StageController(enemy,infected)!=observedEnemy||(player->instance&&tw_player_dodge_root::CurrentDefinition(*player)!=def)||
       (pairedEnemy&&(!pd::PairRoles(*player,ordered)||!pd::PairRoles(*otherAction,ordered)||
        tw_player_dodge_root::CurrentDefinition(*otherAction)!=enemyDef)))return;
    if(registered){
        Id firstClip{},secondClip{};
        if(tw_player_paired::detail::Observe(mem::game,body,true)!=observation||!CompatibleSlots(roles,nativeRows)||
           tw_player_dodge_root::CurrentDefinition(*player)!=def||!pd::RoleClip(def,playerRole,firstClip)||
           !pd::RoleClip(def,1-playerRole,secondClip)||firstClip!=playerClip||secondClip!=enemyClip||
           (!sharedAction&&!linkedTrack()))return;
    }
    if(player->instance){
        std::array<mem::Handle,4> committedRoles{};
        if(!mem::Read(player->instance+0x1108,committedRoles)||committedRoles!=roles)return;
    }
    if(!orderedRoles){
        std::unique_lock lock(pd::ownerLock,std::try_to_lock);
        if(!lock||!playerWire||pd::owner.scope!=scope||pd::owner.move.serial!=playerWire||
           pd::owner.move.ended||pd::owner.last!=signedAction||pd::owner.pair!=actors)return;
    }
    Pose displayed{};
    const bool freshDisplay=Displayed(enemy,infected,displayed);
    if(freshDisplay)f.infected=displayed;
    else if(source.last.sequence&&source.actors==actors&&source.last.move.target==target&&
            source.last.move.ticket.allocation==stage.ticket.allocation&&source.last.move.ticket.generation==stage.ticket.generation){
        // A retained sample keeps its actual age on the wire.
        f.infected=source.last.infected;
    }else return;
    const auto sampledAt=freshDisplay?now:source.rootAt;
    if(!sampledAt)return;
    unsigned measuredRoles{};
    const auto ownerLayers=SampleDisplayed(game,stage,actors,*player,enemyController,now,lastPlaced,&measuredRoles);
    if(wantsReference){
        f.referencePhases=tracks&&measuredRoles==3&&lastPlaced.clip==stage.clips?ownerLayers:MissingLayers;
    }
    MeasureTerminal(f,scope,now,actors,lastPlaced,ownerLayers,measuredRoles,tracks&&(first||RunnerEscape(stage)));
    if(watchRunnerFinish)watchRunnerFinish(game.context,link,scope,now,f,true);
    if((measuredRoles&1)&&playerClip&&ownerLayers[0]>=0&&
       ((first&&tracks&&terminal_tracks::Matches(stage.clips))||
        (infected_archetype::Clicker(target.spawner)&&(!first||(playerWire&&pd::PresentationFinisher(move.name)))))){
        const float seconds=Duration(stage.seconds[0])?stage.seconds[0]:game.Seconds(physical.id,playerClip);
        if(Duration(seconds))f.playerLayer={ownerLayers[0],seconds};
    }
    if(chain&&playerWire&&ChainTicket(*chainMove,stage,!link.host)&&tracks&&first&&stage.solved&&measuredRoles==3&&lastPlaced.sampledFrame&&
       ownerLayers[0]>=0.f&&ownerLayers[1]>=0.f&&lastPlaced.clip==stage.clips&&
       lastPlaced.locator[0]&&lastPlaced.locator[1]){
        f.terminalRoles=MeasuredTerminal{{*lastPlaced.locator[0],*lastPlaced.locator[1]},ownerLayers,f.sequence,lastPlaced.sampledFrame};
    }
    if(negotiatedGrab&&pairedEnemy&&tracks&&stage.solved&&lastPlaced.clip==stage.clips)
        CaptureGrabRoots(f,lastPlaced,measuredRoles);
    // Only a requested extra packet is presentation-only. Existing guest
    // infected frames keep their normal route even when carrying more samples.
    f.measurementOnly=humanEntry||(link.host&&supplement&&physicalFirst&&!hostFinish&&!wantsReference);
    if(f.measurementOnly){
        if(!playerWire||!f.terminalRoles)return;
        f.referencePhases.reset();
    }
    if(tracks&&stage.solved&&(OwnerGrabRoots(stage,!link.host)||(RunnerEscape(stage)&&f.terminalRoles))&&CaptureGrabRoots(f,lastPlaced,measuredRoles)&&
       infected_archetype::Stalker(target.spawner))++stalkerOwnerRoots;
    // Reverse entries need the owner's measured grab, terminal player layer or chain roles.
    if(link.host&&!wantsReference&&opening&&!f.grabbedPlayer&&!(hostFinish&&f.playerLayer.Valid())&&!(chain&&f.terminalRoles)&&!(hostEscape&&f.terminalRoles)){
        const unsigned role=first?0u:1u;
        NoteCaptureGate({scope,player->name,player->generation,playerWire,other,role,"opening lacks measured roles"},*player,now);
        return;
    }
    if(!captureBound(GetTickCount64())||pd::StageController(physical,body)!=player||
       pd::StageController(enemy,infected)!=observedEnemy)return;
    source.lastPlaced=lastPlaced;source.definitionClips={playerClip,authoredOther};
    ownerBodies[0]=body;ownerBodies[1]=infected;
    source.hostOwned=link.host;
    source.actors=actors;source.player=move;source.enemy=referenceEnemy;source.rootAt=(f.grabbedPlayer||f.terminalRoles)?now:sampledAt;
    source.reference=reference;source.start=start;f.elapsed=float(now-start)/1000.f;source.last=f;
    traceOwnerPublished=f.sequence;
    if(traceKillStage&&(change||promoted))traceKillStage(link,scope,f,false);
    FromOwner(link.host).Publish(scope,source.rootAt,f,change||promoted);
    if(melee_trace::memory.load())melee_trace::PairWindow(scope,now,f.move,Traced(actors),true,false,-1.f,ownerLayers,"native owner","observed native move",f.sequence);
    evidence::journal.Writer(scope,now,f,true,Traced(actors),"native owner","observed native move",-1,false,ownerLayers,lastPlaced,1u|(freshDisplay?2u:0u));
}
struct Active {
    Pair actors{};
    Stage stage{};
    std::array<Id,2> entities{};
    Id began{};
    float elapsedAtStart{};
    bool playing{};
    std::array<ClipRoot,2> placements{};
    PerformerControls controls{};
    Id scope{},wire{};
    std::array<LayerClock,2> clocks{};
    PlacedPhases lastPlaced{};
    float lastWeight{-1.f};
    Id entranceAt{};
    unsigned drawRoles{3};
    GrabPlacement grabPlacement;
    bool sharedStandingLayer{};
};
inline Active active;
// A physical takeover retires the drawing lease. Keep only the bound identity
// for the release journal so both final rigs can still be observed read-only.
struct GrabConflict {
    Id scope{},action{};
    Target target{};
    Pair pair{};
};
inline GrabConflict grabConflict;
inline Playback playback;
inline std::optional<Received> current;
inline TerminalStartWait terminalStartWait;
inline std::atomic<Id> terminalBeforeStart{},terminalSameFrameStarts{},terminalSameFramePlaced{};
inline void (*rescueGrabEnd)(Id,const Frame&){};
inline bool (*rescuePresenting)(Id,const Target&){};
struct Sample {Id at{},sequence{};Stage stage{};const char* writer{};const char* reason{};float elapsed{},weight{};};
inline std::array<Sample,512> history{};
inline std::mutex historyLock;
inline Id written{};
inline void Journal(Id now,const Frame& f,const char* why,float elapsed,float weight=0,
                    const evidence::Bodies& bodies={},const char* actual=nullptr,float releaseWeight=-1.f,
                    LayerPhases exitLayers=MissingLayers,PlacedPhases placed={},std::optional<unsigned> signedRoles={},
                    std::optional<bool> referencePlaced={}){
    const bool host=enemies::CurrentLink().host;
    const char* writer=actual?actual:playback.writer==Writer::AI?(host?"P1-AI":"P2-AI"):
        playback.writer==Writer::Authored?"authored-pair":(host?"P2-stream":"P1-stream");
    const float nativeWeight=f.released?releaseWeight:playback.writer==Writer::Authored?weight:-1.f;
    const float drawnWeight=referencePlaced.has_value()?(*referencePlaced?weight:-1.f):nativeWeight;
    const bool refused=referencePlaced.has_value()?!*referencePlaced:playback.writer==Writer::OwnerStream;
    evidence::journal.Writer(scriptScope,now,f,false,bodies,writer,why,drawnWeight,refused,exitLayers,placed,signedRoles);
    std::lock_guard guard(historyLock);
    history[written++%history.size()]={now,f.sequence,f.move,writer,why,elapsed,weight};
}
inline std::string ReferenceStatus();
inline std::string VictimHoldStatus();
inline std::string Status(){
    const auto phases=status_writer::History(status_writer::PhaseEvidence,[]{return evidence::journal.Json();});
    const auto gates=CaptureGateStatus();
    auto rows=std::make_unique<decltype(history)>();
    Id count{};
    {std::lock_guard guard(historyLock);*rows=history;count=written;}
    std::ostringstream out;out<<"{\"signedPairPlayback\":\""<<(playback_options::reference?"reference":"native")<<"\",\"playbackWriters\":"<<ReferenceStatus()<<",\"hostCaptureGates\":"<<gates<<",\"frames\":"<<count<<",\"bystanderPlayerAttacks\":"<<int(requestedPlayerAttacks.load())<<",\"nativeRootReturns\":"<<nativeRootReturns.load()<<",\"nativeRootRearms\":"<<nativeRootRearms.load()<<",\"rows\":[";
    const auto first=count>(Id)rows->size()?count-rows->size():0;
    for(auto i=first;i<count;++i){
        const auto& s=(*rows)[i%rows->size()];
        if(i!=first)out<<',';
        out<<"{\"tick\":"<<s.at<<",\"action\":"<<s.stage.action<<",\"stage\":"<<s.stage.stage<<",\"frame\":"<<s.sequence
           <<",\"hostId\":\""<<s.stage.target.host<<"\",\"writer\":\""<<s.writer
           <<"\",\"reason\":\""<<s.reason<<"\",\"elapsed\":"<<s.elapsed<<",\"blend\":"<<s.weight;
        WriteStage(out,s.stage,s.sequence);out<<'}';
    }
    out<<"],\"standingGrabTakeovers\":"<<grab_selection::Json()
       <<",\"grabPartnerRigMatched\":"<<grabRigMatched.load()<<",\"grabPartnerRigCorrected\":"<<grabRigCorrected.load()
       <<",\"grabPartnerRigMissed\":"<<grabRigMissed.load()<<",\"grabLayersContinued\":"<<grabLayersContinued.load()
       <<",\"clickerPerformerPrograms\":{\"grabPlayed\":"<<r97_players::performerAccepted[0].load()
       <<",\"grabNative\":"<<r97_players::performerNative[0].load()<<",\"finisherPlayed\":"<<r97_players::performerAccepted[1].load()
       <<",\"finisherNative\":"<<r97_players::performerNative[1].load()
       <<",\"grabRoleDrawn\":"<<r97_players::performerRoleDrawn[0].load()<<",\"finisherRoleDrawn\":"<<r97_players::performerRoleDrawn[1].load()
       <<",\"grabSharedStock\":"<<r97_players::grabSharedStock.load()<<",\"grabSharedReplay\":"<<r97_players::grabSharedReplay.load()
       <<",\"grabSharedNativeOnGap\":"<<r97_players::grabSharedNativeOnGap.load()
       <<",\"missingRoleAsset\":["<<r97_players::performerMissingAsset[0].load()<<','<<r97_players::performerMissingAsset[1].load()
       <<"],\"missingRolePhase\":["<<r97_players::performerNoPhase[0].load()<<','<<r97_players::performerNoPhase[1].load()
       <<"],\"performerClipFrames\":[";
    for(unsigned role=0;role<2;++role){
        const auto last=r97_players::performerLastFrame[role].load(std::memory_order_relaxed);
        if(role)out<<',';
        out<<"{\"frameIndex\":"<<std::bit_cast<float>(static_cast<std::uint32_t>(last))<<",\"frameCount\":"<<(last>>32)
           <<",\"drawsPastFirstFrame\":"<<r97_players::performerPastFirstFrame[role].load(std::memory_order_relaxed)<<'}';
    }
    out<<"],\"finisherRecoveryBody\":"<<r97_players::finisherRecoveryBody.load()<<",\"finisherRecoveryNative\":"<<r97_players::finisherRecoveryNative.load()<<",\"finisherRecoveryHeld\":"<<r97_players::finisherRecoveryHeld.load()
       <<"}"<<VictimHoldStatus()<<",\"finisherRelease\":"<<finisher_release::measurements.Status()
       <<",\"handbacks\":"<<handbacks.Status()<<",\"phaseEvidence\":"<<phases<<'}';return out.str();
}
inline bool LosingCopy(Id scope,const Stage& stage,mem::Handle handle){
    if(stage.victim!=1||!pair_direction::channel.Active(scope))return false;
    const auto& t=stage.target;
    const bool host=guest_combat::activeHost.load();
    return pair_direction::channel.Current(scope).Find(scope,host,{t.spawner,t.occurrence,t.guest,t.host},
        GetTickCount64(),handle.generation,handle.slot)!=nullptr;
}
inline bool ReturnBodyAlive(const ReturnLocator& slot){
    const bool copy=slot.destination==Destination::PlayerStream;
    const guest_combat::Actor actor{slot.handle,slot.entity};
    if(!combat::Bound(actor,slot.body,copy))return false;
    if(!copy&&LosingCopy(slot.scope,slot.provenance,slot.handle))return false;
    if(copy){
        tw_player_root_owner::Health life{};
        return tw_player_root_owner::HasLife(slot.body,life);
    }
    std::uintptr_t component{};float health{};
    std::uint8_t down{};
    return guest_combat::ReadHealth(mem::game,actor,slot.body,0,component,health)&&health>0&&
           mem::Read(slot.body+0x9dc,down)&&!(down&1)&&actor.Matches(slot.body);
}
inline void ArmReturn(Id scope,const Stage& stage,Id wire,const guest_combat::Actor& actor,std::uintptr_t body,Destination to,const std::optional<Pose>& committed={},float phase=-1.f,Id clip=0,bool clickerEscape=false,Id fendOffThrough=0,const std::optional<finisher_release::End>& finisher={}){
    ReturnLocator slot{scope,stage.action,stage.stage,actor.id,body,actor.handle,to};
    slot.wire=wire;slot.provenance=stage;slot.finisher=finisher;
    if(const auto prior=drawing.load();prior&&prior->scope==scope&&
       (to==Destination::PlayerStream?
          ((prior->roles&1)&&prior->copy==body&&prior->copyId==actor.id&&prior->playerHandle==actor.handle):
          ((prior->roles&2)&&prior->infected==body&&prior->enemyId==actor.id&&prior->infectedHandle==actor.handle)))
        slot.before=WriterName(prior->writer);
    else if(!wire&&to==Destination::PlayerStream)slot.before="native action";
    if(clickerEscape&&to==Destination::RunnerAI&&stage.victim==0&&!StandingVictimPair(stage)&&infected_archetype::Clicker(stage.target.spawner))
        slot.escape.emplace();
    if(!ReturnBodyAlive(slot))return;
    if(committed)slot.glide.from=*committed;
    else if(!Displayed(actor,body,slot.glide.from))return;
    if(fendOffThrough&&to==Destination::PlayerStream&&committed&&stage.victim==0&&!StandingVictimPair(stage)&&
       infected_archetype::Clicker(stage.target.spawner)&&GetTickCount64()<=fendOffThrough)
        slot.fendOff=FendOffDraw{*committed,fendOffThrough};
    slot.exitPhase=phase;slot.clip=clip;
    if(ValidPose(slot.glide.from)&&actor.Matches(body)&&ReturnBodyAlive(slot))handbacks.Arm(slot);
}
// r220 (GOAL 62): native animation held the copy's root (its owner's melee action,
// finisher, contact or dodge). Twelve Weeks releases a puppet from its displayed offset
// onto the moving network target (paired.c:570-646); without this the first ordinary
// locator snapped it (r217: 73.5 degrees and 0.683 m in 47 ms). A pair's own hand-back
// keeps priority. The action id marks this kind of return in the hand-back journal.
inline constexpr Id NativeRootReturn=~Id{0};
inline void ReturnCopyFromNative(Id scope,std::uintptr_t body,const finisher_release::Stream* stream){
    // r223 (GOAL 70): a pair's own hand-back keeps priority. Our own earlier return is
    // re-armed from the newly displayed pose: in r220 native animation reclaimed the copy
    // mid-glide, the wall-clock glide expired unseen, and the copy snapped (A878, 104 deg).
    if(!body||handbacks.HoldsOther(Destination::PlayerStream,body,NativeRootReturn)){
        if(stream)finisher_release::tracker.Lost();
        return;
    }
    const auto actor=guest_combat::Identify(body);
    if(!actor.id||!actor.Matches(body)){
        if(stream)finisher_release::tracker.Lost(finisher_release::Refusal::Rebind);
        return;
    }
    Stage stage{};stage.action=NativeRootReturn;
    const bool rearm=handbacks.Holds(Destination::PlayerStream,body);
    const auto end=stream?finisher_release::ForReturn(finisher_release::tracker,scope,{body,actor.handle,actor.id},*stream):std::nullopt;
    // Keep the native return's arbitration key. The signed ticket qualifies only its drawing policy.
    ArmReturn(scope,stage,0,actor,body,Destination::PlayerStream,{},-1.f,0,false,0,end);
    if(handbacks.Holds(Destination::PlayerStream,body))++(rearm?nativeRootRearms:nativeRootReturns);
}
inline void ReturnCopyFromNative(Id scope,std::uintptr_t body){ReturnCopyFromNative(scope,body,nullptr);}
struct CopyTail {
    Id scope{},wire{},body{},at{};guest_combat::Actor actor{};Stage stage{};ClipRoot placement{};
    float phase{};Action controller{};Handback entrance{};
};
inline CopyTail tail;
inline void EndTail(bool handback){
    tailThrough=0;tailBinding.store({});
    if(handback&&tail.scope&&tail.actor.Matches(tail.body)&&mem::Player(1)==tail.body){
        Pose shown{};if(Displayed(tail.actor,tail.body,shown))ArmReturn(tail.scope,tail.stage,tail.wire,tail.actor,
            tail.body,Destination::PlayerStream,shown,tail.phase,tail.stage.clips[0]);
    }
    tail={};
}
inline bool BeginTail(Id scope,Id now,const Frame& f,const Pair& pair,float phase){
    if(!active.playing||!(active.drawRoles&1)||!active.stage.clips[0]||phase>=1||phase<0||mem::Player(1)!=pair.attackerBody||
       !pair.attacker.Matches(pair.attackerBody)||localConflict.load()==f.move.action)return false;
    const auto observedController=pd::StageController(pair.attacker,pair.attackerBody);
    Pose shown{};
    if(!observedController||!Displayed(pair.attacker,pair.attackerBody,shown))return false;
    tail={scope,f.sequence,pair.attackerBody,now,pair.attacker,active.stage,active.placements[0],phase,*observedController};
    tail.entrance.from=shown;
    tailBinding.store(std::make_shared<const TailBinding>(TailBinding{scope,f.move.action,pair.attacker.id,pair.attackerBody,pair.attacker.handle}));
    tailThrough.store(now+180,std::memory_order_release);return true;
}
inline void ServiceTail(const clips::Script& game,Id scope,Id now){
    if(!tail.scope)return;
    tw_player_root_owner::Health life{};
    const bool owns=scope==tail.scope&&TailOwns(tail.body)&&tw_player_root_owner::HasLife(tail.body,life);
    const auto ctl=owns?pd::StageController(tail.actor,tail.body):std::nullopt;
    const bool newer=ctl&&ctl->instance&&*ctl!=tail.controller;
    const auto clip=tail.stage.clips[0];
    const auto phase=owns&&ctl&&!newer?game.CurrentPhase(tail.actor.id,clip):std::nullopt;
    if(!phase||*phase>=1||*phase<tail.phase||now<tail.at||now-tail.at>=180){
        if(phase&&*phase<1&&owns&&!newer&&now>=tail.at&&now-tail.at>=180)game.Fade(tail.actor.id,clip,.08f);
        EndTail(scope==tail.scope&&!newer&&localConflict.load()!=tail.stage.action);return;
    }
    if(*phase>tail.phase){tail.phase=*phase;tail.at=now;}
    Pose resolved{};
    if(!tail.placement.World(tail.stage.reference,*phase,[&](float t,Pose& p){return game.Aligned(tail.actor.id,clip,{},t,p);},resolved)||
       !TailOwns(tail.body)){EndTail(true);return;}
    Pose handoff{};const auto& selected=tail.entrance.Draw(resolved,static_cast<double>(now),handoff)?handoff:resolved;
    if(tail.entrance.metres>4.f||!game.Place(tail.actor.id,selected)){EndTail(true);return;}
    tailThrough=now+180;
}
inline void HandCopyBack(const std::shared_ptr<const Lease>& lease,const Frame& edge){
    if(lease&&lease->writer==Writer::Authored)
        ArmReturn(lease->scope,edge.move,edge.sequence,{lease->playerHandle,lease->copyId},lease->copy,Destination::PlayerStream);
}
#include "paired_down_restore.inl"
inline bool SetControl(unsigned i,BodyFlags flags,bool restore){
    const auto& p=active.actors;
    combat::Result result{};
    bool skipped=false;
    if(i&&restore){
        const auto v=enemies::book.TrialView(p.enemy.spawner,p.enemy.occurrence);
        if(v.key==p.enemy&&v.peerId==p.peer&&(v.killed||v.peerKilled||v.guestDeathReported)){
            skipped=true;result.outcome="dead runner (roster)";
        }
    }
    const bool ok=!skipped&&(i?combat::Apply(p.defender,p.defenderBody,false,flags,restore,&result):
                               combat::Apply(p.attacker,p.attackerBody,true,flags,restore,&result));
    if(paired_down::enabled&&restore&&!ok&&!skipped)
        repairs[i]={p,active.scope,active.wire,GetTickCount64(),active.stage,flags};
    evidence::journal.Control({active.scope,GetTickCount64(),active.wire,active.stage,Traced(p)[i],i,
        active.controls.before[i],flags,result.applied,restore?"restore":"take",result.outcome});
    return ok;
}
inline bool stoppedAttacker{}; // VM only, cleared for every incoming release.
inline void FadeActive(const clips::Script& game,bool cut){
    if(active.playing){
        const unsigned victim=active.stage.victim;
        for(unsigned i=0;i<2;++i){
            const auto& actor=i?active.actors.defender:active.actors.attacker;
            const auto body=mem::Resolve(actor.handle);
            if((active.drawRoles&(1u<<i))&&(i!=victim||cut)&&actor.Matches(body)&&body!=mem::Player(0)&&(!i?body==mem::Player(1):body!=mem::Player(1)))
            {
                const bool stopped=game.Fade(active.entities[i],active.stage.clips[i]);
                if(i==1&&!victim)stoppedAttacker=stopped;
            }
        }
    }
}
inline void ReleaseActive(){
    Unpublish();active.controls.Release(SetControl);
    if(active.playing&&traceHandback)traceHandback(active.scope,active.stage,active.began);
    active={};playback.Release();
}
inline void Drop(const clips::Script& game,bool cut){
    FadeActive(game,cut);ReleaseActive();
}
inline float Clock(const Received& row,Id now){
    const float transit=static_cast<float>(tw_state::frames.oneWayMs.load());
    return row.frame.elapsed+(static_cast<float>(row.queueMs)+float(now>=row.at?now-row.at:0)+transit)/1000.f;
}
inline bool FreshRunner(const Received& row,Id now){
    return FreshRunnerSample(row,now,static_cast<Id>(tw_state::frames.oneWayMs.load()),native_join::ReplicaReportMs);
}
inline bool ClickerTargetOnly(const Pair& pair,const Action& physical,const Action& enemy){
    if(physical.instance||!enemy.instance||!enemy.generation||!infected_archetype::Clicker(pair.enemy.spawner))return false;
    const auto local=mem::Player(0);const auto fighter=guest_combat::Identify(local);
    if(!fighter.id||local==pair.attackerBody||local==pair.defenderBody)return false;
    std::array<mem::Handle,4> slots{};
    if(!mem::Read(enemy.instance+0x1108,slots)||!vr::SameHandle(slots[0],pair.defender.handle)||
       !vr::SameHandle(slots[1],fighter.handle)||!vr::NoActor(slots[2])||!vr::NoActor(slots[3]))return false;
    tw_player_paired::detail::Observation npc{};
    npc.action.generation=enemy.generation;npc.action.live=enemy.instance;
    const auto rows=[&]{return tw_player_paired::detail::ObserveRows(mem::game,pair.defenderBody,npc,true);};
    const auto physicalRows=tw_player_paired::detail::Observe(mem::game,local,true);
    const auto seen=rows();
    const ActorRow actor{pair.defenderBody,pair.defender.id,pair.defender.handle.slot,pair.defender.handle.generation};
    std::array<mem::Handle,4> again{};
    return physicalRows.state==tw_player_paired::State::Ordinary&&!physicalRows.action.live&&OnlyRegisteredClicker(seen,actor)&&
           fighter.Matches(local)&&mem::Player(0)==local&&pd::StageController(fighter,local)==physical&&
           pd::StageController(pair.defender,pair.defenderBody)==enemy&&seen==rows()&&
           mem::Read(enemy.instance+0x1108,again)&&again==slots;
}
inline bool InP1Fight(const Pair& p,const Action& physical,const Action& enemy){
    const auto local=mem::Seat(0);
    const auto names=[&](const Action& action,mem::Handle participant){
        std::array<mem::Handle,2> slots{};
        return action.instance&&mem::Read(action.instance+0x1108,slots)&&
            (vr::SameHandle(slots[0],participant)||vr::SameHandle(slots[1],participant));
    };
    return names(physical,p.defender.handle)||names(enemy,local);
}
#include "terminal_role_placement.inl"
#include "knife_chain_placement.inl"
// psync_tick samples the actual layer on each body. An unreadable early layer
// skips that half's placement until the first observation or the lost-layer rule.
inline LayerPhases Evaluated(const clips::Script& game,const Stage& s,float elapsed,Roots& aligned,LayerPhases& localLayers){
    LayerPhases placed=MissingLayers;
    for(unsigned i=0;i<2;++i){
        const float raw=game.CurrentPhase(active.entities[i],s.clips[i]).value_or(-1.f);
        localLayers[i]=raw;
        const float phase=active.clocks[i].Placement(raw,elapsed,s.seconds[i]);
        if(phase<0)continue;
        if(active.placements[i].World(s.reference,phase,[&](float t,Pose& out){
            return game.Aligned(active.entities[i],s.clips[i],{},t,out);
        },aligned[i]))placed[i]=phase;
    }
    return placed;
}
inline void RefuseStalker(const clips::Script& game,Id scope,Id now,const Frame& f,const Pair& p,float elapsed,const char* why){
    refusedStalker={scope,f.move.action,f.move.stage,f.move.target};
    ++stalkerCorrectionRefusals;
    Drop(game,true);playback.Refuse();playback.retryLocal=false;
    Journal(now,f,why,elapsed,0,Traced(p),"ordinary player and infected");
}
inline const char* Start(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,
                         const Frame& f,const Pair& p,const Action& player,const Action& enemy,float elapsed,bool segment,bool nomination,bool fresh,bool& divergentStalker){
    const auto& s=f.move;
    const std::array<Id,2> entities{p.attacker.id,p.defender.id};
    if(const auto* why=SourceRefusal(s))return why;
    if(paired_down::enabled&&Repairing())return "participant unavailable";
    if(!playback.MayPlay(f,elapsed))return "stage expired";
    Roots local{},aligned{};
    if(!pd::PlayerBound(p,1,link,scope,now)||!pd::ReadPlacementBody(p.attackerBody,local[0])||
       !pd::ReadPlacementBody(p.defenderBody,local[1]))return "participant unavailable";
    if(s.victim==1)if(const auto* why=pd::FinisherClipRefusal(p,s.clips,[&](const auto& lookup){
        finisher_lookup::Row drawReceipt{scope,now,s.action,f.sequence,p.attacker.id,p.attacker.handle.generation,
                                      s.clips,lookup,link.host};
        {
            auto& joinState=native_join::shared;
            std::unique_lock guard(joinState.mutex,std::try_to_lock);
            if(guard)drawReceipt.Banks(joinState.boundPartnerAssets[1],joinState.flow.Attempt());
        }
        finisher_lookup::checks.Add(drawReceipt);
    }))return why;
    for(unsigned i=0;i<2;++i)
        if(!Duration(game.Seconds(entities[i],s.clips[i])))return "clip unavailable";
    std::array<ClipRoot,2> placements{};
    const bool authored=Expected(game,s,entities,elapsed,placements,aligned);
    if(s.victim==0){
        Roots shown{};
        if(!Displayed(p.attacker,p.attackerBody,shown[0])||!Displayed(p.defender,p.defenderBody,shown[1]))
            return "grab displayed rig unavailable";
        const bool stalker=link.host&&infected_archetype::Stalker(s.target.spawner)&&StandingVictimPair(s);
        if(stalker&&fresh&&GrabPairSample(f)){
            if(const char* why=StalkerCorrection(shown,{*f.grabbedPlayer,f.infected}))return why;
            divergentStalker=!authored||!WithinGrabEntrance(local,aligned)||!WithinGrabEntrance(shown,aligned);
        }
        if(const char* why=GrabEntrance(f,fresh,(paired_down::Shared(scope)&&GrabPairSample(f))||OwnerGrabRoots(s,link.host)||(RunnerEscape(s)&&ValidTerminalMeasurement(f)),authored,shown,local,aligned))return why;
    }else if(!authored)return "authored align unavailable";
    const auto ordered=pd::NativeOrder(p,s.victim==0);
    const auto physical=mem::Seat(0);
    if(player.instance&&pd::NativeStageRoles(player,p,physical)!=pd::Occupancy::Ready)return "performers differ";
    if(enemy.instance&&pd::NativeStageRoles(enemy,p,physical)!=pd::Occupancy::Ready){
        const auto body=mem::Player(0);
        const auto localAction=pd::StageController(guest_combat::Identify(body),body);
        if(!nomination||!localAction||!ClickerTargetOnly(p,*localAction,enemy))return "performers differ";
    }
    const bool attached=pd::PairRoles(player,ordered)&&pd::PairRoles(enemy,ordered);
    if(attached){
        const auto observed=pd::ObservePerformers(p,player,1,&enemy);
        const bool controllers=observed&&observed->player.clip==s.clips[0]&&observed->infected.clip==s.clips[1]&&
            observed->player.move==s.move&&observed->infected.move==s.enemyMove;
        if(!controllers){
            const std::array<ActorRow,2> rows{{
                {ordered.attackerBody,ordered.attacker.id,ordered.attacker.handle.slot,ordered.attacker.handle.generation},
                {ordered.defenderBody,ordered.defender.id,ordered.defender.handle.slot,ordered.defender.handle.generation}}};
            const auto seen=tw_player_paired::detail::Observe(mem::game,p.attackerBody,true);
            const auto def=tw_player_dodge_root::CurrentDefinition(player);
            Id first{},second{};
            const unsigned playerRole=s.victim==0?1u:0u;
            if(player.name!=s.move||enemy.name!=s.enemyMove||!RegisteredPair(seen,player,rows)||
               !(MoveReference::SameMove(player,enemy)||(player.lineage.Valid()&&player.lineage==enemy.lineage))||
               !pd::RoleClip(def,playerRole,first)||first!=s.clips[0]||
               !pd::RoleClip(tw_player_dodge_root::CurrentDefinition(enemy),1-playerRole,second)||second!=s.clips[1]||
               pd::StageController(p.attacker,p.attackerBody)!=player||pd::StageController(p.defender,p.defenderBody)!=enemy||
               tw_player_paired::detail::Observe(mem::game,p.attackerBody,true)!=seen)return "performers differ";
        }
        // A pre-existing pair's native locator cannot own either body. A
        // divergent heading requires retiring that exact attachment before START.
        const bool divergent=Degrees(Yaw(local[0])-Yaw(aligned[0]))>15||Degrees(Yaw(local[1])-Yaw(aligned[1]))>15;
        if(divergent&&(!pd::PlayerBound(p,1,link,scope,GetTickCount64())||!vr::AbortExact(p.attacker,p.attackerBody,player)))
            return "divergent attachment could not be detached";
    }
    if(!pd::PlayerBound(p,1,link,scope,GetTickCount64()))return "participant changed";
    if(infected_archetype::Clicker(s.target.spawner)&&(pd::StageController(p.attacker,p.attackerBody)!=player||
       pd::StageController(p.defender,p.defenderBody)!=enemy))return "participant changed";
    const bool carryGrab=s.victim==0&&!StandingVictimPair(s)&&infected_archetype::Clicker(s.target.spawner)&&segment&&active.playing&&
        active.scope==scope&&active.actors==p&&active.stage.victim==0&&active.stage.action==s.action&&active.stage.reference==s.reference;
    // This authenticated packet identifies the occurrence and both move roles.
    // The observer's delayed chase locator is not an action input.
    const auto entry=SignedEntry(local,f.infected,fresh);
    const auto entrance=carryGrab?playback.entrance:Begin(entry,aligned,s.victim,segment);
    const auto entranceAt=carryGrab?active.entranceAt:now;
    if(carryGrab&&active.stage.ticket.allocation==s.ticket.allocation&&active.stage.ticket.generation==s.ticket.generation&&
       active.stage.clips==s.clips&&active.stage.move==s.move&&active.stage.enemyMove==s.enemyMove){
        active.stage=s;active.wire=f.sequence;return nullptr;
    }
    const bool standingRefresh=fresh&&segment&&active.playing&&active.scope==scope&&active.actors==p&&
        active.wire<f.sequence&&StandingVictimPair(active.stage)&&StandingVictimPair(s);
    if((carryGrab||standingRefresh)&&active.drawRoles==3&&GrabPairSample(f)&&active.stage.clips==s.clips){
        const std::array<float,2> localPhase{game.CurrentPhase(entities[0],s.clips[0]).value_or(-1.f),
                                           game.CurrentPhase(entities[1],s.clips[1]).value_or(-1.f)};
        if(ContinuingGrabLayers(active.stage,s,localPhase)){
            active.stage=s;active.wire=f.sequence;++grabLayersContinued;
            return nullptr;
        }
    }
    std::array<BodyFlags,2> flags{};
    if(active.playing&&active.actors==p){
        flags=active.controls.before;
        if(infected_archetype::Clicker(s.target.spawner)&&s.victim==0){
            if((!(active.controls.mask&1)&&!combat::Read(p.attacker,p.attackerBody,true,flags[0]))||
               (!(active.controls.mask&2)&&!combat::Read(p.defender,p.defenderBody,false,flags[1])))return "performer combat state unavailable";
        }else if(!combat::Read(p.attacker,p.attackerBody,true,flags[0]))return "performer combat state unavailable";
        FadeActive(game,true);
    }else{
        if(active.playing)Drop(game,true);
        if(!combat::Read(p.attacker,p.attackerBody,true,flags[0])||!combat::Read(p.defender,p.defenderBody,false,flags[1]))
            return "performer combat state unavailable";
    }
    if(paired_down::enabled&&Repairing())return "participant unavailable";
    active={p,s,entities,now,elapsed,false,placements,{},scope,f.sequence};
    active.entranceAt=entranceAt;
    PublishLease({scope,s.action,p.defender.id,p.attackerBody,p.defenderBody,p.attacker.handle,p.defender.handle,carryGrab?local[1]:entry[1],Writer::Authored,s.move,s.enemyMove,s.clips,s.victim,p.attacker.id,s,f.sequence});
    if(!active.controls.Take(s.victim,flags,SetControl)){
        Drop(game,true);return "performer combat takeover refused";
    }
    unsigned started{};
    for(unsigned k:{1-s.victim,s.victim}){
        if(!Enemy(p.defenderBody)||!Copy(p.attackerBody)||
           !game.Play(entities[k],s.clips[k],s.reference,(std::min)(.95f,Phase(elapsed,s.seconds[k])),carryGrab?.1f:entrance.seconds)){
            if(started&&p.attacker.Matches(p.attackerBody)&&p.defender.Matches(p.defenderBody))
                game.Fade(entities[1-s.victim],s.clips[1-s.victim]);
            Drop(game,true);return "clip refused";
        }
        ++started;
    }
    handbacks.Cancel(p.attackerBody);handbacks.Cancel(p.defenderBody);
    active.playing=true;playback.entrance=entrance;playback.writer=Writer::Authored;
    if(paired_down::Shared(scope)&&!s.victim)FromOwner(!link.host).Started(scope,f);
    return nullptr;
}
inline void ReceivedClickerMove(void* context,const nr_enemy::Link& link,Id scope,Id now,Id arrival,const melee::Move& m){
    const enemy_stun::Target target{m.spawner,m.hostId,m.guestId,m.ordinal};
    auto state=enemy_stun::Stun::Unknown;
    auto reason="signed player move received, host stun unmeasured";unsigned generation{},controllerGeneration{};Id controllerMove{},nativeReadTick{};
    const auto view=enemies::book.TrialView(m.spawner,m.ordinal);
    if(context&&link.Fresh(now)&&scope==enemies::scopeVersion.load()&&view.key.id==m.hostId&&view.peerId==m.guestId){
        const auto binding=enemies::Resolve(context,view.key);const auto actor=guest_combat::Identify(binding.actor);
        if(actor.id==m.hostId&&actor.handle.generation==binding.generation&&actor.Matches(binding.actor)&&
           r17_perception::CanUseProcessManager(enemies::base)){
            enemies::Game game{context};const auto stun=enemy_stun::ReadHost(game,actor.id);
            if(actor.Matches(binding.actor)&&scope==enemies::scopeVersion.load()){
                generation=binding.generation;state=stun;nativeReadTick=GetTickCount64();
                if(const auto live=pd::StageController(actor,binding.actor)){
                    controllerMove=live->name;controllerGeneration=live->generation;
                }
                if(stun==enemy_stun::Stun::Active)reason="signed player move received, host stunned";
                if(stun==enemy_stun::Stun::Clear)reason="signed player move received, host clear";
            }
        }
    }
    const auto subject=enemy_stun::SubjectOf(target,link,generation);
    enemy_stun::signedActions.Put(subject,reason,m.serial,m.name,0,controllerMove,controllerGeneration);
    if(m.name==clicker_strike_search::Intro||m.name==clicker_strike_search::Sync){
        const auto lastClear=enemy_stun::journal.LastHostClear(subject);
        enemy_stun::strikeTiming.Record(subject,m.episode,m.serial,m.name,arrival,nativeReadTick,state,lastClear,
            tw_state::frames.oneWayMs.load());
    }
}
inline void ObserveClickerStrike(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,const Frame& f){
    const auto& s=f.move;
    if(!link.host||!game.context||!scope||!link.Fresh(now)||!infected_archetype::Clicker(s.target.spawner)||f.released)return;
    const auto wire=s.ticket.playerWire?s.ticket.playerWire:s.ticket.infectedWire;
    static Id lastScope{},lastAction{},lastStage{},lastWire{};
    if(lastScope==scope&&lastAction==s.action&&lastStage==s.stage&&lastWire==wire)return;
    const auto view=enemies::book.TrialView(s.target.spawner,s.target.occurrence);
    if(!melee::Bound(view)||view.key.id!=s.target.host||view.peerId!=s.target.guest)return;
    const auto binding=enemies::Resolve(game.context,view.key);
    const auto actor=guest_combat::Identify(binding.actor);
    if(!actor.id||actor.id!=s.target.host||actor.handle.generation!=binding.generation||!actor.Matches(binding.actor))return;
    if(!r17_perception::CanUseProcessManager(enemies::base))return;
    enemies::Game script{game.context};const auto stun=enemy_stun::ReadHost(script,actor.id);
    if(!actor.Matches(binding.actor)||scope!=enemies::scopeVersion.load())return;
    lastScope=scope;lastAction=s.action;lastStage=s.stage;lastWire=wire;
    const char* event=s.victim==0?(stun==enemy_stun::Stun::Active?"received clicker grab, host stunned":
        stun==enemy_stun::Stun::Clear?"received clicker grab, host clear":"received clicker grab, host stun unknown"):
        (stun==enemy_stun::Stun::Active?"received player attack, host stunned":
        stun==enemy_stun::Stun::Clear?"received player attack, host clear":"received player attack, host stun unknown");
    enemy_stun::signedActions.Put(enemy_stun::SubjectOf({s.target.spawner,s.target.host,s.target.guest,s.target.occurrence},
        link,binding.generation),event,wire,s.move);
}
#include "pair_reference_playback.inl"
#include "finisher_victim_native.inl"
// The attacker already travels in the TW player stream. A reversed grab
// needs the signed victim layer even after the host has credited the kill.
inline bool ObserveGrabSuccessor(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,const Received& row){
    const auto& f=row.frame;const auto& s=f.move;
    if(link.host||s.victim!=1||!terminal_tracks::Matches(s.clips)||!s.ticket.allocation||
       (!s.ticket.generation[0]||!s.ticket.generation[1])||!melee::playerDodges.SupportsPlayerLayer(scope))return false;
    auto saved=vr::grabSuccessor.load();
    if(saved.scope!=scope||saved.enemy.id!=s.target.guest||saved.peer!=s.target.host||
       saved.enemy.spawner!=s.target.spawner||saved.enemy.occurrence!=s.target.occurrence)return false;
    if(saved.action)return saved.action==s.action&&saved.clip==s.clips[1];
    if(f.released||!saved.Waiting(now)||!FreshRunner(row,now)||!f.playerLayer.Valid())return false;
    const auto view=enemies::FindActor(saved.victim);
    const auto body=mem::Resolve(saved.victim.handle);
    const auto copyBody=mem::Player(1);const auto copy=guest_combat::Identify(copyBody);
    const Pair pair{view.key,view.peerId,copy,saved.victim,copyBody,body};
    const auto currentLife=[&]{
        const auto v=pd::PlayerIdentityBinding(pair,1,link,scope,GetTickCount64());
        if(!saved.Same(scope,v.key,v.peerId,pair.defender)||!v.alive||v.killed||
           !r20_off_guard::Infected(body)||!pair.defender.Matches(body))return false;
        const auto local=mem::Player(0);
        const auto physical=pd::StageController(guest_combat::Identify(local),local);
        const auto enemy=pd::StageController(pair.defender,body);
        return physical&&enemy&&!InP1Fight(pair,*physical,*enemy);
    };
    if(!currentLife())return false;
    const auto seconds=game.Seconds(saved.victim.id,s.clips[1]);
    const auto elapsed=Clock(row,now);
    if(!Duration(seconds)||!std::isfinite(elapsed)||elapsed<0||elapsed>=seconds)return false;
    const float phase=elapsed/seconds;
    const auto already=game.CurrentPhase(saved.victim.id,s.clips[1]);
    auto next=saved;
    if(!next.Start(now,s.action,s.clips[1],seconds,phase,already,[&]{
        return game.PlayLayer(saved.victim.id,s.clips[1],s.solved?&s.reference:nullptr,phase,.05f,currentLife);
    }))return false;
    if(!vr::grabSuccessor.compare_exchange_strong(saved,next))return false;
    Journal(now,f,already?"registered victim layer active":"signed grab successor victim started",elapsed,0,Traced(pair));
    return true;
}
#include "grab_observer.inl"
inline void Observe(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,Received row){
    auto& f=row.frame;auto& s=f.move;
    const auto liveLease=drawing.load();
    if(StaleRelease(liveLease.get(),scope,f)){current.reset();return;}
    auto& observedGrab=pd::grabPlayback;
    if(observedGrab.pending.scope==scope&&!observedGrab.pending.closed&&observedGrab.pending.Superseded(f))
        EndGrabLayer(game,observedGrab,"paired frame ended or changed");
    if(f.measurementOnly){
        if(f.released)current.reset();
        return;
    }
    if(!f.released&&s.victim==1&&pair_direction::channel.Active(scope)){
        const auto view=enemies::book.TrialView(s.target.spawner,s.target.occurrence);
        const auto local=link.host?s.target.host:s.target.guest;
        if(view.key.id==local&&view.peerId==(link.host?s.target.guest:s.target.host)){
            const auto binding=enemies::Resolve(game.context,view.key);
            const auto actor=guest_combat::Identify(binding.actor);
            if(actor.id==local&&actor.handle.generation==binding.generation&&actor.Matches(binding.actor)&&
               pair_direction::channel.Current(scope).BlocksCopy(scope,link.host,
                   {s.target.spawner,s.target.occurrence,s.target.guest,s.target.host},now,
                   binding.generation,actor.handle.slot,view.key.book)){
                handbacks.Cancel(binding.actor);
                if(active.scope==scope&&active.stage.target==s.target)Drop(game,true);
                if(liveLease&&liveLease->scope==scope&&liveLease->stage.target==s.target)Unpublish();
                Journal(now,f,"local pair owns shared root",Clock(row,now),0,{},"local physical selection committed");
                return;
            }
        }
    }
    if(watchRunnerFinish)watchRunnerFinish(game.context,link,scope,now,f,false);
    ObserveClickerStrike(game,link,scope,now,f);
    if(rescuePresenting&&rescuePresenting(scope,s.target))return;
    if(ObserveGrabSuccessor(game,link,scope,now,row))return;
    const auto ownership=engaged::state.Find(scope,link.host,link.host?s.target.host:s.target.guest,now);
    if(!ownership.hold&&ownership.terminal&&ownership.ownerHost==link.host&&
       ownership.target==hits::Target{s.target.spawner,s.target.occurrence,s.target.guest,s.target.host}){
        if(active.scope==scope&&active.stage.target==s.target){Drop(game,true);handbacks.CancelAction(scope,s);}
        if(current&&current->frame.move.target==s.target)current.reset();
        return;
    }
    const hits::Target signedTarget{s.target.spawner,s.target.occurrence,s.target.guest,s.target.host};
    if(engaged::traceGates&&engaged::enabled&&engaged::state.activeScope==scope&&!f.released&&s.victim==1){
        // Body samples repeat within a stage. Keep one observation per signed transition.
        static Id priorScope{},priorAction{},priorStage{},priorWire{};
        if(scope!=priorScope||s.action!=priorAction||s.stage!=priorStage||s.ticket.playerWire!=priorWire){
            priorScope=scope;priorAction=s.action;priorStage=s.stage;priorWire=s.ticket.playerWire;
            const bool refused=engaged::WasRefused(scope,s.ticket.playerWire,signedTarget);
            engaged::gateJournal.Note({scope,link.host?s.target.host:s.target.guest,now,ownership.through,
                s.ticket.playerWire,"bystander",ownership.target!=signedTarget?"no matching window":
                ownership.ownerHost!=link.host?"engagement owner":
                refused?"signed stage refused":"no prior refusal",ownership.target?int(ownership.ownerHost):-1,int(!link.host)});
        }
    }
    if(!f.released&&s.victim==1&&ownership.ownerHost==link.host&&ownership.target==signedTarget&&
       engaged::WasRefused(scope,s.ticket.playerWire,signedTarget))return;
    if(!f.released&&s.victim==1&&pd::SignedFinisher(s.move)){
        const auto& w=ownership;
        if(w.target==signedTarget&&engaged::Suppress(w,!link.host,engaged::Input::Finisher,terminal_tracks::Matches(s.clips)))return;
    }
    static Id lastPatientScope{};
    if(!f.released&&s.victim==0&&(coop_revive_target::active.load()||lastPatientScope==scope)){
        static std::array<coop_revive_target::RetiredAttack,encounter_join::MaxEnemies> retired{};
        const auto v=enemies::book.TrialView(s.target.spawner,s.target.occurrence);
        const bool down=coop_revive_target::active.load()&&
            coop_revive_target::IsPatient(coop_revive_target::CurrentFrame(now),1,mem::Player(1));
        if(v.key&&v.slot<retired.size()&&v.key.id==(link.host?s.target.host:s.target.guest)&&
           v.peerId==(link.host?s.target.guest:s.target.host)&&retired[v.slot].Reject(scope,v.key.id,v.peerId,s.action,down)){
            lastPatientScope=scope;
            if(SameAttackLease(active.scope,active.stage,scope,s))Drop(game,true);
            handbacks.CancelAction(scope,s);
            if(current&&current->frame.move.action==s.action&&current->frame.move.target==s.target)current.reset();
            ++coop_revive_target::staleReplays;return;
        }
    }
    if(UsesReference(f)){
        if(active.playing)Drop(game,true);
        if(terminal.draw.scope)EndTerminal(f.sequence,false);
        if(tail.scope)EndTail(false);
        ObserveReference(game,link,scope,now,row);return;
    }
    ++nativeFrames;
    if(playback_options::reference.load()&&!f.referencePhases)++compatibilityNativeFrames;
    if(s.solved)++nativeWithReference;
    if(refusedStalker.scope==scope&&refusedStalker.target==s.target&&refusedStalker.action==s.action&&refusedStalker.stage==s.stage){
        if(f.released)current.reset();
        return;
    }
    const bool requested=s.playerAttacksMode>=0?s.playerAttacksMode!=0:requestedPlayerAttacks.load(std::memory_order_relaxed);
    if(s.victim==1&&!f.released&&s.ticket.playerWire&&s.clips[0]&&f.playerLayer.Valid()&&
       terminal_tracks::Matches(s.clips)){
        const auto transit=static_cast<Id>(tw_state::frames.oneWayMs.load());
        if(FreshRunnerSample(row,now,transit)&&row.at>transit+row.queueMs){
            const auto at=row.at-transit-row.queueMs;
            if(finisherSample.scope!=scope||at>=finisherSample.at)
                finisherSample={scope,s.ticket.playerWire,at,s.target,s.move,s.clips[0],f.playerLayer};
        }
    }
    if(RunnerEscape(s)&&melee::playerDodges.SupportsEscapeRoots(scope)){
        const auto v=enemies::book.TrialView(s.target.spawner,s.target.occurrence);
        const auto local=link.host?s.target.host:s.target.guest,peer=link.host?s.target.guest:s.target.host;
        Pair p{};
        if(v.key.id==local&&v.peerId==peer&&!v.killed&&!v.peerKilled&&!v.friendly){
            const auto a=melee::Actors(game.context,v,1);
            p={v.key,v.peerId,a.player,a.enemy,a.playerBody,a.enemyBody};
        }
        const bool authored=active.playing&&active.scope==scope&&SameTerminal(active.stage,s);
        const bool held=terminal.draw.scope==scope&&SameTerminal(terminal.draw.stage,s);
        const bool bound=p.attackerBody&&pd::PlayerBound(p,1,link,scope,now);
        unsigned measured{};
        if(!authored&&bound&&(ValidTerminalMeasurement(f)||f.released)&&(!f.released||(held&&terminal.draw.pair==p)))
            measured=NativeTerminal(game,link,scope,now,row,p);
        else if(held&&(f.released||!bound))EndTerminal(f.sequence,false);
        if(held||(terminal.draw.scope==scope&&SameTerminal(terminal.draw.stage,s))||!link.host){
            if(active.playing&&!authored&&active.scope==scope&&active.stage.target==s.target)Drop(game,true);
            Journal(now,f,measured?"standing escape owner placement measured":"standing escape awaits registered owner roles",
                    Clock(row,now),0,Traced(p),measured?"native signed escape":"no verified escape placement",
                    -1.f,terminal.layers,terminal.shown,measured);
            if(f.released)current.reset();
            return;
        }
        // LAN can already own an authored pair for Ellie's escape. Keep its layers and feed its registered owner roots.
    }
    const bool signedTerminal=s.solved&&s.victim==1&&terminal_tracks::Matches(s.clips);
    // A coalesced player wire can advance the source stage while the same two native roles still play.
    const bool attachedFinisher=signedTerminal&&!f.released&&terminal.draw.scope==scope&&now<=terminal.draw.through&&
        ContinuedFinisher(terminal.draw.stage,s)&&FreshRunnerSample(row,now,static_cast<Id>(tw_state::frames.oneWayMs.load()))&&
        pd::StageController(terminal.draw.pair.attacker,terminal.draw.pair.attackerBody)==terminal.draw.actions[0]&&
        pd::StageController(terminal.draw.pair.defender,terminal.draw.pair.defenderBody)==terminal.draw.actions[1];
    if(terminal.draw.scope&&!attachedFinisher&&(!SameTerminal(terminal.draw.stage,s)||terminal.draw.scope!=scope)){
        if(f.released&&s.stage<terminal.draw.stage.stage)return;
        EndTerminal(f.sequence,false);
    }
    const bool chainFrame=!signedTerminal&&!f.released&&s.victim==1&&
        (infected_archetype::Stalker(s.target.spawner)||(infected_archetype::Runner(s.target.spawner)&&
         melee::victimRoots.SupportsRunnerStagePlacement(scope)))&&ValidTerminalMeasurement(f)&&f.terminalRoles->wire==f.sequence&&melee::playerDodges.SupportsChainPlacement(scope);
    if(!link.host&&chainFrame){PlaceNativeChain(game,link,scope,now,row);return;}
    const bool signedGrab=paired_down::Shared(scope)&&!s.victim&&s.ticket.allocation&&
        s.ticket.generation[0]&&s.ticket.generation[1]&&(f.released||s.solved);
    if(!signedGrab&&!link.host&&!signedTerminal&&(s.victim!=0||!infected_archetype::Clicker(s.target.spawner)))return;
    const auto localEnemy=link.host?s.target.host:s.target.guest;
    const auto peerEnemy=link.host?s.target.guest:s.target.host;
    const auto choice=link.host?attackRoutes.Observe(scope,f,requested,melee_trace::alternate.load()):
                                FrameChoice{0,FrameRoute::Bystander};
    s.playerAttacksMode=choice.mode;
    const auto prior=drawing.load();
    const float elapsed=active.playing&&active.stage.stage==s.stage?
        active.elapsedAtStart+float(now>=active.began?now-active.began:0)/1000.f:Clock(row,now);
    if(tail.scope&&(tail.scope!=scope||tail.stage.action!=s.action||tail.stage.stage!=s.stage))
        EndTail(tail.scope==scope);
    if(choice.route!=FrameRoute::Bystander){
        const bool native=choice.route==FrameRoute::Native;
        evidence::Bodies bodies{};Pair placedPair{};
        if(native){
            if(prior&&SameAttackLease(prior->scope,prior->stage,scope,s))Unpublish();
            if(SameAttackLease(active.scope,active.stage,scope,s)){
                FadeActive(game,true);active.controls.Release(SetControl);
                if(active.playing&&traceHandback)traceHandback(active.scope,active.stage,active.began);
                active={};
            }
            if(playback.action==s.action&&playback.target==s.target&&playback.stage<=s.stage&&
               (!prior||SameAttackLease(prior->scope,prior->stage,scope,s)))playback={};
            if(!signedTerminal)handbacks.CancelAction(scope,s);
            const auto view=enemies::book.TrialView(s.target.spawner,s.target.occurrence);
            if(view.key.id==localEnemy&&view.peerId==peerEnemy){
                const auto a=melee::Actors(game.context,view,1);
                const Pair pair{view.key,view.peerId,a.player,a.enemy,a.playerBody,a.enemyBody};
                if(pd::PlayerBound(pair,1,link,scope,now)){bodies=Traced(pair);placedPair=pair;}
            }
        }
        const bool confirmed=native&&s.ticket.playerWire&&pd::mirror.scope==scope&&
            pd::mirror.lastSignedPlayback==s.ticket.playerWire&&pd::mirror.last.name==s.move;
        if(native&&signedTerminal&&(confirmed||attachedFinisher||f.released||(terminal.draw.scope==scope&&SameTerminal(terminal.draw.stage,s)))){
            if(!placedPair.attackerBody&&SameTerminal(terminal.draw.stage,s)){
                placedPair=terminal.draw.pair;bodies=Traced(placedPair);
            }
            const unsigned measured=NativeTerminal(game,link,scope,now,row,placedPair);
            Journal(now,f,measured?"signed terminal placement measured":"signed terminal placement unverified",elapsed,0,bodies,
                    measured?"native signed playback":"no verified placement",-1.f,terminal.layers,terminal.shown,measured);
            if(f.released)current.reset();
            return;
        }
        if(native&&signedTerminal&&!confirmed&&!f.released&&(s.ticket.playerWire||MeasuredTerminalEntry(f))){
            terminalStartWait={scope,f.sequence};
            ++terminalBeforeStart;
        }
        if(native&&chainFrame){PlaceNativeChain(game,link,scope,now,row);return;}
        Journal(now,f,native?"native signed route":"awaiting signed player ticket",elapsed,0,bodies,
                confirmed?"native signed playback":"no bystander write",-1.f,MissingLayers,{},confirmed?3u:0u);
        if(f.released)current.reset();
        return;
    }
    const bool newStage=playback.Starts(f),segment=playback.action==s.action&&playback.target==s.target;
    const auto v=enemies::book.TrialView(s.target.spawner,s.target.occurrence);
    if(!f.released&&!v.key){
        HandCopyBack(prior,f);
        Drop(game,true);playback.StageSeen(f);playback.Refuse();
        Journal(now,f,"occurrence unavailable",elapsed,0,{},"no verified writer");return;
    }
    if(!link.host&&signedTerminal&&f.released&&terminal.draw.scope==scope&&SameTerminal(terminal.draw.stage,s)){
        auto pair=terminal.draw.pair;NativeTerminal(game,link,scope,now,row,pair);current.reset();return;
    }
    if(f.released||v.key.id!=localEnemy||v.peerId!=peerEnemy||v.killed||v.peerKilled||v.friendly){
        if(!f.released||!playback.action||playback.action==s.action){
            LayerPhases layers=MissingLayers;
            PlacedPhases placed{};
            const char* finalWriter="ordinary hand-back requested";
            float releaseWeight=-1.f;
            if(prior&&prior->scope==scope&&prior->action==s.action&&prior->stage.target==s.target){
                const Pair pair{v.key,v.peerId,{prior->playerHandle,prior->copyId},{prior->infectedHandle,prior->enemyId},
                                prior->copy,prior->infected};
                const auto body=mem::Player(0);
                const auto physical=pd::StageController(guest_combat::Identify(body),body);
                const auto enemy=pd::StageController(pair.defender,pair.defenderBody);
                if(physical&&enemy&&InP1Fight(pair,*physical,*enemy)){
                    const bool measuredRelease=f.released&&s.victim==0&&active.playing&&
                        active.scope==scope&&active.actors==pair&&active.stage.action==s.action&&active.stage.stage==s.stage&&
                        active.stage.target==s.target&&active.grabPlacement.performers[0].wire&&
                        active.grabPlacement.performers[1].wire&&FreshRunnerSample(row,now,static_cast<Id>(tw_state::frames.oneWayMs.load()));
                    if(!measuredRelease||!ClickerTargetOnly(pair,*physical,*enemy))localConflict.store(s.action);
                }
                const bool sameStage=prior->stage.stage==s.stage&&prior->wire<f.sequence;
                const bool living=f.released&&physical&&enemy&&localConflict.load()!=s.action&&
                    v.key.id==localEnemy&&v.peerId==peerEnemy&&v.key.spawner==s.target.spawner&&
                    v.key.occurrence==s.target.occurrence&&
                    pd::PlayerBound(pair,1,link,scope,now)&&!v.killed&&!v.peerKilled&&!v.friendly;
                const bool standing=prior->writer==Writer::Authored&&StandingVictimPair(prior->stage);
                const auto standingExit=[&]{
                    if(!standing||!prior->stage.ticket.allocation||!prior->stage.ticket.generation[0]||
                       !prior->stage.ticket.generation[1])return true;
                    if(!living||!EnemyValid(*prior)||!StandingReleaseMatches(prior->stage,f,prior->wire,
                       FreshRunnerSample(row,now,static_cast<Id>(tw_state::frames.oneWayMs.load()))))return false;
                    const auto copyAction=pd::StageController(pair.attacker,pair.attackerBody);
                    const auto seat=mem::Seat(0);
                    return copyAction&&(!copyAction->instance||pd::NativeStageRoles(*copyAction,pair,seat)==pd::Occupancy::Ready)&&
                        (!enemy->instance||pd::NativeStageRoles(*enemy,pair,seat)==pd::Occupancy::Ready||
                         ClickerTargetOnly(pair,*physical,*enemy));
                }();
                if(f.released&&sameStage&&mem::Player(1)==prior->copy&&EnemyValid(*prior)){
                    placed=prior->placed;
                    if(active.playing&&active.stage.stage==s.stage)placed=active.lastPlaced;
                    const auto copyAction=pd::StageController(pair.attacker,pair.attackerBody);
                    if(copyAction&&enemy){
                        auto observed=placed;
                        layers=SampleDisplayed(game,s,pair,*copyAction,*enemy,now,observed);
                        for(unsigned i=0;i<2;++i){
                            if(prior->writer==Writer::Authored&&placed.phaseTick[i]&&observed.clip[i]==placed.clip[i]){
                                observed.phase[i]=placed.phase[i];observed.phaseTick[i]=placed.phaseTick[i];
                            }
                        }
                        placed=observed;
                    }
                }
                // psync_pup_release samples the displayed hand-back origin after the living attacker's fade starts.
                const bool deadVictim=s.victim==1&&(v.killed||v.peerKilled)&&v.key.id==localEnemy&&v.peerId==peerEnemy;
                const bool copyBound=mem::Player(1)==prior->copy&&pair.attacker.Matches(prior->copy);
                const auto tailPhase=deadVictim&&active.playing&&active.actors==pair&&copyBound&&localConflict.load()!=s.action&&
                    prior->writer==Writer::Authored?game.CurrentPhase(pair.attacker.id,prior->clips[0]):std::nullopt;
                const bool keptTail=tailPhase&&BeginTail(scope,now,f,pair,*tailPhase);
                if(keptTail)finalWriter="surviving authored attacker layer";
                else FadeActive(game,false);
                bool placedSignedExit=false;
                if(living&&FinalStreamSample(*prior,scope,f)&&FreshRunner(row,GetTickCount64())&&EnemyValid(*prior)){
                    Pose shown{};
                    const auto& finalRoot=handbacks.Present(Destination::RunnerStream,prior->infected,f.infected,shown)?shown:f.infected;
                    auto released=*prior;released.root=finalRoot;released.wire=f.sequence;
                    released.stage=s;released.writer=Writer::OwnerStream;
                    PublishLease(released);
                    if(Enemy(prior->infected)&&game.Place(prior->enemyId,finalRoot)){
                        finalWriter=link.host?"final P2 runner stream":"final P1 clicker stream";
                        placed.locator[1]=finalRoot;placed.tick[1]=now;
                        if(finisher_presentation::StreamLayerShown(s.clips[1],placed.clip[1],layers[1],placed.phaseTick[1],now))
                            RememberHostVictim(link,scope,now,s,pair,finisher_presentation::ShownBy::StreamLayer);
                        placedSignedExit=true;
                    }
                }
                if(!keptTail&&f.released&&sameStage&&prior->writer==Writer::Authored&&active.playing&&localConflict.load()!=s.action){
                    // psync_pup_release takes the displayed body. Re-solving from END's sent_ms
                    // would rewind either layer, or force an incomplete entrance to full weight.
                    finalWriter="authored-pair displayed release";
                    releaseWeight=active.lastWeight;
                }
                const auto escapeEnd=[&](unsigned role){
                    return EscapeEndpoint(f,role,standingExit&&sameStage&&localConflict.load()!=s.action&&
                        FreshRunnerSample(row,now,static_cast<Id>(tw_state::frames.oneWayMs.load())),
                        active.grabPlacement.performers[role].wire);
                };
                if(!keptTail&&standingExit&&(prior->roles&1)&&localConflict.load()!=s.action&&copyBound&&(deadVictim||(f.released&&prior->wire<f.sequence))){
                    const bool sameGrab=living&&!StandingVictimPair(prior->stage)&&SameGrabExit(*prior,scope,f,prior->copy,pair.attacker.handle,pair.attacker.id)&&
                        infected_archetype::Clicker(s.target.spawner);
                    Pose displayed{};
                    // A preceding missing-track edge can already own this return.
                    if(const auto endRoot=escapeEnd(0)){
                        ArmReturn(scope,s,f.sequence,pair.attacker,prior->copy,Destination::PlayerStream,endRoot,layers[0],prior->clips[0]);++escapeEndAnchors;
                    }else if(sameGrab&&HasGrabRig(*prior,prior->copy,now)){
                        ArmReturn(scope,s,f.sequence,pair.attacker,prior->copy,Destination::PlayerStream,prior->grabbedPlayerRig,
                                  layers[0],prior->clips[0],false,prior->grabRigThrough);
                    }else if(!(sameGrab&&prior->grabReturnStarted)&&Displayed(pair.attacker,prior->copy,displayed)){
                        ArmReturn(scope,s,f.sequence,pair.attacker,prior->copy,Destination::PlayerStream,displayed,
                                  tailPhase.value_or(layers[0]>=0?layers[0]:placed.phase[0]),prior->clips[0]);
                    }
                }
                if(living&&standingExit&&(prior->roles&2)){
                    const auto endRoot=escapeEnd(1);
                    if(endRoot)++escapeEndAnchors;
                    // On release prefer the rig that was actually displayed to
                    // either the incoming END root or an earlier placement request.
                    Pose visible{};
                    const auto origin=Displayed(pair.defender,prior->infected,visible)?std::optional{visible}:endRoot;
                    ArmReturn(scope,s,f.sequence,pair.defender,prior->infected,Destination::RunnerAI,
                        origin,layers[1]>=0?layers[1]:placed.phase[1],placed.clip[1],placedSignedExit);
                }
                else if(!living)handbacks.Cancel(prior->infected);
            }else FadeActive(game,false);
            if(active.stage.action==s.action&&active.stage.stage==s.stage)active.wire=f.sequence;
            ReleaseActive();playback.StageSeen(f);playback.Release();
            auto bodies=Traced(prior.get(),scope,s);
            if(f.released&&grabConflict.scope==scope&&grabConflict.action==s.action&&grabConflict.target==s.target){
                if(localConflict.load()==s.action&&pd::PlayerBound(grabConflict.pair,1,link,scope,now)){
                    bodies=Traced(grabConflict.pair);
                    finalWriter="local physical selection committed";
                }
                grabConflict={};
            }
            Journal(now,f,f.released?"signed release":"terminal or changed identity",elapsed,0,
                bodies,finalWriter,releaseWeight,layers,placed);
        }
        current.reset();return;
    }
    if(newStage){
        if(!segment&&prior){
            Frame last{};last.move=prior->stage;last.sequence=prior->wire;
            HandCopyBack(prior,last);
            if(prior->infected!=0&&prior->enemyId!=localEnemy){
                ArmReturn(prior->scope,last.move,last.sequence,{prior->infectedHandle,prior->enemyId},prior->infected,Destination::RunnerAI);
            }
        }
        if(!segment||!active.playing)Drop(game,true);
        playback.StageSeen(f);
    }
    const auto binding=enemies::Resolve(game.context,v.key);
    const auto enemy=guest_combat::Identify(binding.actor);
    const auto copyBody=mem::Player(1);const auto copy=guest_combat::Identify(copyBody);
    const Pair p{v.key,v.peerId,copy,enemy,copyBody,binding.actor};
    if(!enemy.id||enemy.id!=v.key.id||enemy.handle.generation!=binding.generation||binding.actor==mem::Player(0)||
       binding.actor==copyBody||!r20_off_guard::Infected(binding.actor)){
        HandCopyBack(prior,f);
        Drop(game,true);playback.Refuse();Journal(now,f,"runner binding unavailable",elapsed,0,{},"no verified writer");return;
    }
    const auto physicalBody=mem::Player(0);
    const auto physical=pd::StageController(guest_combat::Identify(physicalBody),physicalBody);
    const auto ea=pd::StageController(enemy,binding.actor);
    const auto ca=pd::StageController(copy,copyBody);
    const bool localFight=physical&&ea&&InP1Fight(p,*physical,*ea);
    if(!link.host&&signedTerminal&&!localFight&&!active.playing&&ca&&ea&&pd::PairRoles(*ca,p)&&pd::PairRoles(*ea,p)){
        const unsigned measured=NativeTerminal(game,link,scope,now,row,p);
        Journal(now,f,measured?"signed terminal placement measured":"signed terminal placement unverified",elapsed,0,Traced(p),
                measured?"native signed playback":"no verified placement",-1.f,terminal.layers,terminal.shown,measured);
        return;
    }
    const bool committed=localConflict.load()==s.action;
    const bool measuredGrab=s.victim==0&&infected_archetype::Clicker(s.target.spawner)&&melee::playerDodges.SupportsGrabRoots(scope);
    const bool targetOnly=measuredGrab&&localFight&&!committed&&ClickerTargetOnly(p,*physical,*ea);
    const bool nomination=targetOnly&&GrabPairSample(f)&&FreshRunnerSample(row,now,static_cast<Id>(tw_state::frames.oneWayMs.load()));
    if((localFight&&!nomination)||committed){
        handbacks.Cancel(binding.actor);HandCopyBack(prior,f);Drop(game,true);
        const char* why="physical P1 fight";
        if(targetOnly){
            // A nomination can precede the first two measured bodies in the signed stream.
            playback.AwaitGrabRoots(f);
            why="NPC target awaiting measured grab";
        }else{
            playback.Conflict();
            if(measuredGrab)why=committed?"local physical selection committed":"physical participant or unverified NPC rows";
            if(measuredGrab&&committed&&(grabConflict.scope!=scope||grabConflict.action!=s.action)&&
               pd::PlayerBound(p,1,link,scope,now))grabConflict={scope,s.action,s.target,p};
        }
        Journal(now,f,why,elapsed,0,Traced(p));return;
    }
    if(playback.deniedAction==s.action){Journal(now,f,"physical P1 handoff",elapsed,0,Traced(p));return;}
    const char* reason="paired clips";
    bool returningGrabCopy=false;
    const bool retry=playback.retryLocal&&f.sequence>playback.attemptedWire&&FreshRunner(row,now);
    if(newStage||retry){
        playback.attemptedWire=f.sequence;
        const bool fresh=FreshRunnerSample(row,now,static_cast<Id>(tw_state::frames.oneWayMs.load()));
        bool divergentStalker=false;
        reason=physical&&ea&&ca?Start(game,link,scope,now,f,p,*ca,*ea,elapsed,playback.segmentEntrance,nomination,fresh,divergentStalker):"participant unavailable";
        if(!link.host&&reason&&infected_archetype::Runner(s.target.spawner)&&std::string_view(reason)=="finisher player role clip unavailable on observer")++guestRunnerClipUnavailable;
        if(!reason&&divergentStalker)++stalkerDivergentEntries;
        if(reason==StalkerCorrectionDistance||reason==StalkerCorrectionHeading){
            RefuseStalker(game,scope,now,f,p,elapsed,reason);
            return;
        }
        playback.retryLocal=reason&&s.solved&&(std::string_view(reason)=="performers differ"||
            std::string_view(reason)=="participant unavailable"||std::string_view(reason)=="clip unavailable"||
            std::string_view(reason)=="authored align unavailable"||std::string_view(reason)=="grab reference outside entry tolerance"||std::string_view(reason)=="grab displayed rig unavailable");
        if(reason){
            // A one-track exit can arrive one draw before END. Take the visible
            // partner as the return origin before fading either authored layer.
            if(newStage&&segment&&prior&&prior->action==s.action&&prior->stage.target==s.target&&
               prior->scope==scope&&s.victim==0&&std::string_view(reason)=="owner clip missing"&&
               !StandingVictimPair(prior->stage)&&HasGrabRig(*prior,copyBody,now)&&Copy(copyBody)){
                ArmReturn(scope,s,f.sequence,copy,copyBody,Destination::PlayerStream,prior->grabbedPlayerRig,
                          prior->placed.phase[0],prior->clips[0],false,prior->grabRigThrough);
                returningGrabCopy=handbacks.Holds(Destination::PlayerStream,copyBody);
            }
            Drop(game,true);playback.Refuse();
        }else reason=retry?"second performer ready":"paired clips";
    }
    if(playback.writer==Writer::Authored){
        active.wire=f.sequence;
        Roots aligned{};
        const bool ownerTimed=paired_down::FollowOwner(signedGrab&&active.playing&&SameTerminal(active.stage,s),
            now,row.at,Id(row.queueMs)+static_cast<Id>(tw_state::frames.oneWayMs.load()));
        const bool ready=playback.PlayingTail(f,ownerTimed?0.f:elapsed)&&active.actors.attacker==copy&&active.actors.defender==enemy&&physical&&ea&&ca&&
            pd::PlayerBound(p,1,link,scope,now)&&(!(active.drawRoles&2)||combat::MaintainRunner(enemy,binding.actor,s.victim,[&](BodyFlags want,const combat::Result& result){
                evidence::journal.Control({scope,now,f.sequence,s,Traced(p)[1],1,active.controls.before[1],want,result.applied,"maintain",result.outcome});
            }));
        if(ready){
            const float t=float(now-active.entranceAt)/1000.f;
            LayerPhases localLayers=MissingLayers;
            auto sampled=Evaluated(game,s,elapsed,aligned,localLayers);
            const auto taken=drawing.load();
            if(taken&&taken->action==s.action&&(!(active.drawRoles&2)||Enemy(binding.actor))&&(!(active.drawRoles&1)||Copy(copyBody))){
                const bool clickerGrab=s.victim==0&&infected_archetype::Clicker(s.target.spawner);
                const bool escapeGrab=RunnerEscape(s)&&ValidTerminalMeasurement(f);
                const bool stalkerGrab=link.host&&StandingVictimPair(s)&&infected_archetype::Stalker(s.target.spawner);
                const bool grab=(signedGrab&&GrabPairSample(f))||clickerGrab||escapeGrab||(stalkerGrab&&(GrabPairSample(f)||active.grabPlacement.performers[0].wire));
                for(unsigned i=0;i<2;++i){
                    const unsigned bit=1u<<i;
                    if(!(ownerTimed&&i==1)&&((grab&&!StandingVictimPair(s))||signedTerminal)&&(active.drawRoles&bit)&&localLayers[i]>=1.f){
                        const auto& actor=i?enemy:copy;const auto body=i?binding.actor:copyBody;
                        Pose shown{};
                        if(Displayed(actor,body,shown)){
                            active.drawRoles&=~bit;active.controls.ReleaseRole(i,SetControl);
                            ArmReturn(scope,s,f.sequence,actor,body,i?Destination::RunnerAI:Destination::PlayerStream,shown,localLayers[i],s.clips[i]);
                        }
                    }
                    if(!(active.drawRoles&bit))sampled[i]=-1.f;
                }
                std::array<std::optional<Pose>,2> placement{};
                const auto transit=static_cast<Id>(tw_state::frames.oneWayMs.load());
                const bool fresh=grab&&FreshRunnerSample(row,now,transit);
                if(stalkerGrab&&fresh&&GrabPairSample(f)&&
                   (active.grabPlacement.performers[0].wire<f.sequence||active.grabPlacement.performers[1].wire<f.sequence)){
                    Roots shown{};
                    if(!Displayed(copy,copyBody,shown[0])||!Displayed(enemy,binding.actor,shown[1]))return;
                    if(const char* why=StalkerCorrection(shown,{*f.grabbedPlayer,f.infected})){
                        RefuseStalker(game,scope,now,f,p,elapsed,why);return;
                    }
                }
                for(unsigned i=0;i<2;++i){
                    if(!(active.drawRoles&(1u<<i)))continue;
                    const bool evaluated=sampled[i]>=0;
                    const auto ordinary=evaluated?playback.entrance.Draw(i,aligned[i],t):Pose{};
                    if(grab)placement[i]=active.grabPlacement.Draw(i,f,fresh,evaluated,aligned[i],ordinary);
                    else if(evaluated)placement[i]=signedTerminal?aligned[i]:ordinary;
                }
                const auto runner=placement[1].value_or(taken->root);
                Lease lease{scope,s.action,enemy.id,copyBody,binding.actor,copy.handle,enemy.handle,runner,Writer::Authored,s.move,s.enemyMove,s.clips,s.victim,copy.id,s,f.sequence};
                lease.roles=active.drawRoles;
                // Start() played both roles through animate_. Retain the first
                // local evaluation until the role ends, including a missed sample.
                if(clickerGrab&&clicker_pose::SharedStandingLayer(s.move,s.enemyMove,s.victim,active.drawRoles,localLayers[0]))
                    active.sharedStandingLayer=true;
                lease.sharedStandingLayer=active.sharedStandingLayer&&(active.drawRoles&1);
                if((!placement[0]||(Copy(copyBody)&&game.Place(copy.id,*placement[0])))&&
                   (!placement[1]||(Enemy(binding.actor)&&game.Place(enemy.id,runner)))){
                    for(unsigned i=0;i<2;++i)if(placement[i]){
                        active.lastPlaced.Observe(i,now,s.clips[i],sampled[i],*placement[i]);
                        const auto& anchor=active.grabPlacement.performers[i];
                        if(grab&&anchor.wire){
                            active.lastPlaced.expected[i]=anchor.owner;
                            active.lastPlaced.sourceWire[i]=anchor.wire;
                        }
                    }
                    lease.placed=active.lastPlaced;
                    if(fresh&&GrabPairSample(f)&&placement[0]){
                        lease.grabbedPlayerRig=placement[0];
                        lease.ownerGrabPhase=Phase(f.elapsed,s.seconds[0]);
                        if(f.playerLayer.Valid()&&row.at>transit+row.queueMs){
                            const auto phase=clicker_pose::PhaseAt(f.playerLayer,row.at-transit-row.queueMs,now);
                            if(phase>=0){lease.ownerGrabPhase=phase;lease.measuredPlayerLayer=true;}
                        }
                        lease.grabRigThrough=row.at+(SampleLife(transit)-transit-row.queueMs);
                    }
                    PublishLease(lease);
                    const bool both=sampled[0]>=0&&sampled[1]>=0;
                    active.lastWeight=both?playback.entrance.Weight(t):-1.f;
                    const unsigned placedRoles=(placement[0]?1u:0u)|(placement[1]?2u:0u);
                    if(fresh&&GrabPairSample(f)&&placedRoles){
                        reason=clickerGrab?"measured clicker grab performers":escapeGrab?"measured standing escape performers":"measured stalker grab performers";
                        if(!clickerGrab&&!escapeGrab&&placedRoles==3)++stalkerRootsPlaced;
                    }
                    const char* roleWriter=grab&&active.drawRoles!=3?(active.drawRoles==1?"authored player copy":active.drawRoles==2?"authored infected":"ordinary role hand-back"):nullptr;
                    Journal(now,f,roleWriter?"independent evaluated role exit":both?reason:"awaiting evaluated layer",elapsed,active.lastWeight,Traced(p),roleWriter,-1.f,
                            grab?localLayers:MissingLayers,grab?active.lastPlaced:PlacedPhases{},placedRoles);return;
                }
            }
        }
        Drop(game,true);playback.Refuse();reason="participant or clip changed";
    }
    // Release the two-body presentation. Only the runner's ordinary root
    // follows P2 now, including between packets. Its stock animation is free.
    if(playback.writer==Writer::OwnerStream){
        const auto runner=playback.Runner(f,nullptr,0);
        if(!runner)return;
        if(!physical||!ea||!pd::PlayerBound(p,1,link,scope,GetTickCount64())){
            Unpublish();Journal(now,f,"stream awaits verified participants",elapsed,0,Traced(p),"no verified writer");return;
        }
        if(!FreshRunner(row,GetTickCount64())){
            Journal(now,f,"awaiting fresh runner sample",elapsed,0,Traced(p),"no new runner write");return;
        }
        if(EntersRunnerStream(prior.get(),scope,s.action,enemy.handle)){
            // paired.c releases an acquired puppet. A refused opening owns no local origin.
            if(ReleasedAuthoredRunner(prior.get(),scope,s.target,enemy.id,enemy.handle,binding.actor)){
                ArmReturn(scope,s,f.sequence,enemy,binding.actor,Destination::RunnerStream);
                if(!returningGrabCopy&&prior->copy==copyBody&&prior->playerHandle==copy.handle&&prior->copyId==copy.id)
                    ArmReturn(scope,s,f.sequence,copy,copyBody,Destination::PlayerStream);
            }else{
                handbacks.RouteToStream(scope,s,f.sequence,enemy.id,enemy.handle,binding.actor);
                if(infected_archetype::Clicker(s.target.spawner)&&!handbacks.Holds(Destination::RunnerStream,binding.actor)){
                    Pose shown{};
                    if(!Displayed(enemy,binding.actor,shown)){
                        Unpublish();Journal(now,f,"clicker stream awaits displayed root",elapsed,0,Traced(p),"no new runner write");return;
                    }
                    ArmReturn(scope,s,f.sequence,enemy,binding.actor,Destination::RunnerStream,shown);
                    if(!handbacks.Holds(Destination::RunnerStream,binding.actor))return;
                }
            }
        }
        Pose blended{};
        const auto& shown=handbacks.Present(Destination::RunnerStream,binding.actor,*runner,blended)?blended:*runner;
        Lease stream{scope,s.action,enemy.id,copyBody,binding.actor,copy.handle,enemy.handle,shown,Writer::OwnerStream,s.move,s.enemyMove,s.clips,s.victim,copy.id,s,f.sequence};
        if(prior&&prior->scope==scope&&prior->stage.target==s.target&&prior->stage.ticket.allocation&&
           prior->stage.ticket.allocation==s.ticket.allocation&&prior->stage.ticket.generation==s.ticket.generation&&
           prior->infectedHandle==enemy.handle&&prior->playerHandle==copy.handle&&prior->copyId==copy.id)
            stream.placed=prior->placed;
        stream.grabReturnStarted=returningGrabCopy||(prior&&prior->grabReturnStarted&&
            SameGrabExit(*prior,scope,f,copyBody,copy.handle,copy.id));
        const auto layers=ca?SampleDisplayed(game,s,p,*ca,*ea,now,stream.placed):MissingLayers;
        if(!FreshRunner(row,GetTickCount64())){Journal(now,f,"awaiting fresh runner sample",elapsed,0,Traced(p),"no new runner write");return;}
        stream.placed.locator[1]=shown;stream.placed.tick[1]=now;
        PublishLease(stream);
        const bool placed=Enemy(binding.actor)&&game.Place(enemy.id,shown);
        if(!placed)Unpublish();
        else if(!localFight&&finisher_presentation::StreamLayerShown(s.clips[1],stream.placed.clip[1],layers[1],stream.placed.phaseTick[1],now))
            RememberHostVictim(link,scope,now,s,p,finisher_presentation::ShownBy::StreamLayer);
        const char* streamReason=newStage?reason:"streamed runner locator";
        if(!newStage&&s.victim==0&&infected_archetype::Clicker(s.target.spawner)){
            if(const auto* missing=SourceRefusal(s))streamReason=missing;
        }
        Journal(now,f,placed?streamReason:"runner locator unavailable",elapsed,0,Traced(p),
                placed?nullptr:"runner write failed");
    }
}
inline guest_combat::Actor WoundActor(const clicker_reaction::Row& row){
    return {{row.slot,row.local.generation,0},row.host?row.key.target.hostId:row.key.target.guestId};
}
inline clicker_reaction::ControlRead WoundControl(const guest_combat::Actor& victim,Id body,bool inspectSolo){
    using C=clicker_reaction::Control;
    if(const auto lease=Enemy(body))return {C::SignedStage,lease->enemyMove};
    const auto enemy=pd::StageController(victim,body);
    if(!enemy)return {C::Unreadable};
    C result=C::Free;
    if(enemy->instance){
        if(!inspectSolo)return {C::PhysicalPair,enemy->name};
        std::uintptr_t definition{};Id name{};
        std::array<Id,3> tracks{};std::array<mem::Handle,4> handles{};
        if(!mem::Read(enemy->instance+0xe90,definition)||!definition||!mem::Read(definition,name)||name!=enemy->name||
           !mem::Read(definition+0x68,tracks)||!mem::Read(enemy->instance+0x1108,handles))return {C::Unreadable,enemy->name};
        if(tracks[1]||tracks[2])return {C::PhysicalPair,enemy->name};
        tw_player_paired::detail::Observation seed{};seed.action.live=enemy->instance;
        const auto observed=tw_player_paired::detail::ObserveRows(mem::game,body,seed,true);
        if(observed.state==tw_player_paired::State::Unverified)return {C::Unreadable,enemy->name};
        const auto selected=mem::Resolve(handles[1]);
        const bool targetVerified=selected&&((selected==mem::Player(0)&&vr::SameHandle(handles[1],mem::Seat(0)))||
                                             (selected==mem::Player(1)&&vr::SameHandle(handles[1],mem::Seat(1))));
        result=clicker_reaction::SoloControl(victim.handle,body,handles,tracks,targetVerified,observed.rows);
        if(result!=C::Solo)return {result,enemy->name};
    }
    for(unsigned seat=0;seat<2;++seat){
        const auto player=mem::Player(seat);const auto action=tw_player_paired::detail::Observe(mem::game,player,true);
        if(action.state==tw_player_paired::State::Unverified)return {C::Unreadable,enemy->name};
        for(const auto& row:action.rows)if(row.process.live==body)return {C::PhysicalPair,enemy->name};
        if(action.action.live){
            std::array<mem::Handle,2> roles{};if(!mem::Read(action.action.live+0x1108,roles))return {C::Unreadable,enemy->name};
            if(vr::SameHandle(roles[0],victim.handle)||vr::SameHandle(roles[1],victim.handle))return {C::PhysicalPair,enemy->name};
        }
    }
    if(const auto lease=Enemy(body))return {C::SignedStage,lease->enemyMove};
    if(!victim.Matches(body))return {C::TargetChanged,enemy->name};
    if(enemy->instance&&pd::StageController(victim,body)!=enemy)return {C::Unreadable,enemy->name};
    return {result,enemy->name};
}
inline bool WoundPerformerFree(const guest_combat::Actor& victim,Id body){
    return WoundControl(victim,body,false).kind==clicker_reaction::Control::Free;
}
inline bool ShooterBound(const clicker_reaction::Row& row,const guest_combat::Actor& actor){
    const auto view=enemies::book.TrialView(row.key.target.spawner,row.key.target.occurrence);
    return !row.Receiver()&&view.paired&&view.alive&&view.peerAlive&&!view.killed&&!view.peerKilled&&!view.friendly&&
        view.key.id==actor.id&&view.peerId==(row.host?row.key.target.guestId:row.key.target.hostId)&&
        view.AdmitsBody(actor.id,actor.handle.slot,actor.handle.generation)&&actor.Matches(row.body)&&mem::Player(0)!=row.body&&mem::Player(1)!=row.body;
}
// Twelve Weeks mhr_puppet_play_age uses an ordinary layer without a world locator.
inline Id CurrentWoundBody(const guest_combat::Actor& victim){
    const auto body=mem::Resolve(victim.handle);
    return body&&body!=mem::Player(0)&&body!=mem::Player(1)&&victim.Matches(body)?body:0;
}
#include "knee_native.inl"
inline clicker_reaction::Playback PresentWound(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,const clicker_reaction::Row& r,Id serviceTick,wd::Probe& probe){
    const auto localId=r.host?r.key.target.hostId:r.key.target.guestId;
    const auto peerId=r.host?r.key.target.guestId:r.key.target.hostId;
    const guest_combat::Actor victim{{r.slot,r.local.generation,0},localId};
    const auto body=mem::Resolve(victim.handle);
    const auto bound=[&]{
        const auto v=enemies::book.TrialView(r.key.target.spawner,r.key.target.occurrence);
        const bool verified=r.Receiver()&&link.host==r.host&&melee::SameRoute(link,scope,GetTickCount64())&&
            (r.SignedImpact()||clicker_reaction::Eligible(r.key.target.spawner,r.settledBullet&&r.peer.firearmWitness))&&
            v.paired&&v.alive&&v.peerAlive&&!v.killed&&!v.peerKilled&&!v.friendly&&v.key.id==victim.id&&
            v.peerId==peerId&&v.AdmitsBody(victim.id,victim.handle.slot,victim.handle.generation)&&body&&CurrentWoundBody(victim)==body;
        if(verified&&probe.ticket)
            wd::VerifiedBody(probe.ticket,probe.tick,{body,r.slot,localId,peerId,r.local.generation});
        return verified;
    };
    const auto control=[&]{
        const clicker_reaction::ControlRead changed{clicker_reaction::Control::TargetChanged};
        if(!bound()){probe.Add(wd::Ordinary,"binding before control");return changed;}
        const auto read=WoundControl(victim,body,r.InspectSolo());
        const auto checked=bound()?read:changed;
        if(checked.kind!=clicker_reaction::Control::Free)
            probe.Add(wd::Ordinary,clicker_reaction::ControlName(checked.kind),{checked.kind,checked.move});
        return checked;
    };
    const auto latency=static_cast<float>(tw_state::frames.oneWayMs.load());
    namespace stun=clicker_reaction::native_stun;
    const auto window=r.peer.window;
    auto lease=r.playback;
    knee::Adapter adapter{game,link,r,victim,body,scope,serviceTick,probe};
    if(lease.nativeDeadline&&!lease.follow.active){
        const bool expired=r.peerAt&&now>=r.peerAt&&now-r.peerAt>=window.milliseconds;
        if(r.peer.endTick||r.kneeWithdrawn||r.superseded||expired||!bound()){
            if(bound())stun::End(body,lease.nativeController,lease.nativeDeadline,lease.nativeFlags,
                (r.peer.endTick||r.kneeWithdrawn)?stun::EndSource::PeerEnd:r.superseded?stun::EndSource::Replaced:
                expired?stun::EndSource::Expired:stun::EndSource::Binding,r.DeadlineTicket());
            lease.nativeDeadline=0;
        }
    }
    clicker_reaction::ApplyNativeStun(r,lease,now,latency,control,[&](auto remaining){
        const auto ctl=stun::Controller(body);
        if(!bound()){probe.Add(wd::Ordinary,"binding before request");return;}
        if(!stun::Clear(ctl)){probe.Add(wd::Ordinary,"controller not clear or unreadable");return;}
        if(r.OwnerStun()){
            probe.route=wd::Probe::Route::Ordinary;
            clicker_reaction::RequestOwnerStun(clicker_reaction::ledger,r,lease,adapter,ctl,now,remaining,
                [&](const char*& result,auto refresh){
                    if(probe.ticket)probe.reservation={body,r.slot,localId,peerId,r.local.generation};
                    return stun::StartChecked(body,ctl,remaining,result,refresh,&probe);
                });
            if(lease.firstPending)probe.Add(wd::Ordinary,"first request deferred by busy lock");
            return;
        }
        if(!clicker_reaction::ledger.ReserveNative(r)){probe.Add(wd::Ordinary,"reservation refused");return;}
        if(probe.ticket)probe.reservation={body,r.slot,localId,peerId,r.local.generation};
        lease.nativeRequested=true;lease.nativeController=ctl;lease.nativeFlags=remaining.flags;
        lease.stunReceipt.tick=now;
        lease.stunReceipt.requested=remaining;
        lease.nativeDeadline=stun::Start(body,ctl,remaining,lease.stunReceipt.result,&probe);
    });
    Id measuredCtl{};int measuredActive=-1;
    const auto ordinary=[&]{
        if(lease.state>=clicker_reaction::Presentation::Ended)return lease;
        if(r.SignedImpact()&&bound()){
            measuredCtl=stun::Controller(body);
            if(const auto observedStun=stun::Active(measuredCtl,&probe)){
                measuredActive=int(*observedStun);lease.stunReceipt.Observe(now,*observedStun);
            }
        }
        // Bullets keep the host selection. Either receiver can adopt or play a signed thrown wound.
        if(r.KeepHostProjectileLayer()){
            if(lease.nativeRequested||r.peer.endTick||r.superseded||r.local.endTick||
               (r.local.firstFrame&&r.local.nativeStun==2)||!bound()||
               (now>=r.peerAt&&now-r.peerAt>clicker_reaction::StunSearch::windowMs)){
                lease.state=clicker_reaction::Presentation::Ended;
                lease.exit=now;
            }
            return lease;
        }
        auto play=clicker_reaction::PresentLayer(r,victim.id,now,latency,game,bound,control,
            [&]{return clicker_reaction::ledger.CanStart(r.key,r.peer.symbol,r.local.generation);},
            []{return ordinary_transition::Frame();});
        play.firstPending=lease.firstPending;
        play.nativeRequested=lease.nativeRequested;play.nativeDeadline=lease.nativeDeadline;
        play.nativeController=lease.nativeController;play.nativeFlags=lease.nativeFlags;play.stunReceipt=lease.stunReceipt;
        if(!r.host&&r.SignedImpact()&&!r.superseded&&!r.peer.endTick&&r.peer.nativeStun==2&&
           r.peer.window.Valid()&&now>=r.peerAt&&now-r.peerAt<r.peer.window.milliseconds&&
           (play.state==clicker_reaction::Presentation::Stock||play.state==clicker_reaction::Presentation::Witness)&&bound()){
            const auto view=enemies::book.TrialView(r.key.target.spawner,r.key.target.occurrence);
            if(view.key.id==victim.id&&view.peerId==peerId)
                thrown_stun::guest.Observe(view.slot,{scope,body,victim.id,victim.handle.generation,victim.handle.slot},ordinary_transition::Frame());
        }
        return play;
    };
    auto play=knee_reaction::Present(r,adapter,ordinary,lease);
    clicker_reaction::FollowStun(clicker_reaction::ledger,r,play,adapter,probe);
    if(play.nativeRequested&&!r.playback.nativeRequested&&probe.route!=wd::Probe::Route::Follow)
        probe.Add(wd::Receipt,play.stunReceipt.result,{obs::Tag(play.nativeController),play.nativeDeadline,
                play.nativeFlags,play.stunReceipt.tick,play.stunReceipt.requested.milliseconds,probe.verifiedDeadline});
    if(r.peer.knee)obs::Note(obs::Knee,"receiver","serial host actor generation slotTag bodyTag tick clip phaseBits state submitted requested resultTick checked general knee confirmed deadline controllerTag",
        {r.key.serial,r.host,victim.id,victim.handle.generation,obs::Tag(r.slot),obs::Tag(body),now,r.peer.symbol,
         play.phase,play.state,play.knee.submitted,play.nativeRequested,play.stunReceipt.tick,play.knee.checked,
         play.knee.sample.general,play.knee.sample.knee,play.knee.confirmed,play.nativeDeadline,obs::Tag(play.nativeController)});
    if(r.settledBullet&&(!r.KeepHostProjectileLayer()||play.knee.begun)){
        const auto view=enemies::book.TrialView(r.key.target.spawner,r.key.target.occurrence);
        if(view.slot<gunshot_draw::watches.size()){
            auto& slot=gunshot_draw::watches[view.slot];
            Id ac{};
            if(play.WatchDraw()&&bound()&&mem::Read(body+0x1b8,ac)&&ac&&bound()){
                gunshot_draw::Arm(view.slot,{r.key,scope,body,victim.id,r.slot,ac,r.peer.symbol,play.began,r.local.generation,r.local.symbol},now);
                if(!play.offeredNative&&gunshot_draw::OfferNative(r,play,now)){
                    play.offeredNative=true;slot.nativeOpportunity.store(r.peerAt+clicker_reaction::StunSearch::windowMs);
                }
            }else if(slot.watch.load().key==r.key)gunshot_draw::Disarm(view.slot);
        }
    }
    stun_observation::Receiver(r,play,scope,body,now,measuredCtl,measuredActive);
    return play;
}
// Bystander intake precedes the signed-stage queue. Service only the exact entry
// which was waiting for that queue, while both locally registered performers still match.
#include "grab_observation.inl"
inline void AfterSignedStart(void* context,Id now,bool held){
    if(!held&&context&&r15_context::OwnsIdleFrame()){
        const auto scope=enemies::scopeVersion.load();
        if(pd::grabPlayback.pending.scope&&(!pd::grabPlayback.pending.closed||pd::grabPlayback.cleanupUntil))
            ServiceGrabLayer({mem::game,context},enemies::CurrentLink(),scope,now);
        if(grab_record::journal.mask.load())ObserveGrabRecords({mem::game,context},scope,now);
    }
    const auto wait=std::exchange(terminalStartWait,{});
    if(!wait.scope||held||!context||!current||!r15_context::OwnsIdleFrame())return;
    const auto scope=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();
    const auto& row=*current;const auto& f=row.frame;const auto& s=f.move;const auto& m=pd::mirror;
    if(!link.host||m.closed||m.terminal.ended||m.scope!=scope||m.last.ended||!melee::SameRoute(link,scope,now)||
       !wait.Matches(scope,f.sequence,s,f.released,m.lastSignedPlayback,m.last.name,SignedTarget(m.last),MeasuredTerminalEntry(f))||
       m.last.serial!=m.lastSignedPlayback||!m.last.performers||!melee::ValidPerformers(*m.last.performers,m.last.name)||
       !FreshRunnerSample(row,now,static_cast<Id>(tw_state::frames.oneWayMs.load())))return;
    const auto& roles=*m.last.performers;
    if(roles.player.role!=0||roles.infected.role!=1||roles.player.clip!=s.clips[0]||roles.infected.clip!=s.clips[1]||
       roles.player.generation!=s.ticket.generation[0]||roles.infected.generation!=s.ticket.generation[1]||
       !pd::PlayerBound(m.pair,1,link,scope,now))return;
    ++terminalSameFrameStarts;
    const auto placed=NativeTerminal({mem::game,context},link,scope,now,row,m.pair);
    if(placed==3)++terminalSameFramePlaced;
    // The entry already owns the pending completed draw. A second Writer call
    // would clear its pending capture before the render jobs can report.
}
inline void Script(void* context,Id now,bool held,Id serviceTick){
    terminalStartWait={};
    gunshot_draw::Expire(now);
    const clips::Script game{mem::game,context};
    const auto scope=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();
    traceKillLink=link;traceOwnerPublished=0;
    if(referencePlayback.draw.scope&&(scope!=referencePlayback.draw.scope||now>referencePlayback.draw.through||
       (referencePlayback.endFrame&&ordinary_transition::Frame()>referencePlayback.endFrame)))
        EndReference(game,scope==referencePlayback.draw.scope&&referencePlayback.endFrame);
    if(scriptScope!=scope){
        gunshot_draw::Reset();
        evidence::journal.Close();EndTail(false);EndTerminal(0,false);
        Drop(game,true);handbacks.Cancel();playback={};current.reset();ClearSource();grabConflict={};localConflict=0;scriptScope=scope;
    }
    if(held||!context||!r15_context::OwnsIdleFrame())return;
    if(paired_down::enabled&&Repairing())RetryControls(now);
    if(native_join::practiceProfile||!melee::SameRoute(link,scope,now)||!melee::playerDodges.SupportsBystander(scope)){
        if(referencePlayback.draw.scope)EndReference(game,false);
        if(active.playing||current||source.last.sequence){Drop(game,true);current.reset();ClearSource();}
        EndTail(false);EndTerminal(0,false);handbacks.Cancel();
        return;
    }
    wound_observation::journal.Poll({link.hostBoot,link.joinBoot,link.run,link.encounter},now,ordinary_transition::Frame(),
        [&](const wound_observation::Row& r,bool& ended)->std::optional<float>{
            const auto& key=r.key.target;
            const auto id=link.host?key.hostId:key.guestId;
            const guest_combat::Actor victim{{r.slot,r.generation,0},id};
            const auto mapped=enemies::book.TrialView(key.spawner,key.occurrence);
            if(mapped.key.id!=id||mapped.peerId!=(link.host?key.guestId:key.hostId)||!victim.Matches(r.body))return {};
            Id body{},descriptor{};
            if(!melee_trace::Argument(r.sample.controller+8,body)||body!=r.body||
               !melee_trace::Argument(r.sample.controller+0x758,descriptor))return {};
            if(descriptor!=r.sample.descriptor){ended=true;return {};}
            const auto phase=game.CurrentPhase(id,r.sample.symbol);
            if(!victim.Matches(r.body)||!melee_trace::Argument(r.sample.controller+0x758,descriptor)||descriptor!=r.sample.descriptor)return {};
            return phase;
        },melee_trace::Now);
    knee_reaction::GuestKnee guestKnee{scope};
    clicker_reaction::ledger.Evaluate({link.hostBoot,link.joinBoot,link.run,link.encounter},now,ordinary_transition::Frame(),
        [&](const clicker_reaction::Row& r,bool& ended,unsigned& stun,clicker_reaction::NativeWindow& window,bool& verifiedKnee,wd::Probe& probe)->std::optional<float>{
            guestKnee.active=false;
            const auto actor=WoundActor(r);
            const auto view=enemies::book.TrialView(r.key.target.spawner,r.key.target.occurrence);
            const auto miss=[&](unsigned check,Id observed=0)->std::optional<float>{
                static constexpr const char* reasons[]{"","local id","peer id","actor binding","controller owner unreadable",
                    "controller owner changed","descriptor unreadable","descriptor replaced","layer initial binding","layer final binding"};
                probe.Add(wd::Miss,reasons[check],{check,observed,obs::Tag(r.sample.descriptor)});
                if(!r.Receiver()&&r.local.firstTick&&(r.local.knee||r.local.leg||r.local.thrownImpact)&&
                   r.local.window.Valid())ended=true;
                if(check==7)probe.OwnerDescriptor(reasons[check],r.sample.controller,r.sample.descriptor,observed,r.sample.onset);
                if(r.shooterBullet)obs::Note(obs::Knee,"evaluation refused","serial host actor generation bodyTag slotTag check observed",
                    {r.key.serial,r.host,actor.id,r.local.generation,obs::Tag(r.body),obs::Tag(r.slot),check,observed});
                return {};
            };
            if(view.key.id!=actor.id)return miss(1,view.key.id);
            if(view.peerId!=(r.host?r.key.target.guestId:r.key.target.hostId))return miss(2,view.peerId);
            mem::Resolution resolution{};
            const auto binding=actor.CheckBinding(r.body,&resolution);
            if(binding!=guest_combat::Actor::BindingCheck::Bound){
                probe.Add(wd::Binding,binding==guest_combat::Actor::BindingCheck::Handle&&resolution.predicate?
                    resolution.predicate:"actor binding",{binding,obs::Tag(r.body),obs::Tag(resolution.body),resolution.generation});
                return miss(3,Id(binding));
            }
            if(r.local.fromLayer){
                if(!ShooterBound(r,actor))return miss(8);
                const auto phase=game.CurrentPhase(actor.id,r.local.symbol);
                return ShooterBound(r,actor)?phase:miss(9);
            }
            Id owner{},descriptor{};
            if(!melee_trace::Argument(r.sample.controller+8,owner))return miss(4);
            if(owner!=r.body)return miss(5,obs::Tag(owner));
            if(!melee_trace::Argument(r.sample.controller+0x758,descriptor))return miss(6);
            if(descriptor!=r.sample.descriptor){ended=true;return miss(7,obs::Tag(descriptor));}
            const auto phase=game.CurrentPhase(actor.id,r.local.symbol);
            if(r.local.knee)verifiedKnee=phase&&*phase>0&&*phase<1&&now>=r.local.firstTick&&
                now-r.local.firstTick<r.local.window.milliseconds&&knee::OwnerStillKneeling(game,r,actor,r.local.window.flags,probe);
            // A playing clip alone cannot keep signing a throw or a leg stun
            // after the controller has left it. Publish an ordinary wound END.
            if(!r.Receiver()&&r.local.firstTick&&(r.local.thrownImpact||r.local.leg)&&r.local.window.Valid()&&
               (now<r.local.firstTick||!r.local.window.Aged(now-r.local.firstTick).Valid()||
                !ShooterBound(r,actor)||!WoundPerformerFree(actor,r.body)||
                !clicker_reaction::native_stun::ActiveWound(r.body,r.sample.controller,r.sample.descriptor,r.local.window.flags))){
                ended=true;
                probe.Add(wd::OwnerFailure,"owner stun ended or occupied");
                return {};
            }
            if(!r.local.firstTick&&phase&&*phase>0){enemies::Game query{context};stun=static_cast<unsigned>(enemy_stun::ReadHost(query,actor.id));
                const auto fail=[&](const char* why,Id observed=0){
                    if(!r.Receiver())probe.Add(wd::OwnerFailure,why,{observed,stun,obs::Tag(r.sample.descriptor)});
                };
                if(stun!=2)fail("owner stun predicate",stun);
                else if(!ShooterBound(r,actor))fail("owner binding before capture");
                else{
                    const auto seconds=game.Seconds(actor.id,r.local.symbol);
                    const auto ctl=clicker_reaction::native_stun::Controller(r.body);
                    const auto matches=[&](bool after){
                        if(!mem::Read(ctl+0x758,descriptor)){
                            fail(after?"descriptor unreadable after capture":"descriptor unreadable before capture");return false;
                        }
                        if(descriptor==r.sample.descriptor)return true;
                        const auto why=after?"descriptor replaced after capture":"descriptor replaced before capture";
                        probe.OwnerDescriptor(why,ctl,r.sample.descriptor,obs::Tag(descriptor),r.sample.onset);
                        fail(why,obs::Tag(descriptor));return false;
                    };
                    if(!ctl||ctl!=r.sample.controller){
                        fail(ctl?"owner controller replaced":"owner controller unavailable",obs::Tag(ctl));
                        if(ctl)probe.Add(wd::ControllerChange,"owner before capture",{obs::Tag(r.sample.controller),obs::Tag(ctl)});
                    }else if(matches(false)){
                        window=clicker_reaction::native_stun::Capture(r.body,*phase,seconds);
                        if(!ShooterBound(r,actor)){fail("owner binding after capture");window={};}
                        else if(!matches(true))window={};
                        else if(!window.Valid())fail("no verified owner window");
                        if(r.shooterBullet&&window.Valid()){
                            if(melee::victimRoots.SupportsKnee(scope))
                                verifiedKnee=knee::OwnerStillKneeling(game,r,actor,window.flags,probe);
                            else fail("knee support unavailable");
                        }
                    }
                }
            }
            guestKnee.Read(r,now,phase,verifiedKnee,[&]{return melee::victimRoots.SupportsKnee(scope);},
                [&](unsigned flags){return knee::OwnerStillKneeling(game,r,actor,flags,probe);},
                [&](unsigned flags){return ShooterBound(r,actor)&&WoundPerformerFree(actor,r.body)&&
                    clicker_reaction::native_stun::ActiveWound(r.body,r.sample.controller,r.sample.descriptor,flags);});
            if(!r.host&&!r.Receiver()&&r.local.thrownImpact&&!r.superseded&&ShooterBound(r,actor)){
                const auto remainingStun=r.local.firstTick&&now>=r.local.firstTick?
                    r.local.window.Aged(now-r.local.firstTick):window;
                if(remainingStun.Valid()&&(!phase||(*phase>0&&*phase<1))&&
                   clicker_reaction::native_stun::ActiveWound(r.body,r.sample.controller,r.sample.descriptor,remainingStun.flags))
                    thrown_stun::guest.Observe(view.slot,{scope,r.body,actor.id,actor.handle.generation,actor.handle.slot},ordinary_transition::Frame());
            }
            if(phase&&*phase>0&&*phase<=1)stun_observation::Source(r,scope,now,stun,verifiedKnee,window);
            return phase;
        },
        [&](const clicker_reaction::Row& row,clicker_reaction::StunSearch& search,Id tick,Id frame){
            const auto actor=WoundActor(row);
            if(!ShooterBound(row,actor)||!WoundPerformerFree(actor,row.body)){search.state=clicker_reaction::StunSearch::State::Conflict;return;}
            clicker_reaction::StunRead read;
            for(unsigned i=0;i<read.phases.size();++i)read.phases[i]=game.CurrentPhase(actor.id,clicker_reaction::stunClips[i]);
            if(search.Observe(row.at,tick,frame,read,[&](Id clip){return game.Seconds(actor.id,clip);})){
                enemies::Game query{context};search.nativeStun=static_cast<unsigned>(enemy_stun::ReadHost(query,actor.id));
                if(search.nativeStun==2)search.window=clicker_reaction::native_stun::Capture(row.body,search.confirmedPhase,
                    game.Seconds(actor.id,search.symbol));
            }
            if(!ShooterBound(row,actor))search.state=clicker_reaction::StunSearch::State::Conflict;
        },
        guestKnee);
    auto& incoming=FromOwner(!link.host);
    bool serviced=false;
    while(auto next=incoming.Pop(scope,true)){
        if(traceKillStage)traceKillStage(link,scope,next->frame,true);
        current=*next;Observe(game,link,scope,now,*next);serviced=true;
    }
    clicker_reaction::ledger.Present({link.hostBoot,link.joinBoot,link.run,link.encounter},now,
        [&](const clicker_reaction::Row& r,wd::Probe& probe){return PresentWound(game,link,scope,now,r,serviceTick,probe);});
    ServiceTail(game,scope,now);
    const bool grabs=melee::playerDodges.SupportsGrabRoots(scope);
    const auto& replay=grab_replay::occupied;
    const bool visual=grab_replay::presenting&&replay.scope==scope;
    if((!link.host||grabs)&&!(visual&&replay.local))Owner(game,link,scope,now);
    if(!link.host&&!grabs)return;
    while(auto next=incoming.Pop(scope)){
        const auto& target=next->frame.move.target;
        if(visual&&!replay.local&&target.spawner==replay.cue.move.spawner&&
           target.occurrence==replay.cue.move.occurrence&&!next->frame.move.victim)continue;
        if(current&&EarlierStandingRelease(current->frame,next->frame)&&
           FreshRunnerSample(*current,now,static_cast<Id>(tw_state::frames.oneWayMs.load())))continue;
        if(traceKillStage)traceKillStage(link,scope,next->frame,true);
        const auto& f=next->frame;
        const bool finishing=paired_down::Shared(scope)&&f.released&&active.playing&&active.scope==scope&&
            SameTerminal(active.stage,f.move)&&(active.drawRoles&2);
        stoppedAttacker=false;
        // The signed end can remove the last display before the rescue owner runs.
        if(link.host&&f.released&&!f.move.victim&&rescueGrabEnd)rescueGrabEnd(scope,f);
        current=*next;Observe(game,link,scope,now,*next);serviced=true;
        if(paired_down::Shared(scope)&&!f.move.victim&&f.released&&!referencePlayback.release)
            incoming.Processed(scope,f,finishing&&stoppedAttacker&&!active.playing&&!Repairing());
    }
    if(!serviced&&current){const auto row=*current;Observe(game,link,scope,now,row);}
    if(!serviced&&!current&&terminal.ending){
        const auto ending=*terminal.ending;
        const auto pair=terminal.draw.pair;
        NativeTerminal(game,link,scope,now,ending,pair);
    }
}
}
