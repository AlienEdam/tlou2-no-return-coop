#pragma once
#include "pins.hpp"

namespace native_join::native_address {
inline constexpr pin::Pin ScreenQuad{pin::Module::Game,0x20029c0,32,0x80b08db3ea83ec4fULL,"ScreenQuad"};
inline constexpr pin::Pin GlyphLayout{pin::Module::Game,0x15a01e0,32,0xea45180385cc9087ULL,"GlyphLayout"};
inline constexpr pin::Pin RefreshCaret{pin::Module::Game,0x20701f0,32,0x1da7c0c1f4cf1528ULL,"RefreshCaret"};
inline constexpr pin::Pin SetAlpha{pin::Module::Game,0x1e5b4d0,32,0x8bc9d2f4981ba8f1ULL,"SetAlpha"};
inline constexpr std::array GeometryPins{ScreenQuad,GlyphLayout,RefreshCaret,SetAlpha};
}
