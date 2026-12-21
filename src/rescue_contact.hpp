// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "grapple_rescue.hpp"
#include "rescue_turn.hpp"
#include <cmath>

namespace standalone::grapple_rescue::contact {
constexpr std::array candidates{
    Symbol("dina-infected-standing-struggle-interrupt--dina"),
    Symbol("buddy-m-1hblade-vs-inf-struggle-interrupt--buddy-m")};
static_assert(candidates[0]==17757933740621352805ULL&&candidates[1]==1270757471749257911ULL);
constexpr std::array joints{Symbol("l_wrist"),Symbol("r_wrist"),Symbol("pelvis"),Symbol("spinec"),
                            Symbol("neck"),Symbol("head"),Symbol("l_shoulder"),Symbol("r_shoulder")};
struct Points {
    std::array<Pose,joints.size()> world{};
    unsigned found{},valid{};
};
// One named-table walk for both wrists, plus the grabber's torso and shoulders.
// A missing or stale row never contributes a zero-location contact.
template<class Tables,class Read,class Block>
inline Points Measure(unsigned role,const Tables& t,Read read,Block block){
    Points points{};
    const auto wanted=role==2?joints.size():2u;
    const unsigned limit=(std::min)(t.named,t.total);
    if(!limit||limit>4096)return {};
    std::array<std::array<Id,2>,64> names;
    for(unsigned first=0;first<limit;first+=64){
        const auto n=(std::min)(64u,limit-first);
        if(!block(t.names+16ull*first,names.data(),16ull*n))return {};
        for(unsigned i=0;i<n;++i)for(unsigned k=0;k<wanted;++k){
            if(names[i][0]!=joints[k])continue;
            const auto bit=1u<<k;
            if(points.found&bit){points.valid&=~bit;continue;}
            points.found|=bit;
            const auto index=first+i;
            Id mask{};Pose p{};
            if(read(t.bits+8ull*(index/64),mask)&&(mask&(1ull<<(index%64)))&&
               read(t.world+sizeof(Pose)*index,p)&&rescue_turn::Finite(p)){
                points.world[k]=p;points.valid|=bit;
            }
        }
    }
    return points;
}
template<class Current,class Inspect,class Report>
inline void CheckCandidates(Current current,Inspect inspect,Report report){
    for(auto clip:candidates){
        if(!current()){report(clip,false,decltype(inspect(clip)){});continue;}
        const auto result=inspect(clip);
        report(clip,current(),result);
    }
}
// These are effective output fractions against a measured target, never
// undocumented engine controls. No fraction is defined on a stationary axis.
struct Progress {float rotation{},translation{};unsigned valid{};};
inline Progress ProgressTo(const Pose& from,const Pose& actual,const Pose& target){
    Progress p{};
    if(!rescue_turn::Finite(from)||!rescue_turn::Finite(actual)||!rescue_turn::Finite(target))return p;
    const auto yaw=[](const Pose& pose){
        const auto f=player_math::Rotate(pose.rotation,{0,0,1,0});
        return std::atan2(f[0],f[2]);
    };
    const auto turn=[&](const Pose& pose){return std::remainder(yaw(pose)-yaw(from),6.283185307179586f);};
    if(const float span=turn(target);std::abs(span)>.001f){p.rotation=turn(actual)/span;p.valid|=1;}
    float dot{},length{};
    for(unsigned i=0;i<3;++i){
        const float delta=target.position[i]-from.position[i];
        dot+=(actual.position[i]-from.position[i])*delta;length+=delta*delta;
    }
    if(length>1.e-6f){p.translation=dot/length;p.valid|=2;}
    return p;
}
}
