#pragma once
#include <cstdint>

namespace standalone {
// Scoped by the caller's room and roster occurrence. A body address is a
// current observation of the life, never part of its identity.
struct PlaybackLife {
    std::uintptr_t handle{};
    std::uint32_t generation{};
    std::uint64_t entity{};
    bool operator==(const PlaybackLife&)const=default;
    explicit operator bool()const{return handle&&generation&&entity;}
};
}
