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

inline float Metres(const Pose& a,const Pose& b){
    return std::hypot(a.position[0]-b.position[0],a.position[1]-b.position[1],a.position[2]-b.position[2]);
}
enum class CopyMotion { Local, Puppet, Host };
enum class RootSource { Stock, FrameTimeline, HostPair, HostPresentation, PuppetStream, PuppetHold };
inline RootSource SelectRootSource(bool capable,bool frameWriter,bool currentPresentation,bool hostPair,
                                   CopyMotion mode=CopyMotion::Local){
    if(mode==CopyMotion::Puppet&&capable)
        return currentPresentation?RootSource::PuppetStream:RootSource::PuppetHold;
    // The presenter already selected its host timeline destination. A newer packet
    // corroborates that source; only the native setter needs a replacement target.
    if(capable&&frameWriter&&currentPresentation)return RootSource::HostPresentation;
    if(capable&&hostPair)return RootSource::HostPair;
    return frameWriter?RootSource::FrameTimeline:RootSource::Stock;
}
// Both ordinary writers reuse one displayed-pose handoff per render and binding.
struct RootBlend {
    Entrance entrance{};
    std::uint64_t frame{};
    Pose target{};
    bool largeEntrance{};
    bool Recent(std::uint64_t draw,std::uint64_t now)const{
        return frame&&draw>=frame&&draw-frame<=1&&now>=entrance.frameAt&&now-entrance.frameAt<=150;
    }
    const Pose& Target(const Pose& displayed,const Pose& host,std::uint64_t draw,std::uint64_t now){
        const bool continuous=Recent(draw,now);
        if(!continuous){
            entrance.Stock(now);
            largeEntrance=Metres(displayed,host)>1.f;
        }
        if(!continuous||draw!=frame)target=entrance.Draw(displayed,host,now);
        frame=draw;
        return target;
    }
};

// paired.c:570-646. The local navigation writer supplies its first real
// destination. Only the displayed offset is owned here; neither AI nor combat
// decisions are transferred to the peer.
inline bool SameDestination(const Pose& a,const Pose& b){
    return std::hypot(a.position[0]-b.position[0],a.position[1]-b.position[1],a.position[2]-b.position[2])<.01f;
}
// r220 (GOAL 63): never a one-frame jump. A fresh target more than 1 m from the displayed
// rig, without a host relocation, starts the same glide from the displayed rig
// (paired.c:570-646, which snaps at 4 m or more). r217: 2.41 m and 2.17 m single-frame
// steps when the buffered host target leapt ahead of the drawn infected.
inline constexpr float JumpMetres=1.f;
// The guest can resume chasing from a parked navigation result while its last
// evaluated rig is still on the host path. Correct the input to native navigation
// until the two destinations agree. Local navigation continues to choose facing.
struct StalkerDrawHistory {
    struct Reading {std::uint64_t frame{};Pose rig{};};
    Reading current{},previous{};
    void Observe(std::uint64_t frame,const Pose& rig){
        if(!frame||frame<current.frame||!bystander::ValidPose(rig))return;
        if(frame!=current.frame)previous=current;
        current={frame,rig};
    }
    const Pose* Prior(std::uint64_t frame)const{
        if(frame<2)return nullptr;
        for(const auto* reading:{&current,&previous})
            if(reading->frame==frame-1)return &reading->rig;
        return nullptr;
    }
    const Pose* Near(std::uint64_t frame,const Pose& host)const{
        for(const auto* s:{&current,&previous})
            if(s->frame&&frame>=s->frame&&frame-s->frame<=1&&Metres(s->rig,host)<=.30f)return &s->rig;
        return nullptr;
    }
};
struct StalkerChaseHandoff {
    std::uint64_t frame{},sequence{};
    std::uint32_t sourceUs{};
    Pose lastHost{};
    bool Place(const Pose& shown,const Pose& stock,const Pose& host,std::uint64_t draw,std::uint64_t serial,
               std::uint32_t captured,bool recentEdge,Pose& output){
        if(!draw||!serial||!bystander::ValidPose(stock)||!bystander::ValidPose(host)||
           Metres(stock,host)<=.30f){*this={};return false;}
        if(frame){
            const auto dt=static_cast<std::int32_t>(captured-sourceUs);
            if(draw<frame||draw-frame>1||serial<sequence||(serial==sequence&&dt!=0)||
               dt<0||dt>150000||Metres(lastHost,host)>.75f+20.f*static_cast<float>(dt)*.000001f){
                *this={};return false;
            }
        }else if(!recentEdge||!bystander::ValidPose(shown)||Metres(shown,host)>.30f||Metres(shown,stock)<=JumpMetres){
            return false;
        }
        output=stock;
        for(unsigned i=0;i<3;++i)output.position[i]=host.position[i];
        frame=draw;sequence=serial;sourceUs=captured;lastHost=host;
        return true;
    }
};
// Preserve the displayed origin on the first stock frame. Subsequent frames advance
// at the remote clock's bounded rate, including when there is no living host sample.
struct ReleasedMotion {
    std::uint64_t frame{},tick{};
    Pose last{};
    bool Place(const Pose& previous,const Pose& stock,std::uint64_t draw,std::uint64_t now,Pose& out){
        if(!draw||!now||!bystander::ValidPose(stock))return false;
        if(!frame){
            if(!bystander::ValidPose(previous)||Metres(previous,stock)<=1.f)return false;
            last=previous;
        }else{
            if(draw<frame||draw-frame>1||now<tick||now-tick>150){*this={};return false;}
            if(draw==frame){out=last;return true;}
            const auto gap=Metres(last,stock);
            const float limit=(std::min)(.75f,.025f*static_cast<float>(now-tick));
            if(gap<=limit){*this={};return false;}
            const float w=limit/gap;
            for(unsigned i=0;i<3;++i)last.position[i]+=(stock.position[i]-last.position[i])*w;
            last.rotation=player_math::BlendRotation(last.rotation,stock.rotation,w);
        }
        frame=draw;tick=now;out=last;return true;
    }
};
struct Return {
    bystander::Handback glide{};
    bool armed{},continuous{};
    void Arm(const Pose& from,bool verifiedHandoff=false){
        glide={};glide.from=from;armed=bystander::ValidPose(from);continuous=verifiedHandoff;
    }
    bool Draw(const Pose& target,double now,Pose& out){
        if(!armed||!bystander::ValidPose(target))return false;
        if(glide.Draw(target,now,out,continuous))return true;
        armed=false;return false;
    }
};
inline bool GuardJump(Return& glide,const Pose& displayed,const Pose& target,bool relocated,double now,Pose& out,bool* started=nullptr,bool verifiedHandoff=false){
    if(started)*started=false;
    if(relocated){glide.armed=false;return false;}
    bool armedNow=false;
    if(!glide.armed&&bystander::ValidPose(displayed)&&bystander::ValidPose(target)&&Metres(displayed,target)>JumpMetres){
        glide.Arm(displayed,verifiedHandoff);armedNow=glide.armed;
    }
    const bool drawn=glide.Draw(target,now,out);
    if(started)*started=armedNow&&drawn;
    return drawn;
}
}
