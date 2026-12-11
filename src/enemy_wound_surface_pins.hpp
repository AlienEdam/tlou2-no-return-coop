#pragma once
#include "tw_player_locator.hpp"
#include "audio_identity.hpp"

namespace standalone::enemy_wound_surface {
namespace loc=tw_player_locator;
using Ptr=std::uintptr_t;
using Pin=tw_player_inputs::detail::Pin;
inline constexpr Ptr SpawnRva=0x1b5eb70;
// The attached branch submits the stored impact frame at stock source line 90.
inline constexpr Ptr ImpactSpawnReturn=0x1e86749;
inline constexpr std::array Pins{
    Pin{"attached and detached impact frame selection",0x1e8662c,0x11d,0x663bdc2f5abb9f23ULL},
    Pin{"wound particle manager",SpawnRva,0x2b5,0x3099a64eeaaed111ULL},
    Pin{"material particle parameters",0x1b5d2b0,0x23b,0xb5bb87464a18d2c7ULL},
    Pin{"material authored overrides",0x1b5d4f0,0x318,0x815c52e63033c2ecULL},
    Pin{"detached surface stamp manager",0x1d042e0,0x370,0x8d7a652d05f9c704ULL},
    Pin{"native surface world pose",0x133db30,0x112,0xa7fb8a0de78cd044ULL},
    Pin{"native parent check",0x133e2e0,0x18,0x3fc3c1effe818ff1ULL},
    Pin{"physics material dictionary",0x1650490,0x13b,0x907bb02782a05d4bULL},
    Pin{"typed bullet/decal selection",0x11a4770,0xf7,0x5e43b607ced74f12ULL},
    Pin{"accepted CPU stamp emission",0x1b54570,0x299,0x0b307030f84f978bULL},
    Pin{"decal manager final stamp",0x1d045df,0x2f,0xa3e68a506799a5f6ULL},
    Pin{"loaded particle dictionary",0x207e140,0x80,0x1221acb4e79f0424ULL},
    Pin{"worker source group handle lookup",0x191ae80,0x100,0x10ee8b68803caed6ULL},
    Pin{"worker source slot acquisition",0x1b62bd0,0x64,0x183cc1f137252415ULL},
    Pin{"particle collision projects onto the actual mesh",0x1b64713,0x60,0xa7b25a3e3866a130ULL},
    loc::ParentConstructor,loc::FrameConstructor
};
inline bool Verify(Ptr base){
    return base&&std::all_of(Pins.begin(),Pins.end(),[base](const Pin& pin){return tw_player_inputs::detail::Matches(base,pin);});
}
// The parent table is indexed with 32 bits by retail even though only 16 bits are valid.
inline bool FrameParentReadable(Ptr frame,Ptr table){
    struct Key {std::uint32_t index,generation;};
    Key key{};Ptr parent{};std::uint32_t generation{};
    std::array<std::uint8_t,0x50> bytes{};std::array<std::uint8_t,32> head{};
    using namespace r15_audio::identity;
    return frame&&table&&Read(frame,bytes)&&Read(frame+8,key)&&key.index<=UINT16_MAX&&
        Read(table+sizeof(parent)*key.index,parent)&&(!parent||(Read(parent+0x40,generation)&&
        (generation!=key.generation||Read(parent,head))));
}
} // namespace standalone::enemy_wound_surface
