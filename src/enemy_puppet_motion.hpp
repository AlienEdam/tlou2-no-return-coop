#pragma once
#include "enemy_root_follow.hpp"
#include "ordinary_locator.hpp"
#include "enemy_copy_decisions.hpp"

namespace standalone::enemy_puppet {
using Pose=enemy_roots::Pose;
using Id=std::uint64_t;

struct Playback {
    Id frame{},at{},sequence{},arrival{},blendAt{};
    std::uint32_t captured{};
    float intervalMs=33.f;
    Pose start{},shown{};
    enemy_roots::HostMotion continuity{};
    Decision last=Decision::Hold;
    // The two locomotion callbacks and the presenter consume exactly one pose per render.
    // The packet clock follows NetPlayer::PushState / InterpAlpha. Rebase each new
    // destination on the evaluated rig, including its orientation, before spending the limit.
    Decision Draw(const Pose& rig,const enemy_roots::Sample* host,Id serial,Id received,Id draw,Id now){
        if(frame==draw&&frame)return last;
        const bool continuous=frame&&draw==frame+1&&now>=at&&now-at<=150;
        const Id elapsed=continuous?now-at:0;
        if(!continuous)*this={};
        const bool ordered=host&&(!sequence||serial>sequence||
            (serial==sequence&&host->capturedUs==captured));
        const bool current=ordered&&(!sequence||serial==sequence||
            (received>=arrival&&static_cast<std::int32_t>(host->capturedUs-captured)>0));
        const auto source=ordinary_locator::SelectRootSource(true,false,current,false,ordinary_locator::CopyMotion::Puppet);
        frame=draw;at=now;
        if(source==ordinary_locator::RootSource::PuppetHold){
            shown=rig;start=rig;blendAt=now;last=Decision::Hold;
            return last;
        }
        if(serial!=sequence){
            if(sequence){
                const auto interval=std::clamp(received-arrival,Id{8},Id{200});
                intervalMs=.8f*intervalMs+.2f*static_cast<float>(interval);
            }
            start=rig;blendAt=now-elapsed;
            sequence=serial;arrival=received;captured=host->capturedUs;
            if(continuity.Observe(*host,now)){
                shown=host->body;last=Decision::Spatial;
                return last;
            }
        }
        const float alpha=(std::min)(1.f,static_cast<float>(now-blendAt)/intervalMs);
        Pose target=host->body;
        for(unsigned i=0;i<3;++i)target.position[i]=start.position[i]+alpha*(target.position[i]-start.position[i]);
        target.rotation=tw_movement::detail::Slerp(start.rotation,target.rotation,alpha);
        shown=enemy_roots::Approach(rig,target,elapsed);
        last=Decision::Follow;
        return last;
    }
};
}
