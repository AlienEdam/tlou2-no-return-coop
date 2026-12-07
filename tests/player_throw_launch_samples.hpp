#pragma once
#include <array>

namespace throw_launch_samples {
using Vector=std::array<float,3>;
struct Launch {Vector origin,velocity;};
inline constexpr Launch Host{{-24.f,2.5f,48.f},{-11.f,3.25f,-1.5f}};
inline constexpr Launch Guest{{104.f,-6.25f,28.f},{9.f,-7.5f,-5.f}};
}
