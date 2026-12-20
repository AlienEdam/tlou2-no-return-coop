#pragma once
#include <algorithm>
#include <cstdint>

namespace nr_enemy::segmented {
// Host capture times unwrapped by the per-enemy movement stream.
struct RootClock {
    static constexpr std::int64_t HoldUs=250000;
    std::int64_t first{},last{},offset{};
    std::uint64_t timeline{};
    std::int64_t (*select)(std::uint64_t,std::uint64_t){};
    std::int64_t Target(std::uint64_t nowUs)const{return static_cast<std::int64_t>(nowUs)+offset;}
    std::int64_t Presented(std::uint64_t nowUs)const{
        if(timeline)return select?select(timeline,nowUs):0;
        const auto t=Target(nowUs);
        if(!first||last<first||t>last+HoldUs)return 0;
        return std::clamp(t,first,last);
    }
};
}
