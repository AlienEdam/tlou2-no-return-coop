// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

namespace standalone::paired_down {
// Local comparison keys only. Never dereference an old key or put it on the wire.
struct RoleAsset {
    std::uint64_t name{},art{},data{};
    std::uint64_t requested{},controller{},skeleton{};
    unsigned clipHierarchy{},bodyHierarchy{},source{},target{};
    enum class Mapping { None, Same, Ordered } mapping{};
    bool operator==(const RoleAsset&)const=default;
    explicit operator bool()const{
        return name&&art&&data&&requested&&controller&&skeleton&&clipHierarchy&&bodyHierarchy&&
            (clipHierarchy==bodyHierarchy?mapping==Mapping::Same:mapping==Mapping::Ordered&&source&&target);
    }
};
}
