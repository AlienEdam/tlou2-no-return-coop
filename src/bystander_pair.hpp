#pragma once
#include "r97_roots.hpp"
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
};
struct Frame {
    Stage move{};
    Id sequence{};
    float elapsed{};
    Pose infected{};                 // P2's ordinary runner stream for this action.
    bool released{};
};
inline bool ValidPose(const Pose& p){
    return p.position[3]==1.f&&std::all_of(p.position.begin(),p.position.begin()+3,
        [](float x){return std::isfinite(x)&&std::abs(x)<100000.f;})&&player_math::Unit(p.rotation);
}
inline bool Duration(float seconds){return seconds>.2f&&seconds<30.f;}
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
};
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
    void Select(const Action& player,const Action& infected){
        if(!SameMove(actors[0],player)||!SameMove(actors[1],infected))world.reset();
        actors={player,infected};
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
struct Handback {
    Pose from{};
    std::array<float,3> offset{};
    player_math::Quaternion rotation{};
    double first{};
    float metres{},degrees{},seconds{};
    bool sampled{};
    bool Draw(const Pose& target,double now,Pose& out){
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
            if(metres>4.f||(metres<.01f&&degrees<.5f))return false;
        }
        const float u=float(now>first?now-first:0)/(1000.f*seconds);
        if(u>=1.f)return false;
        const float weight=1.f-u*u*(3.f-2.f*u);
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
    bool owned{};
    template<class Set> void Release(Set set){
        if(!owned)return;
        for(unsigned i=0;i<2;++i)set(i,before[i],true);
        owned=false;
    }
    template<class Set> bool Take(unsigned victim,const std::array<BodyFlags,2>& flags,Set set){
        before=flags;owned=true;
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
