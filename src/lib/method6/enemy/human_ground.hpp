#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace nr_enemy::segmented::ground {
// Signed millimetres from the game's projected floor to the owner's root. Airborne
// actors, disjoint floors and stale projections keep their authored world height.
inline constexpr std::int16_t Unknown=std::numeric_limits<std::int16_t>::min();
inline constexpr int MinMm=-350,MaxMm=450;
inline constexpr float NearXZ=.60f,MaxFloorDifference=.75f;
using Point=std::array<float,4>;
inline bool Valid(std::int16_t mm){return mm>=MinMm&&mm<=MaxMm;}
inline bool Nearby(const Point& root,const Point& projected){
    for(unsigned i=0;i<3;++i)if(!std::isfinite(root[i])||!std::isfinite(projected[i]))return false;
    const float dx=root[0]-projected[0],dz=root[2]-projected[2];
    return dx*dx+dz*dz<=NearXZ*NearXZ;
}
inline std::int16_t Measure(const Point& root,const Point& projected){
    if(!Nearby(root,projected))return Unknown;
    const float mm=(root[1]-projected[1])*1000.f;
    if(mm<MinMm||mm>MaxMm)return Unknown;
    return static_cast<std::int16_t>(std::lround(mm));
}
// Both named ball joints must be materialized in the same animation frame.
inline constexpr std::uint64_t LeftBall=0xd8a2fb5d70cc6241ULL,RightBall=0x3fb3d54ac76797afULL;
inline bool BallHeight(const Point& floor,const Point& left,const Point& right,float& height){
    for(const auto& foot:{left,right}){
        for(unsigned j=0;j<3;++j)if(!std::isfinite(foot[j])||!std::isfinite(floor[j]))return false;
        const float dx=foot[0]-floor[0],dz=foot[2]-floor[2],dy=foot[1]-floor[1];
        if(dx*dx+dz*dz>2.25f||dy<-.75f||dy>2.5f)return false;
    }
    height=(std::min)(left[1],right[1])-floor[1];return true;
}
inline bool Place(Point& root,const Point& projected,std::int16_t ownerClearance){
    if(!Valid(ownerClearance)||!Nearby(root,projected))return false;
    const float y=projected[1]+static_cast<float>(ownerClearance)*.001f;
    if(std::fabs(y-root[1])>MaxFloorDifference)return false;
    root[1]=y;
    return true;
}
}
