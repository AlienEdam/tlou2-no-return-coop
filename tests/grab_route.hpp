// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/grab_route.hpp"
#include "reference_playback.hpp"

namespace grab_route_tests {
using namespace standalone;
namespace gr=grab_replay;
struct FaultScript:reference_playback_tests::Script {
    mutable std::array<unsigned,2> attempts{};
    bool failVictim{};
    template<class Current> bool PlayLayer(gr::Id entity,gr::Id clip,const bystander::Pose* root,float at,float blend,Current current)const{
        ++attempts[Role(entity)];
        if(failVictim&&entity==ids[0])return false;
        return Script::PlayLayer(entity,clip,root,at,blend,current);
    }
};
inline void Run(){
    gr::Publications sent;
    gr::Cast selected{{14,15,16,17,{18,19},2},31,32,33,34,{10,4,3}};
    sent.Sent(7,{16,{10,3,3},{20,21}});
    Check(sent.Available(7,selected),"struggle prevented successor");
    sent.Sent(7,{16,selected.lineage,{0,19}});
    Check(!sent.Available(7,selected)&&sent.Available(8,selected),"partial ordinary publication admitted twice");
    for(bool partial:{false,true})for(bool fading:{false,true})for(unsigned order:{0u,1u,2u}){
        gr::Receiver route;
        FaultScript api;
        for(auto& samples:api.channels)samples={{0,{}},{1,{}}};
        auto s=r232_tests::Example().move;s.victim=0;s.seconds={3.f,3.f};s.stage=41;
        bystander::ReferenceLayers layers;
        api.failVictim=partial;
        const auto draw=[&](unsigned wire){
            if(route.Retired(7,wire))return;
            if(!layers.started[1]&&!route.Claim(7,s.stage))return;
            if(layers.Draw(api,s,api.ids,{.5f,.5f},0,[]{return true;},true))layers={};
        };
        // The stop may precede the reciprocal capability, which is not
        // consulted for spending a stage. Repeat the retained START at +16
        // and a newer sample, then test END on either side of the cut.
        draw(41);api.failVictim=false;
        if(!fading)api.animated=bystander::MissingLayers;
        draw(41);draw(42);
        api.animated={.533f,.533f};draw(43);
        if(!order)layers={};
        route.Retire(7,44);
        if(order==1)layers={};
        draw(41);draw(43);
        if(order==2)layers={};
        draw(44);
        Check(api.attempts==std::array<unsigned,2>{1,1},"retained reference or phase correction repeated a command");
        Check(!route.Claim(7,41)&&route.Claim(7,45)&&route.Claim(8,1),"sequence cut leaked into a new stage or scope");
        route.FailedRelease(8);
        Check(!route.Clean(8)&&route.Clean(9),"failed control restoration authorized handoff");
    }
    std::puts("PASS r601 ordinary publication exclusion, partial reference refusal, saved START, late phase, END ordering and cleanup");
}
}
