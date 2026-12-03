#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace standalone::player_shot_muzzle {
// Retail weapon-art.bin includes three lists per firearm and separately keyed
// suppressor overrides. These are all distinct nonzero authored muzzle groups.
inline constexpr std::array<std::uint64_t,14> Groups{
    0x0b9db9a9de879cf1ULL,0x2203e551895bbe14ULL,0x31f0d39f8a39f72dULL,0x449968cf75ddfb82ULL,
    0x67a1abc34280738eULL,0x7ae2db9fd46e0b58ULL,0x7befc3194b2e5965ULL,0x99894320c022bfb8ULL,
    0xb3b237e44b1dbd45ULL,0xb3b83ed89926710bULL,0xc677c7f8f66190b1ULL,0xe692c681e563b2f9ULL,
    0xf405842b9d862f06ULL,0xf5882fa0ea45cb69ULL};
inline constexpr bool Authored(std::uint64_t sid){return std::binary_search(Groups.begin(),Groups.end(),sid);}
}
