// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "lib/method6/enemy/clip_packages.hpp"
#include "partner_backpack_banks.hpp"
#include <algorithm>
#include <iterator>
#include <string_view>

namespace standalone::backpack_clips {
inline bool InBodyBank(std::uint64_t clip,std::uint32_t source){
    using namespace nr_clip_packages;
    auto it=std::lower_bound(std::begin(Clips),std::end(Clips),clip);
    for(;it!=std::end(Clips)&&*it==clip;++it){
        const auto i=it-std::begin(Clips);
        if(Namespaces[i]==source && Bank(Names[Packages[i]]))return true;
    }
    return false;
}
// The owner signed the ArtItemAnim source and clip. A same-name entry from
// the observer's table can belong to a different body. Let the normal replay
// retry the signed command when its retained package finishes streaming.
template<class Lookup,class Matches>
std::uintptr_t ResolveBody(std::uint64_t clip,std::uint32_t source,std::uintptr_t exact,Lookup byName,Matches matches){
    if(exact)return exact;
    const auto candidate=byName();
    return candidate && (!InBodyBank(clip,source)||matches(candidate,clip,source)) ? candidate : 0;
}
}
