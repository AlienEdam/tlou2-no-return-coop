// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tw_movement.hpp"
#include <cstdint>
#include <atomic>

namespace standalone::partner_head {
using tw_movement::Q4;
struct Pose {
    std::uint32_t skeleton{},hierarchy{};
    std::array<Q4,3> rotation{}; // neck, heada, headb
};
// Local trace data only. No part of this key is encoded on the wire.
struct SampleKey {
    std::uint64_t look{};
    std::uint32_t stream{},life{},lower{},upper{};
    float fraction{};
    Pose first{},second{};
};
inline constexpr unsigned Stride=8;
inline bool Sampled(const SampleKey& k){
    return k.stream&&(k.lower%Stride==0||k.upper%Stride==0);
}
enum class Target : unsigned { Unknown, Empty, Partner, DifferentSlot, Stale };
struct Selection {
    std::uint64_t at{},partnerLook{};
    Target object{},interest{};
};
inline std::atomic<bool> targetVerified{};
inline bool Unit(const Q4& q){
    const auto n=tw_movement::detail::Dot(q,q);
    return n>.96f&&n<1.04f;
}
inline bool Valid(const Pose& p){
    return p.skeleton&&p.hierarchy&&Unit(p.rotation[0])&&Unit(p.rotation[1])&&Unit(p.rotation[2]);
}
inline bool SameRig(const Pose& a,const Pose& b){
    return a.skeleton==b.skeleton&&a.hierarchy==b.hierarchy;
}
inline Pose At(const Pose& a,const Pose& b,float fraction){
    if(fraction<=0.f)return a;
    if(fraction>=1.f)return b;
    if(!Valid(a)||!Valid(b)||!SameRig(a,b))return {};
    Pose out=a;
    for(unsigned i=0;i<out.rotation.size();++i){
        auto from=a.rotation[i],to=b.rotation[i];
        tw_movement::detail::Normalize(from);tw_movement::detail::Normalize(to);
        out.rotation[i]=tw_movement::detail::Slerp(from,to,fraction);
    }
    return out;
}
inline bool SpineValid(const float* v,unsigned joints=5){
    if(!v||!joints||joints>5)return false;
    for(unsigned i=0;i<4*joints;i+=4)if(!Unit({v[i],v[i+1],v[i+2],v[i+3]}))return false;
    return true;
}
// A buffered root can select an older endpoint while TW falls back to
// the newest packet for the spine. That packet may have no vectors at all.
// Keep the selected stock neck and its parents together in the hideout.
inline bool RestoreEndpoint(tw_movement::Display& draw,const Pose& head,const tw_movement::Vectors& spine){
    if(!draw.buffered||!draw.locatorValid||draw.vectorsInterpolated||!Valid(head)||
       !SpineValid(spine.data(),4)||(draw.fraction!=0.f&&draw.fraction!=1.f))return false;
    std::copy_n(spine.begin(),16,draw.vectors.begin());
    std::copy_n(head.rotation[0].begin(),4,draw.vectors.begin()+16);
    draw.vectorsValid=true;
    return true;
}
// After an exclusive action the movement buffer can still display old samples.
class Resume {
    std::uint64_t lease_{};
    std::uint32_t stream_{},life_{},lastHeld_{};
    bool held_{};
public:
    void Hold(std::uint64_t lease,std::uint32_t stream,std::uint32_t life,std::uint32_t seq){
        lease_=lease;stream_=stream;life_=life;lastHeld_=seq;held_=true;
    }
    bool Allow(std::uint64_t lease,std::uint32_t stream,std::uint32_t life,std::uint32_t shown){
        if(held_&&(lease!=lease_||stream!=stream_||life!=life_||tw_movement::detail::Step(shown,lastHeld_)>0))held_=false;
        return !held_;
    }
};
}
