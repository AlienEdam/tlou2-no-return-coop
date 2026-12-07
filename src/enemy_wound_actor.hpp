#pragma once
#include "audio_identity.hpp"
#include "lib/join-run/body.hpp"

namespace standalone::enemy_wound_actor {
namespace id=r15_audio::identity;

// Attack events, material queries and physical-seat globals can point through different
// handle slots to the same actor. The generation lives on the actor, not on the slot.
inline id::Body ResolveHandle(id::Ptr field){
    struct Handle {id::Ptr slot{};std::uint32_t generation{},reserved{};};
    Handle first{},last{};id::Ptr actor{},again{};
    if(!id::Read(field,first)||!first.slot||!first.generation||!id::Read(first.slot+8,actor)||!actor)return {};
    const auto body=id::BodyOf(actor);
    if(!body||first.generation!=body.generation||!id::Read(first.slot+8,again)||again!=actor||
       !id::Read(field,last)||last.slot!=first.slot||last.generation!=first.generation||id::Resolve(body)!=actor)return {};
    return body;
}

// GetWorldPose accumulates a fourth position lane for a parented frame. Only XYZ and
// the unit quaternion describe a world transform. Never divide metric XYZ by this lane.
inline bool CanonicalPose(native_join::Body& pose){
    if(!std::isfinite(pose.v[3]))return false;
    pose.v[3]=1.f;
    return native_join::ValidBody(pose);
}
}
