#pragma once
#include <cstdint>
#include <cstring>
#include <span>

// Older peers use this label for three unrelated signed messages. Shape
// selects a validator only. Each protocol still verifies its own sender,
// authentication and session before acting.
namespace standalone::nhp_wire {
using Bytes=std::span<const std::uint8_t>;
inline constexpr unsigned TagBytes=32,PunchBytes=6+16+TagBytes;
inline constexpr unsigned PreparationBody=4+32+5*8+1+8,PreparationBytes=PreparationBody+TagBytes;
inline constexpr unsigned ProjectileHeader=62,HitBody=84,ProjectileBytes=ProjectileHeader+HitBody+2*TagBytes;
enum class Kind {Other,Punch,Preparation,HostProjectile,Malformed};
inline bool Label(Bytes b){return b.size()>=4&&!std::memcmp(b.data(),"NHP1",4);}
inline Kind Classify(Bytes b){
    if(!Label(b))return Kind::Other;
    switch(b.size()){
    case PunchBytes:return Kind::Punch;
    case PreparationBytes:return Kind::Preparation;
    case ProjectileBytes:return Kind::HostProjectile;
    default:return Kind::Malformed;
    }
}
}
