#pragma once
#include <array>
#include <cmath>
#include <cstdint>

namespace standalone::wave_spawns {
using Id=std::uint64_t;
using Point=std::array<float,3>;

struct Signature {
    std::uint32_t npcClass{};
    Id sourceId{},archetype{};
    explicit operator bool() const{return npcClass&&sourceId&&archetype;}
    bool operator==(const Signature&) const=default;
};
inline bool ValidPoint(const Point& point){
    for(float v:point)if(!std::isfinite(v)||std::fabs(v)>100000.f)return false;
    return true;
}
enum class Match : std::uint8_t {None,Archetype,Indexed,Identity};
struct Rank {
    Match kind{};
    float distanceSquared{};
};
inline Rank CompareBody(Signature host,const Point& position,Signature local,const Point& root){
    if(!host||!local||host.npcClass!=local.npcClass||host.archetype!=local.archetype||
       !ValidPoint(position)||!ValidPoint(root)||root[1]<position[1]-200.f)return {};
    float square{};
    for(unsigned i=0;i<3;++i){const float d=root[i]-position[i];square+=d*d;}
    if(square>150.f*150.f)return {};
    return {host.sourceId==local.sourceId?Match::Identity:Match::Archetype,square};
}
inline bool Better(Rank proposed,Rank best){
    return proposed.kind>best.kind||(proposed.kind!=Match::None&&proposed.kind==best.kind&&proposed.distanceSquared<best.distanceSquared);
}
}
