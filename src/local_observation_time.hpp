#pragma once
#include <cstdint>

namespace standalone {
// Both times come from this process's uptime clock. A producer can post an observation
// after a consumer timestamps its pass but before that consumer acquires the snapshot.
constexpr std::uint64_t LocalObservationAge(std::uint64_t now,std::uint64_t observed){
    return now>=observed?now-observed:0;
}
}
