// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

namespace standalone::paired_down {
// Local comparison keys only. Never dereference an old key or put it on the wire.
struct RoleAsset {
    std::uint64_t name{},art{},data{};
    bool operator==(const RoleAsset&)const=default;
    explicit operator bool()const{return name&&art&&data;}
};
}
