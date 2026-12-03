#pragma once
// Method6 r24: infected attack stages started on P2's copies (generated from the pinned SID database): runner/stunner/
// shambler/stalker/clicker swing or sweep names, INCLUDING the approach/opening stages (-enter, -idle, -idle-enter), and none of
// hit/struggle/grab/bite/kill/finisher/sync/wall/contextual/supine/prone/taunt/squeeze/trap/counter/miss. The r19-r21 hangs on
// entry stages were the ProcessMgr deadlock that r23 guards (process_lock.hpp); r22 had held these stages, so copies slid.
// r89: plus the infected combo windups (-combo-enter) whose -combo-swing is an attack stage (gen_combo_enters.py; r88: P2 never
// started them, so its game saw no incoming attack during a combo windup).
#include <algorithm>
#include <array>
#include <cstdint>
#include "contact_audio.hpp"

namespace nr_enemy::interaction {
inline constexpr std::array<std::uint64_t,90> AttackMoves{
    0x04f459fc096eeddbULL,0x0677e62a24430d69ULL,0x09fb8fc5557ba51bULL,0x0c02fe819695ce5cULL,
    0x0ccc8fdff17e9f1fULL,0x1014ed6c96bc0d9fULL,0x116a658b989c8210ULL,0x11b010e901cb958bULL,
    0x16e3fcb48484dd92ULL,0x1bd2bef566933d9dULL,0x21199f2a11c993d5ULL,0x2326b6658db2a8f0ULL,
    0x23dc86d5924c4e36ULL,0x2593b8c3d3cb6aefULL,0x2c64be24ae99b940ULL,0x30d7a88a715780eaULL,
    0x314cfeff650b5efcULL,0x33716d16b7d55bf4ULL,0x3495f44ac4c27f40ULL,0x37435f4c69a984b0ULL,
    0x393339ca89654531ULL,0x3dbf2ea3590b5b4cULL,0x3eeffabdefe3b1f3ULL,0x4028f377411fb699ULL,
    0x41ac240e2760a689ULL,0x41d57fd89e7b8360ULL,0x45d2e2489f6ba583ULL,0x47e83685417cb440ULL,
    0x48726a7cd24c41cbULL,0x48ebb3dfdceac2d1ULL,0x4aed4f23624aaeaeULL,0x4c1158076d819e56ULL,
    0x4f0fbf524eb5cc69ULL,0x52b6502474d3830eULL,0x5771dde51b8a3c62ULL,0x57dc7d149a8c7262ULL,
    0x5d377598f0f227fcULL,0x5ddbc369556b8ed2ULL,0x5e84faa50b47a433ULL,0x6576622a53459674ULL,
    0x6705d54599c97b34ULL,0x67550b2064b61befULL,0x68e865becaa27f24ULL,0x69544574eecbac3fULL,
    0x69def8e42d3d0aa2ULL,0x6c0eff788a6872a7ULL,0x6e0bf92fefed1e6cULL,0x6f270fc09dea15abULL,
    0x6f61c921d16cfba5ULL,0x7269f88a73286476ULL,0x78d0f1617d6d9b9eULL,0x79f206032b726513ULL,
    0x7c97d21b6518ec29ULL,0x7cd5306369fc0f4fULL,0x7dea655e764fd1e1ULL,0x7e8b661182a0456eULL,
    0x8047a8f6266e4928ULL,0x84aeb0379eb760a3ULL,0x853a3c012fd776ddULL,0x865c895c41dc6dd7ULL,
    0x86de2152368141ecULL,0x876487bc46c87b0eULL,0x8bb7f6044577ad54ULL,0x92716cd049d5e33cULL,
    0x96df32386602672dULL,0x97fce4b9e79e3266ULL,0x98956e90dab44540ULL,0x9ea5c2943c8ed24aULL,
    0xa5f84c606206c2a6ULL,0xa660caf10af65bc3ULL,0xadf8f715b08c0fb6ULL,0xb3d2439ff4f499d2ULL,
    0xb86258404f1fe512ULL,0xb8bdf5fe18447515ULL,0xb95b3c9ad7f94698ULL,0xbcb3723ffe2af5a5ULL,
    0xbcea214bd977deb5ULL,0xc4430a53e32aa624ULL,0xc67a280704ac2862ULL,0xc81ec7315a56e424ULL,
    0xc8cd2d2d01a7fa86ULL,0xd6c1766b77db7d59ULL,0xd92959f0d95eb674ULL,0xdb1412edfb593802ULL,
    0xdfa2ba6576015fd1ULL,0xed7e59841bc70ff2ULL,0xee0e6d19f0e9b6beULL,0xee38594e36115ff5ULL,
    0xf2b22bb03d598abdULL,0xfdeb2005dd285053ULL
};
inline constexpr bool SporeStage(std::uint64_t sid){
    using nr_contact_audio::Cue;
    return sid==Cue("shambler-standing-explode")||sid==Cue("shambler-stand-explode-chained")||
        sid==Cue("shambler-explode-moving-charge")||sid==Cue("shambler-explode-moving-explode");
}
inline bool AttackMove(std::uint64_t sid){return SporeStage(sid)||std::binary_search(AttackMoves.begin(),AttackMoves.end(),sid);}
}
