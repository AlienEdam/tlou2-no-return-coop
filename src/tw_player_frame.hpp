// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "lib/join-run/native_memory.hpp"
#include "retail_pins.hpp"
#include "third_party/minhook/include/MinHook.h"

namespace standalone::tw_player_frame {
using Tick=void(__fastcall*)() noexcept;
inline constexpr std::uintptr_t Pattern=0x2b78fd,Call=Pattern+0x51,Stock=0x1c4cd80;
inline constexpr std::array<retail::Pin,3> Pins{{
    {Pattern,0xf20ea90560dc8814ULL},{Call,0xaa878877f1c1ebd8ULL},{Stock,0xbe645f383e3dc4b3ULL}
}};
extern "C" {
    inline Tick TwPlayerFrameBefore{};
    inline std::uintptr_t TwPlayerFrameStock{};
    void TwPlayerFrameDispatch();
}
inline Tick movement{},serviceReplicaFrames{};
inline void __fastcall Before() noexcept {
    static thread_local bool active=false;
    const auto error=GetLastError();
    if(!active&&movement){
        active=true;
        movement();
        if(serviceReplicaFrames)serviceReplicaFrames();
        active=false;
    }
    SetLastError(error);
}
inline bool Prepare(std::uintptr_t base,Tick tick){
    // boot.cpp hooks before the CALL at the matched pattern +0x51. Use
    // that exact call, leaving its containing function and the stock callee
    // intact. Only this call site invokes the standalone movement tick.
    if(!base||!tick)return false;
    for(const auto& pin:Pins)if(!retail::Matches(base,pin))return false;
    movement=tick;TwPlayerFrameBefore=&Before;TwPlayerFrameStock=base+Stock;
    return MH_CreateCallHook(reinterpret_cast<void*>(base+Call),reinterpret_cast<void*>(TwPlayerFrameStock),
                             reinterpret_cast<void*>(&TwPlayerFrameDispatch))==MH_OK;
}
}
