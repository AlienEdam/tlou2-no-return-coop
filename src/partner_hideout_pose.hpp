// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_head_pose.hpp"
#include "partner_backpack_track.hpp"
#include "lib/join-run/menu_document.hpp"
#include <algorithm>
#include <bit>
#include <array>
#include <cmath>
#include <cstring>
#include <span>

namespace standalone::partner_hideout {
using Q=tw_movement::Q4;
using native_join::menu::Sid;
// These are named joints in the retail player rigs. Their indices differ
// between looks, especially in the presence of secondary hair/strap helpers.
inline constexpr std::array Bones{
    Sid("pelvis"),Sid("l_clavicle"),Sid("r_clavicle"),Sid("l_shoulder"),Sid("r_shoulder"),
    Sid("l_elbow"),Sid("r_elbow"),Sid("l_wrist"),Sid("r_wrist"),Sid("l_upper_leg"),Sid("r_upper_leg"),
    Sid("l_knee"),Sid("r_knee"),Sid("l_ankle"),Sid("r_ankle"),Sid("l_ball"),Sid("r_ball")
};
#include "partner_inventory_grip.inl"
inline constexpr unsigned FirstLeg=9;
static_assert(Bones[FirstLeg]==Sid("l_upper_leg") && Bones.back()==Sid("r_ball"));
struct Legs {
    bool present{};
    std::array<tw_movement::V3,Bones.size()-FirstLeg> position{};
};
inline bool ValidLegs(const Legs& legs){
    if(!legs.present)return false;
    for(const auto& joint:legs.position)for(float x:joint)if(!std::isfinite(x)||std::abs(x)>3.f)return false;
    return true;
}
inline constexpr std::size_t LegBytes=6*(Bones.size()-FirstLeg);
struct Pose {
    std::uint32_t rig{},hierarchy{};
    std::array<Q,Bones.size()> rotation{};
    std::array<float,3> pelvis{};
    Grip grip{};
    Legs legs{};
};
inline bool Valid(const Pose& p){
    return p.rig&&p.hierarchy&&std::all_of(p.rotation.begin(),p.rotation.end(),partner_head::Unit)&&
        std::all_of(p.pelvis.begin(),p.pelvis.end(),[](float x){return std::isfinite(x)&&std::abs(x)<3.f;});
}
inline Pose At(const Pose& a,const Pose& b,float amount){
    if(amount<=0)return a;
    if(amount>=1)return b;
    if(!Valid(a)||!Valid(b)||a.rig!=b.rig||a.hierarchy!=b.hierarchy)return {};
    Pose result=a;
    for(unsigned i=0;i<Bones.size();++i)result.rotation[i]=tw_movement::detail::Slerp(a.rotation[i],b.rotation[i],amount);
    for(unsigned i=0;i<3;++i)result.pelvis[i]=a.pelvis[i]+(b.pelvis[i]-a.pelvis[i])*amount;
    result.grip.mask=a.grip.mask&b.grip.mask;
    result.legs.present=ValidLegs(a.legs)&&ValidLegs(b.legs);
    if(result.legs.present)for(unsigned i=0;i<result.legs.position.size();++i)for(unsigned k=0;k<3;++k)
        result.legs.position[i][k]=std::lerp(a.legs.position[i][k],b.legs.position[i][k],amount);
    for(unsigned i=0;i<GripBones.size();++i)if(result.grip.mask&(1u<<i)){
        result.grip.joints[i].rotation=tw_movement::detail::Slerp(a.grip.joints[i].rotation,b.grip.joints[i].rotation,amount);
        for(unsigned j=0;j<3;++j)result.grip.joints[i].position[j]=std::lerp(a.grip.joints[i].position[j],b.grip.joints[i].position[j],amount);
    }
    return result;
}
// Save the largest quaternion component's index and sign-normalize it. Store
// 3 x 10 bits in the remaining 30 bits; four bytes per completed joint.
inline std::uint32_t Pack(Q q){
    tw_movement::detail::Normalize(q);
    unsigned largest=0;
    for(unsigned i=1;i<4;++i)if(std::abs(q[i])>std::abs(q[largest]))largest=i;
    std::uint32_t word=largest;
    for(unsigned i=0,shift=2;i<4;++i)if(i!=largest){
        const float val=q[largest]<0?-q[i]:q[i];
        const auto fixed=std::lround(std::clamp(val*1.41421356237f,-1.f,1.f)*511.f);
        word|=(static_cast<std::uint32_t>(fixed)&1023u)<<shift;shift+=10;
    }
    return word;
}
inline bool Unpack(std::uint32_t w,Q& q){
    unsigned largest=w&3u;float sum=0;
    for(unsigned i=0,shift=2;i<4;++i)if(i!=largest){
        int n=(w>>shift)&1023u;if(n&512)n-=1024;
        if(n==-512)return false;
        q[i]=float(n)*(0.70710678118f/511.f);sum+=q[i]*q[i];shift+=10;
    }
    if(sum>0.7521f)return false;
    q[largest]=std::sqrt(1.f-sum);
    for(unsigned i=0;i<4;++i)if(std::abs(q[i])>q[largest]+.004f)return false;
    return true;
}
// The bag-off bit is the actual worn-to-prop handoff, independent of TAB.
// The visual resource is the owner's ProcessBackpack look, not the player look.
struct Bag {
    std::uint64_t art{};
    bool off{},option{},placed{};
    tw_movement::V3 point{};
    Q rotation{};
    bool operator==(const Bag&)const=default;
};
inline bool Art(std::uint64_t look){return look>0x0000ffffffffffffULL&&look<0xffff000000000000ULL;}
inline bool Track(const Bag& b){
    float d=0;for(float value:b.point)d+=value*value;
    return b.off&&b.placed&&std::isfinite(d)&&d<=9.f&&partner_head::Unit(b.rotation);
}
inline Bag At(const Bag& a,const Bag& b,float amount){
    if(amount<=0.f)return a;
    if(amount>=1.f)return b;
    if(a.art!=b.art||a.off!=b.off||!Track(a)||!Track(b))return a;
    Bag out=a;
    for(unsigned i=0;i<3;++i)out.point[i]=std::lerp(a.point[i],b.point[i],amount);
    out.rotation=tw_movement::detail::Slerp(a.rotation,b.rotation,amount);return out;
}
inline constexpr std::size_t BagBytes=9,TrackBytes=10,BodyBytes=6+4*Bones.size();
inline constexpr std::uint64_t Capability=Sid("no-return-owner-idle-bag-v1");
#include "partner_inventory_state.inl"
struct Frame { Pose pose{};Bag bag{};Inventory inventory{}; };
inline std::size_t Size(const Frame& f){return (Valid(f.pose)?BodyBytes:0)+(Art(f.bag.art)?BagBytes+(Track(f.bag)?TrackBytes:0):0);}
inline bool Shape(std::size_t n){return !n||n==BagBytes||n==BagBytes+TrackBytes||n==BodyBytes||n==BagBytes+BodyBytes||n==BagBytes+TrackBytes+BodyBytes;}
inline void Write(std::uint8_t* p,const Frame& f){
    if(Art(f.bag.art)){
        const bool placed=Track(f.bag);
        std::memcpy(p,&f.bag.art,8);p[8]=(f.bag.off?1:0)|(f.bag.option&&f.bag.off?2:0)|(placed?4:0);p+=BagBytes;
        if(placed){
            for(float v:f.bag.point){const auto mm=static_cast<std::int16_t>(std::lround(v*1000.f));std::memcpy(p,&mm,2);p+=2;}
            const auto q=Pack(f.bag.rotation);std::memcpy(p,&q,4);p+=4;
        }
    }
    if(!Valid(f.pose))return;
    for(float component:f.pose.pelvis){const auto mm=static_cast<std::int16_t>(std::lround(component*1000.f));std::memcpy(p,&mm,2);p+=2;}
    for(const auto& rot:f.pose.rotation){auto bits=Pack(rot);std::memcpy(p,&bits,4);p+=4;}
}
inline bool Read(std::span<const std::uint8_t> b,const partner_head::Pose& identity,Frame& out){
    out={};const auto n=b.size();if(!Shape(n))return false;
    if(n&&n!=BodyBytes){
        std::memcpy(&out.bag.art,b.data(),8);
        if(!Art(out.bag.art)||b[8]>7||(!(b[8]&1)&&b[8]))return false;
        out.bag.off=(b[8]&1)!=0;out.bag.option=(b[8]&2)!=0;out.bag.placed=(b[8]&4)!=0;b=b.subspan(BagBytes);
        if(out.bag.placed!=(b.size()==TrackBytes||b.size()==TrackBytes+BodyBytes))return false;
        if(out.bag.placed){
            for(float& v:out.bag.point){std::int16_t mm{};std::memcpy(&mm,b.data(),2);v=float(mm)*.001f;b=b.subspan(2);}
            std::uint32_t q{};std::memcpy(&q,b.data(),4);b=b.subspan(4);
            if(!Unpack(q,out.bag.rotation)||!Track(out.bag))return false;
        }
    }
    if(b.empty())return true;
    out.pose.rig=identity.skeleton;out.pose.hierarchy=identity.hierarchy;
    for(float& component:out.pose.pelvis){std::int16_t mm{};std::memcpy(&mm,b.data(),2);component=float(mm)*.001f;b=b.subspan(2);}
    for(auto& q:out.pose.rotation){std::uint32_t bits{};std::memcpy(&bits,b.data(),4);b=b.subspan(4);if(!Unpack(bits,q))return false;}
    return Valid(out.pose);
}
#include "partner_inventory_wire.inl"
inline bool IdleAction(const std::array<std::uint8_t,13>& flags){
    // Aim through inventory are the ten stock action bits. The final
    // three report input device and grip, and can be true while idle.
    return std::none_of(flags.begin(),flags.begin()+10,[](auto set){return set!=0;});
}
class Still {
    std::uint64_t stream_{},at_{},stillFrom_{};
    std::uint64_t equipped_{};
    tw_movement::V3 position_{};
public:
    bool Sample(std::uint64_t stream,std::uint64_t now,const tw_movement::V3& where,bool allowed,std::uint64_t weapon){
        if(!stream||!allowed||stream!=stream_||now<at_||now-at_>200||weapon!=equipped_){
            stream_=stream;equipped_=weapon;stillFrom_=at_=now;position_=where;return false;
        }
        float d=0;for(unsigned i=0;i<3;++i){auto n=where[i]-position_[i];d+=n*n;}
        if(d>.0008f*.0008f){position_=where;stillFrom_=now;}
        at_=now;return now-stillFrom_>=140;
    }
};
}
