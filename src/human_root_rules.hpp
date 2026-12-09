#pragma once
#include <cstdint>

namespace standalone::human_root_rules {
using Id=std::uint64_t;
inline bool Available(Id offeredFrame,Id frame,Id tick,Id now){
    return offeredFrame&&frame>=offeredFrame&&frame-offeredFrame<=1&&now>=tick&&now-tick<=100;
}
// The caller holds the slot lock. Never spend a superseded offer or correct twice on one draw.
inline bool Spend(Id& spent,Id frame,bool newer,bool lifeMatches){
    if(!frame||spent==frame||newer||!lifeMatches)return false;
    spent=frame;return true;
}
template<class Pose> void Apply(Pose& submitted,const Pose& accepted){
    for(unsigned axis=0;axis<3;++axis)submitted.position[axis]=accepted.position[axis];
    submitted.rotation=accepted.rotation;
}
}
