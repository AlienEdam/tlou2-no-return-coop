#pragma once
#include "hit_types.hpp"

namespace standalone::hits {
// The blow and HP pair belong to the same authenticated hit. A wound offer
// has its own serial and cannot supply a missing field by proximity in time.
enum class ShotRoute { Ordinary, Lethal, MissingContact, MissingPart, MissingPoint, MissingDirection,
                       MissingWeapon, AmbiguousPart, CauseMismatch, WeaponMismatch, InvalidContact, Count };
// A false return from native means "retry this dispatcher"; it must never
// drop into an ordinary damage call on the same positive-HP observation.
template<class Dispatch>
std::optional<bool> TerminalIssue(ShotRoute route,bool settled,Dispatch dispatch){
    if(route!=ShotRoute::Lethal||settled)return std::nullopt;
    return dispatch();
}
inline constexpr const char* ShotReasons[]{"ordinary","lethal","missing terminal contact","missing body part",
    "missing position","missing direction","missing weapon","ambiguous body part","cause mismatch",
    "weapon mismatch","invalid contact"};
inline ShotRoute TerminalShotRoute(const Event& e,float liveHp){
    if(!(HasMeasuredImpact(e)||e.cause==Cause::MeasuredBullet)||!e.health.Valid()||e.health.after!=0||
       !std::isfinite(liveHp)||liveHp<=0||DebitAmount(e)<liveHp)return ShotRoute::Ordinary;
    const auto& hit=e.blow;
    switch(hit.detail){
    case BlowDetail::MissingContact:return ShotRoute::MissingContact;
    case BlowDetail::MissingPart:return ShotRoute::MissingPart;
    case BlowDetail::MissingPoint:return ShotRoute::MissingPoint;
    case BlowDetail::MissingDirection:return ShotRoute::MissingDirection;
    case BlowDetail::MissingWeapon:return ShotRoute::MissingWeapon;
    case BlowDetail::AmbiguousPart:return ShotRoute::AmbiguousPart;
    default:break;
    }
    if(hit.cause!=BlowCause::Gun&&hit.cause!=BlowCause::Headshot)return ShotRoute::CauseMismatch;
    const auto weapon=e.bullet.weapon?e.bullet.weapon:e.hostContact.weapon;
    if(weapon&&weapon!=hit.weapon)return ShotRoute::WeaponMismatch;
    return hit.Complete()&&hit.Valid()?ShotRoute::Lethal:ShotRoute::InvalidContact;
}
}
