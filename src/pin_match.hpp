#pragma once
#include "start_report.hpp"
#include <cstring>

namespace standalone::pin_match {
using Bytes = std::span<const std::uint8_t>;
struct Pin {
    const char* name;
    std::uintptr_t rva;
    std::size_t size;
    std::uint64_t expected;
};
inline std::uint64_t Hash(Bytes bytes) {
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (auto byte : bytes) hash = (hash ^ byte) * 0x100000001b3ULL;
    return hash;
}
// Only the startup worker supplies a disk-verified image. Other callers,
// including isolated verification fixtures, retain strict byte matching.
using Matcher = bool (*)(std::uintptr_t, Pin);
inline thread_local Matcher startup{};
inline bool Strict(std::uintptr_t address, std::size_t size, std::uint64_t expected) {
    __try { return Hash({reinterpret_cast<const std::uint8_t*>(address), size}) == expected; }
    __except (1) { return false; }
}
// For optional recorders: exact bytes or nothing. A mismatch is never recorded
// as a startup failure and leaves no pin behind.
inline thread_local Matcher optional{};
inline bool Untouched(std::uintptr_t base, Pin pin) {
    if (optional) return optional(base, pin);
    return base && pin.size && Strict(base+pin.rva, pin.size, pin.expected);
}
inline bool Matches(std::uintptr_t base, Pin pin) {
    if (startup) return startup(base, pin);
    if (base && pin.size && pin.rva <= UINTPTR_MAX-base && pin.size-1 <= UINTPTR_MAX-base-pin.rva &&
        Strict(base+pin.rva, pin.size, pin.expected)) return true;
    start_report::Note(pin.rva, pin.size);
    return false;
}
}
