#pragma once
#include <array>
#include <cstdint>

// Public half of the update signing key (P-256, X then Y). The private half
// stays with the project owner. All zeros means that no key has been set up,
// and then this build never looks for updates.
namespace standalone::update {
inline constexpr std::array<std::uint8_t,64> PublicKey{};
}
