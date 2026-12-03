#pragma once
#include "enemy_root_follow.hpp"

namespace standalone::infected_navigation {
using Pose=enemy_roots::Pose;
using Clock=enemy_roots::Clock;
// Both Shipyard spawn journals bind this spawner to infected-clicker.
inline constexpr Clock ClickerSpawner=0x77ffa853a54d9ac7ULL;

// The stock navigation job returns a world-space locator. The next physics update
// consumes this result even when an animation job already placed the visible actor.
struct Playback {
    Pose last{},native{};
    std::array<float,3> residual{};
    Clock at{},nativeAt{};
    std::uint32_t sourceUs{};
    bool hasSource{},driving{};

    void Released(const Pose& stock,Clock now){
        if(!nr_enemy::pose::Finite(stock)){*this={};return;}
        native=stock;nativeAt=now;driving=false;
    }
    void Recovered(const Pose& verified,Clock now,std::uint32_t source){
        *this={};last=verified;at=now;sourceUs=source;hasSource=true;
    }
    bool Accepts(std::uint32_t source)const{
        return !hasSource||static_cast<std::int32_t>(source-sourceUs)>=0;
    }
    bool Recent(Clock now)const{return driving&&now>=at&&now-at<=100;}

    Pose Advance(const Pose& target,Clock now,std::uint32_t source){
        Pose out=target;
        if(nativeAt&&now>=nativeAt&&now-nativeAt<300){
            const auto fraction=static_cast<float>(now-nativeAt)/300.f;
            for(unsigned i=0;i<3;++i)out.position[i]=std::lerp(native.position[i],target.position[i],fraction);
        }
        // Carry the unused part of a short correction into the next step. A long
        // break or a four-metre discontinuity starts at the new host position.
        if(at&&now>=at&&now-at<500){
            const auto elapsed=static_cast<float>((std::min)(now-at,Clock{100}));
            const float decay=std::exp(-elapsed/80.f);
            Pose candidate=out;
            for(unsigned i=0;i<3;++i){
                residual[i]*=decay;
                if(std::fabs(residual[i])>=10.f)residual[i]=0;
                candidate.position[i]+=residual[i];
            }
            const float distance=enemy_roots::Distance(last,candidate);
            if(distance>=4.f){residual={};}
            else if(distance>.35f){
                for(unsigned i=0;i<3;++i)
                    residual[i]=last.position[i]+(candidate.position[i]-last.position[i])*(.35f/distance)-out.position[i];
            }
        }else residual={};
        for(unsigned i=0;i<3;++i)out.position[i]+=residual[i];
        out.position[3]=1;last=out;at=now;sourceUs=source;hasSource=driving=true;
        return out;
    }
};
} // namespace standalone::infected_navigation
