// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include "lib/join-run/body.hpp"
#include "player_pose_math.hpp"

namespace standalone::partner_flashlight {
using Id=std::uint64_t;
using Aim=std::array<std::int16_t,3>;
inline std::atomic<Id> signedLightStates{},signedLightOrigins{};
struct Origin {
    bool known{};
    std::array<float,3> world{};
    bool operator==(const Origin&)const=default;
};
struct LocalOrigin {bool known{};std::array<float,3> offset{};};
inline player_math::Quaternion RootRotation(const native_join::Body& body){
    return {body.v[4],body.v[5],body.v[6],body.v[7]};
}
inline player_math::Quaternion UnitRotation(player_math::Quaternion q){
    const float n=std::sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]);
    for(auto& component:q)component/=n;
    return q;
}
inline LocalOrigin RelativeOrigin(const native_join::Body& actor,const Origin& origin){
    if(!origin.known||!native_join::ValidBody(actor))return {};
    auto q=RootRotation(actor);if(!player_math::Unit(q))return {};q=UnitRotation(q);
    const auto inv=player_math::Quaternion{-q[0],-q[1],-q[2],q[3]};
    const auto p=player_math::Rotate(inv,{origin.world[0]-actor.v[0],origin.world[1]-actor.v[1],origin.world[2]-actor.v[2],0});
    if(!(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]<=16.f))return {};
    return {true,{p[0],p[1],p[2]}};
}
inline Origin PlacedOrigin(const native_join::Body& actor,const LocalOrigin& origin){
    if(!origin.known||!native_join::ValidBody(actor)||!player_math::Unit(RootRotation(actor)))return {};
    const auto p=player_math::Rotate(UnitRotation(RootRotation(actor)),{origin.offset[0],origin.offset[1],origin.offset[2],0});
    return {true,{p[0]+actor.v[0],p[1]+actor.v[1],p[2]+actor.v[2]}};
}
struct State {
    bool known{},on{};
    Aim aim{};
    Origin source{};
    bool operator==(const State&) const=default;
    bool Sane() const {
        if(!known)return false;
        if(source.known){
            if(!on||aim==Aim{})return false;
            for(float coordinate:source.world)if(!std::isfinite(coordinate)||std::abs(coordinate)>100000.f)return false;
        }
        if(aim==Aim{})return true;
        if(!on)return false;
        double n=0;
        for(auto v:aim)n+=double(v)*v;
        return n>32764.0*32764.0&&n<32770.0*32770.0;
    }
};
struct Sample {State state{};Id at{};};
inline Aim CameraAim(const std::array<float,4>& q){
    const float x=q[0],y=q[1],z=q[2],w=q[3];
    const float qn=x*x+y*y+z*z+w*w;
    if(!(qn>0.98f&&qn<1.02f))return {};
    const float dx=2*(x*z+w*y),dy=2*(y*z-w*x),dz=1-2*(x*x+y*y);
    const auto length=std::sqrt(dx*dx+dy*dy+dz*dz);
    if(!(length>0.9f&&length<1.1f))return {};
    const auto axis=[length](float v){return static_cast<std::int16_t>(std::lround(v/length*32767.0f));};
    return {axis(dx),axis(dy),axis(dz)};
}

// The engine moves processes during heap compaction. Actor and container are weak
// generation-checked handles supplied by the adapter. The only owned object is the
// one returned from Spawn for this partner, never a player's stock flashlight.
template<class Handle> class Display {
    Handle actor_{},container_{};
    Id ticket_{},incarnation_{},attemptAt_{},checkAt_{},aimAt_{};
    State request_{};
public:
    template<class Native> void Reset(Native& native){
        if(container_.slot)native.Retire(container_);
        *this={};
    }
    template<class Native> void Update(Native& native,Handle actor,Id ticket,Id incarnation,State remote,Id now){
        if(!actor.slot||!ticket||!remote.Sane()||!native.Partner(actor)){
            Reset(native);return;
        }
        if(actor!=actor_||ticket!=ticket_||incarnation!=incarnation_){
            Reset(native);actor_=actor;ticket_=ticket;incarnation_=incarnation;
        }
        const bool toggle=!request_.known||request_.on!=remote.on;
        request_=remote;
        if(!container_.slot){
            if(!remote.on||(attemptAt_&&now>=attemptAt_&&now-attemptAt_<1500))return;
            attemptAt_=now;container_=native.Spawn(actor);
            if(!container_.slot)return;
            checkAt_=aimAt_=0;
        }
        if(toggle||!checkAt_||now<checkAt_||now-checkAt_>=150){
            checkAt_=now;
            const auto actual=native.ReadState(container_);
            if(actual<0){
                if(now>=attemptAt_&&now-attemptAt_>=2000){native.Retire(container_);container_={};attemptAt_=now;}
                return;
            }
            if((actual!=0)!=remote.on)native.Switch(container_,remote.on);
        }
        if(remote.on&&remote.aim!=Aim{}&&(!aimAt_||now<aimAt_||now-aimAt_>=40)){
            aimAt_=now;native.Point(container_,remote.aim);
        }
    }
};
}
