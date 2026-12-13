#pragma once
#include <bit>
#include <cstdint>

namespace standalone::tw_player_pose {

// A masked blend combines a base (d1) with an overlay (d2) and publishes
// into d3. Retail's 0x0F copies the entire pose AND its joint masks from
// d1 to d2. A plain blend unions masks, even with overlay weight zero.
inline std::uint32_t KeepBlendBase(const std::uint32_t* blend, std::uint32_t* out, bool missingNumberedBody=false) {
    if (missingNumberedBody && std::bit_cast<float>(blend[5]) > 0.f) return 0;
    const auto base = blend[1];
    const auto overlay = blend[2];
    const auto destination = blend[3];
    // The native emitter selects one of its two inputs. For a third slot
    // the retail blend's empty-input and normal paths disagree on where
    // they publish. The caller can retain the preceding good frame.
    if (destination != base && destination != overlay) return 0;
    // The native emitter reserves four words. Its unused tail word keeps
    // 64-bit operands in later commands aligned.
    out[0] = (4u << 16) | 0x0fu;
    out[1] = base;
    out[2] = destination;
    out[3] = 0;
    return 4;
}

}
