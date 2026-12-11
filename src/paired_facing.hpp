#pragma once
#include "lib/method6/enemy/melee_align.hpp"
#include "human_melee_trace.hpp"
#include <algorithm>
#include <cstring>
#include <limits>

namespace standalone::paired_facing {
using Id=std::uint64_t;
using Rotation=std::array<float,4>;
inline constexpr float Missing=std::numeric_limits<float>::quiet_NaN();

inline float Heading(const Rotation& q){
    const auto [x,y,z,w]=q;
    const float norm=x*x+y*y+z*z+w*w;
    const float dx=2*(x*z+w*y),dz=norm-2*(x*x+y*y);
    if(!(norm>.98f&&norm<1.02f)||std::hypot(dx,dz)<1e-6f)return Missing;
    return std::atan2(dx,dz)*180.f/nr_enemy::interaction::align::Pi;
}
struct Cast {Id slot{};std::uint32_t generation{},reserved{};bool operator==(const Cast&)const=default;};
struct Descriptor {Id definition{};std::array<Cast,4> roles{};bool operator==(const Descriptor&)const=default;};
static_assert(sizeof(Descriptor)==0x48);
struct Role {Id actor{},entity{},clip{};float rigYaw{Missing},inputYaw{Missing};};

template<class Read> float WorldInput(Id address,Read read){
    namespace alignment=nr_enemy::interaction::align;
    // Ignore local rotations on parented frames. Both snapshots include the parent handle.
    struct Frame {Id tags,parentHandle;std::array<float,8> parent;Rotation position,rotation;};
    static_assert(sizeof(Frame)==0x50);
    Frame a{},b{};
    if(!read(address,a)||a.tags!=0x7fcccccc7fccccccULL||a.parentHandle||!read(address,b)||std::memcmp(&a,&b,sizeof(a))||
       !std::all_of(a.parent.begin(),a.parent.end(),[](float v){return std::isfinite(v);})||
       !alignment::WorldParent(a.parent))return Missing;
    return Heading(a.rotation);
}

template<class Read,class Rig,class Record>
void Observe(Id descriptor,Id definition,Id move,Read read,Rig rig,Record record){
    Descriptor before{},after{};
    if(!descriptor||!definition||!move||!read(descriptor,before)||before.definition!=definition)return;
    const auto& cast=before.roles;
    if(!cast[0].slot||!cast[1].slot||cast[0].slot==cast[1].slot||
       cast[2].slot||cast[2].generation||cast[3].slot||cast[3].generation)return;
    std::array<Role,2> roles{};
    const auto live=[&](unsigned i,const Role& r){
        Id actor{},slot{},entity{};std::uint32_t generation{};
        return r.actor&&r.entity&&cast[i].generation&&read(cast[i].slot+8,actor)&&actor==r.actor&&
            read(actor+0x80,slot)&&slot==cast[i].slot&&read(actor+0x94,generation)&&generation==cast[i].generation&&
            read(actor+0xc0,entity)&&entity==r.entity;
    };
    for(unsigned i=0;i<roles.size();++i){
        auto& r=roles[i];
        if(!read(cast[i].slot+8,r.actor)||!r.actor||!read(r.actor+0xc0,r.entity)||!live(i,r))return;
        Rotation rotation{};
        if(rig(r.actor,rotation))r.rigYaw=Heading(rotation);
        r.inputYaw=WorldInput(descriptor+0x50+i*0x50,read);
        Id track{},clip{},sameTrack{};
        if(human_melee_trace::RoleTrack(definition,i,read,track)&&track&&read(track+0x20,clip)&&
           human_melee_trace::RoleTrack(definition,i,read,sameTrack)&&sameTrack==track)r.clip=clip;
    }
    Id checkedMove{};
    if(!read(descriptor,after)||after!=before||!read(definition,checkedMove)||checkedMove!=move||
       !live(0,roles[0])||!live(1,roles[1]))return;
    for(unsigned i=0;i<roles.size();++i)record(i,cast[i],roles[i]);
}
}
