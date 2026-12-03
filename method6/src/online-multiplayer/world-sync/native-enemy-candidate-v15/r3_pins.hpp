#pragma once
namespace nr_r3_pin {
struct Pin {std::uintptr_t rva;std::uint64_t hash;unsigned bytes;};
inline constexpr Pin SpawnProcess{0x14cd790,0x272fe2fc3de246dfULL,96};
inline constexpr Pin PlayAttached{0x1eee910,0x66b352e220057858ULL,96};
inline constexpr Pin NpcTakeDamage{0x64ca50,0xf696a998df5e9416ULL,96};
}
