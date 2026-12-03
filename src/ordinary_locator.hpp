// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "bystander_pair.hpp"
#include "tw_movement.hpp"

namespace standalone::ordinary_locator {
using Pose=bystander::Pose;

// Twelve-Weeks-main/tools/ext/netsmooth.c:714-731. The first buffered
// locator is entirely stock. This transition does not classify a teleport
// from the distance between two local writers.
struct Entrance {
    bool buffered{};
    float stockWeight{};
    std::uint64_t frameAt{};
    void Stock(std::uint64_t now){buffered=false;frameAt=now;}
    Pose Draw(const Pose& stock,const Pose& bufferedPose,std::uint64_t now){
        const double dt=frameAt&&now>=frameAt?static_cast<double>(now-frameAt):0.;
        frameAt=now;
        if(!buffered)stockWeight=1.f;
        buffered=true;
        Pose out=bufferedPose;
        if(stockWeight>0){
            for(unsigned i=0;i<3;++i)out.position[i]+=(stock.position[i]-bufferedPose.position[i])*stockWeight;
            auto stockRotation=stock.rotation;
            tw_movement::detail::Normalize(stockRotation);
            out.rotation=tw_movement::detail::Slerp(bufferedPose.rotation,stockRotation,stockWeight);
            stockWeight=(std::max)(0.f,stockWeight-static_cast<float>(dt/100.));
        }
        return out;
    }
};

// paired.c:570-646. The local navigation writer supplies its first real
// destination. Only the displayed offset is owned here; neither AI nor combat
// decisions are transferred to the peer.
inline bool SameDestination(const Pose& a,const Pose& b){
    return std::hypot(a.position[0]-b.position[0],a.position[1]-b.position[1],a.position[2]-b.position[2])<.01f;
}
struct Return {
    bystander::Handback glide{};
    bool armed{};
    void Arm(const Pose& from){glide={};glide.from=from;armed=bystander::ValidPose(from);}
    bool Draw(const Pose& target,double now,Pose& out){
        if(!armed||!bystander::ValidPose(target))return false;
        if(glide.Draw(target,now,out))return true;
        armed=false;return false;
    }
};
}
