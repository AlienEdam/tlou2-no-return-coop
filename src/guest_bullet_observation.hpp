#pragma once
#include "guest_hit_owners.hpp"
#include "gunshot_trace.hpp"

namespace standalone::guest_combat {
inline hits::ProjectileContact ReadProjectileContact(std::uintptr_t event,std::uint64_t item){
    hits::ProjectileContact contact{};
    unsigned type{},points{},parts{};
    std::uint8_t flags{};
    if(!event||!native::Read(event+0x18,type)||type||!native::Read(event+0x20,contact.item)||contact.item!=item||
       !native::Read(event+0x44,points)||points>1||!native::Read(event+0x48,parts)||parts>1||
       (parts&&(!native::Read(event+0x50,contact.joint)||!contact.joint))||
       !native::Read(event+0x110,contact.point)||!native::Read(event+0x120,contact.ray)||
       !native::Read(event+0x9a0,contact.kind)||!native::Read(event+0x9b4,flags))return {};
    contact.points=static_cast<std::uint8_t>(points);
    contact.headshot=flags&1;
    if(points&&!native::Read(event+0x150,contact.pointDamage))return {};
    return contact.Valid()?contact:hits::ProjectileContact{};
}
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
inline BulletObservation ReadNpcBullet(std::uintptr_t event,bool captureProjectile=false){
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
    if(!captureProjectile){r.impact=shot;r.reason=nullptr;return r;}
    shot.contact=ReadProjectileContact(event,weapon);
    const auto* frame=gunshot_trace::active.Get();
    if(frame&&frame->event==event&&frame->weapon==weapon&&(!shot.contact.item||!shot.contact.joint)){
        const auto token=gunshot_trace::Token(frame->shooter,frame->victim,weapon);
        const auto joint=token?hit_visuals::owner.ProjectileJoint(token,frame->physical,frame->target,weapon,
            {(*r.point)[0],(*r.point)[1],(*r.point)[2]}):0;
        if(joint){
            if(!shot.contact.item){
                shot.contact.item=weapon;shot.contact.kind=1;shot.contact.points=1;
                shot.contact.point=*r.point;shot.contact.ray=*r.ray;
            }
            shot.contact.joint=joint;
        }
    }
    // This response supplied one validated contact point and its incoming ray.
    // The retail base response skips its per-point processing when the count is zero.
    if(!shot.contact.item){
        shot.contact.item=weapon;shot.contact.kind=1;shot.contact.point=*r.point;shot.contact.ray=*r.ray;
    }
    shot.contact.points=1;
    r.impact=shot;r.reason=nullptr;return r;
}
}
