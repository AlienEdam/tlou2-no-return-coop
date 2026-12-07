#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace standalone::wave_spawns {
struct Transform {std::array<float,4> position{},rotation{};};
static_assert(sizeof(Transform)==32);
struct Placement {
    std::uint64_t spawner{},result{};
    std::array<float,3> point{};
    bool impose{},captured{},applied{};
    std::array<float,4> rotation{};
    bool authoredOnly{};
    // The caller owns the aligned copy until the synchronous game constructor returns.
    const void* Select(const void* original,const Transform& source,Transform& copy){
        float length{};
        for(float v:source.rotation){if(!std::isfinite(v))return original;length+=v*v;}
        if(length<.98f||length>1.02f||!std::isfinite(source.position[3]))return original;
        for(unsigned i=0;i<3;++i)if(!std::isfinite(source.position[i])||std::fabs(source.position[i])>100000)return original;
        if(impose&&authoredOnly&&!std::equal(point.begin(),point.end(),source.position.begin()))impose=false;
        if(!impose){std::copy_n(source.position.begin(),3,point.begin());rotation=source.rotation;captured=true;return original;}
        for(float v:point)if(!std::isfinite(v)||std::fabs(v)>100000)return original;
        copy=source;std::copy(point.begin(),point.end(),copy.position.begin());
        if(rotation!=std::array<float,4>{})copy.rotation=rotation;
        else rotation=source.rotation;
        applied=true;return &copy;
    }
};
}
