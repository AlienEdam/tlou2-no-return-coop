// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>
#include <cstdint>
#include <string_view>
#include <array>

namespace standalone::playback_options {
inline std::atomic<bool> rescueApproachAssist{true};
inline std::atomic<bool> reference{}, ownerRoot{}, rescueHostDecides{}, grabKillRelay{};
using HoldReader=bool(*)(std::uintptr_t,std::uint64_t);
inline std::atomic<HoldReader> referenceHold{};
inline bool Holds(std::uintptr_t actor,std::uint64_t now){
    if(!reference.load(std::memory_order_relaxed))return false;
    const auto read=referenceHold.load(std::memory_order_acquire);
    return read&&read(actor,now);
}
inline void Configure(std::wstring_view pair, std::wstring_view root, std::wstring_view alias){
    reference.store(pair == L"reference");
    ownerRoot.store((root.empty() ? alias : root) == L"owner");
}
}
