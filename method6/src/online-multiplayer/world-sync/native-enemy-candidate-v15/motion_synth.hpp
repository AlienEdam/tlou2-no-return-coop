#pragma once
// r38: walking input for a copy while P1's zombie moves in an action state (melee aggression moves, a traversal run-out).
// The host sends motion-match input only with locomotion frames; on action frames the copy had none, stood in its idle or a
// finished clip's end pose and was dragged by the stream (r37: 32 of 41 slide samples). The desired-direction field's basis
// is not known (method6 semantic research FINDINGS: "exact Ps basis, units and magnitude remain open"), so each copy learns
// it from its own locomotion frames: world, or actor-local turned one way or the other, by comparing the input's direction
// with the measured root velocity. Only a basis with NeedVotes agreeing frames is used; the magnitude stays the one the host
// last sent. Facing follows the stream's own body yaw in the same basis.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include "../native-owner-candidate-v37/motion_state.hpp"

namespace nr_enemy::segmented::synth {
namespace m6=nr::fullpose::motion;
inline constexpr float MinSpeed=0.6f,MinInput=0.05f,MaxAngleDeg=35.f;
inline constexpr unsigned NeedVotes=3;inline constexpr std::uint64_t MaxAgeMs=20000;
enum Basis : std::uint8_t {None=0,World=1,LocalPos=2,LocalNeg=3};
inline float YawOf(const std::array<float,4>& q){return 2.f*std::atan2(q[1],q[3]);}
// (x,z) turned by angle a about +y.
inline void Turn(float x,float z,float a,float& ox,float& oz){const float c=std::cos(a),s=std::sin(a);ox=x*c+z*s;oz=-x*s+z*c;}
// The world vector (x,z) written in basis b for a body at yaw.
inline void InBasis(Basis b,float x,float z,float yaw,float& ox,float& oz){
    if(b==World){ox=x;oz=z;}else if(b==LocalPos)Turn(x,z,yaw,ox,oz);else Turn(x,z,-yaw,ox,oz);}
inline float Angle(float ax,float az,float bx,float bz){
    const float la=std::hypot(ax,az),lb=std::hypot(bx,bz);if(la<1e-6f||lb<1e-6f)return 180.f;
    const float c=(std::max)(-1.f,(std::min)(1.f,(ax*bx+az*bz)/(la*lb)));return std::acos(c)*57.29578f;}
// Which basis explains this locomotion frame (None when moving too slowly, without input, or nothing fits).
inline Basis Vote(const m6::State& s,float vx,float vz,float yaw){
    if(!(s.flags&m6::Present)||!m6::Valid(s)||std::hypot(vx,vz)<MinSpeed||std::hypot(s.desired[0],s.desired[2])<MinInput)return None;
    Basis best=None;float bestAngle=MaxAngleDeg;
    for(const Basis b:{World,LocalPos,LocalNeg}){float ex{},ez{};InBasis(b,vx,vz,yaw,ex,ez);const float a=Angle(s.desired[0],s.desired[2],ex,ez);
        if(a<bestAngle){bestAngle=a;best=b;}}
    return best;
}
struct Calib {
    m6::State state{};float magnitude{},facingLength{};std::array<std::uint8_t,4> votes{};std::uint64_t at{};
    Basis Chosen()const{Basis b=None;unsigned most=0;for(unsigned i=1;i<4;++i)if(votes[i]>most){most=votes[i];b=static_cast<Basis>(i);}return most>=NeedVotes?b:None;}
    // A moving locomotion frame votes for the basis it fits; returns whether it voted.
    bool Learn(const m6::State& s,float vx,float vz,float yaw,std::uint64_t now){
        const auto b=Vote(s,vx,vz,yaw);if(b==None)return false;
        if(votes[b]<255)++votes[b];for(unsigned i=1;i<4;++i)if(i!=b&&votes[i])--votes[i];
        state=s;magnitude=std::hypot(s.desired[0],s.desired[2]);facingLength=std::hypot(s.facing[0],s.facing[2]);at=now;return true;}
    bool Ready(std::uint64_t now)const{return Chosen()!=None&&at&&now>=at&&now-at<=MaxAgeMs;}
    // The learnt input pointing along the measured velocity; facing along the stream's body yaw.
    bool Make(float vx,float vz,float yaw,std::uint64_t now,m6::State& out)const{
        if(!Ready(now))return false;return MakeAnyAge(vx,vz,yaw,out);}
    // r42: the same without the age limit, for a basis borrowed from another copy (spawner or session): the basis itself does
    // not go stale (r41: species bases had expired by the time new zombies spawned; synthesis seldom helped right after takeover).
    bool MakeAnyAge(float vx,float vz,float yaw,m6::State& out)const{
        if(std::hypot(vx,vz)<MinSpeed||Chosen()==None||!at)return false;
        const auto b=Chosen();float ex{},ez{};InBasis(b,vx,vz,yaw,ex,ez);const float l=std::hypot(ex,ez);if(l<1e-6f)return false;
        out=state;out.desired[0]=ex/l*magnitude;out.desired[2]=ez/l*magnitude;
        if((out.flags&m6::FacingValid)&&facingLength>1e-6f){float fx{},fz{};InBasis(b,std::sin(yaw),std::cos(yaw),yaw,fx,fz);
            const float fl=std::hypot(fx,fz);if(fl>1e-6f){out.facing[0]=fx/fl*facingLength;out.facing[2]=fz/fl*facingLength;}}
        return m6::Valid(out);}
};
}
