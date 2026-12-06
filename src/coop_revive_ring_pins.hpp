// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "enemy_ping_stock_pins.hpp"

namespace standalone::coop_revive_ring::retail {
inline constexpr unsigned ChildPath=0x1e895a0;
inline constexpr unsigned ChildPathRegistration=0x240c50;
inline constexpr unsigned StockBuddyDown=0x2109b90;
inline constexpr unsigned StockBuddyDownRegistration=0x26e1b0;
inline constexpr unsigned Progress=0x1e8dc20;
inline constexpr unsigned ProgressRegistration=0x2424b0;
inline constexpr unsigned Tint=0x1e8e810;
inline constexpr unsigned TintRegistration=0x242870;
inline constexpr unsigned Transform=0x1e8af90;
inline constexpr unsigned TransformRegistration=0x241510;
inline constexpr unsigned Scale=0x1e8d210;
inline constexpr unsigned ScaleRegistration=0x242190;
inline constexpr unsigned ProgressCast=0x1f5d810;
inline constexpr unsigned ApplyScale=0x2003770;
inline constexpr unsigned ClampDefault=0x2054618;
inline constexpr unsigned ProjectWidget=0x2055033;
inline constexpr unsigned ProjectClamped=0x13af490;
inline constexpr unsigned ClampPoint=0x13ab610;
inline constexpr unsigned ApplyPalette=0x1e5cd80;
inline constexpr std::array Pins{
    tw_player_inputs::detail::Pin{"ChildPath",ChildPath,0x24b,0x58ac45c3dc65c047ULL},
    tw_player_inputs::detail::Pin{"ChildPathRegistration",ChildPathRegistration,0x50,0x1dbd9438382ac324ULL},
    tw_player_inputs::detail::Pin{"StockBuddyDown",StockBuddyDown,0x173,0xc9603a311c2dcb11ULL},
    tw_player_inputs::detail::Pin{"StockBuddyDownRegistration",StockBuddyDownRegistration,0x50,0xf751514500e2d9f5ULL},
    tw_player_inputs::detail::Pin{"Progress",Progress,0x13d,0xb95fe15762fc496eULL},
    tw_player_inputs::detail::Pin{"ProgressRegistration",ProgressRegistration,0x50,0xfb23ee6ef0f4d538ULL},
    tw_player_inputs::detail::Pin{"Tint",Tint,0x147,0x3e5df8b876aafebfULL},
    tw_player_inputs::detail::Pin{"TintRegistration",TintRegistration,0x50,0x18101ee49be17844ULL},
    tw_player_inputs::detail::Pin{"Transform",Transform,0x10b,0x571f448998568ce7ULL},
    tw_player_inputs::detail::Pin{"TransformRegistration",TransformRegistration,0x50,0x643aa69a37798227ULL},
    tw_player_inputs::detail::Pin{"Scale",Scale,0xc2,0xabd61844a41c7093ULL},
    tw_player_inputs::detail::Pin{"ScaleRegistration",ScaleRegistration,0x50,0xa32fb8a308c9b296ULL},
    tw_player_inputs::detail::Pin{"ProgressCast",ProgressCast,0x2d,0x4c7b106229fc7104ULL},
    tw_player_inputs::detail::Pin{"ApplyScale",ApplyScale,0x10,0x1964895e0aefdf55ULL},
    tw_player_inputs::detail::Pin{"ClampDefault",ClampDefault,0xc0,0x659fe8d5cf8b1e78ULL},
    tw_player_inputs::detail::Pin{"ProjectWidget",ProjectWidget,0xa1,0xe0b87c171fab0400ULL},
    tw_player_inputs::detail::Pin{"ProjectClamped",ProjectClamped,0x22e,0x40f913147aba2d9cULL},
    tw_player_inputs::detail::Pin{"ClampPoint",ClampPoint,0x1f2,0xc9cc34212b9fdb23ULL},
    tw_player_inputs::detail::Pin{"ApplyPalette",ApplyPalette,0x13b,0xa9a932b66de22271ULL},
};
inline bool Verify(std::uintptr_t image){
    return enemy_ping_stock::retail::Verify(image)&&std::all_of(Pins.begin(),Pins.end(),
        [&](const auto& pin){return tw_player_inputs::detail::Matches(image,pin);});
}
}
