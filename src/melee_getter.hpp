#pragma once
// r217 (GOAL 59): call a melee-controller getter only on a character.
// Retail characters keep it at vtable slot +0xe90. NPCs (infected and humans) share
// 0x4d1c90 and the player class uses 0xec5d40. Weapons and other engine objects have
// shorter vtables, so their +0xe90 holds data (0x200 on one weapon class) or an unrelated
// method (another weapon class). r216 called it on a pistol's animation job and crashed.
#include <atomic>
#include <cstdint>
namespace standalone::melee_getter {
inline constexpr std::uintptr_t Slot=0xe90,NpcGetter=0x4d1c90,PlayerGetter=0xec5d40;
// r218: the player class keeps its melee participants getter at the next slot.
inline constexpr std::uintptr_t ParticipantsSlot=0xe98,PlayerParticipants=0xec5d60;
inline constexpr std::uintptr_t NpcControllerAction=0x623810;
inline std::atomic<std::uint64_t> refused{};
inline std::atomic<std::uint64_t> lastRefusedTable{};
// Offline tests dispatch through a fake vtable to a test function. Production never sets it.
inline std::atomic<std::uintptr_t> testGetter{};
inline bool Known(std::uintptr_t game,std::uintptr_t getter){
    if(!getter)return false;
    if(game&&(getter==game+NpcGetter||getter==game+PlayerGetter))return true;
    return getter==testGetter.load(std::memory_order_relaxed);
}
// A refusal reads as "unreadable" at the caller. It records the refused vtable as an
// image offset (0 when the table lies outside the game image).
inline bool Allow(std::uintptr_t game,std::uintptr_t table,std::uintptr_t getter){
    if(Known(game,getter))return true;
    refused.fetch_add(1,std::memory_order_relaxed);
    lastRefusedTable.store(game&&table>=game&&table-game<0x10000000?table-game:0,std::memory_order_relaxed);
    return false;
}
}
