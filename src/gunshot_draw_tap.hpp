#pragma once
#include <atomic>
#include <cstdint>

namespace standalone::gunshot_draw {
using Address=std::uintptr_t;
enum class CoreWrite { Before, Applied, Unverified };
using BuildCommands=Address(*)(Address,Address,Address,bool,bool&);
using InspectCommands=Address(*)(Address,Address,Address,BuildCommands);
inline std::atomic<InspectCommands> inspectCommands{};
inline std::atomic<std::uint32_t> activeMask{},deathMask{};
inline std::atomic<unsigned char> runnerFinisher{}; // bit 0 finisher/grab, bit 1 bite
}
