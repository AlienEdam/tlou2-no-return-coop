#pragma once
#include <array>

namespace recorded_molotov_launches {
using Vector=std::array<float,3>;
struct Launch {Vector origin,velocity;};
// Recorded owner and peer values agree at the precision of the game logs.
inline constexpr Launch Host{{0.4f,2.7f,-258.7f},{-12.9f,2.5f,-0.6f}};
inline constexpr Launch Guest{{1061.6f,-8.0f,188.4f},{12.1f,-9.9f,-7.9f}};
// Target coordinates, impact poses, fire lifetime and damage are synthetic
// when supplied by a fixture; the captured launches contain none of them.
}
