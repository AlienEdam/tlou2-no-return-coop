#pragma once
#include <cmath>
#include <cstdint>
#include "bullet_hit.hpp"
#include "melee_hit.hpp"
#include "lib/method6/enemy/runner_combat.hpp"

namespace standalone::hits {
using Time=std::uint64_t;
constexpr Time LifeMs=3000,RetryMs=85,ObserveMs=45;
constexpr float MaxAmount=5000.f;
enum class Kind:std::uint8_t {Request=1,Applied,Refused};
enum class Cause:std::uint8_t {Contact=1,Finisher,Melee,StockMelee,Opening,HealthOnly,Bullet,WeaponMelee,MeasuredBullet,MeasuredMelee,SwitchbladeFinishHealth,MeasuredExplosive,ThrownImpact};
constexpr float SwitchbladeFinishAmount=15000.f;
constexpr std::uint64_t SwitchbladeWeapon=0xc7774a1b137f27cdULL;
inline bool Measured(Cause c){return c==Cause::MeasuredBullet||c==Cause::MeasuredMelee||c==Cause::SwitchbladeFinishHealth||c==Cause::MeasuredExplosive;}
inline bool HealthWrite(Cause c){return c==Cause::HealthOnly||Measured(c);}
struct HealthChange {
    float before{},after{};
    bool operator==(const HealthChange&)const=default;
    bool Valid()const{return std::isfinite(before)&&before<1000001.f&&after>=0.f&&after<before;}
};
// Both Jackson finishing contacts with missing attack details used this retail
// damage value. Only the matched guest's native health write can publish it.
inline bool HealthOnlyMeleeAmount(float amount){return amount==50000.f;}
inline bool IsContact(Cause c){return c==Cause::Contact||c==Cause::Melee||c==Cause::StockMelee||c==Cause::Opening;}
inline bool IsMelee(Cause c){return c==Cause::Melee||c==Cause::StockMelee||c==Cause::Opening||c==Cause::Finisher||c==Cause::WeaponMelee;}
inline bool OpeningMove(std::uint64_t move){return nr_runner::FistOpener(move)||nr_runner::BladeOpener(move);}
enum class Result {Retry,Applied,Refused};
struct Scope {
    std::uint64_t hostBoot{},guestBoot{};
    unsigned run{},encounter{};
    bool operator==(const Scope&)const=default;
    explicit operator bool()const{return hostBoot&&guestBoot&&hostBoot!=guestBoot&&run&&encounter;}
};
struct Target {
    std::uint64_t spawner{};
    std::uint16_t occurrence{};
    std::uint64_t guestId{},hostId{};
    bool operator==(const Target&)const=default;
    explicit operator bool()const{return spawner&&guestId&&hostId;}
};
struct HostContact {
    std::uint64_t weapon{};float raw{};
    bool operator==(const HostContact&)const=default;
    // A terminal explosive can identify its owner and item without a typed nominal amount.
    explicit operator bool()const{return weapon&&std::isfinite(raw)&&raw>=0.f&&raw<=1000000.f;}
};
enum class BlowCause : std::uint8_t {Unknown,Gun,Headshot,Melee,Finisher,Explosive,Count};
enum class BlowDetail : std::uint8_t {Complete,MissingPart,MissingPoint,MissingDirection,MissingWeapon,MissingContact,AmbiguousPart,Count};
struct Blow {
    std::uint64_t weapon{},joint{};
    std::array<float,4> point{},ray{};
    BlowCause cause{};
    BlowDetail detail{BlowDetail::MissingContact};
    bool operator==(const Blow&)const=default;
    bool Complete()const{return detail==BlowDetail::Complete;}
    bool Valid()const{
        if(!weapon||cause>=BlowCause::Count||detail>=BlowDetail::Count)return false;
        if(!Complete())return !joint&&point==std::array<float,4>{}&&ray==std::array<float,4>{};
        const float norm=ray[0]*ray[0]+ray[1]*ray[1]+ray[2]*ray[2];
        return joint&&BulletWorld::ValidPoint(point)&&std::abs(norm-1.f)<.025f&&std::abs(ray[3])<=1.01f;
    }
};
// A signed player-stage edge, explicitly identified inside the same physical HP call.
struct FinisherStage {
    std::uint64_t episode{},wire{},move{};
    std::uint32_t phase{},guestGeneration{};
    std::uint8_t playerRole{};
    bool operator==(const FinisherStage&)const=default;
    explicit operator bool()const{return episode&&wire>=episode&&move&&guestGeneration&&playerRole<2;}
};
struct Event {
    Scope scope{};
    std::uint64_t serial{};
    Target target{};
    float amount{};
    Cause cause{Cause::Contact};
    std::uint64_t move{};
    BulletImpact bullet{};
    MeleeImpact melee{};
    HealthChange health{};
    HostContact hostContact{};
    Blow blow{};
    FinisherStage finisher{};
    std::uint32_t impactGeneration{};
    bool operator==(const Event&)const=default;
};
inline bool HasMeasuredImpact(const Event& e){return e.cause==Cause::Bullet&&e.health.Valid();}
inline bool TerminalImpact(const Event& e){return HasMeasuredImpact(e)&&e.health.after==0.f;}
// A separate death page can spend three seconds waiting for the original impact.
// During the second interval only that numbered death or its still-live reaction can settle.
inline Time ReceiptLife(const Event& e){return e.finisher||TerminalImpact(e)||e.cause==Cause::SwitchbladeFinishHealth?2*LifeMs:LifeMs;}
inline float DebitAmount(const Event& e){return HasMeasuredImpact(e)?e.health.before-e.health.after:e.amount;}
inline bool Valid(const Event& e){
    if(!e.scope||!e.serial||!e.target)return false;
    if(e.cause==Cause::ThrownImpact){
        Event expected{e.scope,e.serial,e.target,0,Cause::ThrownImpact};
        expected.impactGeneration=e.impactGeneration;
        const auto& contact=e.bullet.contact;
        if(contact!=ProjectileContact{}){
            if(!contact.Valid()||contact.pointDamage!=0.f||(contact.item!=nr_runner::Sid("brick")&&contact.item!=nr_runner::Sid("bottle")))return false;
            expected.bullet.contact=contact;
        }
        return e.impactGeneration&&e==expected;
    }
    if(e.impactGeneration)return false;
    const auto& contact=e.bullet.contact;
    if(contact!=ProjectileContact{}&&(!contact.Valid()||e.cause!=Cause::Bullet||!e.bullet.world||
       e.bullet.weapon!=contact.item||e.bullet.world->kind!=1||contact.kind!=1||
       contact.point!=e.bullet.world->point||contact.ray!=e.bullet.WorldRay()))return false;
    if(e.finisher!=FinisherStage{}&&(!e.finisher||
       (e.cause!=Cause::MeasuredMelee&&e.cause!=Cause::SwitchbladeFinishHealth)||!e.health.Valid()||e.health.after!=0||
       !e.blow.Valid()||e.blow.cause!=BlowCause::Finisher||e.hostContact!=HostContact{}))return false;
    if(e.hostContact!=HostContact{}&&(!e.hostContact||!Measured(e.cause)||
       (e.hostContact.raw==0.f&&e.cause!=Cause::MeasuredExplosive)))return false;
    if(e.cause==Cause::MeasuredExplosive&&(!e.hostContact||e.health.after!=0.f))return false;
    if(e.cause==Cause::SwitchbladeFinishHealth)
        return !e.move&&e.hostContact==HostContact{}&&e.bullet==BulletImpact{}&&e.melee==MeleeImpact{}&&
               e.amount==SwitchbladeFinishAmount&&e.health.Valid()&&e.health.after==0.f&&e.health.before<=e.amount;
    if(Measured(e.cause))return !e.move&&e.melee==MeleeImpact{}&&e.bullet==BulletImpact{}&&
        e.health.Valid()&&e.amount==e.health.before-e.health.after;
    if(e.health!=HealthChange{}&&!(HasMeasuredImpact(e)&&e.bullet.world&&e.bullet.world->kind==1))return false;
    if(e.cause==Cause::WeaponMelee)return e.melee&&e.bullet==BulletImpact{}&&!e.move&&
        std::isfinite(e.amount)&&e.amount>0.f&&e.amount<=MaxAmount;
    if(e.melee!=MeleeImpact{})return false;
    if(e.cause==Cause::Bullet)return e.bullet&&!e.move&&e.amount>0.f&&e.amount<=MaxAmount&&
        (e.bullet.world.has_value()||std::floor(e.amount)==e.amount);
    if(e.bullet!=BulletImpact{})return false;
    if(e.cause==Cause::Finisher)return e.amount==0.f;
    if(e.cause==Cause::HealthOnly)return !e.move&&HealthOnlyMeleeAmount(e.amount);
    if(!IsContact(e.cause)||!std::isfinite(e.amount)||e.amount<=0.f||e.amount>MaxAmount)return false;
    if(e.cause==Cause::Opening)return e.amount==12.f&&OpeningMove(e.move);
    if(e.cause==Cause::Melee)return e.move!=0;
    return e.move==0;
}
// Local host observations never cross the wire. A native debit can outlive its
// immediate health readback, and a recycled actor cannot inherit that debit.
struct Stamp {
    unsigned book{},generation{};
    std::uintptr_t entry{},component{};
    bool operator==(const Stamp&)const=default;
    explicit operator bool()const{return book&&generation&&entry&&component;}
};
struct Source {
    std::uintptr_t entry{};std::uint32_t generation{};std::uint64_t id{};
    bool operator==(const Source&)const=default;
    explicit operator bool()const{return entry&&generation&&id;}
};
struct BulletOrigin {
    Source player{};Stamp victim{};
    bool operator==(const BulletOrigin&)const=default;
    explicit operator bool()const{return player&&victim;}
};
enum class WoundState {Waiting,Changed,AlreadyIncluded,DeathObserved,DeathReported};
struct WoundReadback {float before{},after{};bool observed{},rosterOnly{};WoundState state{};const char* retirementReason{};};
struct ReceiverService {
    Time received{},firstCheck{},lastCheck{};
    std::uint64_t waitedForSerial{};
    unsigned senderAge{},checks{};
};
enum class ShotPrecondition:std::uint8_t;
struct ShotRetry {
    ShotPrecondition reason{};
    unsigned servicePasses{};
    bool ordinary{};
};
enum class ReceiptStage : std::uint8_t {BeforeIssue,Issue,Readback,Confirmation};
enum class Health {Wait,Refused,Alive,Killed,MirroredGuestKill,GuestReportedZero,TerminalUnconfirmed};
// One record follows the shot through the channel, including ordinary fallback.
// Only the current check can fail. A failed check or a roster report supplies
// no new HP sample and cannot retract earlier evidence.
struct ReceiptFacts {
    struct Attempt {
        const char* fault{};
        ShotPrecondition precondition{};
        bool attempted{},observed{};
    } attempt{};
    Time hpAt{};
    float hp{},expected{};
    bool hasHp{},zeroHp{},alive{},dead{},deathConfirmed{},guestDeathReported{};
    bool fired{},attributed{},rosterMatched{},numberedOrder{},terminal{},measured{};
    bool confirmationOnly{},damageWindowClosed{};

    // Latest valid host HP sampled after the native call was issued, with its service time.
    // Pre-issue reads never enter it; an absent sample stays unknown.
    Time afterIssueAt{};
    float afterIssueHp{};
    bool hasAfterIssueHp{};
    void ReadHp(float value,Time check){
        if(!std::isfinite(value)||value<0)return;
        zeroHp|=value==0;
        if(!hasHp||check>=hpAt){hasHp=true;hp=value;hpAt=check;}
    }
    void ReadAfterIssue(float value,Time check){
        if(!std::isfinite(value)||value<0)return;
        if(!hasAfterIssueHp||check>=afterIssueAt){hasAfterIssueHp=true;afterIssueHp=value;afterIssueAt=check;}
    }
    void Observe(Health state,float value,Time check,bool matched){
        attempt.observed=state!=Health::Wait&&state!=Health::Refused;
        rosterMatched|=matched;
        guestDeathReported|=state==Health::GuestReportedZero||state==Health::MirroredGuestKill;
        dead|=state==Health::Killed||state==Health::MirroredGuestKill;
        deathConfirmed|=state==Health::MirroredGuestKill;
        // A kill query has no HP payload. Both living classifications do.
        if(state==Health::Alive||state==Health::GuestReportedZero){
            alive=true;
            ReadHp(value,check);
        }
    }
};
struct Progress {
    Stamp victim{};
    float before{};
    bool issued{};
    std::uint64_t otherBefore{},oursBefore{};
    Source source{};
    BulletApplication bullet{};
    MeleeApplication melee{};
    WoundReadback wound{};
    bool knifeReadbackOnly{};
    ReceiverService service{};
    const char* firstRefusal{};
    ShotRetry terminalRetry{};
    unsigned finisherBook{},finisherGeneration{};
    bool ordinaryFinisher{},returnedLethalLinked{},pairedDebit{};
    ReceiptFacts receipt{};

    void RecordService(const Event& e){
        auto& f=receipt;
        f.confirmationOnly|=bullet.confirmationOnly;
        f.damageWindowClosed|=bullet.damageWindowClosed;
        f.numberedOrder|=bullet.sawMirroredDeath;
        f.terminal|=bullet.terminalDispatched;
        if(issued&&!f.fired){
            f.fired=true;
            f.measured=HasMeasuredImpact(e)||e.cause==Cause::MeasuredBullet;
            const auto debit=DebitAmount(e);
            f.expected=before>debit?before-debit:0.f;
        }
    }
};
}
