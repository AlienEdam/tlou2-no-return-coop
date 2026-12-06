// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tw_player_inputs.hpp"

namespace standalone::partner_flashlight {
using Pin=tw_player_inputs::detail::Pin;
inline constexpr Pin OwnerOn{"player-flashlight-on?",0xaad660,0xed,0x780810169c223218ULL};
inline constexpr Pin Reticle{"camera-through-reticle-locator",0x40b6a0,0x1af,0x7fd3c8c8a3ffcd0aULL};
inline constexpr Pin Rotation{"get-locator-rotation",0xd44d90,0x102,0xe1a25e6adeea7c87ULL};
inline constexpr Pin SpawnContainer{"FlashlightContainer spawn",0xaac560,0x151,0xbcd5444c53f4c95aULL};
inline constexpr Pin SetOn{"Flashlight absolute switch",0xaaf760,0x1ee,0x776a67e66658e755ULL};
inline constexpr Pin Remove{"deferred process retirement by handle",0x1341480,0x34,0xad705d2911b2ba58ULL};
inline constexpr Pin Define{"light definition lookup",0x1356d60,0x1f5,0x1b461fa165ebdb61ULL};
inline constexpr Pin Source{"set Flashlight world source",0xaaefd0,0xb0,0x525074eda3834578ULL};
inline constexpr Pin Direction{"set Flashlight world direction",0xaaef10,0xb9,0xd78b7583ca11b3beULL};
inline constexpr std::array<Pin,12> Pins{{OwnerOn,Reticle,Rotation,SpawnContainer,SetOn,Remove,Define,Source,Direction,
    {"player-flashlight-on? registration",0x1182e0,0x50,0x932bfd12e5236856ULL},
    {"camera-through-reticle-locator registration",0x80230,0x50,0xb0fa48c88243d5e3ULL},
    {"get-locator-rotation registration",0x150260,0x50,0x328776532f1aacd1ULL}}};
inline constexpr Pin LightFrame{"Flashlight job owner lookup and pool registration",0xaafd10,0xc1,0xba65209bf3330d4dULL};
inline constexpr Pin FrameResolver{"stock parent-composed world strap position",0x133db30,0x112,0xa7fb8a0de78cd044ULL};
inline constexpr std::array FramePins{
    LightFrame,FrameResolver,
    Pin{"flashlight consumes its current owner strap world pose",0xaafe5a,0x14,0xd2b310877e0d196dULL},
    Pin{"active lamp consumes owner source and direction",0xab0ad7,0x76,0xe0c6640eb5336044ULL},
    Pin{"alternate lamp path consumes same frame overrides",0xab1e92,0x72,0x1f74551014d8de32ULL},
    Pin{"light clears both overrides when a frame completes",0xab231f,0x28,0xe75330273886df07ULL},
    Pin{"living non-player light job update",0xaafca0,0x64,0x3c5f986ac658f060ULL},
    Pin{"second non-player light job update",0xab25e0,0x70,0x56787c1a02449f07ULL},
    Pin{"physical local player's dedicated slot update",0xb9e510,0x10f,0xc09b9093745de9c0ULL},
    Pin{"extra player projection is limited to row zero",0x3fee62,0x6b,0xe09426d508d6b7bdULL}
};
inline bool VerifiedFrames(std::uintptr_t base){
    return base&&std::all_of(FramePins.begin(),FramePins.end(),[base](const Pin& pin){return tw_player_inputs::detail::Matches(base,pin);});
}
inline constexpr std::array ProjectionPins{
    Pin{"first scene snapshot copies the complete solved flashlight bank",0x2a2044,0x23,0xa5818340dc812dd2ULL},
    Pin{"second scene snapshot copies the complete solved flashlight bank",0x2a42a4,0x23,0xb59a097de86394cbULL},
    Pin{"renderer selects the scene copy",0x3fea55,0x2b,0x63de95b795da2a6eULL},
    Pin{"renderer requires an active registered projection",0x3feb15,0x11,0xfa5f1ac060c5d2f8ULL},
    Pin{"cone reads the copied world origin and direction",0x3fec61,0x44,0x7d90a1dad83775b8ULL},
    Pin{"cone descriptor receives the world origin and direction",0x3fed1f,0xa,0x7acbb91c0a6e87abULL},
    Pin{"submit the primary cone descriptor",0x3ff406,0x15,0xdcdedcf75577de86ULL},
    Pin{"renderer advances between separate lighting rows",0x3ffb07,0x16,0x14e33649dc79a95cULL}
};
inline bool VerifiedProjection(std::uintptr_t base){
    return base&&std::all_of(ProjectionPins.begin(),ProjectionPins.end(),[base](const Pin& pin){return tw_player_inputs::detail::Matches(base,pin);});
}
inline bool Verified(std::uintptr_t base){
    return std::all_of(Pins.begin(),Pins.end(),[base](const Pin& pin){return tw_player_inputs::detail::Matches(base,pin);});
}
}
