#pragma once
#include <array>
#include <cmath>
#include <cstdint>

namespace standalone::hits {
struct MeleeImpact {
    std::uint64_t weapon{};
    std::array<float,4> worldPoint{},direction{};
    bool operator==(const MeleeImpact&)const=default;
    explicit operator bool()const{
        if(!weapon)return false;
        for(const auto v:worldPoint)if(!std::isfinite(v)||std::abs(v)>100000.f)return false;
        for(const auto v:direction)if(!std::isfinite(v)||std::abs(v)>1.01f)return false;
        const float length=direction[0]*direction[0]+direction[1]*direction[1]+direction[2]*direction[2];
        return std::abs(length-1.f)<.025f&&std::abs(worldPoint[3])<=1.01f;
    }
};
struct MeleeApplication {
    bool debitEntered{},debitReturned{},responseEntered{},responseReturned{},guestSource{};
    bool readHealth{},killed{};
    float before{},after{};
    unsigned reactionDebitsBlocked{};
};
}
