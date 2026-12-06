// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstdint>

namespace standalone::revive_tracks {
struct Root { float x,y,z,yaw; };
struct Clip {
    std::uint64_t sid;
    std::uint32_t source,hierarchy;
    std::uint16_t frames;
    float fps;
    const std::uint8_t* data;
    std::uint32_t bytes;
    const Root* roots;
    std::uint16_t rootCount;
};
}
