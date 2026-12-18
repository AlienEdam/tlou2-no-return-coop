// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "bystander_pair.hpp"
#include "playback_options.hpp"
#include "grab_route.hpp"

namespace standalone::bystander {
inline bool UsesReference(const Frame& f){return playback_options::reference.load(std::memory_order_relaxed)&&f.referencePhases.has_value();}
inline bool UpdateReferenceEnd(LayerPhases& retained,bool sameCast,bool sampled,const LayerPhases& observed){
    if(!sameCast){retained=MissingLayers;return false;}
    if(!sampled||!std::ranges::all_of(observed,[](float v){return v>=0.f&&v<=1.f;}))return false;
    retained=observed;return true;
}
struct ReferenceLayers {
    std::array<ClipRoot,2> curves{};
    std::array<bool,2> started{};
    LayerPhases phases=MissingLayers;
    Roots world{};
    unsigned placedMask{};

    template<class Script>
    const char* Prepare(const Script& api,const Stage& stage,const std::array<Id,2>& entities,
                        const LayerPhases& owner,float age){
        if(!ValidPose(stage.reference)||!std::isfinite(age)||age<0||age>.15001f)return "reference expired";
        for(unsigned role=0;role<2;++role){
            if(!(owner[role]>=0&&owner[role]<=1))return "signed phase missing";
            if(!Duration(api.Seconds(entities[role],stage.clips[role])))return "observer clip unavailable";
            phases[role]=(std::min)(1.f,owner[role]+age/stage.seconds[role]);
            const auto sample=[&](float phase,Pose& out){return api.Aligned(entities[role],stage.clips[role],{},phase,out);};
            if(!curves[role].World(stage.reference,phases[role],sample,world[role]))return "clip align channel unavailable";
        }
        return nullptr;
    }
    template<class Script,class Current>
    const char* Draw(const Script& api,const Stage& stage,const std::array<Id,2>& entities,
                     const LayerPhases& owner,float age,Current current,grab_replay::Receiver* once=nullptr,Id scope=0,Id wire=0){
        placedMask=0;
        if(const auto* why=SourceRefusal(stage))return why;
        const bool positionOnly=once&&!started[0]&&!started[1]&&once->ResumeReference(scope,stage,wire);
        if(once&&!positionOnly&&!started[1]&&!once->Available(scope,stage))return "grab clip already submitted";
        if(const auto* why=Prepare(api,stage,entities,owner,age))return why;
        if(!positionOnly)for(unsigned role:{1-stage.victim,stage.victim}){
            const auto live=api.CurrentPhase(entities[role],stage.clips[role]);
            if(once&&started[role]){
                if(!live)return "victim layer lost";
                continue;
            }
            if(!started[role]||!live||std::abs(*live-phases[role])*stage.seconds[role]>.04f){
                const auto ready=[&]{
                    return !once||role==stage.victim||once->Claim(scope,stage,wire);
                };
                if(!current()||!api.PlayLayer(entities[role],stage.clips[role],&stage.reference,phases[role],0.f,current,ready))
                    return "signed layer refused";
                started[role]=true;
            }
        }
        for(unsigned role=0;role<2;++role){
            if(!current()||!api.Place(entities[role],world[role]))return "role locator refused";
            placedMask|=1u<<role;
        }
        return current()?nullptr:"performer changed";
    }
};
}
