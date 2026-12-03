#pragma once
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include "flow.hpp"

namespace native_join {
struct Body { std::array<float,8> v{}; };
struct Place {
    std::uint64_t node{}, sub{};
    std::uint32_t start{};
    bool operator==(const Place&) const = default;
};
inline bool ValidBody(const Body& body) {
    for(float v : body.v) if(!std::isfinite(v)) return false;
    for(unsigned i=0;i<3;++i) if(std::abs(body.v[i])>100000.f) return false;
    const auto& p=body.v;
    const float n=p[4]*p[4]+p[5]*p[5]+p[6]*p[6]+p[7]*p[7];
    return std::abs(p[3])<=1.01f && n>0.95f && n<1.05f;
}
inline bool SamePlace(Scene local,Place here,Scene remote,Place there) {
    return (local==Scene::Hub || (local==Scene::Encounter && here.start)) &&
        local==remote && here.node && here.sub && here==there;
}
}
