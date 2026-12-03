#pragma once
#include "player_dodge_native.hpp"
#include "bystander_clips.hpp"
#include "bystander_performers.hpp"
#include "bystander_lease.hpp"
#include "bystander_wire.hpp"
#include "bystander_combat.hpp"
#include "paired_phase_evidence.hpp"
#include <sstream>

namespace standalone::bystander::native {
namespace pd=player_dodge;
namespace vr=victim_roots;
namespace melee=r97_melee;
using Pair=pd::Pair;
using Action=vr::Action;

struct Source {
    Frame last{};
    Pair actors{};
    Action player{},enemy{};
    Id start{},rootAt{};
    MoveReference reference{};
};
inline Source source;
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
template<class SameMove> inline LayerPhases ExitLayers(const clips::Script& game,const Pair& p,const Stage& s,SameMove same){
    LayerPhases result=MissingLayers;
    for(unsigned i=0;i<2;++i){
        const auto& actor=i?p.defender:p.attacker;const auto body=i?p.defenderBody:p.attackerBody;
        if(s.clips[i]&&actor.Matches(body)&&same(i,actor,body)){
            const auto phase=game.CurrentPhase(actor.id,s.clips[i]);
            if(phase&&actor.Matches(body)&&same(i,actor,body))result[i]=*phase;
        }
    }
    return result;
}
inline void EndSource(const clips::Script& game,Id scope,Id now){
    if(!source.last.sequence)return;
    auto end=source.last;end.sequence=++sourceSequence;end.released=true;
    end.elapsed=float(now-source.start)/1000;
    Pose lastRoot{};
    auto sampled=source.rootAt;
    if(source.actors.defender.Matches(source.actors.defenderBody)&&pd::ReadPlacementBody(source.actors.defenderBody,lastRoot)&&
       ValidPose(lastRoot)&&source.actors.defender.Matches(source.actors.defenderBody)){end.infected=lastRoot;sampled=now;}
    const auto phases=ExitLayers(game,source.actors,end.move,[&](unsigned i,const auto& actor,auto body){
        const auto live=pd::StageController(actor,body);
        return live&&(!live->instance||*live==(i?source.enemy:source.player));
    });
    channel.Publish(scope,sampled,end,true);
    evidence::journal.Writer(scope,now,end,true,Traced(source.actors),"native owner","signed release",-1,false,phases);
    source={};
}
// All four roles are read from the owner's current native controller, before
// asking either clip for its authored channels. An unreadable clip can thus
// still carry the signed runner stream. No move catalogue is involved.
inline void Owner(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now){
    const auto body=mem::Player(0);const auto physical=guest_combat::Identify(body);
    const auto player=pd::StageController(physical,body);
    if(!player)return;
    std::array<mem::Handle,4> roles{};
    if(player->instance&&!mem::Read(player->instance+0x1108,roles))return;
    if(!vr::NoActor(roles[2])||!vr::NoActor(roles[3])){
        EndSource(game,scope,now);return;
    }
    // A committed one-role opening can name its victim in the signed melee
    // ticket before the defender joins the controller (r208 P225.0/.1).
    // This authorizes only the runner stream. Two halves still require the
    // existing ordered handles and corroborating native allocations.
    Pair signedPair{};Id playerWire{};Action signedAction{};
    {
        std::unique_lock lock(pd::ownerLock,std::try_to_lock);
        if(!lock)return;
        const auto& owner=pd::owner;
        if(owner.scope==scope&&owner.last.instance&&owner.last.generation&&(owner.last==*player||!player->instance)&&
           owner.pair.attacker==physical&&owner.pair.attackerBody==body&&
           owner.move.serial&&!owner.move.ended&&owner.move.spawner==owner.pair.enemy.spawner&&
           owner.move.ordinal==owner.pair.enemy.occurrence&&owner.move.guestId==owner.pair.enemy.id&&owner.move.hostId==owner.pair.peer){
            signedPair=owner.pair;playerWire=owner.move.serial;signedAction=owner.last;
        }
    }
    const bool physicalFirst=vr::SameHandle(roles[0],physical.handle);
    const bool physicalSecond=vr::SameHandle(roles[1],physical.handle);
    if(!physicalFirst&&!physicalSecond&&
       (!playerWire||!vr::NoActor(roles[0])||!vr::NoActor(roles[1]))){EndSource(game,scope,now);return;}
    const bool first=!physicalSecond;
    auto other=roles[first?1:0];
    if(vr::NoActor(other)&&playerWire)other=signedPair.defender.handle;
    if(vr::NoActor(other)){EndSource(game,scope,now);return;}
    const auto infected=mem::Resolve(other);const auto enemy=guest_combat::Identify(infected);
    if(!enemy.id||!vr::SameHandle(other,enemy.handle))return;
    if(!r20_off_guard::Infected(infected)){EndSource(game,scope,now);return;}
    const auto v=enemies::FindLocal(enemy.id);
    const Pair actors{v.key,v.peerId,physical,enemy,body,infected};
    if(playerWire&&signedPair!=actors)playerWire=0;
    if(!pd::PlayerBound(actors,0,link,scope,now)){
        if(v.key&&(v.killed||v.peerKilled))EndSource(game,scope,now);
        return;
    }
    const Action& move=player->instance?*player:signedAction;
    const auto observedEnemy=pd::StageController(enemy,infected);
    const auto enemyController=observedEnemy.value_or(Action{});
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
    if(pairedEnemy)pd::RoleClip(enemyDef,1-playerRole,enemyClip);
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
    if(!enemyClip&&observedEnemy&&orderedRoles&&playerClip&&authoredOther&&(sharedAction||linkedTrack())){
        observation=tw_player_paired::detail::Observe(mem::game,body);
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
    const Target target{v.key.spawner,v.peerId,v.key.id,v.key.occurrence};
    if(source.last.sequence&&(source.last.move.target!=target||source.actors.attacker!=physical||source.actors.defender!=enemy))
        EndSource(game,scope,now);
    // Read loss can still carry a fresh ordinary runner sample. It cannot create
    // a new native allocation or authorize the previous infected clip.
    const bool retainIdentity=!observedEnemy&&source.last.sequence&&source.actors==actors&&MoveReference::SameMove(source.player,move);
    const Action& referenceEnemy=retainIdentity?source.enemy:performer;
    auto f=source.last;auto& stage=f.move;
    const bool opening=!f.sequence;
    const std::array<Id,2> clips{playerClip,enemyClip};
    const bool change=opening||source.player!=move||source.enemy!=referenceEnemy||stage.enemyMove!=performer.name||stage.clips!=clips||
        stage.victim!=(first?1u:0u)||stage.roles!=roleInfo;
    f.sequence=++sourceSequence;f.infected=roots[1];
    const std::array<Id,2> entities{physical.id,enemy.id};
    auto reference=source.reference;auto start=source.start;
    const auto wasReady=stage.solved;
    if(opening||!MoveReference::SameMove(source.player,move)||!MoveReference::SameMove(source.enemy,referenceEnemy)){
        stage.ticket.allocation=f.sequence;stage.ticket.referencePhase=-1.f;reference.world.reset();
    }
    stage.ticket.generation={move.generation,performer.generation};
    stage.ticket.playerWire=playerWire;stage.ticket.infectedWire=InfectedWire(actors,*otherAction,scope);
    if(change){
        if(opening)stage.action=f.sequence;
        reference.Select(move,referenceEnemy);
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
    if(!pd::PlayerBound(actors,0,link,scope,GetTickCount64())||pd::StageController(physical,body)!=player||
       pd::StageController(enemy,infected)!=observedEnemy||(player->instance&&tw_player_dodge_root::CurrentDefinition(*player)!=def)||
       (pairedEnemy&&(!pd::PairRoles(*player,ordered)||!pd::PairRoles(*otherAction,ordered)||
        tw_player_dodge_root::CurrentDefinition(*otherAction)!=enemyDef)))return;
    if(registered){
        Id firstClip{},secondClip{};
        if(tw_player_paired::detail::Observe(mem::game,body)!=observation||!pd::PairRoles(*player,ordered)||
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
    source.actors=actors;source.player=move;source.enemy=referenceEnemy;source.rootAt=now;
    source.reference=reference;source.start=start;f.elapsed=float(now-start)/1000.f;source.last=f;
    channel.Publish(scope,now,f,change||promoted);
    evidence::journal.Writer(scope,now,f,true,Traced(actors),"native owner","observed native move",-1);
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
};
inline Active active;
inline Playback playback;
inline std::optional<Received> current;
struct Sample {Id at{},sequence{};Stage stage{};Writer writer{};const char* reason{};float elapsed{},weight{};};
inline std::array<Sample,512> history{};
inline std::mutex historyLock;
inline Id written{};
inline void Journal(Id now,const Frame& f,const char* why,float elapsed,float weight=0,
                    const evidence::Bodies& bodies={},const char* actual=nullptr,float releaseWeight=-1.f,
                    LayerPhases exitLayers=MissingLayers,PlacedPhases placed={}){
    const char* writer=actual?actual:playback.writer==Writer::AI?"P1-AI":playback.writer==Writer::Authored?"authored-pair":"P2-stream";
    evidence::journal.Writer(scriptScope,now,f,false,bodies,writer,why,
        f.released?releaseWeight:playback.writer==Writer::Authored?weight:-1.f,playback.writer==Writer::OwnerStream,exitLayers,placed);
    std::lock_guard guard(historyLock);
    history[written++%history.size()]={now,f.sequence,f.move,playback.writer,why,elapsed,weight};
}
inline std::string Status(){
    const auto phases=evidence::journal.Json();
    std::lock_guard guard(historyLock);
    std::ostringstream out;out<<"{\"frames\":"<<written<<",\"rows\":[";
    const auto first=written>(Id)history.size()?written-history.size():0;
    for(auto i=first;i<written;++i){
        const auto& s=history[i%history.size()];
        if(i!=first)out<<',';
        out<<"{\"tick\":"<<s.at<<",\"action\":"<<s.stage.action<<",\"stage\":"<<s.stage.stage<<",\"frame\":"<<s.sequence
           <<",\"hostId\":\""<<s.stage.target.host<<"\",\"writer\":\""<<(s.writer==Writer::AI?"P1-AI":s.writer==Writer::Authored?"authored-pair":"P2-stream")
           <<"\",\"reason\":\""<<s.reason<<"\",\"elapsed\":"<<s.elapsed<<",\"blend\":"<<s.weight;
        WriteStage(out,s.stage,s.sequence);out<<'}';
    }
    out<<"],\"handbacks\":"<<handbacks.Status()<<",\"phaseEvidence\":"<<phases<<'}';return out.str();
}
inline bool ReturnBodyAlive(const ReturnLocator& slot){
    const bool copy=slot.destination==Destination::PlayerStream;
    const guest_combat::Actor actor{slot.handle,slot.entity};
    if(!combat::Bound(actor,slot.body,copy))return false;
    if(copy){
        tw_player_root_owner::Health life{};
        return tw_player_root_owner::HasLife(slot.body,life);
    }
    std::uintptr_t component{};float health{};
    std::uint8_t down{};
    return guest_combat::ReadHealth(mem::game,actor,slot.body,0,component,health)&&health>0&&
           mem::Read(slot.body+0x9dc,down)&&!(down&1)&&actor.Matches(slot.body);
}
inline void ArmReturn(Id scope,const Stage& stage,Id wire,const guest_combat::Actor& actor,std::uintptr_t body,Destination to){
    ReturnLocator slot{scope,stage.action,stage.stage,actor.id,body,actor.handle,to};
    slot.wire=wire;slot.provenance=stage;
    if(ReturnBodyAlive(slot)&&pd::ReadPlacementBody(body,slot.glide.from)&&ValidPose(slot.glide.from)&&actor.Matches(body))handbacks.Arm(slot);
}
inline void HandCopyBack(const std::shared_ptr<const Lease>& lease,const Frame& edge){
    if(lease&&lease->writer==Writer::Authored)
        ArmReturn(lease->scope,edge.move,edge.sequence,{lease->playerHandle,lease->copyId},lease->copy,Destination::PlayerStream);
}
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
    evidence::journal.Control({active.scope,GetTickCount64(),active.wire,active.stage,Traced(p)[i],i,
        active.controls.before[i],flags,result.applied,restore?"restore":"take",result.outcome});
    return ok;
}
inline void FadeActive(const clips::Script& game,bool cut){
    if(active.playing){
        const unsigned victim=active.stage.victim;
        for(unsigned i=0;i<2;++i){
            const auto& actor=i?active.actors.defender:active.actors.attacker;
            const auto body=mem::Resolve(actor.handle);
            if((i!=victim||cut)&&actor.Matches(body)&&body!=mem::Player(0)&&(!i?body==mem::Player(1):body!=mem::Player(1)))
                game.Fade(active.entities[i],active.stage.clips[i]);
        }
    }
}
inline void ReleaseActive(){
    Unpublish();active.controls.Release(SetControl);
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
inline bool InP1Fight(const Pair& p,const Action& physical,const Action& enemy){
    const auto local=mem::Seat(0);
    const auto names=[&](const Action& action,mem::Handle participant){
        std::array<mem::Handle,2> slots{};
        return action.instance&&mem::Read(action.instance+0x1108,slots)&&
            (vr::SameHandle(slots[0],participant)||vr::SameHandle(slots[1],participant));
    };
    return names(physical,p.defender.handle)||names(enemy,local);
}
inline bool Expected(const clips::Script& game,const Stage& s,const std::array<Id,2>& entities,float elapsed,
                     std::array<ClipRoot,2>& placements,Roots& aligned){
    for(unsigned i=0;i<2;++i){
        const auto sample=[&](float phase,Pose& out){return game.Aligned(entities[i],s.clips[i],{},phase,out);};
        if(!placements[i].World(s.reference,Phase(elapsed,s.seconds[i]),sample,aligned[i]))return false;
    }
    return true;
}
// psync_tick samples the actual layer on each body. An unreadable early layer
// skips that half's placement until the first observation or the lost-layer rule.
inline LayerPhases Evaluated(const clips::Script& game,const Stage& s,float elapsed,Roots& aligned){
    LayerPhases placed=MissingLayers;
    for(unsigned i=0;i<2;++i){
        const float raw=game.CurrentPhase(active.entities[i],s.clips[i]).value_or(-1.f);
        const float phase=active.clocks[i].Placement(raw,elapsed,s.seconds[i]);
        if(phase<0)continue;
        if(active.placements[i].World(s.reference,phase,[&](float t,Pose& out){
            return game.Aligned(active.entities[i],s.clips[i],{},t,out);
        },aligned[i]))placed[i]=phase;
    }
    return placed;
}
inline const char* Start(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,
                         const Frame& f,const Pair& p,const Action& player,const Action& enemy,float elapsed,bool segment){
    const auto& s=f.move;
    const std::array<Id,2> entities{p.attacker.id,p.defender.id};
    if(const auto* why=SourceRefusal(s))return why;
    if(!playback.MayPlay(f,elapsed))return "stage expired";
    Roots local{},aligned{};
    if(!pd::PlayerBound(p,1,link,scope,now)||!pd::ReadPlacementBody(p.attackerBody,local[0])||
       !pd::ReadPlacementBody(p.defenderBody,local[1]))return "participant unavailable";
    for(unsigned i=0;i<2;++i)
        if(!Duration(game.Seconds(entities[i],s.clips[i])))return "clip unavailable";
    std::array<ClipRoot,2> placements{};
    if(!Expected(game,s,entities,elapsed,placements,aligned))return "authored align unavailable";
    const auto ordered=pd::NativeOrder(p,s.victim==0);
    const auto physical=mem::Seat(0);
    for(const auto& action:{player,enemy}){
        if(action.instance&&pd::NativeStageRoles(action,p,physical)!=pd::Occupancy::Ready)return "performers differ";
    }
    const bool attached=pd::PairRoles(player,ordered)&&pd::PairRoles(enemy,ordered);
    if(attached){
        const auto observed=pd::ObservePerformers(p,player,1,&enemy);
        if(!observed||observed->player.clip!=s.clips[0]||observed->infected.clip!=s.clips[1]||
           observed->player.move!=s.move||observed->infected.move!=s.enemyMove)return "performers differ";
        // A pre-existing pair's native locator cannot own either body. A
        // divergent heading requires retiring that exact attachment before START.
        const bool divergent=Degrees(Yaw(local[0])-Yaw(aligned[0]))>15||Degrees(Yaw(local[1])-Yaw(aligned[1]))>15;
        if(divergent&&(!pd::PlayerBound(p,1,link,scope,GetTickCount64())||!vr::AbortExact(p.attacker,p.attackerBody,player)))
            return "divergent attachment could not be detached";
    }
    if(!pd::PlayerBound(p,1,link,scope,GetTickCount64()))return "participant changed";
    const auto entrance=Begin(local,aligned,s.victim,segment);
    std::array<BodyFlags,2> flags{};
    if(active.playing&&active.actors==p){
        flags=active.controls.before;
        if(!combat::Read(p.attacker,p.attackerBody,true,flags[0]))return "performer combat state unavailable";
        FadeActive(game,true);
    }else{
        if(active.playing)Drop(game,true);
        if(!combat::Read(p.attacker,p.attackerBody,true,flags[0])||!combat::Read(p.defender,p.defenderBody,false,flags[1]))
            return "performer combat state unavailable";
    }
    active={p,s,entities,now,elapsed,false,placements,{},scope,f.sequence};
    PublishLease({scope,s.action,p.defender.id,p.attackerBody,p.defenderBody,p.attacker.handle,p.defender.handle,local[1],Writer::Authored,s.move,s.enemyMove,s.clips,s.victim,p.attacker.id,s,f.sequence});
    if(!active.controls.Take(s.victim,flags,SetControl)){
        Drop(game,true);return "performer combat takeover refused";
    }
    unsigned started{};
    for(unsigned k:{1-s.victim,s.victim}){
        if(!Enemy(p.defenderBody)||!Copy(p.attackerBody)||
           !game.Play(entities[k],s.clips[k],s.reference,(std::min)(.95f,Phase(elapsed,s.seconds[k])),entrance.seconds)){
            if(started&&p.attacker.Matches(p.attackerBody)&&p.defender.Matches(p.defenderBody))
                game.Fade(entities[1-s.victim],s.clips[1-s.victim]);
            Drop(game,true);return "clip refused";
        }
        ++started;
    }
    handbacks.Cancel(p.attackerBody);handbacks.Cancel(p.defenderBody);
    active.playing=true;playback.entrance=entrance;playback.writer=Writer::Authored;
    return nullptr;
}
inline void Observe(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,const Received& row){
    const auto& f=row.frame;const auto& s=f.move;
    const auto prior=drawing.load();
    const float elapsed=active.playing&&active.stage.stage==s.stage?
        active.elapsedAtStart+float(now-active.began)/1000.f:Clock(row,now);
    const bool newStage=playback.Starts(f),segment=playback.action==s.action&&playback.target==s.target;
    const auto v=enemies::book.TrialView(s.target.spawner,s.target.occurrence);
    if(!f.released&&!v.key){
        HandCopyBack(prior,f);
        Drop(game,true);playback.StageSeen(f);playback.Refuse();
        Journal(now,f,"occurrence unavailable",elapsed,0,{},"no verified writer");return;
    }
    if(f.released||v.key.id!=s.target.host||v.peerId!=s.target.guest||v.killed||v.peerKilled||v.friendly){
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
                if(physical&&enemy&&InP1Fight(pair,*physical,*enemy))localConflict.store(s.action);
                const bool sameStage=prior->stage.stage==s.stage&&prior->wire<f.sequence;
                const bool living=f.released&&physical&&enemy&&localConflict.load()!=s.action&&
                    v.key.id==s.target.host&&v.peerId==s.target.guest&&v.key.spawner==s.target.spawner&&
                    v.key.occurrence==s.target.occurrence&&
                    pd::PlayerBound(pair,1,link,scope,now)&&!v.killed&&!v.peerKilled&&!v.friendly;
                if(f.released&&sameStage&&mem::Player(1)==prior->copy&&EnemyValid(*prior)){
                    layers=ExitLayers(game,pair,s,[&](unsigned,const auto&,auto){return EnemyValid(*prior)&&mem::Seat(1)==prior->playerHandle;});
                    if(active.playing&&active.stage.stage==s.stage)placed=active.lastPlaced;
                }
                // psync_pup_release samples the displayed hand-back origin after the living attacker's fade starts.
                FadeActive(game,false);
                if(living&&FinalStreamSample(*prior,scope,f)&&FreshRunner(row,now)&&Enemy(prior->infected)){
                    Pose shown{};
                    const auto& finalRoot=handbacks.Present(Destination::RunnerStream,prior->infected,f.infected,shown)?shown:f.infected;
                    auto released=*prior;released.root=finalRoot;released.wire=f.sequence;
                    released.stage=s;released.writer=Writer::OwnerStream;
                    PublishLease(released);
                    if(Enemy(prior->infected)&&game.Place(prior->enemyId,finalRoot))finalWriter="final P2 runner stream";
                }
                if(f.released&&sameStage&&prior->writer==Writer::Authored&&active.playing&&localConflict.load()!=s.action){
                    // psync_pup_release takes the displayed body. Re-solving from END's sent_ms
                    // would rewind either layer, or force an incomplete entrance to full weight.
                    finalWriter="authored-pair displayed release";
                    releaseWeight=active.lastWeight;
                }
                if(localConflict.load()!=s.action)HandCopyBack(prior,f);
                if(living)ArmReturn(scope,s,f.sequence,pair.defender,prior->infected,Destination::RunnerAI);
                else handbacks.Cancel(prior->infected);
            }else FadeActive(game,false);
            if(active.stage.action==s.action&&active.stage.stage==s.stage)active.wire=f.sequence;
            ReleaseActive();playback.StageSeen(f);playback.Release();
            Journal(now,f,f.released?"signed release":"terminal or changed identity",elapsed,0,
                Traced(prior.get(),scope,s),finalWriter,releaseWeight,layers,placed);
        }
        current.reset();return;
    }
    if(newStage){
        if(!segment&&prior){
            Frame last{};last.move=prior->stage;last.sequence=prior->wire;
            HandCopyBack(prior,last);
            if(prior->infected!=0&&prior->enemyId!=s.target.host){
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
    if((physical&&ea&&InP1Fight(p,*physical,*ea))||localConflict.load()==s.action){
        handbacks.Cancel(binding.actor);HandCopyBack(prior,f);
        Drop(game,true);playback.Conflict();Journal(now,f,"physical P1 fight",elapsed,0,Traced(p));return;
    }
    if(playback.deniedAction==s.action){Journal(now,f,"physical P1 handoff",elapsed,0,Traced(p));return;}
    const char* reason="paired clips";
    const bool retry=playback.retryLocal&&f.sequence>playback.attemptedWire&&FreshRunner(row,now);
    if(newStage||retry){
        playback.attemptedWire=f.sequence;
        reason=physical&&ea&&ca?Start(game,link,scope,now,f,p,*ca,*ea,elapsed,playback.segmentEntrance):"participant unavailable";
        playback.retryLocal=reason&&s.solved&&(std::string_view(reason)=="performers differ"||
            std::string_view(reason)=="participant unavailable"||std::string_view(reason)=="clip unavailable"||
            std::string_view(reason)=="authored align unavailable");
        if(reason){Drop(game,true);playback.Refuse();}else reason=retry?"second performer ready":"paired clips";
    }
    if(playback.writer==Writer::Authored){
        active.wire=f.sequence;
        Roots aligned{};
        const bool ready=playback.PlayingTail(f,elapsed)&&active.actors.attacker==copy&&active.actors.defender==enemy&&physical&&ea&&ca&&
            pd::PlayerBound(p,1,link,scope,now)&&combat::MaintainRunner(enemy,binding.actor,s.victim,[&](BodyFlags want,const combat::Result& result){
                evidence::journal.Control({scope,now,f.sequence,s,Traced(p)[1],1,active.controls.before[1],want,result.applied,"maintain",result.outcome});
            });
        if(ready){
            const float t=float(now-active.began)/1000.f;
            const auto sampled=Evaluated(game,s,elapsed,aligned);
            const auto taken=Enemy(binding.actor);
            if(taken&&Copy(copyBody)){
                const auto runner=sampled[1]>=0?playback.entrance.Draw(1,aligned[1],t):taken->root;
                PublishLease({scope,s.action,enemy.id,copyBody,binding.actor,copy.handle,enemy.handle,runner,Writer::Authored,s.move,s.enemyMove,s.clips,s.victim,copy.id,s,f.sequence});
                if((sampled[0]<0||(Copy(copyBody)&&game.Place(copy.id,playback.entrance.Draw(0,aligned[0],t))))&&
                   (sampled[1]<0||(Enemy(binding.actor)&&game.Place(enemy.id,runner)))){
                    for(unsigned i=0;i<2;++i)if(sampled[i]>=0){active.lastPlaced.phase[i]=sampled[i];active.lastPlaced.tick[i]=now;}
                    const bool both=sampled[0]>=0&&sampled[1]>=0;
                    active.lastWeight=both?playback.entrance.Weight(t):-1.f;
                    Journal(now,f,both?reason:"awaiting evaluated layer",elapsed,active.lastWeight,Traced(p));return;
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
        if(!FreshRunner(row,now)){
            Journal(now,f,"awaiting fresh runner sample",elapsed,0,Traced(p),"no new runner write");return;
        }
        if(EntersRunnerStream(prior.get(),scope,s.action,enemy.handle)){
            ArmReturn(scope,s,f.sequence,enemy,binding.actor,Destination::RunnerStream);
            if(prior&&prior->writer==Writer::Authored)ArmReturn(scope,s,f.sequence,copy,copyBody,Destination::PlayerStream);
        }
        Pose blended{};
        const auto& shown=handbacks.Present(Destination::RunnerStream,binding.actor,*runner,blended)?blended:*runner;
        PublishLease({scope,s.action,enemy.id,copyBody,binding.actor,copy.handle,enemy.handle,shown,Writer::OwnerStream,s.move,s.enemyMove,s.clips,s.victim,copy.id,s,f.sequence});
        const bool placed=Enemy(binding.actor)&&game.Place(enemy.id,shown);
        Journal(now,f,placed?(newStage?reason:"streamed runner locator"):"runner locator unavailable",elapsed,0,Traced(p),
                placed?nullptr:"runner write failed");
    }
}
inline void Script(void* context,Id now,bool held){
    const clips::Script game{mem::game,context};
    const auto scope=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();
    if(scriptScope!=scope){
        evidence::journal.Close();
        Drop(game,true);handbacks.Cancel();playback={};current.reset();source={};localConflict=0;scriptScope=scope;
    }
    if(held||!context||!r15_context::OwnsIdleFrame())return;
    if(native_join::practiceProfile||!melee::SameRoute(link,scope,now)||!melee::playerDodges.SupportsBystander(scope)){
        if(active.playing||current||source.last.sequence){Drop(game,true);current.reset();source={};}
        handbacks.Cancel();
        return;
    }
    if(!link.host){Owner(game,link,scope,now);return;}
    bool serviced=false;
    while(auto next=channel.Pop(scope)){current=*next;Observe(game,link,scope,now,*next);serviced=true;}
    if(!serviced&&current){const auto row=*current;Observe(game,link,scope,now,row);}
}
}
