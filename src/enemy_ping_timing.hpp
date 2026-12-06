#pragma once
#include <cstdint>

namespace standalone::enemy_ping {
inline constexpr unsigned LifetimeMs=3000,FadeInMs=120,FadeOutMs=1000;
inline constexpr float Opacity(std::uint64_t age){
    if(age>=LifetimeMs)return 0.f;
    if(age<FadeInMs)return static_cast<float>(age)/FadeInMs;
    if(age>LifetimeMs-FadeOutMs)return static_cast<float>(LifetimeMs-age)/FadeOutMs;
    return 1.f;
}
}
