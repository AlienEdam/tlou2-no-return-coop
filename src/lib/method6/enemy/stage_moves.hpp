#pragma once
// Method6 r22 (from r21 probe 3): infected attack SWING stages (generated from the pinned SID database): runner/stunner/shambler/stalker
// names with swing/sweep and none of enter/hit/struggle/grab/bite/kill/finisher/sync/wall/contextual/supine/prone/charge/
// taunt/idle/squeeze/trap/counter/miss. Every in-call hang so far was an entry ("-enter") move; probe 3 started two runner
// swing stages on original infected (P1 defender): both returned in under 70 ms and played (evidence r21-probe3/private-evidence/run1).
#include <algorithm>
#include <array>
#include <cstdint>

namespace nr_enemy::interaction {
inline constexpr std::array<std::uint64_t,38> StageMoves{
    0x04f459fc096eeddbULL,0x116a658b989c8210ULL,0x16e3fcb48484dd92ULL,0x2326b6658db2a8f0ULL,
    0x2c64be24ae99b940ULL,0x33716d16b7d55bf4ULL,0x393339ca89654531ULL,0x4028f377411fb699ULL,
    0x45d2e2489f6ba583ULL,0x48726a7cd24c41cbULL,0x48ebb3dfdceac2d1ULL,0x4c1158076d819e56ULL,
    0x5771dde51b8a3c62ULL,0x57dc7d149a8c7262ULL,0x5e84faa50b47a433ULL,0x67550b2064b61befULL,
    0x69544574eecbac3fULL,0x69def8e42d3d0aa2ULL,0x78d0f1617d6d9b9eULL,0x79f206032b726513ULL,
    0x7c97d21b6518ec29ULL,0x7cd5306369fc0f4fULL,0x7dea655e764fd1e1ULL,0x8047a8f6266e4928ULL,
    0x865c895c41dc6dd7ULL,0x876487bc46c87b0eULL,0x8bb7f6044577ad54ULL,0x97fce4b9e79e3266ULL,
    0x98956e90dab44540ULL,0xb86258404f1fe512ULL,0xb95b3c9ad7f94698ULL,0xbcea214bd977deb5ULL,
    0xc4430a53e32aa624ULL,0xd6c1766b77db7d59ULL,0xd92959f0d95eb674ULL,0xdb1412edfb593802ULL,
    0xdfa2ba6576015fd1ULL,0xee0e6d19f0e9b6beULL
};
inline bool StageMove(std::uint64_t sid){return std::binary_search(StageMoves.begin(),StageMoves.end(),sid);}
}
