#pragma once
#include <cstdint>
namespace nr_contact {
inline constexpr std::uint64_t Switchblade=0xc7774a1b137f27cdULL, AbbyFists=0x6ac05fba9c921900ULL;
inline constexpr bool KnownWeapon(std::uint64_t id){return id==Switchblade||id==AbbyFists;}
}
