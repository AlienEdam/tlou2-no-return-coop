#pragma once
#include <cstdint>
namespace nr_recipe_bridge {
inline constexpr unsigned Version=1;
// Caller-owned receipt lasts only across one exact native publication call.
struct Receipt {
    std::uint64_t token{},context{},source{},descriptor{},models{},locals{},auxiliary{},table{};
    unsigned segment{},flags{};
};
using Before=std::uint64_t(__fastcall*)(unsigned,void*,void*,unsigned,unsigned,Receipt*);
using After=void(__fastcall*)(unsigned,const Receipt*);
}
