#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>

namespace standalone::terminal_tracks {
// Both registered clips must belong to the same retail killing animation.
// The stage carries the order of the two performers independently.
using Pair = std::array<std::uint64_t,2>;
inline constexpr Pair pairs[] = {
#include "terminal_tracks.inc"
};
inline bool Matches(Pair clips){
    if(clips[1]<clips[0])std::swap(clips[0],clips[1]);
    return std::binary_search(std::begin(pairs),std::end(pairs),clips);
}
}
