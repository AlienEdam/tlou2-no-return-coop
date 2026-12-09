#pragma once
#include "hit_types.hpp"
#include <atomic>

namespace standalone::hits {
// The blow and HP pair belong to the same authenticated hit. A wound offer
// has its own serial and cannot supply a missing field by proximity in time.
enum class ShotRoute { Ordinary, Lethal, MissingContact, MissingPart, MissingPoint, MissingDirection,
                       MissingWeapon, AmbiguousPart, CauseMismatch, WeaponMismatch, InvalidContact, Count };
enum class ShotOutcome { NotEntered, Fired, FiredUnconfirmed };
enum class ShotPrecondition:std::uint8_t {
    None, TargetBody, Unsupported, Context, HostSeat, LinkFresh, Scope,
    World, ActorAllowed, RosterKey, RosterAlive, RosterKilled, Friendly, Paired,
    Peer, ReportedShot, Book, ObservedGeneration, Actor, Entry, Generation,
    Component, TargetBinding, HpChanged, Dispatcher, TargetRegistry, HealthTable, SourceId,
    Self, LocalSource, LocalVictim, PartnerVictim, SourceHandle, SourceBinding, PartnerSeat,
    PartnerOwner, PositiveHp, Contact, SourceFrame, TargetFrame, AttackInit, AttackType,
    AttackFlags, PeerDeath, Ragdoll, ClaimBinding, ClaimIssued, ClaimAmbiguous, ClaimSerial,
    RosterReservation,
    Count
};
inline constexpr std::array ShotPreconditionNames{
    "none", "target body missing", "unsupported target class",
    "script context missing", "seat is not host", "link stale",
    "hit scope changed", "world inactive", "actors unavailable",
    "roster key changed", "roster no longer alive", "roster already killed",
    "target friendly", "occurrence unpaired", "guest identity changed",
    "different shot reported", "roster generation changed", "observed host generation changed",
    "target actor changed", "target handle entry changed", "target handle generation changed",
    "target health component changed", "target native binding changed", "native HP changed",
    "lethal dispatcher unavailable", "target registry mismatch", "target health class changed",
    "source identity missing", "source is victim", "source is local player",
    "victim is local player", "victim is partner", "source handle changed",
    "source native binding changed", "partner seat changed", "source not owned encounter partner",
    "positive native HP unavailable", "invalid lethal contact", "source frame unavailable",
    "target frame unavailable", "stock attack construction failed", "stock attack type changed",
    "stock attack flags changed", "peer death state not ready", "ragdoll native fault",
    "claim binding changed", "lethal slot already issued", "ambiguous lethal slot",
    "different serial owns lethal slot", "host death reservation refused",
};
static_assert(ShotPreconditionNames.size()==static_cast<unsigned>(ShotPrecondition::Count));
inline std::array<std::atomic<unsigned>,ShotPreconditionNames.size()> lethalPreconditionFallback{};
// Three service passes normally span 90 ms, within the 3000 ms damage window.
// If the next 45 ms check would miss that window, re-observe for fallback now.
inline constexpr unsigned MaxLethalAttempts=3;
inline void PreconditionRefused(Progress& p,ShotPrecondition why){
    auto& retry=p.terminalRetry;
    retry.reason=why;
    ++retry.refusals;
    p.bullet.waitReason=ShotPreconditionNames[static_cast<unsigned>(why)];
    const auto& service=p.service;
    const bool lastChance=service.received&&service.lastCheck>=service.received&&
        service.lastCheck-service.received+service.senderAge>=LifeMs-ObserveMs;
    if(!retry.ordinary&&(retry.refusals>=MaxLethalAttempts||lastChance)){
        retry.ordinary=true;
        ++lethalPreconditionFallback[static_cast<unsigned>(why)];
    }
}
inline bool IssuedShot(ShotOutcome outcome,BulletApplication& application){
    if(outcome==ShotOutcome::NotEntered)return false;
    application.entered=application.terminalDispatched=true;
    return true;
}
inline ShotOutcome FiredShot(bool returned,std::optional<int> after){
    return returned&&after&&*after==0?ShotOutcome::Fired:ShotOutcome::FiredUnconfirmed;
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
