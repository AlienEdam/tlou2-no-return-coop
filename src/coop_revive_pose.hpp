// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace standalone::coop_revive_play {
using Id=std::uint64_t;
struct HoldInput {
    std::uint16_t previous{},button{};
    bool wasPress{},keyboard{};
    bool Read(bool press,bool hold,bool key,std::uint16_t pad){
        // The mapped press may be a single frame on Xbox/DualSense. Latch
        // only its physical control. A held stick or a second button cannot
        // keep an already-released interaction alive.
        if(press&&!wasPress){
            const auto changed=static_cast<std::uint16_t>(pad&~previous&0xf3c0);
            const auto faces=static_cast<std::uint16_t>(pad&0xf000);
            const auto candidate=changed?changed:faces;
            button=candidate&&(candidate&(candidate-1))==0?candidate:0;
            keyboard=key;
        }
        previous=pad;wasPress=press;
        if(!(pad&button))button=0;
        if(!key)keyboard=false;
        return hold||press||button||keyboard;
    }
};
enum class Motion { Free, Fall, Crawl, GiveEnter, GiveLoop, GiveFinish, ReceiveEnter, ReceiveLoop, ReceiveFinish };
using enum Motion;
inline bool Giving(Motion m){return m==GiveEnter||m==GiveLoop||m==GiveFinish;}
inline bool Receiving(Motion m){return m==ReceiveEnter||m==ReceiveLoop||m==ReceiveFinish;}
inline bool Finish(Motion m){return m==GiveFinish||m==ReceiveFinish;}
struct Tune {unsigned fallMs=700,finishMs=850;};
inline constexpr unsigned EntryMs=800,PullLeadMs=850;
struct Sequence {
    Id binding{},episode{},since{},touched{},finishedSelf{},finishedPeer{};
    Motion motion=Free;
    bool booked{};
    Motion Select(const coop_revive::View& v,Id now,const Tune& t){
        if(!v.binding||(!v.negotiated&&!v.localDown)||v.terminal){*this={};return Free;}
        if(binding!=v.binding){
            *this={};binding=v.binding;
            finishedSelf=v.localRescuedEpisode;finishedPeer=v.remoteRescuedEpisode;
        }
        const bool selfFinish=v.localRescuedEpisode>finishedSelf;
        const bool peerFinish=v.remoteRescuedEpisode>finishedPeer;
        finishedSelf=std::max(finishedSelf,v.localRescuedEpisode);
        finishedPeer=std::max(finishedPeer,v.remoteRescuedEpisode);
        if((selfFinish&&v.localRescuedEpisode==episode&&Receiving(motion))||
           (peerFinish&&v.remoteRescuedEpisode==episode&&Giving(motion))){
            if(!Finish(motion))since=now;
            motion=selfFinish?ReceiveFinish:GiveFinish;booked=true;
        }
        if(booked&&Finish(motion)&&!v.localDown&&!v.helping&&now>=since&&now-since<t.finishMs)return motion;
        // A confirmation can arrive one heartbeat after the helper dropped its hold.
        if(peerFinish&&!v.localDown&&episode==v.remoteRescuedEpisode&&touched&&now>=touched&&now-touched<1000&&motion==Free){
            motion=GiveFinish;booked=true;since=now;return motion;
        }
        const bool receive=v.negotiated&&v.localDown&&(v.beingHelped||v.restorePending);
        const bool give=v.negotiated&&!v.localDown&&v.helping;
        if(receive||give){
            const Id id=receive?v.localEpisode:v.remoteEpisode;
            const bool continuing=id==episode&&(receive?Receiving(motion):Giving(motion));
            if(!continuing){episode=id;since=now;booked=false;}
            touched=now;
            // Both owners use the same clock thresholds even when the two stock
            // clips have different lengths or one body uses its stance fallback.
            const bool pull=v.progressMs>=coop_revive::HoldMs-PullLeadMs;
            if(pull&&!Finish(motion))since=now;
            const bool entry=v.progressMs<EntryMs;
            motion=receive?(pull?ReceiveFinish:entry?ReceiveEnter:ReceiveLoop)
                          :(pull?GiveFinish:entry?GiveEnter:GiveLoop);
            return motion;
        }
        booked=false;
        if(v.localDown){
            const bool starting=episode!=v.localEpisode||motion==Free||Giving(motion);
            if(starting){since=now;episode=v.localEpisode;motion=Fall;}
            // Cancelling assistance returns straight to prone. Replaying the original fall would stand the patient up.
            if(motion!=Fall||now<since||now-since>=t.fallMs)motion=Crawl;
            return motion;
        }
        motion=Free;
        return motion;
    }
};
struct FlatAnchor { std::array<float,3> at{};float yaw{};bool valid{}; };
inline FlatAnchor Anchor(const std::array<float,3>& patient,const std::array<float,3>& rescuer,
                         float patientYaw,bool forRescuer) {
    const float dx=rescuer[0]-patient[0],dz=rescuer[2]-patient[2],length=std::hypot(dx,dz);
    if(!std::isfinite(length)||length>coop_revive::KeepMetres||!std::isfinite(patientYaw))return {};
    const float heading=length>.05f?std::atan2(dx,dz):patientYaw;
    if(!forRescuer)return {patient,heading,true};
    // Unmodified stand-alone clips are individual body halves. Avoid overlapping their roots.
    auto beside=patient;beside[0]+=.70f*std::sin(heading);beside[2]+=.70f*std::cos(heading);
    return {beside,heading+3.14159265f,true};
}
}
