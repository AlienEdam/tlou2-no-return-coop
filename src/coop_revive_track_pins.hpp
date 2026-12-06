#pragma once
#include "tw_player_inputs.hpp"
namespace standalone::revive_tracks {
using Pin=tw_player_inputs::detail::Pin;
inline constexpr std::array<Pin,7> Pins{{
    {"ordered skeleton retarget table getter",0x14f0610,0x33,0x7da7e709a67bd7b7ULL},
    {"full-body clip sampler and source skeleton lookup",0x169b1ab,0xc1,0x02b1dddf9acfbc7fULL},
    {"retarget requires segment masks and joint map",0x169b557,0x76,0x06f82fea7aab98d2ULL},
    {"ordered raw-channel locator translation scale",0x160aea2,0x3a,0x0fcf3bc919fc0bcbULL},
    {"construct stock donor package want",0x1ab41e0,32,0x75d1db900a6b2f05ULL},
    {"retain stock donor package want",0x1af3430,32,0x63f0abc58be502c2ULL},
    {"query stock donor package residency",0x1a511b0,32,0x1127d39e4ef0b6ceULL}
}};
inline bool Verify(std::uintptr_t image){
    return std::all_of(Pins.begin(),Pins.end(),[&](const auto& p){return tw_player_inputs::detail::Matches(image,p);});
}
}
