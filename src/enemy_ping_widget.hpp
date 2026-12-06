#pragma once
#include <array>
#include <cstdint>
#include <string_view>
#include <cstring>

namespace standalone::enemy_ping_widget {
using Id=std::uint64_t;
constexpr Id Hash(std::string_view name){
    Id value=14695981039346656037ULL;
    for(char c:name)value=(value^static_cast<unsigned char>(c))*1099511628211ULL;
    return value;
}
inline constexpr Id EnemyWidgetKey=Hash("standalone-enemy-ping-widget"),Joint=Hash("head");
using Key=std::array<Id,3>;
inline constexpr char Glyph[]="!";
inline constexpr char NoAction[]="";
inline bool OwnsKey(const Key& key,Id sid){
    return sid&&key[0]==sid&&key[1]==Joint&&!key[2];
}
inline void LabelOnly(Id* record){
    // Request+0x10 is the optional input glyph ("gen:interact" in the
    // interact-default template). No C-string lookup, rebind or global mutation.
    record[0x10/8]=reinterpret_cast<std::uintptr_t>(NoAction);
    record[0x90/8]=0;record[0x130/8]=0;
    auto* bytes=reinterpret_cast<std::uint8_t*>(record);
    bytes[0x139]=0;bytes[0x13a]=0;bytes[0x13b]=0;
    constexpr std::array<float,4> offset{0.f,.30f,0.f,0.f};
    std::memcpy(bytes+0x110,offset.data(),sizeof(offset));
}
}
