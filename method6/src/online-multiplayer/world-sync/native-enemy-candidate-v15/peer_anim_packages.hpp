#pragma once
// r56: animation packages of the other player's character that this PC lacks, handed from NoReturnEncounterJoin (which sees
// the missing clips in the copy's animation job, clip_miss_log.hpp) to NoReturnOnline (which holds a native package want
// for each, appearance.hpp PeerAnimPackages, the r41 infected-melee call). Join exports NoReturnJoinPeerAnimPackages(),
// returning this block. Join only appends: it reserves an index with `reserved`, writes the name, then sets ready[index] to 1.
// A name never changes after its ready flag is set. NoReturnOnline only reads.
#include <windows.h>
#include <cstdint>

namespace nr_peer_anim {
inline constexpr LONG Version=1;
inline constexpr unsigned MaxPackages=16,NameBytes=64;
struct Block {
    volatile LONG version;
    volatile LONG reserved;
    volatile LONG ready[MaxPackages];
    std::uint32_t kilobytes[MaxPackages];
    char names[MaxPackages][NameBytes];
};
using Export=const Block*(__fastcall*)();
inline constexpr const char* ExportName="NoReturnJoinPeerAnimPackages";
} // namespace nr_peer_anim
