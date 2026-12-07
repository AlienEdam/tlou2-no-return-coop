#pragma once
#include "breakable_glass.hpp"
#include "player_shot_events.hpp"

namespace standalone::breakables {
inline Seat BoundSeat(const player_shots::HideoutGroundScope& snapshot,Id now){
    const auto& context=snapshot.context;
    if(!snapshot.bodies||!snapshot.incarnation||!context.peerIncarnation||!context.Fresh(now)||
       LocalObservationAge(now,snapshot.bodyAt)>500)return {};
    const bool host=context.link.host;
    return {{context.link.hostBoot,context.link.joinBoot,host?snapshot.incarnation:context.peerIncarnation,
        host?context.peerIncarnation:snapshot.incarnation,context.rules,context.place,context.scene},host};
}
inline void SetRoom(bool paired,Id now){
    channel.Bind(paired?BoundSeat(player_shots::channel.BoundBodies(),now):Seat{},now);
}
}
