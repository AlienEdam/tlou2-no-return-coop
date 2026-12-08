#pragma once
#include "victim_roots.hpp"

namespace standalone::victim_roots {
// The sender's actor generations and the locally resolved actors have separate lifetimes.
struct SwingOriginTrack {
    Id scope{},episode{},wire{},root{};
    Pair pair{};
    std::uint32_t infectedGeneration{},defenderGeneration{};
    bool ended{};
    bool Accept(Id room,const Move& move,const Pair& current){
        if(!room||!move.swingOrigin||!move.swingOrigin->Valid()||!move.serial||!move.episode||
           !r97_melee::TimedRunnerSwing(move)||move.episode>move.serial)return false;
        const auto& origin=*move.swingOrigin;
        const bool same=scope==room&&episode==move.episode;
        if(scope==room&&wire>=move.serial)return false;
        if(same){
            if(ended||root!=r97_melee::RootName(move)||current.enemy!=pair.enemy||current.peer!=pair.peer||
               current.attacker!=pair.attacker||current.defender!=pair.defender||
               infectedGeneration!=origin.infectedGeneration||defenderGeneration!=origin.defenderGeneration)return false;
        }else if(move.ended||move.phase.index||move.serial!=move.episode)return false;
        *this={room,move.episode,move.serial,r97_melee::RootName(move),current,origin.infectedGeneration,origin.defenderGeneration,move.ended};
        return true;
    }
};
// At a native transition the locator can lead the displayed role. Qualify its
// translation and facing independently against the last evaluated rig.
inline unsigned KnifeComponents(const r97_roots::Pose& body,const r97_roots::Pose& drawn,unsigned role){
    if(role>=2||!r97_commands::ValidRoot(body)||!r97_commands::ValidRoot(drawn))return 0;
    auto position=body;position.rotation=drawn.rotation;
    auto facing=body;facing.position=drawn.position;
    const unsigned bits=(pair_alignment::SamePlayerPose(position,drawn,.09f,.99144486f)?1u:0u)|
                        (pair_alignment::SamePlayerPose(facing,drawn,.09f,.99144486f)?2u:0u);
    return bits<<(2*role);
}
inline r97_roots::Pose KnifeTarget(const r97_roots::Pose& target,const r97_roots::Pose& local,unsigned role,unsigned mask){
    const unsigned components=(mask>>(2*role))&3u;
    return {components&1u?target.position:local.position,components&2u?target.rotation:local.rotation};
}
inline std::optional<r97_roots::Pose> SwingPlacement(const nr_enemy::Pose& local,const r97_melee::SwingOrigin& origin){
    if(!origin.Valid()||!nr_enemy::Valid(local))return {};
    const auto world=[](const nr_enemy::Pose& p){
        return r97_roots::Pose{{p.position[0],p.position[1],p.position[2],1},p.rotation};
    };
    const auto from=world(local),to=world(origin.world);
    r97_roots::Pose delta{};
    if(!pair_alignment::Relative(from,to,delta)||!pair_alignment::Valid(delta)||
       pair_alignment::SamePlayerPose(from,to,.0144f,.99862953f))return {};
    return to;
}
}
