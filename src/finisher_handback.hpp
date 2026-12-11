#pragma once
#include "clicker_performer_pose.hpp"
#include <atomic>
#include <cstdint>

namespace standalone::r97_players {
struct KnifeReturn {
    uintptr_t actor{},control{},instance{},resource{},hierarchy{};std::uint64_t epoch{},at{};unsigned generation{};
    clicker_pose::Demand pose{};
    std::uint64_t programSerial{};bool confirmed{};
};
// The partner animation job owns the pending finisher handback.
inline std::atomic<KnifeReturn> knifeReturn{};
}
