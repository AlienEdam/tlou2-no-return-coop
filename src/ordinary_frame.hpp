#pragma once
#include <atomic>
#include <cstdint>

namespace standalone::ordinary_transition {
using Clock=std::uint64_t(*)();
inline std::atomic<Clock> frameClock{};
inline std::uint64_t Frame(){const auto read=frameClock.load();return read?read():0;}
}
