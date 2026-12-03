#pragma once
#include <array>
#include <atomic>
#include <cstdint>

namespace standalone::guest_combat {
struct HitWrites {
    std::atomic<std::uintptr_t> component{};
    std::atomic<std::uint64_t> other{},ours{};
};
inline std::array<HitWrites,128> hostWrites{};
inline thread_local std::uintptr_t issuingComponent{};
struct ScopedDebit {
    std::uintptr_t prior{issuingComponent};
    explicit ScopedDebit(std::uintptr_t component){issuingComponent=component;}
    ~ScopedDebit(){issuingComponent=prior;}
};
inline void ObserveHostDebit(std::uintptr_t component){
    if(!component)return;
    for(auto& watch:hostWrites)if(watch.component.load(std::memory_order_acquire)==component){
        if(issuingComponent==component)++watch.ours;else ++watch.other;
    }
}
}
