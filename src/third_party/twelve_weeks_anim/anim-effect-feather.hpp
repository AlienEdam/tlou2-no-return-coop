// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

struct FeatherEffectBounds { float min, max; };

namespace feather_effect_detail {
inline constexpr FeatherEffectBounds Unknown{0.f,1.f};
struct Factor { std::uint32_t lane; float value; };
static_assert(sizeof(Factor)==8);

template<class T> inline bool Read(std::uintptr_t base,std::size_t offset,T& out) noexcept {
    // These are transient process-local animation pointers. Bounds also prevent
    // index arithmetic on corrupted addresses from wrapping to valid low memory.
    constexpr std::uintptr_t high=0x00007fffffffffffULL;
    if(base<0x10000||base>high-sizeof(T)||offset>high-sizeof(T)-base)return false;
    __try {std::memcpy(&out,reinterpret_cast<const void*>(base+offset),sizeof(T));return true;}
    __except(NR_FREEZE_FILTER(175, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Weight(float value) noexcept {return std::isfinite(value)&&value>=0.f&&value<=1.f;}
inline void Include(FeatherEffectBounds& range,float weight) noexcept {
    if(weight<range.min)range.min=weight;
    if(weight>range.max)range.max=weight;
}
inline bool Spend(unsigned count,unsigned& remaining) noexcept {
    if(count>remaining){remaining=0;return false;}
    remaining-=count;return true;
}

struct Mask {
    std::uintptr_t counts, factors;
    std::uint16_t groups;
    float fallback;
};
inline bool ReadMask(const std::uint32_t* resolvedCmd,std::uintptr_t skeleton,Mask& mask) noexcept {
    const auto cmd=reinterpret_cast<std::uintptr_t>(resolvedCmd);
    std::uint32_t head{};
    std::uintptr_t hierarchy{};
    // LoginFeatherBlend takes exactly this group count for its 4- and 8-byte tables.
    return Read(cmd,0,head)&&head==0x000c0009u&&Read(cmd,20,mask.fallback)&&Weight(mask.fallback)&&
        Read(cmd,24,mask.counts)&&mask.counts&&!(mask.counts&3)&&
        Read(cmd,32,mask.factors)&&mask.factors&&!(mask.factors&7)&&
        Read(skeleton,0x50,hierarchy)&&Read(hierarchy,0x18,mask.groups)&&mask.groups;
}
inline bool ReadGroup(const Mask& mask,unsigned group,std::uint32_t& count,std::uintptr_t& entries) noexcept {
    return group<mask.groups&&Read(mask.counts,sizeof(count)*group,count)&&count<=UINT16_MAX&&
        (!count||(Read(mask.factors,sizeof(entries)*group,entries)&&entries&&!(entries&15)));
}
} // namespace feather_effect_detail

// For a resolved opcode 9, the command's d5 is the default for each group.
// Retail 0x2191F30 fills 128 floats with it, then assigns individual entries
// in order. Sparse entries replace the default, including when d5 is zero.
// The bounds span all possibly used lanes; a mixed range does not identify a foot.
inline FeatherEffectBounds FeatherEffectRange(const std::uint32_t* resolvedCmd,std::uintptr_t skeleton,
                                               unsigned& remaining) noexcept {
    using namespace feather_effect_detail;
    if(!remaining)return Unknown;
    Mask mask;
    if(!ReadMask(resolvedCmd,skeleton,mask)||!Spend(mask.groups,remaining))return Unknown;
    FeatherEffectBounds range{1.f,0.f};
    for(unsigned group=0;group<mask.groups;++group){
        std::uint32_t count{};
        std::uintptr_t entries{};
        if(!ReadGroup(mask,group,count,entries)||!Spend(count,remaining))return Unknown;
        if(!count){Include(range,mask.fallback);continue;}
        std::uint64_t seen[2]{};
        // Traverse backwards: native repeated writes to the same lane keep the final value.
        for(unsigned i=count;i>0;--i){
            Factor item{};
            if(!Read(entries,sizeof(item)*(i-1),item)||item.lane>=128)return Unknown;
            const auto bit=std::uint64_t{1}<<(item.lane&63);
            auto& lanes=seen[item.lane>>6];
            if(lanes&bit)continue;
            if(!Weight(item.value))return Unknown;
            lanes|=bit;Include(range,item.value);
        }
        // A group may have fewer than 128 used lanes. Keep the broader range
        // unless every possible lane is known to have been overwritten.
        if(seen[0]!=UINT64_MAX||seen[1]!=UINT64_MAX)Include(range,mask.fallback);
    }
    return range;
}

// Native initializes every lane to d5, then overwrites entries in command order.
// Only the final override for the requested lane can affect the foot contact.
inline bool FootFeatherFactor(const std::uint32_t* cmd,std::uintptr_t skeleton,unsigned group,
                              unsigned lane,unsigned& remaining,float& out) noexcept {
    using namespace feather_effect_detail;
    Mask mask;
    std::uint32_t count{};
    std::uintptr_t entries{};
    if(lane>=128||!Spend(1,remaining)||!ReadMask(cmd,skeleton,mask)||!ReadGroup(mask,group,count,entries))
        return false;
    for(unsigned i=count;i>0;--i){
        Factor item;
        if(!Spend(1,remaining)||!Read(entries,sizeof(item)*(i-1),item)||item.lane>=128)return false;
        if(item.lane!=lane)continue;
        if(!Weight(item.value))return false;
        out=item.value;
        return true;
    }
    out=mask.fallback;
    return true;
}
