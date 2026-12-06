// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive.hpp"

namespace standalone::coop_revive_play {
enum class RingMode { Hidden, Bleeding, Helping };
struct ReviveMarker {
    unsigned seat{};
    coop_revive::Id episode{};
    RingMode mode{};
    float fraction{};
    explicit operator bool()const{return mode!=RingMode::Hidden;}
};
inline ReviveMarker MarkerFor(const coop_revive::View& view,bool partnerPresent){
    if(!view.binding||view.terminal||(!view.localDown&&(!view.remoteDown||!partnerPresent)))return {};
    const auto seat=view.localDown?0u:1u;
    const auto episode=seat?view.remoteEpisode:view.localEpisode;
    if(!episode)return {};
    if(view.patientRestoring)return {seat,episode,RingMode::Helping,1.f};
    if(!view.markerRemainingMs||view.markerRemainingMs>coop_revive::InitialBleedMs)return {};
    if(partnerPresent&&view.negotiated&&(seat?view.helping:view.beingHelped)){
        return {seat,episode,RingMode::Helping,std::min(view.progressMs,coop_revive::HoldMs)/float(coop_revive::HoldMs)};
    }
    const auto window=coop_revive::EpisodeWindow(episode);
    return {seat,episode,RingMode::Bleeding,std::min(view.markerRemainingMs,window)/float(window)};
}
}
