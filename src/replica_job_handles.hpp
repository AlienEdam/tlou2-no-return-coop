#pragma once
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>

namespace standalone::replica_jobs {
// Each bit denotes one of the 32 published enemy slots. The first byte normally
// rules out a job or identifies one slot. Even colliding handles take at most
// eight indexed loads and one exact comparison, independent of the roster.
class EnemyHandles {
    std::array<std::array<std::atomic<std::uint32_t>,256>,8> bytes{};
    std::array<std::atomic<std::uintptr_t>,32> handles{};
    static std::uintptr_t Digits(std::uintptr_t slot){return std::rotr(slot,3);}
public:
    static constexpr unsigned Missing=32;
    // Single publisher under enemy_animation::mapLock. Change only affected keys.
    void Set(unsigned i,std::uintptr_t slot){
        const auto old=handles[i].load(std::memory_order_relaxed);
        if(old==slot)return;
        const auto bit=std::uint32_t{1}<<i;
        auto removed=Digits(old),added=Digits(slot);
        for(auto& digit:bytes){
            if(old)digit[removed&255].fetch_and(~bit,std::memory_order_release);
            if(slot)digit[added&255].fetch_or(bit,std::memory_order_release);
            removed>>=8;added>>=8;
        }
        handles[i].store(slot,std::memory_order_release);
    }
    unsigned Find(std::uintptr_t slot) const {
        if(!slot)return Missing;
        auto digits=Digits(slot);
        auto mask=bytes[0][digits&255].load(std::memory_order_acquire);
        for(unsigned n=1;mask&&(mask&(mask-1))&&n<bytes.size();++n){
            digits>>=8;mask&=bytes[n][digits&255].load(std::memory_order_acquire);
        }
        if(!std::has_single_bit(mask))return Missing;
        const auto i=static_cast<unsigned>(std::countr_zero(mask));
        return handles[i].load(std::memory_order_acquire)==slot?i:Missing;
    }
};
inline EnemyHandles enemies;
inline std::atomic<std::uintptr_t> partner{};
}
