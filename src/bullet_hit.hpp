#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include "melee_hit.hpp"

namespace standalone::hits {
// NGH5 used a target-relative point. NGH7 carries the natural hit in world space.
struct BulletWorld {
    std::array<float,4> point{};
    float directionW{};
    std::uint32_t kind{},zone{};
    bool operator==(const BulletWorld&)const=default;
    // The retail contact has four values. Hardware Store's fourth value can be below -8.
    static bool ValidPoint(const std::array<float,4>& point){
        for(const auto value:point)if(!std::isfinite(value)||std::abs(value)>100000.f)return false;
        return true;
    }
};
// Only value fields from a physical type-zero projectile cross seats. The host
// resolves both actors and constructs its own retail attack object.
struct ProjectileContact {
    std::uint64_t item{},joint{};
    std::array<float,4> point{},ray{};
    std::uint32_t kind{};
    std::uint8_t points{},headshot{};
    float pointDamage{};
    bool operator==(const ProjectileContact&)const=default;
    bool Valid()const{
        if(!item||points>1||headshot>1||kind>1||!BulletWorld::ValidPoint(point)||
           !std::isfinite(pointDamage)||pointDamage<0.f||pointDamage>5000.f||(!points&&pointDamage!=0.f))return false;
        for(float v:ray)if(!std::isfinite(v)||std::abs(v)>1.01f)return false;
        return true;
    }
};
struct BulletImpact {
    std::uint64_t weapon{};
    std::array<float,3> localPoint{},direction{};
    std::optional<BulletWorld> world{};
    ProjectileContact contact{};
    bool operator==(const BulletImpact&)const=default;
    explicit operator bool()const{
        const auto lengthSquared=[](const auto& v){return v[0]*v[0]+v[1]*v[1]+v[2]*v[2];};
        if(!weapon||!(std::abs(lengthSquared(direction)-1.f)<.025f))return false;
        if(!world)return lengthSquared(localPoint)<=16.f&&std::abs(lengthSquared(direction)-1.f)<.02f;
        return localPoint==std::array<float,3>{}&&BulletWorld::ValidPoint(world->point)&&
            std::abs(world->directionW)<=1.01f&&world->kind<=1&&!world->zone;
    }
    std::array<float,4> WorldRay()const{return {direction[0],direction[1],direction[2],world->directionW};}
};
struct BulletApplication {
    std::array<float,3> point{},direction{};
    std::array<float,3> stockPoint{},stockDirection{};
    float before{},after{},stockAmount{};
    std::uint64_t stockWeapon{};
    std::uint64_t mirroredDeathShot{};
    bool sawMirroredDeath{},healthAlreadySettled{},confirmationOnly{},damageWindowClosed{},reactionOnly{};
    const char* waitReason{};
    bool entered{},returned{},readHealth{},killed{},stockEvent{},guestSource{},anonymousAtEntry{},withheld{};
    bool terminalDispatched{},terminalReturned{};
    MeleeApplication nativeAttack{};
    std::array<float,4> responsePoint{},responseRay{};
    std::uint32_t responseKind{},responseZone{};
    bool RecordedResponse(const BulletImpact& impact,float amount)const{
        return impact.world&&impact.world->kind==1&&nativeAttack.responseEntered&&nativeAttack.responseReturned&&
            guestSource&&stockEvent&&!withheld&&stockWeapon==impact.weapon&&stockAmount==amount&&
            responsePoint==impact.world->point&&responseRay==impact.WorldRay()&&responseKind==1&&responseZone==impact.world->zone;
    }
    bool AcceptedNative(const BulletImpact& impact,float amount)const{
        if(!impact.world||!nativeAttack.debitReturned||withheld)return false;
        if(!impact.world->kind)return !nativeAttack.responseEntered;
        return RecordedResponse(impact,amount);
    }
    bool ObservedGuestShot(const BulletImpact& impact,float amount)const{
        if(impact.world)return AcceptedNative(impact,amount);
        return entered&&returned&&stockEvent&&anonymousAtEntry&&guestSource&&!withheld&&stockWeapon==impact.weapon&&stockAmount==amount;
    }
    void Geometry(std::uintptr_t frame,const float* impact){
        std::array<float,3> source{};
        std::memcpy(source.data(),reinterpret_cast<const void*>(frame+0x30),sizeof(source));
        for(unsigned i=0;i<3;++i){point[i]=impact[i];direction[i]=impact[i]-source[i];}
        entered=true;
    }
};
}
