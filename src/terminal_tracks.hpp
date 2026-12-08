#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>

namespace standalone::terminal_tracks {
// Both registered clips must belong to the same retail killing animation.
// Slot zero is the authored initiator. Runtime checks bind both registered actors.
using Pair = std::array<std::uint64_t,2>;
inline constexpr Pair pairs[] = {
#include "terminal_tracks.inc"
};
inline bool Matches(const Pair& clips){
    return std::binary_search(std::begin(pairs),std::end(pairs),clips);
}
template<class Available>
const char* MissingRole(const Pair& clips,Available available){
    if(!Matches(clips))return nullptr;
    if(!available(0,clips[0]))return "finisher player role clip unavailable on observer";
    if(!available(1,clips[1]))return "finisher infected role clip unavailable on observer";
    return nullptr;
}
}
