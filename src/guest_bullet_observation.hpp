#pragma once
#include "guest_hit_owners.hpp"

namespace standalone::guest_combat {
struct BulletObservation {
    hits::BulletImpact impact{};
    float raw{};
    std::optional<std::uint32_t> kind{},zone{};
    std::optional<std::array<float,4>> point{},ray{};
    const char* reason{"no NPC bullet response observed"};
    bool Valid()const{return reason==nullptr;}
    std::string Json()const{
        const auto vec=[](const std::optional<std::array<float,4>>& values){
            if(!values)return std::string("null");
            std::string text="[";
            for(unsigned i=0;i<4;++i){if(i)text+=',';text+=std::isfinite((*values)[i])?std::to_string((*values)[i]):"null";}
            return text+"]";
        };
        return "{\"reason\":\""+std::string(reason?reason:"verified NPC impact")+"\",\"kind\":"+(kind?std::to_string(*kind):"null")+
            ",\"zone\":"+(zone?std::to_string(*zone):"null")+",\"point\":"+vec(point)+",\"ray\":"+vec(ray)+"}";
    }
};
inline BulletObservation ReadNpcBullet(std::uintptr_t event){
    BulletObservation r;
    std::uint32_t type{},field{};std::uint64_t weapon{};
    if(!native::Read(event+0x18,type)||type){r.reason="attack type is missing or is not a bullet";return r;}
    if(!native::Read(event+0x20,weapon)||!weapon){r.reason="missing weapon";return r;}
    if(native::Read(event+0x9a0,field))r.kind=field;
    if(native::Read(event+0x9d0,field))r.zone=field;
    std::array<float,4> v{};
    if(native::Read(event+0x110,v))r.point=v;
    if(native::Read(event+0x120,v))r.ray=v;
    if(!native::Read(event+0x40,r.raw)||!std::isfinite(r.raw)||r.raw<=0.f||r.raw>hits::MaxAmount){
        r.reason="nominal damage outside supported range";return r;
    }
    if(!r.kind||*r.kind!=1){r.reason=r.kind?"unsupported reaction kind":"unreadable reaction kind";return r;}
    if(!r.zone||*r.zone){r.reason=r.zone?"unsupported reaction zone":"unreadable reaction zone";return r;}
    if(!r.point||!r.ray){r.reason=r.point?"unreadable incoming ray":"unreadable impact point";return r;}
    if(!hits::BulletWorld::ValidPoint(*r.point)){r.reason="invalid impact point";return r;}
    hits::BulletImpact shot;shot.weapon=weapon;
    std::copy_n(r.ray->begin(),3,shot.direction.begin());
    shot.world=hits::BulletWorld{*r.point,(*r.ray)[3],*r.kind,*r.zone};
    if(!shot){r.reason="invalid incoming ray";return r;}
    r.impact=shot;r.reason=nullptr;return r;
}
}
