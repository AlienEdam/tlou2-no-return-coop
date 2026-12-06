#pragma once
#include "pose_wire.hpp"

namespace nr_impact {
using Point=std::array<float,3>;
using Root=nr_enemy::pose::NativePose;
struct Contact {Point point{},direction{};};
inline constexpr unsigned DeathMode=5;
inline constexpr unsigned HostBodyKill=6,HostHeadKill=7;
inline bool HostKill(unsigned mode){return mode==HostBodyKill||mode==HostHeadKill;}
inline constexpr std::uint64_t WaitMs=1800;
inline bool StreamsCorpse(unsigned mode){return mode>=1&&mode<=4;}
inline bool WaitsForGuestPose(unsigned mode){return StreamsCorpse(mode)&&mode!=3;}

inline float Length2(const Point& v){return v[0]*v[0]+v[1]*v[1]+v[2]*v[2];}
inline bool Unit(const Point& v){
    const float n=Length2(v);return std::isfinite(n)&&std::abs(n-1.f)<.02f;
}
inline bool Local(const Contact& c){
    // Includes a standing shambler and a prone human. A distant tracer endpoint is never a body contact.
    return Length2(c.point)<=16.f&&Unit(c.direction);
}
inline Point Rotated(const nr_enemy::pose::Quat& rotation,const Point& v){
    const auto p=nr_enemy::pose::Rotate(rotation,{v[0],v[1],v[2],0.f});
    return {p[0],p[1],p[2]};
}
inline bool ValidRoot(const Root& root){
    float n{};
    for(float v:root.rotation)n+=v*v;
    for(float v:root.position)if(!std::isfinite(v)||std::abs(v)>100000.f)return false;
    return std::isfinite(n)&&std::abs(n-1.f)<.001f;
}
inline bool Relative(const Root& body,const Contact& world,Contact& result){
    if(!ValidRoot(body)||!Unit(world.direction))return false;
    auto q=body.rotation;for(unsigned i=0;i<3;++i)q[i]=-q[i];
    Point offset=world.point;for(unsigned i=0;i<3;++i)offset[i]-=body.position[i];
    Contact local{Rotated(q,offset),Rotated(q,world.direction)};
    if(!Local(local))return false;result=local;return true;
}
inline bool World(const Root& body,const Contact& local,Contact& result){
    if(!ValidRoot(body)||!Local(local))return false;
    Contact world{Rotated(body.rotation,local.point),Rotated(body.rotation,local.direction)};
    for(unsigned i=0;i<3;++i)world.point[i]+=body.position[i];
    if(!Unit(world.direction))return false;result=world;return true;
}
// The stock damage wrapper normalizes (impact - source). A point one unit back
// along the measured ray supplies exactly that direction, independent of shooter movement.
inline std::array<float,4> Source(const Contact& world){
    return {world.point[0]-world.direction[0],world.point[1]-world.direction[1],world.point[2]-world.direction[2],1.f};
}
// Only BulletHitVictim supplies the complete bullet event. The retail single-contact
// writer and npc-take-damage-from-position agree on the contact count, point and incoming ray.
template<class Read> bool ReadSingle(std::uintptr_t caller,std::uintptr_t event,Read&& read,Contact& out){
    unsigned count{};Contact c;
    if(caller!=0x11a0af3||!read(event+0x44,count)||count!=1||
       !read(event+0x110,c.point)||!read(event+0x120,c.direction)||!Unit(c.direction))return false;
    for(float v:c.point)if(!std::isfinite(v)||std::abs(v)>100000.f)return false;
    out=c;return true;
}
}
