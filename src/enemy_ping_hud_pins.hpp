#pragma once
#include "tw_player_inputs.hpp"
namespace standalone::enemy_ping_hud::retail {
using Binding = tw_player_inputs::detail::Binding;
enum Native { Aim, Button, Reticle, Vector, Offset, Cast, Hit, Frame, Color, Highlight, Count };
// Both the complete script wrapper and its named registration must match the supported executable.
inline constexpr std::array<Binding, Count> Bindings{{
    {{"player-is-aiming?",0xca12e0,0x39,0x56d5d9a8768ee995ULL},
     {"player-is-aiming? registration",0x13d7a0,0x50,0xb81337d6e868671eULL}},
    {{"joypad-command-active?",0xd4c710,0xf6,0xf2d7726147df4e36ULL},
     {"joypad-command-active? registration",0x152a50,0x50,0xafcca38740e9c686ULL}},
    {{"camera-through-reticle-locator",0x40b6a0,0x1af,0x7fd3c8c8a3ffcd0aULL},
     {"camera-through-reticle-locator registration",0x80230,0x50,0xb0fa48c88243d5e3ULL}},
    {{"alloc-vector",0xd521c0,0x175,0xf1513862aa6abd37ULL},
     {"alloc-vector registration",0x154080,0x50,0xe81a00995d2c30f8ULL}},
    {{"offset-locator",0xd529f0,0x1c6,0xc9de02d4d72e440aULL},
     {"offset-locator registration",0x154350,0x50,0x73c8109fd7dc387eULL}},
    {{"kick-spherecast",0x20430b0,0x49c,0xefbc0502ba50f31dULL},
     {"kick-spherecast registration",0x25f5d0,0x50,0x9a7418b1987dd6b2ULL}},
    {{"wait-raycast-get-object",0x2047fb0,0x33b,0x79444ae026728548ULL},
     {"wait-raycast-get-object registration",0x2602a0,0x50,0x21f7109e0f741ca5ULL}},
    {{"get-current-frame-count",0xd42670,0x23,0x22f2624f073622d4ULL},
     {"get-current-frame-count registration",0x14f1d0,0x50,0xc592e3f610a87947ULL}},
    {{"alloc-color",0xd519f0,0x16e,0xe56268132ea152bbULL},
     {"alloc-color registration",0x153ea0,0x50,0x447c900953be45afULL}},
    {{"character-highlight",0xd39210,0xf1,0x2c88e8c75e16364aULL},
     {"character-highlight registration",0x14c690,0x50,0xb7039b6a1408a5b8ULL}},
}};
}
