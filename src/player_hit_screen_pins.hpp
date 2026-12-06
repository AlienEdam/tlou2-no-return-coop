#pragma once
#include "partner_melee_camera.hpp"
#include "lib/run-join/encounter-start/pins.hpp"

namespace standalone::player_feedback::screen {
using ImagePin=encounter_start_pin::Target;
inline constexpr std::array ImagePins{
    ImagePin{"damage screen override native object and method",0x154490,0x1a,0xd2bfbcc8558c07ceULL},
    ImagePin{"damage screen override registered script symbol",0x1544b0,0x30,0xea60bbebf00d8d87ULL},
    ImagePin{"damage screen VM push and success",0xd52fdd,0x43,0x229dc80d0871045fULL},
    ImagePin{"melee hit callback saves both participant names",0xeda6e7,0x45,0x3756ee1f10aef45dULL},
    ImagePin{"melee hit passes the six original arguments",0xeda784,0x1e,0x363d555eeea8b558ULL},
    ImagePin{"ticked hit resolves current actor and defender",0xee240a,0x5e,0xe9dfbe69421bd113ULL},
    ImagePin{"ticked hit passes six original arguments",0xee24d8,0x22,0xf3bacd10a0d1ce0aULL}
};
// The parent already verifies the common fast VM ABI, event rows and adapter.
inline bool Verified(std::uintptr_t base){
    for(const auto& p:ImagePins)if(!enemies::Matches(base,p))return false;
    for(const auto& p:partner_melee_camera::Pins)if(!enemies::Matches(base,p))return false;
    return true;
}
}
