#pragma once
#include "enemy_wound_fiber.hpp"
#include <array>
#include <atomic>
#include <cstdint>

namespace standalone::guest_combat {
struct HitWrites {
    std::atomic<std::uintptr_t> component{};
    std::atomic<std::uint64_t> other{},ours{};
};
inline std::array<HitWrites,128> hostWrites{};
inline enemy_wound_fiber::ReplayIdentity issuingComponent;
struct ScopedDebit {
    enemy_wound_fiber::ReplayIdentity::Scope owner;
    explicit ScopedDebit(std::uintptr_t component):owner(issuingComponent,component){}
};
inline void ObserveHostDebit(std::uintptr_t component){
    if(!component)return;
    for(auto& watch:hostWrites)if(watch.component.load(std::memory_order_acquire)==component){
        if(issuingComponent==component)++watch.ours;else ++watch.other;
    }
}
}
