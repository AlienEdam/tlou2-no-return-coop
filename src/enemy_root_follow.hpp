#pragma once
#include "world-sync/native-enemy-candidate-v15/pose_wire.hpp"
#include "world-sync/native-enemy-candidate-v15/types.hpp"
#include "player_pose_math.hpp"
#include <optional>

namespace standalone::enemy_roots {
using Pose=nr_enemy::pose::NativePose;
using Clock=std::uint64_t;
struct Sample {
    Pose body{};std::uint64_t spawner{};std::uint16_t ordinal{};std::uint32_t sequence{},capturedUs{};
};
inline Sample Capture(const nr_enemy::pose::Frame* f){
    return f?Sample{f->body,f->spawner,f->occurrence,f->sequence,f->capturedUs}:Sample{};
}
inline float Distance(const Pose& a,const Pose& b){
    float d2{};for(unsigned i=0;i<3;++i){const float d=a.position[i]-b.position[i];d2+=d*d;}
    return std::sqrt(d2);
}
inline Pose Approach(const Pose& from,const Pose& to,Clock elapsed){
    if(!elapsed)return from;
    const float seconds=.001f*static_cast<float>((std::min)(elapsed,Clock{33}));
    const float distance=Distance(from,to);
    // Follow ordinary locomotion directly. Close larger disagreements promptly without crossing
    // the whole gap on an animation job, including the first job after a long scheduling stall.
    const float step=(std::min)(.65f,std::clamp(distance*5.f,12.f,36.f)*seconds);
    Pose out=to;
    if(distance>step)for(unsigned i=0;i<3;++i)out.position[i]=from.position[i]+(to.position[i]-from.position[i])*step/distance;
    float dot{},a{},b{};
    for(unsigned i=0;i<4;++i){dot+=from.rotation[i]*to.rotation[i];a+=from.rotation[i]*from.rotation[i];b+=to.rotation[i]*to.rotation[i];}
    const float angle=2.f*std::acos(std::clamp(std::fabs(dot)/std::sqrt(a*b),0.f,1.f));
    if(angle>10.f*seconds)out.rotation=nr_enemy::pose::Nlerp(from.rotation,to.rotation,10.f*seconds/angle);
    return out;
}

// Only consecutive authenticated P1 positions can establish a discontinuity. The distance
// from a P2 native or displayed body does not participate in this decision.
class HostMotion {
    Sample last_{};
    Pose takeoff_{},landing_{};
    Clock warpedAt_{};
    bool candidate_{};
public:
    bool Observe(const Sample& s,Clock now){
        if(!s.sequence||!s.spawner||!nr_enemy::pose::Finite(s.body))return false;
        if(last_.spawner!=s.spawner||last_.ordinal!=s.ordinal){*this={};}
        if(s.sequence<=last_.sequence)return false;
        // Host microseconds wrap. Reordered sender times and long capture intervals cannot
        // certify a warp even if the authenticated UDP packets arrive in a single burst.
        const std::uint32_t us=s.capturedUs-last_.capturedUs;
        if(last_.sequence&&(!us||us>0x7fffffffU))return false;
        const bool consecutive=last_.sequence&&us<=180000;
        const float seconds=static_cast<float>(us)*.000001f;
        const bool checking=consecutive&&candidate_;
        const bool landed=checking&&Distance(s.body,landing_)<=.75f+20.f*seconds;
        const bool returned=checking&&Distance(s.body,takeoff_)<=.75f+20.f*seconds;
        candidate_=false;
        if(landed)warpedAt_=now;
        else if(consecutive&&!returned&&Distance(last_.body,s.body)>6.f+20.f*seconds){takeoff_=last_.body;landing_=s.body;candidate_=true;}
        last_=s;return landed;
    }
    bool StaleVisual(const Pose& target,Clock now)const{
        return warpedAt_&&now>=warpedAt_&&now-warpedAt_<=350&&Distance(target,last_.body)>3.f;
    }
    const Pose& Latest()const{return last_.body;}
};

class Follow {
    HostMotion host_{};
    Pose shown_{},lastInput_{},attackTarget_{};
    Clock at_{},targetAt_{},attackAt_{};
    std::uint32_t attackUs_{};
    bool seen_{},sparse_{};
    std::uint16_t reserved_{};
public:
    bool RecentlyShown(Clock now)const{
        return seen_&&now>=at_&&now-at_<=nr_enemy::LinkFreshMs;
    }
    void Local(const Pose& body,Clock now){
        shown_=lastInput_=body;at_=now;targetAt_=attackAt_=0;seen_=true;sparse_=false;host_={};
    }
    // Start the next draw at the verified host position and discard commands from before that observation.
    void Recovered(const Pose& actual,Clock now,std::uint32_t sourceUs){
        Local(actual,now);targetAt_=attackAt_=now;attackTarget_=actual;attackUs_=sourceUs;
    }
    bool AcceptsSource(std::uint32_t us,Clock now,bool leased=false)const{
        return !attackAt_||now<attackAt_||(!leased&&now-attackAt_>350)||static_cast<std::int32_t>(us-attackUs_)>=0;
    }
    void Verified(const Pose& actual){shown_=actual;}
    bool Missing(const Pose& native,Clock now,Pose& hold,bool leased=false){
        // A few draws between visual and motion sources can reuse the last verified
        // local position. This never refreshes the host timestamp or its movement lease.
        if(!seen_||!targetAt_||now<at_||(!leased&&now-targetAt_>120)){
            Local(native,now);return false;
        }
        hold=shown_;lastInput_=native;at_=now;if(!leased)host_={};return true;
    }
    Pose Next(const Pose& native,const Pose& target,const Sample& sample,Clock now,bool& warped,bool hostTimeline=false,std::optional<std::uint32_t> attackUs={},bool leased=false){
        const bool slow=seen_&&now>=at_&&now-at_>100;
        float facing{};for(unsigned i=0;i<4;++i)facing+=native.rotation[i]*lastInput_.rotation[i];
        // A native evaluation may restore the same pre-replay root on every callback.
        // Alternating slow and fast jobs must not re-anchor to that same stale input.
        const bool changedNative=Distance(native,lastInput_)>.25f||std::fabs(facing)<.98f;
        // A timed command draw, the independent host motion stream and a local defensive
        // animation can all expose different native roots for the same displayed body.
        const bool recentDisplay=hostTimeline&&targetAt_&&now>=targetAt_&&now-targetAt_<=350;
        const bool rebase=!seen_||now<at_||(!leased&&slow&&!sparse_&&changedNative&&!recentDisplay);
        if(rebase)host_={};
        warped=host_.Observe(sample,now);
        // The last observed guest-owned melee draw is the start of the return. After a
        // longer unobserved interruption the body now on screen is fresher.
        auto from=rebase?native:shown_;
        const auto elapsed=rebase?Clock{}:now-at_;
        const auto& goal=warped||host_.StaleVisual(target,now)?host_.Latest():target;
        if(attackUs){
            const auto us=*attackUs-attackUs_;
            // Apply each measured host displacement once, even if two game jobs have the
            // same millisecond timestamp. Only convergence of an old local offset is eased.
            // Requiring nearby source endpoints excludes one-packet teleports.
            if(!rebase&&!warped&&attackAt_&&now>=attackAt_&&now-attackAt_<=150&&us&&us<=150000&&
               Distance(attackTarget_,goal)<=.25f+20.f*static_cast<float>(us)*.000001f){
                for(unsigned i=0;i<3;++i)from.position[i]+=goal.position[i]-attackTarget_.position[i];
                const auto a=player_math::BlendRotation(attackTarget_.rotation,attackTarget_.rotation,0);
                const auto b=player_math::BlendRotation(goal.rotation,goal.rotation,0);
                float dot{};for(unsigned i=0;i<4;++i)dot+=a[i]*b[i];
                if(std::fabs(dot)>=std::cos(.20f+8.f*static_cast<float>(us)*.000001f)){
                    const auto d=player_math::Multiply(b,{-a[0],-a[1],-a[2],a[3]});
                    const auto advanced=player_math::Multiply(d,from.rotation);
                    from.rotation=player_math::BlendRotation(advanced,advanced,0);
                }
            }
            attackAt_=now;attackTarget_=goal;attackUs_=*attackUs;
        }
        shown_=warped?goal:Approach(from,goal,elapsed);
        lastInput_=native;seen_=true;sparse_=slow;at_=targetAt_=now;return shown_;
    }
};
}
