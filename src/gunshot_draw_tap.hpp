#pragma once
#include <atomic>
#include <cstdint>

namespace standalone::gunshot_draw {
using Address=std::uintptr_t;
using BuildCommands=Address(*)(Address,Address,Address,bool,bool&);
using InspectCommands=Address(*)(Address,Address,Address,BuildCommands);
inline std::atomic<InspectCommands> inspectCommands{};
inline std::atomic<std::uint32_t> activeMask{};
}
