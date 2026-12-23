#pragma once
#include <cstdint>
#include <utility>

namespace standalone::signed_stage {
using Id=std::uint64_t;
inline bool InWindow(Id arrival,Id now){return arrival&&now>=arrival&&now-arrival<=500;}
}

namespace standalone::melee_strike_guard {
using Id=std::uint64_t;
inline bool ClaimStart(bool* issued){
    return !issued||!std::exchange(*issued,true);
}
inline const char* Missing(Id key,Id definition,Id component){
    if(!key)return "copy best melee weapon unavailable";
    if(!definition)return "copy weapon gameplay definition unavailable";
    return component?nullptr:"copy melee component unavailable";
}
}
