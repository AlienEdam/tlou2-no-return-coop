#pragma once
#include "commands.hpp"
#include "pair_clock.hpp"
#include "player_pose_math.hpp"

namespace standalone::pair_alignment {
using r97_roots::Pose;
// Only these two P2-authored moves showed a large error in the r20 paired-root capture.
constexpr std::uint64_t KneeGrabLeft=0x342c972532e75320ULL;
constexpr std::uint64_t PistolWhip=0x76b2decb59c0506cULL;
inline bool Applies(std::uint64_t name){return name==KneeGrabLeft||name==PistolWhip;}

// A native locator's fourth position lane can contain parent-transform residue. Only XYZ
// identifies the position. Normalize at the native read boundary, before validating any wire data.
inline Pose FromNative(std::array<float,4> position,const std::array<float,4>& rotation){
    position[3]=1.f;
    return {position,rotation};
}
inline bool Relative(const Pose& player,const Pose& victim,Pose& out){
    if(!r97_commands::ValidRoot(player)||!r97_commands::ValidRoot(victim))return false;
    const auto facing=player_math::BlendRotation(player.rotation,player.rotation,0);
    const player_math::Quaternion inverse{-facing[0],-facing[1],-facing[2],facing[3]};
    const player_math::Quaternion delta{victim.position[0]-player.position[0],victim.position[1]-player.position[1],
                                       victim.position[2]-player.position[2],0};
    out.position=player_math::Rotate(inverse,delta);
    out.rotation=player_math::Multiply(inverse,player_math::BlendRotation(victim.rotation,victim.rotation,0));
    return r97_commands::ValidRoot(out);
}
inline bool Valid(const Pose& relative){
    // A corrupt formation must not move the victim renderer to another part of the encounter.
    const auto& p=relative.position;
    return r97_commands::ValidRoot(relative)&&p[3]==1.f&&p[0]*p[0]+p[1]*p[1]+p[2]*p[2]<=64.f;
}
inline bool Compose(const Pose& player,const Pose& relative,Pose& world){
    if(!r97_commands::ValidRoot(player)||!Valid(relative))return false;
    const auto facing=player_math::BlendRotation(player.rotation,player.rotation,0);
    world.position=player_math::Rotate(facing,relative.position);
    for(unsigned i=0;i<3;++i)world.position[i]+=player.position[i];
    world.rotation=player_math::Multiply(facing,relative.rotation);
    return r97_commands::ValidRoot(world);
}
inline bool SamePlayerPose(const Pose& measured,const Pose& current,float maxDistanceSquared=.000001f,float minRotationDot=.9999f){
    if(!r97_commands::ValidRoot(measured)||!r97_commands::ValidRoot(current))return false;
    float distance2{},dot{},a{},b{};
    for(unsigned i=0;i<3;++i){const auto d=measured.position[i]-current.position[i];distance2+=d*d;}
    for(unsigned i=0;i<4;++i){
        dot+=measured.rotation[i]*current.rotation[i];a+=measured.rotation[i]*measured.rotation[i];b+=current.rotation[i]*current.rotation[i];
    }
    return distance2<=maxDistanceSquared&&std::fabs(dot)>=minRotationDot*std::sqrt(a*b);
}
inline bool NearFrame(std::uint32_t a,std::uint32_t b){return a-b<=40000u||b-a<=40000u;}
inline bool ValidRecord(const r97_commands::Record& r){
    return r.playerRelative==(r.episode&&Applies(r.name))&&
           (!r.playerRelative||(Valid(r.root)&&NearFrame(r.rootUs,r.captureUs)));
}

// One host-side window for the current signed guest episode. Queries accept only measured endpoints or
// interpolation between adjacent received samples. They never hold across a phase boundary or packet gap.
class Samples {
    struct Sample {std::uint32_t us{};Pose pose{};};
    std::array<Sample,32> ring_{};
    unsigned next_{},count_{};
public:
    void Clear(){next_=count_=0;}
    void Push(std::uint32_t us,const Pose& pose){
        if(count_){
            auto& newest=ring_[(next_+ring_.size()-1)%ring_.size()];
            const auto delta=static_cast<std::int32_t>(us-newest.us);
            if(delta<0)return;
            if(delta==0){newest.pose=pose;return;}
        }
        ring_[next_]={us,pose};
        next_=(next_+1)%static_cast<unsigned>(ring_.size());
        if(count_<ring_.size())++count_;
    }
    bool At(std::uint32_t us,Pose& pose)const{
        const Sample* later=nullptr;
        for(unsigned n=0;n<count_;++n){
            const auto& s=ring_[(next_+ring_.size()-1-n)%ring_.size()];
            const auto delta=static_cast<std::int32_t>(us-s.us);
            if(delta==0){pose=s.pose;return true;}
            if(delta>0){
                if(!later)return false;
                const auto gap=later->us-s.us;
                if(gap>100000u)return false;
                const auto blend=player_math::BlendPose({s.pose.position,s.pose.rotation},{later->pose.position,later->pose.rotation},
                                                       static_cast<float>(delta)/static_cast<float>(gap));
                pose={blend.position,blend.rotation};return true;
            }
            later=&s;
        }
        return false;
    }
};
inline bool AtPlayer(const pair_clock::Presented& proof,const r97_commands::Phase& phase,const Samples& samples,
                     std::uint64_t now,r97_commands::PairDraw& result){
    const auto source=proof.Read(phase,now);
    Pose relative{},victim{};
    if(!source||!proof.measured||!phase.host||!Applies(phase.name)||
       !samples.At(static_cast<std::uint32_t>(source),relative)||!Compose(proof.actual,relative,victim))return false;
    result={proof.actual,victim,source};return true;
}
inline bool CurrentDraw(const r97_roots::Draw& draw,const r97_commands::Phase& phase,std::uint64_t sourceUs){
    if(draw.actor!=phase.actor||!draw.binding||!draw.stream||!draw.time||draw.gap)return false;
    return NearFrame(static_cast<std::uint32_t>(sourceUs),static_cast<std::uint32_t>(draw.time));
}
inline bool SelectClock(r97_roots::Clock& clock,std::uint64_t sourceUs,std::int64_t nowUs){
    if(!sourceUs||nowUs<=0||!clock.first||clock.first>clock.last)return false;
    const auto time=clock.last+static_cast<std::int32_t>(static_cast<std::uint32_t>(sourceUs)-static_cast<std::uint32_t>(clock.last));
    if(time<clock.first||time>clock.last||nowUs+clock.offset>clock.last+250000)return false;
    clock={time,time,time-nowUs};return true;
}
}
