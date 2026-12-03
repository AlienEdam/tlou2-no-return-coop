#pragma once
// Method6 r25: alignment frame for P2's melee moves replayed on P1 (pure math, no game access).
// Evidence: r24 play 1 recorder (features/method6-state-receiver-20261117-r24/private-evidence/play1-p1, play1-p2,
// NoReturnFinisherFrames.jsonl). start-melee-action keeps the frame it aligned the pair on in the attacker's melee
// controller (+0x270 position, +0x280 rotation): on P1 it held exactly the frame our replay passed. Natively (all 12 of
// P2's own finishers on P2, P1's own on P1) that frame sits at the defender (0.01-0.26 m) and faces the attacker
// (attacker yaw + 180). r16-r24 replays passed P2's character frame instead, which put the zombie on top of P2's
// character on P1's screen, turned 180 degrees.
// r25: P2 measures the native frame relative to its own character and sends it in the record's reason field (unused by
// melee records before r25). P1 rebuilds it from P2's character on P1's PC. Without it, P1 uses the zombie's own
// position facing P2's character, which is the rule the game follows for its own moves.
#include <array>
#include <cmath>
#include <cstdint>

namespace nr_enemy::interaction::align {
inline constexpr std::uintptr_t ApRefPos=0x270,ApRefRot=0x280; // melee controller (actor vtable+0xe90)
inline constexpr std::uintptr_t FramePos=0x30,FrameRot=0x40,FrameParent=0x10; // BoundFrame (actor+0x100 and its script copies)
inline constexpr float Pi=3.14159265358979f,MaxReach=3.0f,MaxRise=1.5f,MaxFromDefender=0.75f,YawOnly=0.02f,SameFrame=0.05f;
struct Frame {std::array<float,3> pos{};float yaw{};};   // yaw: radians about +Y; forward is (sin yaw, 0, cos yaw)
struct Local {float x{},y{},z{},yaw{};};                  // in the attacker's frame: x right, z forward
inline bool Finite(float v){return std::isfinite(v)&&std::fabs(v)<100000.f;}
inline float Wrap(float a){while(a>Pi)a-=2*Pi;while(a<-Pi)a+=2*Pi;return a;}
// Quaternion (x,y,z,w) -> yaw. False unless it is a unit, yaw-only rotation.
inline bool YawOf(const std::array<float,4>& q,float& yaw){
    for(const float v:q)if(!Finite(v))return false;
    const float n=q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3];
    if(n<.98f||n>1.02f||std::fabs(q[0])>YawOnly||std::fabs(q[2])>YawOnly)return false;
    yaw=Wrap(2.f*std::atan2(q[1],q[3]));return true;
}
inline std::array<float,4> QuatOf(float yaw){return {0.f,std::sin(yaw*.5f),0.f,std::cos(yaw*.5f)};}
// A BoundFrame whose parent is the world: zero parent position and identity parent rotation.
inline bool WorldParent(const std::array<float,8>& parent){
    for(unsigned i=0;i<7;++i)if(std::fabs(parent[i])>1e-4f)return false;
    return std::fabs(parent[7]-1.f)<1e-4f;
}
inline Local ToLocal(const Frame& a,const Frame& r){
    const float dx=r.pos[0]-a.pos[0],dz=r.pos[2]-a.pos[2],c=std::cos(a.yaw),s=std::sin(a.yaw);
    return {dx*c-dz*s,r.pos[1]-a.pos[1],dx*s+dz*c,Wrap(r.yaw-a.yaw)};
}
inline Frame FromLocal(const Frame& a,const Local& l){
    const float c=std::cos(a.yaw),s=std::sin(a.yaw);
    return {{a.pos[0]+l.x*c+l.z*s,a.pos[1]+l.y,a.pos[2]-l.x*s+l.z*c},Wrap(a.yaw+l.yaw)};
}
// Only the off-guard stealth predicate uses this test. An ordinary frontal strike runs its native selection.
inline bool InFrontForStealth(const Frame& npc,const Frame& player){
    const auto offset=ToLocal(npc,player);
    if(!Finite(offset.x)||!Finite(offset.y)||!Finite(offset.z)||std::fabs(offset.y)>MaxRise)return false;
    const float d=std::hypot(offset.x,offset.z);
    return d>=.05f&&d<=MaxReach&&offset.z>d*.25f;
}
inline bool Plausible(const Local& l){
    return Finite(l.x)&&Finite(l.y)&&Finite(l.z)&&Finite(l.yaw)&&std::hypot(l.x,l.z)<=MaxReach&&std::fabs(l.y)<=MaxRise;
}
// Wire (reason): x | y<<16 | z<<32 | yaw<<48, int16 each: millimetres, yaw in 2*pi/65536. 0 = no frame.
inline std::uint64_t Pack(const Local& l){
    if(!Plausible(l))return 0;
    const auto word=[](long v)->std::uint64_t{return static_cast<std::uint16_t>(static_cast<std::int16_t>(v<-32767?-32767:v>32767?32767:v));};
    return word(std::lround(l.x*1000.f))|word(std::lround(l.y*1000.f))<<16|word(std::lround(l.z*1000.f))<<32|word(std::lround(Wrap(l.yaw)*(32767.f/Pi)))<<48;
}
inline bool Unpack(std::uint64_t v,Local& l){
    if(!v)return false;
    const auto f=[v](unsigned shift){return static_cast<float>(static_cast<std::int16_t>(static_cast<std::uint16_t>(v>>shift)));};
    l={f(0)/1000.f,f(16)/1000.f,f(32)/1000.f,f(48)*(Pi/32767.f)};
    return Plausible(l);
}
enum class Measured : std::uint8_t {Frame,TooFar,Stale};
inline bool Same(const Frame& a,const Frame& b);
// r33: a wall move (fist-wall-attack-enter-*-far-hit) aligns on the wall, up to MaxWallFromDefender from the zombie (r32: P2
// alignStale 1, P1 fell back to the zombie's own spot and it moved the wrong way). A frame that far is accepted when it is not
// the frame read for the previous move (a leftover); without a previous frame the r25 rule stays.
inline constexpr float MaxWallFromDefender=2.5f;
// P2: the native frame relative to its own character. The defender check refuses a frame left over from an earlier move.
inline Measured Measure(const Frame& self,const Frame& native,const Frame* defender,Local& out,const Frame* previous=nullptr){
    out=ToLocal(self,native);if(!Plausible(out))return Measured::TooFar;
    if(defender){const float d=std::hypot(native.pos[0]-defender->pos[0],native.pos[2]-defender->pos[2]);
        if(d>MaxFromDefender&&(!previous||!(d<=MaxWallFromDefender)||Same(native,*previous)))return Measured::Stale;}
    return Measured::Frame;
}
// P1 without P2's frame: the zombie's position, facing P2's character.
inline Frame FacingAttacker(const Frame& attacker,const Frame& defender){return {defender.pos,Wrap(attacker.yaw+Pi)};}
// r26 conform (P1): at each replayed P2 move, P1's zombie is moved to the frame P2's game aligned on (for hits that is
// where P2's copy stood) over ConformBlendMs, unless it is already there or implausibly far (then it is left alone).
inline constexpr float ConformNear=0.15f,ConformFar=5.0f,ConformRise=1.5f;inline constexpr std::uint64_t ConformBlendMs=150,ConformHoldMs=400; // r28 hold
enum class ConformCase : std::uint8_t {Move,Near,Far};
inline ConformCase Classify(const std::array<float,3>& from,const std::array<float,3>& to){
    const float d=std::hypot(to[0]-from[0],to[2]-from[2]);
    if(!Finite(d)||d>ConformFar||std::fabs(to[1]-from[1])>ConformRise)return ConformCase::Far;
    return d<ConformNear?ConformCase::Near:ConformCase::Move;
}
inline float ConformWeight(std::uint64_t now,std::uint64_t start){
    if(now<=start)return 0.f;const auto t=now-start;return t>=ConformBlendMs?1.f:static_cast<float>(t)/static_cast<float>(ConformBlendMs);
}
// The script copy must describe the same place as the live character (else its layout is not the one measured).
inline bool Same(const Frame& a,const Frame& b){
    return std::fabs(a.pos[0]-b.pos[0])<SameFrame&&std::fabs(a.pos[1]-b.pos[1])<SameFrame&&std::fabs(a.pos[2]-b.pos[2])<SameFrame&&std::fabs(Wrap(a.yaw-b.yaw))<.05f;
}
}
