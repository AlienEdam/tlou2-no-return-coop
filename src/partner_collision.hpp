// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace standalone::partner_collision {
using Id=std::uint64_t;
struct Vec {float x{},y{},z{};};
inline Vec Add(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec Sub(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec Scale(Vec a,double k){return {float(a.x*k),float(a.y*k),float(a.z*k)};}
inline double Dot(Vec a,Vec b){return double(a.x)*b.x+double(a.z)*b.z;}
inline bool Finite(Vec v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
inline bool SoundRadius(float r){return std::isfinite(r)&&r>=.12f&&r<=1.25f;}
inline constexpr Id FreshMs=180;
inline constexpr double LongestGroundStep=16.;
struct Contact {double time{2.};Vec normal{};};

// Sweep the local/remote pair in relative coordinates. A body starting in contact can
// move out or around the other player immediately. A stationary body is never displaced.
inline Contact Sweep(Vec separation,Vec localStep,Vec otherStep,double width){
    const auto delta=Sub(localStep,otherStep);
    const double a=Dot(delta,delta),b=Dot(separation,delta),c=Dot(separation,separation)-width*width;
    if(a<1.e-12||b>=0)return {};
    double t=0.;
    if(c>0.){
        const double discriminant=b*b-a*c;
        if(discriminant<=0.)return {};
        t=c/(-b+std::sqrt(discriminant));
        if(t>1.)return {};
    }
    const auto at=Add(separation,Scale(delta,t));
    // Require contact on the same walking level. Bridge/floor separation and a jump
    // passing overhead cannot create a planar wall on the lower floor.
    constexpr float maxFootDifference=.70f;
    if(std::abs(at.y)>maxFootDifference)return {};
    const double length=std::sqrt(Dot(at,at));
    if(length<1.e-5)return {};
    const Vec n{float(at.x/length),0,float(at.z/length)};
    if(Dot(localStep,n)>=-1.e-7)return {};
    return {t,n};
}
struct Sample {std::uint32_t seq{};Id sourceUs{},received{};Vec position{};double transitMs{};};
struct Motion {
    Sample last{};Vec velocity{};
    void Update(const Sample& next){
        if(last.seq&&(next.seq==last.seq||next.received<last.received||next.sourceUs<last.sourceUs||
           (next.sourceUs==last.sourceUs&&static_cast<std::int32_t>(next.seq-last.seq)<=0)))return;
        velocity={};
        if(last.seq&&next.received>=last.received&&next.received-last.received<=FreshMs&&
           next.sourceUs>last.sourceUs&&next.sourceUs-last.sourceUs<=200000){
            const double seconds=double(next.sourceUs-last.sourceUs)*1.e-6;
            const auto v=Scale(Sub(next.position,last.position),1./seconds);
            if(Finite(v)&&Dot(v,v)<=12.*12.&&std::abs(v.y)<=8.)velocity=v;
        }
        last=next;
    }
};
struct Result {Vec step{};bool clipped{};};
inline Result Limit(Vec local,Vec requested,float ownRadius,float peerRadius,const Motion& peer,Id now,double seconds){
    Result out{requested,false};
    if(!peer.last.seq||!peer.last.received||now<peer.last.received||now-peer.last.received>FreshMs||
       !Finite(local)||!Finite(requested)||!Finite(peer.last.position)||!Finite(peer.velocity)||
       !SoundRadius(ownRadius)||!SoundRadius(peerRadius)||!std::isfinite(seconds)||seconds<=0.||seconds>.25)return out;
    const double distance=Dot(requested,requested);
    if(distance<1.e-12||distance>LongestGroundStep*LongestGroundStep||std::abs(requested.y)>3.)return out;
    const auto from=Sub(local,peer.last.position);
    const double radius=double(ownRadius)+peerRadius;
    // Bound anticipation to one short movement interval. Stop input continues to take
    // effect immediately; a delayed peer sample can never push or drag the physical body.
    const double transit=std::isfinite(peer.last.transitMs)?std::clamp(peer.last.transitMs,0.,120.):0.;
    const double age=(std::min)(.120,(transit+double(now-peer.last.received))*.001);
    const auto predictedFrom=Sub(from,Scale(peer.velocity,age));
    const auto peerStep=Scale(peer.velocity,(std::min)(seconds,.120));
    const auto first=Sweep(predictedFrom,requested,peerStep,radius);
    if(first.time>1.)return out;
    const double available=(std::min)(0.,Dot(peerStep,first.normal));
    const double inward=(Dot(requested,first.normal)-available)*(1.-first.time);
    if(inward>=-1.e-7)return out;
    out.step=Sub(requested,Scale(first.normal,inward));
    out.clipped=true;
    return out;
}
}

