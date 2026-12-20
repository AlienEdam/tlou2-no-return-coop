// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>
#include <cstdint>

namespace standalone::host_timing {
using Time=std::uint64_t;
using ReadClock=Time(*)(std::uintptr_t,Time,unsigned,bool&);
using StoreStamp=void(*)(Time,Time,unsigned,Time,Time,unsigned,Time,Time,std::uint32_t);
using DrawStamp=void(*)(Time,Time,unsigned,Time,Time,unsigned,Time,std::uint32_t);
inline std::atomic<bool> humanEnabled{},humanAllStates{};
using NativeHumanJob=bool(*)(std::uintptr_t,Time,unsigned,bool);
inline std::atomic<NativeHumanJob> nativeHumanJob{};
inline std::atomic<bool(*)(std::uintptr_t,Time,unsigned)> nativeInfected{};
inline std::atomic<ReadClock> readClock{};
inline std::atomic<DrawStamp> drawStamp{};
inline std::atomic<StoreStamp> storeStamp{};
}
