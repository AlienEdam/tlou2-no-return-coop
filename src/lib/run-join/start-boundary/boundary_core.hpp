#pragma once
#include <array>
#include <cstdint>

namespace start_boundary {
inline constexpr std::uintptr_t SetterRva=0x104c440,ManagerRva=0x4162cd0;
inline constexpr std::array<std::uint8_t,9> SetterBytes{0x48,0x89,0x51,0x60,0x4c,0x89,0x41,0x68,0xc3};
using Setter=void(__fastcall*)(void*,std::uint64_t,std::uint64_t);
template<class Read> bool OriginalSetter(std::uintptr_t game,Read read) {
    std::array<std::uint8_t,9> a{},b{};
    return read(game+SetterRva,a) && a==SetterBytes && read(game+SetterRva,b) && a==b;
}
template<class Observe> void Forward(Setter original,void* manager,std::uint64_t runTemplate,
    std::uint64_t structure,Observe observe) {
    // All requests, including unknown managers/callers, retain their exact
    // original arguments and one invocation on the engine's calling thread.
    // The observer never creates a run, calls the VM or replaces any IDs.
    observe(false);original(manager,runTemplate,structure);observe(true);
}
}
