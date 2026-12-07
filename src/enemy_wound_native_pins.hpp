// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tw_player_inputs.hpp"
#include "retail_pins.hpp"
namespace standalone::enemy_wound_native {
using Pin=tw_player_inputs::detail::Pin;
inline constexpr std::array Pins{
    Pin{"retail actor Attack to firearm wound selection",0x3eefbc,0x19,0xed08d43277709ab6ULL},
    Pin{"character wound selection entry and empty return",0x3c1340,0xbf,0x772323d93618e999ULL},
    Pin{"candidate registration by definition and authored name",0x3bca40,0x4a,0x6409b99a6e7f0bf7ULL},
    Pin{"registered firearm wound entry built from resource and table",0x3bab57,0x147,0x184bb83699bcea6eULL},
    Pin{"per-character injury comparison and selected call",0x3be3eb,0x480,0x3367e06ad9f409aaULL},
    Pin{"character wound application and returned result",0x3be960,0x160,0x4d25a6291b14df5fULL},
    Pin{"application result and body-region transitions",0x3bf1ff,0x180,0xc96439cc519adee8ULL},
    Pin{"complete character wound result",0x3bfffc,0x5a,0x6998e225020b496cULL},
    Pin{"select exact gore asset inside a typed gore table",0x13b9520,0x4c,0x2b2bd9214a34aff4ULL},
    Pin{"find typed local gore asset for the model",0x13b9570,0x10e,0x6b9cfeaa5116add2ULL},
    Pin{"named wound application entry and checked actor",0x3c1c90,0x190,0xbf2d9d4eac55693eULL},
    Pin{"named wound rebuilds descriptor on the local body",0x3c1e20,0x20c,0xbda4604ad6c10bd6ULL},
    Pin{"scripted helper optional detach notice after named call",0x3c2017,0x88,0xc353b09d889dfb88ULL},
    Pin{"appearance-specific source table lookup and registration",0x3bacc8,0x180,0x3b22ee85eb5d60f5ULL},
    Pin{"second accepted model-specific source appearance branch",0x3baf25,0x1a8,0xcc50febb5778f64fULL},
    Pin{"stock gore region definition selection",0x3bb830,0x100,0xf25fc7ebab34e747ULL},
    Pin{"skin collision region index for the selected wound",0x1e04c00,0x6a,0x8f0efef1c700938ULL},
    Pin{"typed model reference and appearance tables",0x152f620,0x145,0x21d3196f23baf456ULL},
    Pin{"resolve linked character model table list",0x152e100,0x34,0x792fdb84430b704aULL},
    Pin{"owner and stock descriptor use fourteen grade pairs",0x3b8a00,0x7d,0xa1d1738f8ecefe4bULL},
    Pin{"physical hit constructor",0x394c10,0x40,0x6219ea208f952211ULL},
    Pin{"bound actor frame to world orientation and offset",0x133db30,0x112,0xa7fb8a0de78cd044ULL},
};
inline bool Verify(std::uintptr_t base){
    return pin_match::Matches(base,retail::gunshot::NpcWound)&&
        std::all_of(Pins.begin(),Pins.end(),[base](const Pin& p){return tw_player_inputs::detail::Matches(base,p);});
}
}
