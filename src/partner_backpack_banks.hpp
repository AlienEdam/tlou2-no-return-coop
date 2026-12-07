#pragma once
#include <cstdint>
#include <iterator>
#include <string_view>

namespace standalone::backpack_clips {
constexpr bool Bank(std::string_view name){
    return name.starts_with("anim-") && name.ends_with("-player-backpack");
}
// The costume index and animation index use different package numbers.
// Select by the retail package name, keep the index belonging to each table.
template<class Names,class Want> bool RetainBanks(const Names& names,Want want){
    bool held=true;
    for(std::uint16_t i=0;i<std::size(names);++i)
        if(Bank(names[i])&&want(i)!=1)held=false;
    return held;
}
}
