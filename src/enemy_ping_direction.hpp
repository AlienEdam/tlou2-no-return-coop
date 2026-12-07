#pragma once
#include "enemy_ping_voice.hpp"
#include "enemy_ping_wire.hpp"
#include "lib/join-run/control.hpp"
#include "player_pose_math.hpp"
#include <optional>

namespace standalone::ping_voice {
// The peer's signed presence contains its physical root, sampled every 50 ms.
// Match its incarnation in host/guest order before using it as the listener.
inline std::optional<native_join::Body> Listener(const enemy_ping::Room& room,const native_join::Presence& here,
                                                 const native_join::Presence& peer,Id received,Id now){
    if(!room.directionalMarks||!room.Ready(now)||!received||LocalObservationAge(now,received)>250||
       !peer.bodyReady||peer.client!=room.link.host||peer.fxIncarnation!=room.bodies[room.link.host?1:0]||
       here.scene!=native_join::Scene::Encounter||here.place.start!=room.link.run||
       !native_join::SamePlace(here.scene,here.place,peer.scene,peer.place))return {};
    return peer.body;
}

inline Direction Classify(const native_join::Body& listener,const std::array<float,3>& target){
    if(!native_join::ValidBody(listener))return Direction::Unknown;
    for(float coordinate:target)
        if(!std::isfinite(coordinate)||std::abs(coordinate)>100000.f)return Direction::Unknown;
    const auto& p=listener.v;
    const float dx=target[0]-p[0],dy=target[1]-p[1],dz=target[2]-p[2];
    const float ground=std::hypot(dx,dz);
    // A storey change needs at least 2 m and 45 degrees of elevation. Ignore
    // sub-half-metre horizontal bearings where a small root shift flips the call.
    if(std::abs(dy)>=2.f&&std::abs(dy)>=ground)return dy>0.f?Direction::Above:Direction::Below;
    if(ground<.5f)return Direction::Unknown;

    const auto forward=player_math::Rotate({p[4],p[5],p[6],p[7]},{0.f,0.f,1.f,0.f});
    if(std::hypot(forward[0],forward[2])<.01f)return Direction::Unknown;
    const float ahead=dx*forward[0]+dz*forward[2];
    // In the retail XZ plane the listener's right is (-forward.z, forward.x).
    const float right=dz*forward[0]-dx*forward[2];
    // The four horizontal sectors are 90 degrees each. Diagonals belong
    // to front or behind. Both projections have the same scale.
    if(std::abs(ahead)>=std::abs(right))return ahead>=0.f?Direction::Front:Direction::Behind;
    return right>0.f?Direction::Right:Direction::Left;
}
}
