// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstdint>

namespace standalone::enemy_ping_hud {
struct CoverProbe {float side,up,radius;};
// Camera-relative endpoints at 60 m. The centre and narrow silhouette probes share the
// original reticle origin and first-hit collision mask, including world geometry.
inline constexpr std::array<CoverProbe,5> CoverProbes{{
    {0,0,.25f}, {0,0,.025f}, {0,.65f,.025f}, {-.45f,0,.025f}, {.45f,0,.025f}}};
struct ProbeHit {std::uint64_t object{};bool checked{};};
enum class UnderReticle { World,Hostile,ExcludedActor };
struct CoverChoice {std::uint64_t object{};unsigned probe{};};
template<class Classify>
CoverChoice CoveredTarget(const std::array<ProbeHit,CoverProbes.size()>& hits,Classify classify){
    // Prefer the object visible at the crosshair. A broad cast may touch an adjacent enemy first.
    if(!hits[1].checked)return {};
    if(hits[1].object){const auto type=classify(hits[1].object);
        if(type==UnderReticle::Hostile)return {hits[1].object,1};
        if(type==UnderReticle::ExcludedActor)return {};
    }
    // A broad hit can be on an adjacent actor. All completed silhouette probes must agree.
    CoverChoice candidate{};
    for(unsigned i:{0u,2u,3u,4u}){
        const auto& hit=hits[i];if(!hit.checked)return {};
        if(!hit.object||classify(hit.object)!=UnderReticle::Hostile)continue;
        if(candidate.object&&candidate.object!=hit.object)return {};
        if(!candidate.object)candidate={hit.object,i};
    }
    return candidate;
}
}
