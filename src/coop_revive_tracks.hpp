// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive_track_types.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <span>

namespace standalone::revive_tracks {
struct Catalogue {
    std::span<const Clip> clips;
    const std::array<std::array<unsigned,2>,3>& stageRoles;
};
Catalogue Assets();
using Choice=std::uint16_t;
inline constexpr float Pi=3.14159265359f;
inline constexpr Choice ProneHelper=0x8000,UnknownHelper=0x8001;
struct DonorRequest {
    std::uintptr_t registry{},manager{};
    std::uint64_t nextCheck{},nextWant{};
    bool retained{},ready{};
    template<class Reset,class Want,class Loaded,class Resident> void Poll(std::uint64_t now,std::uintptr_t reg,
            std::uintptr_t mgr,Reset reset,Want want,Loaded loaded,Resident resident){
        if(!reg||!mgr)return;
        if(registry!=reg||manager!=mgr){*this={};registry=reg;manager=mgr;reset();}
        if(now<nextCheck)return;
        if(!retained&&now>=nextWant){retained=want();nextWant=now+2000;}
        ready=loaded()&&resident();
        nextCheck=now+(ready?2000:200);
    }
};
inline Choice Facing(float dx,float dz,float helperYaw,bool prone){
    if(!std::isfinite(dx)||!std::isfinite(dz)||!std::isfinite(helperYaw)||std::hypot(dx,dz)>3.f)return 0;
    if(prone)return ProneHelper;
    const float yaw=std::remainder(std::hypot(dx,dz)<.2f?helperYaw:std::atan2(dx,dz),2.f*Pi);
    return static_cast<Choice>(1+std::lround((yaw+Pi)*(32766.f/(2.f*Pi))));
}
inline bool Standing(Choice choice){return choice&&choice<ProneHelper;}
inline float FacingYaw(Choice choice){return (choice-1)*(2.f*Pi/32766.f)-Pi;}
inline float Seconds(const Clip& c){return c.frames>1&&c.fps>0.f?(c.frames-1)/c.fps:0.f;}
inline bool Valid(const Clip& c){
    return c.sid&&c.source&&c.hierarchy&&c.data&&c.bytes>=0x28&&c.roots&&c.rootCount&&
        c.fps>=10.f&&c.fps<=120.f&&Seconds(c)>0.f&&Seconds(c)<30.f;
}
inline bool Valid(const Root& p){
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::isfinite(p.yaw)&&
        std::hypot(p.x,p.z)<=4.f&&std::abs(p.y)<=2.f;
}
inline Root Blend(Root a,Root b,float t){
    return {std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),std::lerp(a.z,b.z,t),
        a.yaw+std::remainder(b.yaw-a.yaw,2.f*Pi)*t};
}
inline Root At(const Clip& clip,float phase){
    const auto frame=std::clamp(phase,0.f,1.f)*(clip.rootCount-1);
    const auto index=static_cast<unsigned>(frame),next=(std::min)(index+1,unsigned(clip.rootCount-1));
    return Blend(clip.roots[index],clip.roots[next],frame-index);
}
inline float LocatorScale(bool directHierarchy,std::optional<float> ordered){
    if(!ordered)return directHierarchy?1.f:0.f;
    return std::isfinite(*ordered)&&*ordered>0.f?*ordered:0.f;
}
inline Root AtScale(Root local,float scale){
    return {local.x*scale,local.y*scale,local.z*scale,local.yaw};
}
inline Root World(Root anchor,Root local){
    const float c=std::cos(anchor.yaw),s=std::sin(anchor.yaw);
    return {anchor.x+local.x*c+local.z*s,anchor.y+local.y,anchor.z-local.x*s+local.z*c,anchor.yaw+local.yaw};
}
enum Stage : unsigned { Enter,Loop,Finish };
struct Sample {Stage stage{};unsigned id[2]{};float phase[2]{};};
struct Plan {
    std::array<std::array<unsigned,2>,3> ids{}; // helper, then patient
    std::array<float,3> duration{};
    Sample AtTime(const Catalogue& assets,float hold,float exit=-1.f)const{
        const auto stage=exit>=0.f?Finish:hold<duration[Enter]?Enter:Loop;
        const float t=stage==Finish?exit:stage==Enter?hold:std::fmod((std::max)(0.f,hold-duration[Enter]),duration[Loop]);
        Sample result{stage};
        for(unsigned i=0;i<2;++i){
            const auto id=ids[stage][i];const auto seconds=Seconds(assets.clips[id]);
            result.id[i]=id;
            // The two preceding halves hold 90 ms before each reference seam.
            const auto at=stage==Finish?t:(std::min)(t,(std::max)(0.f,duration[stage]-.09f));
            result.phase[i]=std::clamp(at/seconds,0.f,1.f);
        }
        return result;
    }
};
inline std::optional<Plan> Prepare(const Catalogue& assets){
    Plan p;
    p.ids=assets.stageRoles;
    for(unsigned stage=0;stage<3;++stage)for(auto id:p.ids[stage]){
        if(id>=assets.clips.size()||!Valid(assets.clips[id]))return {};
        p.duration[stage]=(std::max)(p.duration[stage],Seconds(assets.clips[id]));
    }
    return p;
}
}
