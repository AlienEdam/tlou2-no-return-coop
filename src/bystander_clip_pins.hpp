#pragma once
#include "tw_player_inputs.hpp"

namespace standalone::bystander::clips {
using Pin=tw_player_inputs::detail::Pin;
enum Call : unsigned {Expected,Animate,Allocate,Stop,Length,SetLocator,GetPhase,World};
inline constexpr std::array<Pin,8> Pins{{
    {"get-channel-locator-from-ap-ref",0xd42130,32,0x18bed1d130d631a4ULL},
    {"animate_",0x1879350,32,0xa5aaae95cd951e7aULL},
    {"#%alloc-array",0x14b62d0,32,0xcda825955cc73e33ULL},
    {"stop-animating",0x1880000,32,0x3c22594d7d39bd56ULL},
    {"get-animation-duration",0x187b610,32,0xe327a8a9ba6a7603ULL},
    {"set-object-locator",0xd5b8c0,32,0xc8972fba6c73cdf8ULL},
    {"get-animation-phase",0x187bd70,32,0x3c22e94d7d3ab206ULL},
    {"world locator of BoundFrame",0x133db30,32,0x409a6291ccc05f06ULL}
}};
inline bool Verify(std::uintptr_t base){
    return std::all_of(Pins.begin(),Pins.end(),[&](const auto& pin){return tw_player_inputs::detail::Matches(base,pin);});
}
}
