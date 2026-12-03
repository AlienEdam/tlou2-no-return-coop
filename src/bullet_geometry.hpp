#pragma once
#include "bullet_hit.hpp"
#include "world-sync/native-enemy-candidate-v15/bullet_impact.hpp"

namespace standalone::hits {
inline BulletImpact CaptureBullet(std::uint64_t weapon,const nr_impact::Root& root,const nr_impact::Contact& world){
    nr_impact::Contact local;
    return weapon&&nr_impact::Relative(root,world,local)?BulletImpact{weapon,local.point,world.direction}:BulletImpact{};
}

// The stock positional damage call takes a local locator and an impact point.
// Both belong to this one callback. Only the measured contact goes on the wire.
template<class MakeLocator,class Apply> bool ApplyBullet(const BulletImpact& hit,const nr_impact::Root& root,
                                                         MakeLocator&& make,Apply&& apply){
    if(!hit||!nr_impact::ValidRoot(root))return false;
    nr_impact::Contact contact{nr_impact::Rotated(root.rotation,hit.localPoint),hit.direction};
    for(unsigned i=0;i<3;++i)contact.point[i]+=root.position[i];
    alignas(32) std::array<std::uint8_t,80> locator{};
    alignas(16) auto source=nr_impact::Source(contact);
    alignas(16) std::array<float,4> point{contact.point[0],contact.point[1],contact.point[2],1.f};
    if(!make(locator.data(),source.data())||std::memcmp(locator.data()+0x30,source.data(),3*sizeof(float))!=0)return false;
    return apply(reinterpret_cast<std::uintptr_t>(locator.data()),point.data());
}
}
