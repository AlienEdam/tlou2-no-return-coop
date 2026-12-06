// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string>

namespace standalone::enemy_wound_native {
using Id=std::uint64_t;
using Vec=std::array<float,3>;
inline constexpr unsigned Regions=14;
using Levels=std::array<std::uint32_t,Regions>;
constexpr Id RegionPlan(const Levels& plan){
    Id hash=0xcbf29ce484222325ULL;
    for(auto pair:plan){
        const auto grade=static_cast<std::uint16_t>(pair>>16);
        hash=(hash^static_cast<std::uint8_t>(grade))*0x100000001b3ULL;
        hash=(hash^static_cast<std::uint8_t>(grade>>8))*0x100000001b3ULL;
    }
    return hash;
}
struct Fields {
    Id effect{},table{},weapon{},joint{};
    Id plan{RegionPlan({})};
    std::uint16_t changedRegions{};
    std::array<std::uint16_t,Regions> levels{},before{};
    std::uint8_t severity{},selectionFlags{};
    float distance{};
    bool secondary{},contact{},boundJoint{};
    Vec point{},ray{};
    bool operator==(const Fields&)const=default;
};
inline constexpr unsigned WireBytes=40+2+4*Regions+5+4+24;

inline float Dot(const Vec& a,const Vec& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline Vec Cross(const Vec& a,const Vec& b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
inline bool Valid(const Fields& f){
    if(!f.effect||!f.table||!f.weapon||!f.joint||!f.plan||(!f.severity&&!f.changedRegions)||
       f.severity>3||f.selectionFlags>15||!std::isfinite(f.distance)||f.distance<0||f.changedRegions>=(1u<<Regions))return false;
    for(unsigned i=0;i<Regions;++i)if(f.levels[i]>255||(!(f.changedRegions&(1u<<i))&&f.levels[i]))return false;
    if(!f.contact)return f.point==Vec{}&&f.ray==Vec{};
    for(float v:f.point)if(!std::isfinite(v)||std::abs(v)>12.f)return false;
    const float length=Dot(f.ray,f.ray);
    return std::isfinite(length)&&length>.98f&&length<1.02f;
}
inline void Put(const Fields& f,auto& put){
    for(Id n:{f.effect,f.table,f.weapon,f.joint,f.plan})put(n,8);
    put(f.changedRegions,2);
    for(auto n:f.levels)put(n,2);
    for(auto n:f.before)put(n,2);
    put(f.severity,1);put(f.secondary,1);put(f.contact,1);put(f.boundJoint,1);put(f.selectionFlags,1);
    put(std::bit_cast<std::uint32_t>(f.distance),4);
    for(float n:f.point)put(std::bit_cast<std::uint32_t>(n),4);
    for(float n:f.ray)put(std::bit_cast<std::uint32_t>(n),4);
}
inline bool Get(Fields& f,auto& get){
    f.effect=get(8);f.table=get(8);f.weapon=get(8);f.joint=get(8);f.plan=get(8);
    f.changedRegions=static_cast<std::uint16_t>(get(2));
    for(auto& n:f.levels)n=static_cast<std::uint16_t>(get(2));
    for(auto& n:f.before)n=static_cast<std::uint16_t>(get(2));
    f.severity=static_cast<std::uint8_t>(get(1));const auto secondary=get(1),contact=get(1),bound=get(1);
    if(secondary>1||contact>1||bound>1)return false;
    f.secondary=secondary!=0;f.contact=contact!=0;f.boundJoint=bound!=0;
    f.selectionFlags=static_cast<std::uint8_t>(get(1));f.distance=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    for(float& n:f.point)n=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    for(float& n:f.ray)n=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    return Valid(f);
}
struct Pose {std::array<float,4> position{},rotation{};};
inline bool Usable(const Pose& p){
    const auto& q=p.rotation;
    for(float x:p.position)if(!std::isfinite(x)||std::abs(x)>2'000'000.f)return false;
    const float length=q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3];
    return std::isfinite(length)&&length>.999f&&length<1.001f;
}
inline Vec Rotate(Vec v,const std::array<float,4>& q,bool inverse){
    const float sign=inverse?-1.f:1.f;
    const Vec axis{sign*q[0],sign*q[1],sign*q[2]};
    const auto t=Cross(axis,v),u=Cross(axis,t);
    for(unsigned i=0;i<3;++i)v[i]+=2.f*(q[3]*t[i]+u[i]);
    return v;
}
inline bool Localize(Fields& f,const Pose& pose,Vec point,Vec ray){
    if(!Usable(pose))return false;
    for(unsigned i=0;i<3;++i)point[i]-=pose.position[i];
    const float length=Dot(ray,ray);if(!std::isfinite(length)||length<.8f||length>1.2f)return false;
    for(float& x:ray)x/=std::sqrt(length);
    f.point=Rotate(point,pose.rotation,true);f.ray=Rotate(ray,pose.rotation,true);f.contact=true;
    for(float v:f.point)if(!std::isfinite(v)||std::abs(v)>12.f){f.contact=false;f.point={};f.ray={};return false;}
    return true;
}
inline bool Project(const Fields& f,const Pose& pose,Vec& point,Vec& ray){
    if(!f.contact||!Usable(pose))return false;
    point=Rotate(f.point,pose.rotation,false);ray=Rotate(f.ray,pose.rotation,false);
    for(unsigned i=0;i<3;++i)point[i]+=pose.position[i];
    return true;
}
inline std::string Details(const Fields& f){
    const auto vec=[](const Vec& v){return "["+std::to_string(v[0])+","+std::to_string(v[1])+","+std::to_string(v[2])+"]";};
    std::string levels="[";
    for(unsigned i=0;i<Regions;++i){if(i)levels+=',';levels+=std::to_string(f.levels[i]);}
    return "{\"woundResource\":\""+std::to_string(f.effect)+"\",\"woundTable\":\""+std::to_string(f.table)+
        "\",\"regionPlan\":\""+std::to_string(f.plan)+
        "\",\"weapon\":\""+std::to_string(f.weapon)+"\",\"regionJoint\":\""+std::to_string(f.joint)+
        "\",\"changedRegions\":"+std::to_string(f.changedRegions)+",\"regionLevels\":"+levels+"],\"result\":"+
        std::to_string(f.severity)+",\"secondary\":"+(f.secondary?"true":"false")+",\"relativePoint\":"+
        (f.contact?vec(f.point):"null")+",\"relativeDirection\":"+(f.contact?vec(f.ray):"null")+"}";
}
}
