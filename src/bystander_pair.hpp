#pragma once
#include "roots.hpp"
#include "melee_start.hpp"
#include "clicker_performer_pose.hpp"
#include "pair_alignment.hpp"
#include "player_pose_math.hpp"
#include "native_melee_action.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

namespace standalone::bystander {
using Id=std::uint64_t;
using r97_roots::Pose;
struct FinalRoleDraws {
    std::array<std::optional<Id>,2> frame{};
    bool Passed(unsigned role,Id now)const{return frame[role]&&now>*frame[role];}
    void Observe(unsigned role,Id now,float phase){
        if(phase>=1.f&&!frame[role])frame[role]=now;
    }
};
using Roots=std::array<Pose,2>; // Player, infected. Native attacker order is carried separately.
struct Target {
    Id spawner{},host{},guest{};
    std::uint16_t occurrence{};
    bool operator==(const Target&)const=default;
    explicit operator bool()const{return spawner&&host&&guest;}
};
// The allocation token changes on either native allocation, generation or lineage
// change. Process addresses stay local. The two melee channels have distinct serials.
struct MoveTicket {
    Id allocation{},playerWire{},infectedWire{};
    std::array<std::uint32_t,2> generation{};
    float observedVictimPhase{-1.f},referencePhase{-1.f};
    bool operator==(const MoveTicket&) const=default;
};
enum class TrackState { Unknown, Empty, Unreadable, Authored };
enum class RoleProof { Unknown, OneRole, Waiting, SeparateControllers, RegisteredRows };
struct RoleEvidence {
    std::array<TrackState,2> tracks{}; // Physical player, infected in the player's current definition.
    RoleProof proof{};
    bool operator==(const RoleEvidence&)const=default;
};
inline const char* TrackName(TrackState track){
    switch(track){
    case TrackState::Empty:return "empty";
    case TrackState::Unreadable:return "unreadable";
    case TrackState::Authored:return "authored";
    default:return "unknown";
    }
}
inline const char* ProofName(RoleProof proof){
    switch(proof){
    case RoleProof::OneRole:return "one authored role";
    case RoleProof::Waiting:return "waiting for second performer";
    case RoleProof::SeparateControllers:return "ordered controllers";
    case RoleProof::RegisteredRows:return "ordered registered rows";
    default:return "unknown";
    }
}
struct Stage {
    Target target{};
    Id action{},stage{},move{},enemyMove{};
    std::array<Id,2> clips{};
    std::array<float,2> seconds{};
    unsigned victim{}; // index in Roots
    Pose reference{};
    bool solved{};
    MoveTicket ticket{};
    RoleEvidence roles{}; // Owner-side evidence, joined to the observer by the existing signed wire.
    int playerAttacksMode{-1}; // Observer-local option, excluded from the wire.
};
inline bool SameTerminal(const Stage& a,const Stage& b){
    return a.target==b.target&&a.action==b.action&&a.stage==b.stage&&a.ticket.allocation==b.ticket.allocation&&
        a.ticket.generation==b.ticket.generation&&a.clips==b.clips&&a.reference==b.reference;
}
inline bool ContinuedFinisher(const Stage& prior,const Stage& next){
    return prior.action&&prior.action==next.action&&prior.target==next.target&&prior.victim==1&&next.victim==1&&
        prior.solved&&next.solved&&prior.stage&&next.stage>prior.stage&&prior.move==next.move&&prior.enemyMove==next.enemyMove&&
        prior.clips==next.clips&&prior.ticket.generation[0]&&prior.ticket.generation[1]&&
        prior.ticket.generation==next.ticket.generation&&prior.ticket.allocation&&next.ticket.allocation>=prior.ticket.allocation;
}
struct TerminalStartWait {
    Id scope{},wire{};
    bool Matches(Id currentScope,Id bystanderWire,const Stage& s,bool ended,Id playedWire,Id move,const Target& target,bool measuredEntry=false)const{
        return scope&&scope==currentScope&&wire==bystanderWire&&!ended&&s.solved&&s.victim==1&&
            playedWire&&(s.ticket.playerWire?s.ticket.playerWire==playedWire:measuredEntry)&&s.move==move&&s.target==target;
    }
};
struct MeasuredTerminal {
    Roots world{};
    std::array<float,2> phase{};
    Id wire{},render{};
};
struct Frame {
    Stage move{};
    Id sequence{};
    float elapsed{};
    Pose infected{};                 // P2's ordinary runner stream for this action.
    bool released{},measurementOnly{};
    std::optional<Pose> grabbedPlayer; // Same owner draw as infected, ordered by performer.
    clicker_pose::Sample playerLayer{}; // Evaluated on the physical player's rig for this clip.
    std::optional<MeasuredTerminal> terminalRoles{};
    std::optional<std::array<float,2>> referencePhases; // Evaluated owner phases on the negotiated reference stream.
    const char* anchorEvidence{}; // Local capture decision, excluded from the wire.
};
// The stock save has a helper/infected sync action and a separate victim action.
// Keep the three evaluated layers in performer order, including during the helper's intro.
enum RescueRole : unsigned { Helper, Grabbed, Grappler, RescueRoleCount };
struct RescueDraw {
    Id clip{};
    float phase{-1.f};
    Pose world{};
    bool operator==(const RescueDraw&) const=default;
};
using RescueDraws=std::array<RescueDraw,RescueRoleCount>;
inline bool StandingVictimPair(const Stage& s){
    return r97_melee::StandingVictimRoles(s.move,s.enemyMove,s.victim);
}
inline bool StandingEscapePair(const Stage& s){
    return StandingVictimPair(s)&&(s.move==r97_melee::EllieStandingEscape||s.move==r97_melee::AbbyStandingEscape);
}
inline bool ValidPose(const Pose& p){
    return p.position[3]==1.f&&std::all_of(p.position.begin(),p.position.begin()+3,
        [](float x){return std::isfinite(x)&&std::abs(x)<100000.f;})&&player_math::Unit(p.rotation);
}
inline bool ValidTerminalMeasurement(const Frame& f){
    if(!f.terminalRoles||!f.terminalRoles->wire||f.terminalRoles->wire>f.sequence||!f.terminalRoles->render||!f.move.solved||(f.move.victim!=1&&!StandingEscapePair(f.move))||!f.move.clips[0]||!f.move.clips[1]||
       !f.move.ticket.allocation||!f.move.ticket.generation[0]||!f.move.ticket.generation[1])return false;
    if(StandingEscapePair(f.move)&&f.terminalRoles->wire<f.move.stage)return false;
    for(unsigned i=0;i<2;++i)
        if(!ValidPose(f.terminalRoles->world[i])||!(f.terminalRoles->phase[i]>=0.f&&f.terminalRoles->phase[i]<=1.f))return false;
    return true;
}
inline bool MeasuredTerminalEntry(const Frame& f){
    return !f.released&&!f.move.ticket.playerWire&&f.move.victim==1&&f.move.stage&&f.move.stage<=f.sequence&&ValidTerminalMeasurement(f)&&
           f.terminalRoles->wire==f.sequence;
}
inline bool RetainFinisherEndpoint(Frame& end,const Frame& previous,Id age){
    if(!end.released||end.move.victim!=1||end.terminalRoles||age>150)return false;
    if(previous.released||previous.move.victim!=1||!ValidTerminalMeasurement(previous)||
       previous.terminalRoles->wire!=previous.sequence||previous.sequence>=end.sequence||
       !SameTerminal(end.move,previous.move))return false;
    end.terminalRoles=previous.terminalRoles;
    return true;
}
inline bool RetainEscapeRelease(Frame& end,const Frame& previous,bool sameBodies,Id age){
    if(!sameBodies||age>150||!end.released||end.terminalRoles||!StandingEscapePair(end.move)||
       previous.released||previous.sequence>=end.sequence||!SameTerminal(end.move,previous.move)||
       !ValidTerminalMeasurement(previous)||previous.terminalRoles->wire!=previous.sequence)return false;
    end.terminalRoles=previous.terminalRoles;return true;
}
inline std::optional<Pose> EscapeEndpoint(const Frame& end,unsigned role,bool fresh,Id acquiredWire){
    if(role>1||!fresh||!acquiredWire||!end.released||!StandingEscapePair(end.move)||
       !ValidTerminalMeasurement(end)||end.terminalRoles->wire<acquiredWire)return {};
    return end.terminalRoles->world[role];
}
inline bool Duration(float seconds){return seconds>.2f&&seconds<30.f;}
inline bool GrabPairSample(const Frame& f){
    Pose offset{};
    return f.grabbedPlayer&&ValidPose(*f.grabbedPlayer)&&ValidPose(f.infected)&&
        pair_alignment::Relative(*f.grabbedPlayer,f.infected,offset)&&pair_alignment::Valid(offset)&&
        f.move.victim==0&&f.move.solved&&f.move.clips[0]&&f.move.clips[1]&&
        f.move.ticket.allocation&&f.move.ticket.generation[0]&&f.move.ticket.generation[1]&&!f.released;
}
inline bool EarlierStandingRelease(const Frame& playing,const Frame& end){
    return !playing.released&&end.released&&StandingVictimPair(playing.move)&&StandingVictimPair(end.move)&&
        playing.move.action&&playing.move.action==end.move.action&&playing.move.target==end.move.target&&
        end.move.stage&&end.move.stage<playing.move.stage;
}
inline bool StandingReleaseMatches(const Stage& held,const Frame& end,Id lastWire,bool fresh){
    return fresh&&end.released&&lastWire&&lastWire<end.sequence&&StandingVictimPair(held)&&
        StandingVictimPair(end.move)&&SameTerminal(held,end.move)&&held.move==end.move.move&&
        held.ticket.allocation&&held.ticket.generation[0]&&held.ticket.generation[1];
}
// A registered standing grab uses the same two owner roots on a stalker and a clicker.
inline bool UsesOwnerGrabRoots(const Stage& s,bool clicker,bool stalker){
    return s.victim==0&&(clicker||(stalker&&StandingVictimPair(s)));
}
inline bool MeasuredGrabEntrance(const Frame& frame,bool fresh,bool ownerRoots,Roots& placement){
    if(!fresh||!ownerRoots||!GrabPairSample(frame))return false;
    placement={*frame.grabbedPlayer,frame.infected};
    return true;
}
// A clicker grab can publish new lineage tickets while the same two native
// performers are partway through the same animation. Preserve acquired layers
// only while both are still evaluating and the owner's stage advances.
inline bool ContinuingGrabLayers(const Stage& old,const Stage& next,const std::array<float,2>& local){
    const auto phase=old.ticket.observedVictimPhase;
    const float ownerElapsed=next.ticket.observedVictimPhase*next.seconds[0];
    for(unsigned i=0;i<local.size();++i){
        if(!Duration(next.seconds[i])||!(local[i]>=0.f&&local[i]<1.f))return false;
        const float expected=(std::min)(ownerElapsed,next.seconds[i]);
        if(std::abs(local[i]*next.seconds[i]-expected)>.150f)return false;
    }
    return next.action==old.action&&next.target==old.target&&next.stage>old.stage&&
        old.victim==0&&next.victim==0&&old.solved&&next.solved&&old.reference==next.reference&&
        old.ticket.generation==next.ticket.generation&&old.clips==next.clips&&old.seconds==next.seconds&&
        old.move==next.move&&old.enemyMove==next.enemyMove&&phase>=0.f&&
        next.ticket.observedVictimPhase>=phase&&next.ticket.observedVictimPhase<=1.f;
}
inline const char* SourceRefusal(const Stage& s){
    if(!s.clips[0]||!s.clips[1])return "owner clip missing";
    if(!Duration(s.seconds[0])||!Duration(s.seconds[1]))return "owner timing missing";
    return s.solved?nullptr:"owner reference not solved";
}
// The native navigation result supplies XYZ and a quaternion. Its fourth
// position lane is scratch. paired.c canonicalizes this lane before ps_loc_ok.
inline Pose OrdinaryLocator(Pose raw){
    raw.position[3]=1.f;
    return raw;
}
inline float Yaw(const Pose& p){
    const auto f=player_math::Rotate(p.rotation,{0,0,1,0});
    return std::atan2(f[0],f[2]);
}
inline float Degrees(float radians){return std::abs(std::remainder(radians,2.f*std::numbers::pi_v<float>))*180.f/std::numbers::pi_v<float>;}
inline Pose Compose(const Pose& a,const Pose& b){
    Pose out{player_math::Rotate(a.rotation,b.position),player_math::Multiply(a.rotation,b.rotation)};
    for(unsigned i=0;i<3;++i)out.position[i]+=a.position[i];
    return out;
}
// paired.c psync_solve_ap: world victim locator composed with the inverse
// of the sampled clip offset on an identity ap. Both headings are upright.
inline Pose Solve(const Pose& victim,const Pose& offset){
    const float half=(Yaw(victim)-Yaw(offset))*.5f;
    Pose ap{victim.position,{0,std::sin(half),0,std::cos(half)}};
    const auto delta=player_math::Rotate(ap.rotation,offset.position);
    for(unsigned i=0;i<3;++i)ap.position[i]-=delta[i];
    return ap;
}
inline float Phase(float elapsed,float duration){
    return std::clamp(elapsed/duration,0.f,1.f);
}
using LayerPhases=std::array<float,2>;
inline constexpr LayerPhases MissingLayers{-1.f,-1.f};
struct PlacedPhases {
    LayerPhases phase{MissingLayers};
    std::array<Id,2> tick{};
    std::array<std::optional<Pose>,2> locator{};
    std::array<Id,2> clip{},phaseTick{};
    std::array<std::optional<Pose>,2> expected{};
    Id sampledFrame{};std::array<Id,2> sourceWire{},sourceRender{};
    void Observe(unsigned i,Id now,Id currentClip,float layer,const Pose& shown){
        if(i>=2||!ValidPose(shown))return;
        if(currentClip!=clip[i]){phase[i]=-1.f;phaseTick[i]=0;clip[i]=currentClip;}
        if(currentClip&&layer>=0.f&&layer<=1.f){phase[i]=layer;phaseTick[i]=now;}
        locator[i]=shown;tick[i]=now;
    }
};
inline bool CaptureGrabRoots(Frame& f,const PlacedPhases& shown,unsigned roles){
    if(roles!=3||!shown.sampledFrame||!shown.locator[0]||!shown.locator[1])return false;
    const auto streamRoot=f.infected;
    f.grabbedPlayer=shown.locator[0];
    f.infected=*shown.locator[1];
    if(GrabPairSample(f))return true;
    f.infected=streamRoot;f.grabbedPlayer.reset();
    return false;
}
inline bool UseDisplayedTerminal(Frame& f,const PlacedPhases& shown,const LayerPhases& phases,unsigned measured,bool registered){
    f.terminalRoles.reset();
    if(!registered||measured!=3||!shown.sampledFrame||shown.clip!=f.move.clips||!shown.locator[0]||!shown.locator[1])return false;
    f.terminalRoles=MeasuredTerminal{{*shown.locator[0],*shown.locator[1]},phases,f.sequence,shown.sampledFrame};
    if(ValidTerminalMeasurement(f))return true;
    f.terminalRoles.reset();return false;
}
// paired.c psync_tick: the sampled layer owns placement. The move clock
// substitutes only for a finished or lost layer. A legitimate zero is an entrance.
struct LayerClock {
    float peak{};
    float Placement(float raw,float elapsed,float duration){
        if(!Duration(duration))return -1.f;
        peak=(std::max)(peak,raw);
        const float clock=Phase(elapsed,duration);
        if(raw<.5f&&(elapsed>=duration-.030f||peak>.6f))return clock;
        if(elapsed>.150f&&raw<.0005f&&raw<clock-.04f)return clock;
        return raw;
    }
};
// Clip/segment names can change inside either controller's allocation. A reused
// allocation or a new lineage step starts another move, even with the same clip.
struct MoveReference {
    using Action=victim_roots::Action;
    std::array<Action,2> actors{};
    std::optional<Pose> world;
    static bool SameMove(const Action& a,const Action& b){
        return a.instance==b.instance&&a.generation==b.generation&&a.lineage==b.lineage;
    }
    bool Select(const Action& player,const Action& infected,bool keepGrabReference=false){
        const bool retained=keepGrabReference&&!r97_melee::StandingVictimRoles(player.name,infected.name,0);
        const bool changed=!retained&&(!SameMove(actors[0],player)||!SameMove(actors[1],infected));
        if(changed)world.reset();
        actors={player,infected};
        return changed;
    }
    template<class Align> bool Sample(const Pose& victim,Align align){
        if(!world){
            Pose offset{};
            if(!align(offset))return false;
            const auto ref=Solve(victim,offset);
            if(!ValidPose(ref))return false;
            world=ref;
        }
        return true;
    }
    // melee_pullout.c pul_solve_ap_at and ctxdown.c cd_offset_at use the
    // victim's elapsed clip seconds for the phase-zero threshold.
    template<class Align> bool SampleAt(const Pose& victim,float phase,float seconds,float& solvedPhase,Align align){
        if(world)return true;
        if(!Duration(seconds)||!(phase>=0.f&&phase<=1.f))return false;
        const float at=phase*seconds>.0005f?phase:0.f;
        if(!Sample(victim,[&](Pose& out){return align(at,out);}))return false;
        solvedPhase=at;return true;
    }
};

// paired.c psync_hb_arm / psync_locator_handback. The offset is measured
// against the first ordinary write, then decays on top of its moving target.
// A clicker's first navigation locator can still point inside the grab.
// Track how much of that discrepancy remains on the released body only.
struct ClickerEscapeOffset {float remainingPosition{1.f},remainingFacing{1.f};};
struct Handback {
    Pose from{};
    std::array<float,3> offset{};
    player_math::Quaternion rotation{};
    double first{};
    float metres{},degrees{},seconds{};
    bool sampled{};
    bool Draw(const Pose& target,double now,Pose& out,bool preserveLargeOffset=false,ClickerEscapeOffset* escape=nullptr){
        out=target;
        if(!ValidPose(target)||!ValidPose(from))return false;
        if(!sampled){
            for(unsigned i=0;i<3;++i)offset[i]=from.position[i]-target.position[i];
            metres=std::hypot(offset[0],offset[1],offset[2]);
            const auto& q=target.rotation;
            const player_math::Quaternion identity{0,0,0,1};
            rotation=player_math::BlendRotation(identity,player_math::Multiply(from.rotation,{-q[0],-q[1],-q[2],q[3]}),1.f);
            degrees=2.f*std::acos((std::min)(1.f,std::abs(rotation[3])))*180.f/std::numbers::pi_v<float>;
            first=now;sampled=true;
            seconds=(std::min)(.9f,.4f+.35f*metres);
            if((metres>4.f&&!preserveLargeOffset)||(metres<.01f&&degrees<.5f))return false;
        }
        const float u=float(now>first?now-first:0)/(1000.f*seconds);
        if(u>=1.f)return false;
        const float weight=1.f-u*u*(3.f-2.f*u);
        if(escape){
            if(metres>.001f){
                float projection{};
                for(unsigned i=0;i<3;++i)projection+=(from.position[i]-target.position[i])*offset[i];
                escape->remainingPosition=(std::min)(escape->remainingPosition,std::clamp(projection/(metres*metres),0.f,1.f));
            }
            for(unsigned i=0;i<3;++i)out.position[i]+=offset[i]*weight*escape->remainingPosition;
            const auto relative=player_math::Multiply(from.rotation,{-target.rotation[0],-target.rotation[1],-target.rotation[2],target.rotation[3]});
            const auto unit=player_math::BlendRotation({0,0,0,1},relative,1.f);
            const float angle=2.f*std::acos((std::min)(1.f,std::abs(unit[3])))*180.f/std::numbers::pi_v<float>;
            escape->remainingFacing=degrees>.5f?(std::min)(escape->remainingFacing,angle/degrees):0.f;
            out.rotation=player_math::BlendRotation(target.rotation,from.rotation,weight*escape->remainingFacing);
            return true;
        }
        for(unsigned i=0;i<3;++i)out.position[i]+=offset[i]*weight;
        const auto q=player_math::BlendRotation({0,0,0,1},rotation,weight);
        out.rotation=player_math::BlendRotation(target.rotation,player_math::Multiply(q,target.rotation),1.f);
        return true;
    }
};
// paired.c psync_place. The engine's channel query includes the clip's root
// motion twice. Recover its upright rigid square root, following the same
// continuous half-yaw branch when first joining a clip in progress.
struct ClipRoot {
    Pose zero{};
    float previousYaw{};
    bool initialized{};
    template<class Sample> bool World(const Pose& reference,float phase,Sample sample,Pose& out){
        if(!initialized&&!sample(0.f,zero))return false;
        const auto& q=zero.rotation;
        const std::array<float,4> inverse{-q[0],-q[1],-q[2],q[3]};
        const int steps=initialized?1:1+static_cast<int>(phase/.02f);
        float previous=initialized?previousYaw:0.f;
        Pose half{};
        for(int step=1;step<=steps;++step){
            Pose twice{};
            if(!sample(phase*static_cast<float>(step)/static_cast<float>(steps),twice))return false;
            Pose relative{};
            for(unsigned j=0;j<3;++j)relative.position[j]=twice.position[j]-zero.position[j];
            relative.position=player_math::Rotate(inverse,relative.position);
            relative.rotation=player_math::Multiply(inverse,twice.rotation);
            const float a=Yaw(relative)*.5f,b=a+std::numbers::pi_v<float>;
            const float yaw=Degrees(a-previous)<=Degrees(b-previous)?a:b;
            previous=yaw;
            const float diagonal=1.f+std::cos(yaw),sinYaw=std::sin(yaw);
            const float determinant=diagonal*diagonal+sinYaw*sinYaw;
            if(determinant<1.e-4f)return false;
            const auto& p=relative.position;
            half.position={(diagonal*p[0]-sinYaw*p[2])/determinant,p[1]*.5f,
                           (sinYaw*p[0]+diagonal*p[2])/determinant,1};
            half.rotation={0,std::sin(yaw*.5f),0,std::cos(yaw*.5f)};
        }
        out=Compose(reference,Compose(zero,half));
        if(!ValidPose(out))return false;
        previousYaw=previous;initialized=true;return true;
    }
};
template<class Script> inline bool Expected(const Script& game,const Stage& s,const std::array<Id,2>& entities,float elapsed,
                     std::array<ClipRoot,2>& placements,Roots& aligned){
    for(unsigned i=0;i<2;++i){
        const auto sample=[&](float phase,Pose& out){return game.Aligned(entities[i],s.clips[i],{},phase,out);};
        if(!placements[i].World(s.reference,Phase(elapsed,s.seconds[i]),sample,aligned[i]))return false;
    }
    return true;
}
// The native victim is already placed. Invert the same single-body transform
// that Expected() uses forward. A late first observation must walk the
// half-yaw branch from zero before its reference can be committed.
template<class Query> bool SamplePlacedReference(MoveReference& reference,const Pose& victim,float phase,
                                                float seconds,float& solvedPhase,Query query){
    if(reference.world)return true;
    if(!Duration(seconds)||!(phase>=0.f&&phase<=1.f)||!ValidPose(victim))return false;
    ClipRoot placement{};
    if(!reference.Sample(victim,[&](Pose& offset){return placement.World({},phase,query,offset);}))return false;
    solvedPhase=phase;
    return true;
}
// Each acquired layer advances from its own measured world pose. Between packets
// only that layer's subsequent motion is composed onto the last measurement.
struct RoleCalibration {
    Pose owner{},model{};
    Id wire{};
    bool At(const Pose& current,Pose& expected)const{
        Pose motion{};
        return wire&&pair_alignment::Relative(model,current,motion)&&pair_alignment::Compose(owner,motion,expected)&&ValidPose(expected);
    }
};
struct GrabPlacement {
    struct Performer {
        Id wire{};
        Pose owner{};
        std::optional<Pose> clipAt;
    };
    std::array<Performer,2> performers{};
    std::optional<Pose> Draw(unsigned role,const Frame& frame,bool fresh,bool evaluated,
                             const Pose& aligned,const Pose& ordinary){
        auto& anchor=performers[role];
        const bool measured=fresh&&GrabPairSample(frame);
        if(measured&&frame.sequence>anchor.wire){
            anchor={frame.sequence,role?frame.infected:*frame.grabbedPlayer,{}};
            if(evaluated)anchor.clipAt=aligned;
            return anchor.owner;
        }
        if(evaluated){
            if(anchor.wire){
                if(!anchor.clipAt)anchor.clipAt=aligned;
                Pose delta{},world{};
                if(pair_alignment::Relative(*anchor.clipAt,aligned,delta)&&pair_alignment::Compose(anchor.owner,delta,world))
                    return world;
            }
            return ordinary;
        }
        if(measured&&frame.sequence==anchor.wire)return anchor.owner;
        return {};
    }
};
struct Entrance {
    Roots start{};
    float seconds{};
    bool easeOut{};
    float Weight(float time)const{
        const float t=std::clamp(time/seconds,0.f,1.f);
        return easeOut?1.f-(1.f-t)*(1.f-t):t*t*(3.f-2.f*t);
    }
    Pose Draw(unsigned i,const Pose& target,float time)const{
        const float w=Weight(time);
        if(w==0)return start[i];
        if(w==1)return target;
        auto out=target;
        for(unsigned j=0;j<3;++j)out.position[j]=start[i].position[j]+(target.position[j]-start[i].position[j])*w;
        out.rotation=player_math::BlendRotation(start[i].rotation,target.rotation,w);
        return out;
    }
};
inline bool WithinGrabEntrance(const Roots& displayed,const Roots& solved){
    for(unsigned i=0;i<2;++i){
        const auto& a=displayed[i];const auto& b=solved[i];
        if(!ValidPose(a)||!ValidPose(b)||Degrees(Yaw(a)-Yaw(b))>15.f||
           std::hypot(a.position[0]-b.position[0],a.position[1]-b.position[1],a.position[2]-b.position[2])>.30f)return false;
    }
    return true;
}
// Both displayed bodies must be within reach of the same signed owner sample.
inline constexpr char StalkerCorrectionDistance[]="stalker grab owner correction exceeds 0.40 m";
inline constexpr char StalkerCorrectionHeading[]="stalker grab owner correction exceeds 120 degrees";
inline const char* StalkerCorrection(const Roots& shown,const Roots& owner){
    for(unsigned i=0;i<2;++i){
        const auto& a=shown[i];const auto& b=owner[i];
        if(!ValidPose(a)||!ValidPose(b)||
           std::hypot(a.position[0]-b.position[0],a.position[1]-b.position[1],a.position[2]-b.position[2])>.40f)
            return StalkerCorrectionDistance;
        if(Degrees(Yaw(a)-Yaw(b))>120.f)return StalkerCorrectionHeading;
    }
    return nullptr;
}
// A standing pair's clip reference orders its two animations. Its owner's
// sampled world roots also cover the approach while the two clips blend in.
inline const char* GrabEntrance(const Frame& f,bool fresh,bool ownerRoots,bool authored,
                                const Roots& shown,Roots& local,Roots& aligned){
    const bool standing=StandingVictimPair(f.move);
    if((standing||!authored)&&MeasuredGrabEntrance(f,fresh,ownerRoots,aligned)){
        local=shown;
        return nullptr;
    }
    if(!authored)return "authored align unavailable";
    if(ownerRoots&&!standing){local=shown;return nullptr;}
    if(WithinGrabEntrance(local,aligned)&&WithinGrabEntrance(shown,aligned))return nullptr;
    return "grab reference outside entry tolerance";
}
inline Roots SignedEntry(Roots local,const Pose& infected,bool fresh){
    if(fresh&&ValidPose(infected))local[1]=infected;
    return local;
}
inline Entrance Begin(const Roots& local,const Roots& aligned,unsigned victim,bool segmentSwitch){
    const unsigned attacker=1-victim;
    const auto distance=[&](unsigned i){return std::hypot(aligned[i].position[0]-local[i].position[0],aligned[i].position[2]-local[i].position[2]);};
    const auto angle=[&](unsigned i){return Degrees(Yaw(aligned[i])-Yaw(local[i]));};
    // The generic pair's distance blend is reused at segment changes. A
    // bodyshield grab uses this blend for entry as well (paired.c 2259).
    const float segment=(std::min)(1.3f,.3f+.45f*(std::max)(0.f,distance(attacker)-.5f)+.004f*(std::max)(0.f,angle(attacker)-30.f));
    if(segmentSwitch||victim==0)return {local,segment,false};
    // paired.c 2301-2350: SP attacker/victim pull and bystander lower bound.
    const float pull=(std::max)({.2f,distance(attacker)/4.15f,angle(attacker)/210.f,distance(victim)/1.5f,angle(victim)/180.f});
    const float bystander=(std::min)(.8f,(std::max)({.25f,(std::max)(distance(0),distance(1))/3.5f,(std::max)(angle(0),angle(1))/360.f}));
    return {local,(std::min)(1.f,(std::max)(pull,bystander)),true};
}
enum class Writer { AI, Authored, OwnerStream };
struct BodyFlags {
    bool collider{},reactions{};
    bool operator==(const BodyFlags&)const=default;
};
inline BodyFlags ReadRunnerFlags(std::uint8_t collider,std::uint8_t reactions){
    return {!(collider&1),bool(reactions&8)};
}
inline void WriteRunnerFlags(std::uint8_t& collider,std::uint8_t& reactions,BodyFlags flags){
    std::atomic_ref<std::uint8_t> c(collider),r(reactions);
    if(flags.collider)c.fetch_and(0xfe);else c.fetch_or(1);
    if(flags.reactions)r.fetch_or(8);else r.fetch_and(0xf7);
}
inline BodyFlags PresentationFlags(unsigned body,unsigned victim,BodyFlags ordinary){
    return {body!=victim&&(body==1||ordinary.collider),false};
}
// Capture ordinary state before the first write. A partial take unwinds through
// the same path as release, refusal, terminal state or a change of scope.
struct PerformerControls {
    std::array<BodyFlags,2> before{};
    bool owned{};unsigned mask{};
    template<class Set> void ReleaseRole(unsigned i,Set set){
        if(i>=2||!owned||!(mask&(1u<<i)))return;
        set(i,before[i],true);mask&=~(1u<<i);owned=mask!=0;
    }
    template<class Set> void Release(Set set){
        for(unsigned i=0;i<2;++i)ReleaseRole(i,set);
    }
    template<class Set> bool Take(unsigned victim,const std::array<BodyFlags,2>& flags,Set set){
        before=flags;owned=true;mask=3;
        for(unsigned i=0;i<2;++i){
            if(!set(i,PresentationFlags(i,victim,flags[i]),false)){
                Release(set);return false;
            }
        }
        return true;
    }
};
inline bool MayRestoreRunner(bool alive,bool known,std::uint8_t down){return alive&&known&&!(down&1);}
struct Playback {
    Id action{},stage{},deniedAction{};
    Target target{};
    Writer writer{Writer::AI};
    Entrance entrance{};
    Id attemptedWire{};
    bool retryLocal{},segmentEntrance{};
    bool Starts(const Frame& f)const{return f.move.action!=action||f.move.stage!=stage||f.move.target!=target;}
    void Refuse(){writer=Writer::OwnerStream;entrance={};}
    void Release(){writer=Writer::AI;entrance={};}
    void Conflict(){deniedAction=action;Release();}
    void AwaitGrabRoots(const Frame& frame){
        Release();
        retryLocal=true;
        attemptedWire=frame.sequence;
    }
    // One writer supplies the infected locator on each presented frame.
    std::optional<Pose> Runner(const Frame& f,const Roots* authored,float localSeconds)const{
        if(action!=f.move.action||stage!=f.move.stage||target!=f.move.target||deniedAction==action)return {};
        if(writer==Writer::OwnerStream)return f.infected;
        if(writer==Writer::Authored&&authored)return entrance.Draw(1,(*authored)[1],localSeconds);
        return {};
    }
    void StageSeen(const Frame& f){
        if(Starts(f)){segmentEntrance=action==f.move.action&&target==f.move.target;retryLocal=false;attemptedWire=0;}
        if(action!=f.move.action)deniedAction=0;
        action=f.move.action;stage=f.move.stage;target=f.move.target;
    }
    bool MayPlay(const Frame& f,float elapsed)const{
        return !f.released&&deniedAction!=f.move.action&&f.move.solved&&f.move.clips[0]&&f.move.clips[1]&&
            Duration(f.move.seconds[0])&&Duration(f.move.seconds[1])&&elapsed<(std::max)(f.move.seconds[0],f.move.seconds[1]);
    }
    bool PlayingTail(const Frame& f,float elapsed)const{
        return !f.released&&deniedAction!=f.move.action&&stage==f.move.stage&&target==f.move.target&&
            f.move.solved&&elapsed<(std::max)(f.move.seconds[0],f.move.seconds[1])+.120f; // paired.c PS_END_PAD_MS
    }
};
}
