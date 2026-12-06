// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tw_player_inputs.hpp"

namespace standalone::coop_revive_interact {
using Pin=tw_player_inputs::detail::Pin;
inline constexpr unsigned Project=0xf7c710,FindWidget=0x1e54850,Cast=0xf57ac0,ApplyStyle=0x2054d80;
inline constexpr unsigned Refresh=0xf58c10,SetText=0x201a720,Alpha=0x1e5b4d0,HudOwner=0x1f21500;
inline constexpr unsigned SetVisible=0x1e5ced0;
inline constexpr std::array Pins{
    Pin{"build stock joint-attached interaction",Project,0x153,0x4076bdb4f7e7909fULL},
    Pin{"construct the stock interaction request",0x87bb50,0x114,0xd450097afe4b548dULL},
    Pin{"interaction manager and three-part cache lookup",0xf7c870,0x6a,0xa663b5a1ef916202ULL},
    Pin{"world interaction widget cache",FindWidget,0x17b,0xbd6af8f860b0c787ULL},
    Pin{"interaction widget type",Cast,0x26,0xf9fb353271d65ddfULL},
    Pin{"world interaction style",ApplyStyle,0x23,0x790d2aad3b163c94ULL},
    Pin{"refresh action glyph and label",Refresh,0x2420,0xee4543ae6fd4edbdULL},
    Pin{"set literal widget text",SetText,0xad,0xb403568f32429fdaULL},
    Pin{"set action-label container visibility",SetVisible,0xd7,0xbd5b8fef3b49e834ULL},
    Pin{"current HUD",HudOwner,0x31,0x3599ecefc12230ffULL},
    Pin{"interaction opacity",Alpha,0x63,0xdb55d3504b4bb5e7ULL}
};
inline bool Verify(std::uintptr_t image){
    return image&&std::all_of(Pins.begin(),Pins.end(),[&](const auto& p){return tw_player_inputs::detail::Matches(image,p);});
}
}
