// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

namespace standalone::clicker_reaction {
// The owner supplies the wound controller's flags and a bounded remaining time.
struct NativeWindow {
    unsigned flags{},milliseconds{};
    static constexpr unsigned mask=0x181e00,limit=30000;
    bool Valid()const{return (flags&mask)&&milliseconds&&milliseconds<=limit;}
    NativeWindow Aged(std::uint64_t age)const{
        return Valid()&&age<milliseconds?NativeWindow{flags,milliseconds-static_cast<unsigned>(age)}:NativeWindow{};
    }
};
}
