#pragma once
// Enemy sync, first step. Each PC still runs its own copy of every enemy, with its own AI.
// - Both PCs' spawn-wave scripts run from the same board, so the same spawners come up. A copy
//   here pairs with a copy there by its spawner and how many that spawner has made so far.
// - A kill on either PC kills the other PC's copy with npc-die, the way a script does, so the
//   wave manager counts it and both PCs' waves stay level.
// - P2's copy goes to the spawn point P1's copy used, the way teleport-npc does it.
// - Damage is shared: each copy goes down to the lower of the two PCs' health for it, with
//   set-object-health. Not the sum: the friend's copy fires real shots on this PC too, so a shot
//   that hit on both PCs would count twice.
// - After that the copies drift apart, and that is measured. P2's copy is sent walking to P1's
//   copy's place with npc-move-to. Very far from it, with neither place on P2's screen, it
//   jumps there instead, the way the game's own npc-teleport-to-locator-when-offscreen does. By
//   default only on every other start, so one test session shows the difference.
//   The AI on P2 still runs: it's corrected, not driven.
// The script thread reads and calls the game; the network thread only ever touches this book.
#include <bitset>
#include <cmath>
#include <mutex>
#include <memory>
#include <shared_mutex>
#include <optional>
#include <vector>
#include "join_core.hpp"
#include "peer_death_melee.hpp"
#include "guest_death_notices.hpp"
#include "death_settlement.hpp"
#include "../../enemy/types.hpp"

namespace encounter_join {
inline constexpr std::uint32_t EnemyMagic=0x3145524eU; // "NRE1"
inline constexpr std::uint64_t EnemyDeathCauseGraceMs=300;
inline bool WaitingForDeathCause(std::uint64_t first,std::uint64_t now){return now<first||now-first<EnemyDeathCauseGraceMs;}
inline void ObserveDeathFlag(std::uint64_t& first,bool wasDead,bool dead,std::uint64_t now){if(dead&&!wasDead)first=now;}
inline constexpr std::uint16_t EnemyVersion=3;
// Version 3 remains the regular roster. A separate signed page identifies both
// native bodies when the guest independently observed a stock NPC death.
inline constexpr std::uint16_t GuestDeathsVersion=4;
inline constexpr std::uint16_t GuestBulletDeathsVersion=5;
inline constexpr std::uint64_t GuestBulletWaitMs=3000;
inline constexpr std::size_t GuestHitReceiptWindow=256;
enum class BulletPhase {Begin,Survived,Lethal,HostApplied};
// Only the retail wave manager's observed c-spawn-npc(spawner,location,0,0,1)
// form can be recreated. Other script calls can still pair and follow normally.
inline constexpr std::uint8_t WaveSpawnRecipe=0xc5;
inline constexpr std::size_t EnemiesPerPage=12,EnemyEntryBytes=48,EnemyHeaderBytes=40;
inline constexpr std::size_t EnemyPayloadBytes=EnemyHeaderBytes+EnemiesPerPage*EnemyEntryBytes,EnemyWireBytes=EnemyPayloadBytes+MacBytes;
static_assert(EnemyWireBytes!=WireBytes && EnemyWireBytes<RulesWireBytes);
inline constexpr std::uint32_t MaxEnemies=128;
inline constexpr std::uint64_t EnemyPollMs=200,EnemySendMs=100;
inline constexpr std::uint64_t EnemyFreshMs=1500;
inline constexpr std::uint64_t EnemyNeverMs=30000;      // a spawn that never shows up alive
inline constexpr std::uint64_t EnemyMoveWindowMs=8000;  // past this it is in the fight: leave it
inline constexpr std::uint64_t EnemyDieRetryMs=1000;
inline constexpr std::uint8_t MaxDieAttempts=3;
inline constexpr std::uint64_t HostDeathRetryMs=400;
inline constexpr unsigned HostDeathMaxOffers=5;
inline constexpr std::size_t MaxEnemyEvents=1024;
inline constexpr float EnemyLeashUnits=12.0f,EnemyWalkUnits=3.0f,EnemyHeadUnits=1.0f,EnemyDamageMin=0.5f;
inline constexpr std::uint64_t EnemyLeashEveryMs=3000,EnemyWalkEveryMs=1000,EnemyDriftLogMs=5000;
enum class EnemyFollow : unsigned {Off=0,On=1,EveryOtherStart=2};
inline constexpr std::uint8_t EnemyAlive=1,EnemyDead=2,EnemyGone=4,EnemyFriendly=8,EnemyFlagBits=15;
inline constexpr std::uint64_t PlayerSymbol=Sid("player");

// Two spare flag bits in a signed host roster entry. Zero is a legacy or unreadable sample.
enum class PairOwner : std::uint8_t { Unknown, Free, Host, Guest };
// Named lives have neither a location nor an occurrence. In a negotiated
// host row these fields carry the current snapshot and its per-phase step.
// Source HP identifies a delayed attack callback after a host-only update.
inline constexpr std::uint8_t HasParameters=64;
inline constexpr std::uint16_t ParameterVersion=8;
struct HealthParameters {
    std::uint32_t maximum{};
    std::uint16_t sequence{};
    unsigned phase{};
    float sourceHp{};
    bool operator==(const HealthParameters&)const=default;
    bool OlderThan(const HealthParameters& prev)const{
        return phase<prev.phase||(phase==prev.phase&&sequence<prev.sequence);
    }
    std::uint64_t Pack()const{
        return maximum|(std::uint64_t(phase)<<25)|(std::uint64_t(std::bit_cast<std::uint32_t>(sourceHp))<<32);
    }
    bool Valid(float hp)const{
        return sequence&&maximum&&maximum<=0x1000000&&hp>=1.f&&hp<=float(maximum)&&
            ((phase==1&&std::isfinite(sourceHp)&&sourceHp>=0)||(phase==2&&sourceHp==0));
    }
};
struct EnemyEntry {
    std::uint64_t spawner{},location{},id{};
    std::uint16_t occurrence{};
    std::uint8_t flags{};
    float x{},y{},z{},health{};
    std::uint32_t sampleAgeMs{};
    std::uint8_t recipe{};
    std::uint64_t deathTarget{},bulletSerial{};
    PairOwner partner{};
    HealthParameters parameters{};
    bool operator==(const EnemyEntry&) const=default;
};
struct EnemyPage {
    Role role{Role::Host};
    std::uint64_t sender{},receiver{};
    std::uint32_t seq{},epoch{},serial{},total{};
    std::uint8_t count{};
    std::array<EnemyEntry,EnemiesPerPage> entries{};
    bool guestDeaths{};
    bool operator==(const EnemyPage&) const=default;
};
using EnemyPayload=std::array<std::uint8_t,EnemyPayloadBytes>;
inline EnemyPayload EncodeEnemies(const EnemyPage& p) {
    EnemyPayload out{};std::size_t at=0;
    auto put=[&](std::uint64_t value,std::size_t bytes){for(std::size_t i=0;i<bytes;++i)out[at++]=static_cast<std::uint8_t>(value>>(i*8));};
    auto real=[&](float value){put(std::bit_cast<std::uint32_t>(value),4);};
    const bool bullets=p.guestDeaths&&std::any_of(p.entries.begin(),p.entries.end(),[](const auto& e){return e.bulletSerial!=0;});
    const bool parameters=std::any_of(p.entries.begin(),p.entries.end(),[](const auto& e){return e.parameters.sequence!=0;});
    put(EnemyMagic,4);put(parameters?ParameterVersion:bullets?GuestBulletDeathsVersion:p.guestDeaths?GuestDeathsVersion:EnemyVersion,2);put(p.count,1);put(static_cast<std::uint8_t>(p.role),1);
    put(p.sender,8);put(p.receiver,8);put(p.seq,4);put(p.epoch,4);put(p.serial,4);put(p.total,4);
    for(const auto& e:p.entries) {
        const bool paired=e.parameters.sequence!=0;
        put(e.spawner,8);put(paired?e.parameters.Pack():p.guestDeaths?e.deathTarget:e.location,8);
        put(e.id,8);put(paired?e.parameters.sequence:e.occurrence,2);
        put(e.flags|(static_cast<unsigned>(e.partner)<<4)|(paired?HasParameters:0),1);put(e.recipe,1);
        if(bullets)put(e.bulletSerial,8);else{real(e.x);real(e.y);}
        real(e.z);real(e.health);put(e.sampleAgeMs,4);
    }
    return out;
}
inline bool DecodeEnemies(std::span<const std::uint8_t> in,EnemyPage& p) {
    if(in.size()!=EnemyPayloadBytes)return false;
    std::size_t at=0;
    auto get=[&](std::size_t bytes){std::uint64_t value=0;for(std::size_t i=0;i<bytes;++i)value|=static_cast<std::uint64_t>(in[at++])<<(i*8);return value;};
    auto real=[&]{return std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));};
    if(get(4)!=EnemyMagic)return false;
    const auto version=get(2);
    const bool bullets=version==GuestBulletDeathsVersion;
    const bool parameters=version==ParameterVersion;
    if(version!=EnemyVersion&&version!=GuestDeathsVersion&&!bullets&&!parameters)return false;
    bool foundParameters=false;
    const auto count=get(1),role=get(1);
    if(count>EnemiesPerPage || role<1 || role>2)return false;
    EnemyPage d;
    if(parameters&&role!=static_cast<unsigned>(Role::Host))return false;
    d.guestDeaths=version==GuestDeathsVersion||bullets;
    if(d.guestDeaths&&(!count||role!=static_cast<unsigned>(Role::Join)))return false;
    d.count=static_cast<std::uint8_t>(count);d.role=static_cast<Role>(role);
    d.sender=get(8);d.receiver=get(8);
    if(!d.sender)return false;
    d.seq=static_cast<std::uint32_t>(get(4));d.epoch=static_cast<std::uint32_t>(get(4));d.serial=static_cast<std::uint32_t>(get(4));d.total=static_cast<std::uint32_t>(get(4));
    if(!d.seq || !d.epoch || !d.serial || d.total>MaxEnemies || d.total<count)return false;
    for(std::size_t i=0;i<EnemiesPerPage;++i) {
        auto& e=d.entries[i];
        e.spawner=get(8);
        if(d.guestDeaths)e.deathTarget=get(8);else e.location=get(8);
        e.id=get(8);e.occurrence=static_cast<std::uint16_t>(get(2));
        auto packed=get(1);
        const auto recipe=get(1);
        if(packed&HasParameters){
            if(!parameters||i>=count||recipe||!e.occurrence||!e.id)return false;
            e.parameters={std::uint32_t(e.location&0x1ffffff),e.occurrence,unsigned((e.location>>25)&127),
                          std::bit_cast<float>(std::uint32_t(e.location>>32))};
            e.occurrence=0;e.location=0;packed^=HasParameters;foundParameters=true;
        }
        const auto flags=packed&EnemyFlagBits;
        if(packed>63||(packed>EnemyFlagBits&&(d.role!=Role::Host||flags!=EnemyAlive||!e.id)))return false;
        e.partner=static_cast<PairOwner>(packed>>4);
        if(bullets)e.bulletSerial=get(8);else{e.x=real();e.y=real();}
        e.z=real();e.health=real();e.sampleAgeMs=static_cast<std::uint32_t>(get(4));
        if((recipe && recipe!=WaveSpawnRecipe) || e.occurrence>=MaxEnemies)return false;
        e.recipe=static_cast<std::uint8_t>(recipe);
        e.flags=static_cast<std::uint8_t>(flags);
        const auto life=e.flags&(EnemyAlive|EnemyDead|EnemyGone);
        if(life && (life&(life-1)))return false;
        if(e.parameters!=HealthParameters{}&&(!e.parameters.Valid(e.health)||flags!=EnemyAlive))return false;
        if(!std::isfinite(e.x) || !std::isfinite(e.y) || !std::isfinite(e.z) || !std::isfinite(e.health))return false;
        if(d.guestDeaths&&i<count&&(!e.id||!e.deathTarget||e.flags!=EnemyDead||e.recipe||e.x||e.y||e.z||e.health||e.sampleAgeMs))return false;
        // The rest of a page is empty, so a page reads only one way.
        if(i<count?!e.spawner:!(e==EnemyEntry{}))return false;
        for(std::size_t j=0;j<i && i<count;++j)if(e.spawner==d.entries[j].spawner && e.occurrence==d.entries[j].occurrence)return false;
    }
    if(parameters!=foundParameters)return false;
    if(bullets&&std::none_of(d.entries.begin(),d.entries.end(),[](const auto& e){return e.bulletSerial!=0;}))return false;
    p=d;
    return true;
}

// What one poll of one copy found.
struct EnemyReading {
    bool alive{},killed{},located{};
    float x{},y{},z{},health{};
};
enum class PeerDeath {Ready,Paired,Unavailable};
enum class EnemyEventKind : std::uint8_t {Spawned,Alive,Friendly,Dead,Gone,Paired,Ordered,Landed,GaveUp,Moved,MoveLate,MoveFailed,Leashed,LeashFailed,Drift,Encounter,Held,ReplicaReleased,HostQueued,GuestProof,GuestProofChecked,PhysicalActionHeld,PartnerActionHeld,BothActionsHeld,NativeHoldEnded,NativeHoldLimit,NativeReleased};
inline bool NativeDeathEvent(EnemyEventKind kind){return kind>=EnemyEventKind::PhysicalActionHeld && kind<=EnemyEventKind::NativeReleased;}
inline const char* EnemyEventName(EnemyEventKind k) {
    switch(k) {
    case EnemyEventKind::Spawned:return "spawned";
    case EnemyEventKind::PhysicalActionHeld:return "infected_death_held_physical_action";
    case EnemyEventKind::PartnerActionHeld:return "infected_death_held_partner_action";
    case EnemyEventKind::BothActionsHeld:return "infected_death_held_both_actions";
    case EnemyEventKind::NativeHoldEnded:return "infected_death_action_ended";
    case EnemyEventKind::NativeHoldLimit:return "infected_death_hold_limit";
    case EnemyEventKind::NativeReleased:return "infected_death_action_released";
    case EnemyEventKind::Alive:return "alive";
    case EnemyEventKind::Friendly:return "friendly";
    case EnemyEventKind::Dead:return "dead";
    case EnemyEventKind::Gone:return "gone";
    case EnemyEventKind::Paired:return "paired";
    case EnemyEventKind::ReplicaReleased:return "replica_melee_released";
    case EnemyEventKind::Held:return "kill_held_local_pair";
    case EnemyEventKind::HostQueued:return "host_death_queued";
    case EnemyEventKind::GuestProof:return "guest_death_received";
    case EnemyEventKind::GuestProofChecked:return "guest_death_polled";
    case EnemyEventKind::Ordered:return "kill_ordered";
    case EnemyEventKind::Landed:return "kill_landed";
    case EnemyEventKind::GaveUp:return "kill_gave_up";
    case EnemyEventKind::Moved:return "moved";
    case EnemyEventKind::MoveLate:return "move_late";
    case EnemyEventKind::MoveFailed:return "move_failed";
    case EnemyEventKind::Leashed:return "leashed";
    case EnemyEventKind::LeashFailed:return "leash_failed";
    case EnemyEventKind::Drift:return "drift";
    default:return "encounter";
    }
}
struct EnemyEvent {
    std::uint64_t tick{};
    std::uint32_t seq{},epoch{};
    EnemyEventKind kind{};
    std::uint64_t spawner{},id{},value{};
    std::uint16_t occurrence{};
};
// One line of the enemy log. Spawner and location names are the game's own hashes.
inline std::string EnemyEventLine(const EnemyEvent& e) {
    return "{\"tick\":"+std::to_string(e.tick)+",\"seq\":"+std::to_string(e.seq)+",\"epoch\":"+std::to_string(e.epoch)+",\"event\":\""+EnemyEventName(e.kind)
        +"\",\"spawner\":"+Hex(e.spawner)+",\"occurrence\":"+std::to_string(e.occurrence)+",\"id\":"+Hex(e.id)+",\"value\":"+Hex(e.value)+"}\n";
}

// Local handle for melee selection only. Never sent or used for settlement.
struct MeleeBody {std::uintptr_t slot{};std::uint32_t generation{};};
class EnemyBook {
    friend struct CameraReadFixture;
public:
    enum class TerminalCredit { Unavailable, Conflict, New, Existing, AlreadyDead, Duplicate };
    enum class TerminalObservation { Notice, NativeDeath, Recycled };
    inline static void (*presentationDeath)(std::uint64_t,std::uint64_t,const nr_enemy::View&,bool,std::uint32_t,std::uint64_t){};
    inline static void (*scoreDeath)(std::uint64_t,std::uint64_t,const nr_enemy::Key&,bool){};
    inline static void (*terminalObservation)(const nr_enemy::View&,TerminalObservation,std::uint64_t){};
    using NoticeVisual=GuestNoticeVisual(*)(const nr_enemy::Key&,unsigned,std::uint64_t,std::uint32_t,std::uint64_t);
private:
    struct HostDeathOrder {
        std::array<std::uint64_t,HostDeathMaxOffers> ticks{};
        unsigned count{};
        bool tracked{},pending{};
    };
    struct Mine {
        MeleeBody melee{};
        PairOwner partner{};
        std::uint64_t spawner{},location{},id{},spawnTick{},lastDie{},lastLeash{},lastWalk{},sampleAt{},positionAt{},absentSince{};
        std::uint16_t occurrence{};
        std::uint8_t dieAttempts{},recipe{};
        bool repaired{},replacement{},deathHeld{},deathOrderCanConfirm{};
        bool guestProofRecorded{},guestProofChecked{},guestRosterCredit{},awaitingQueuedFinisher{};
        PlayerLethal playerLethal{};
        // Scoped by this occurrence, its two boot-bound IDs and the host generation.
        // A death page has no melee serial. Never infer a kill from an older
        // surviving wound once the helper hit has deliberately left this life up.
        struct ProtectedContact {
            std::uint64_t serial{},attackerBoot{},at{};
            std::uint32_t generation{};
            // The hit channel accepts out-of-order requests inside its receipt
            // window. A gap between protected serials can be an ordinary hit.
            std::bitset<GuestHitReceiptWindow> contacts{};
            bool Excludes(std::uint64_t hit)const{
                if(!hit||hit>serial)return false;
                const auto age=serial-hit;
                return age>=contacts.size()||contacts[age];
            }
            bool Reserve(std::uint64_t guest,std::uint32_t gen,std::uint64_t hit,std::uint64_t now){
                if(Excludes(hit)||now<at)return false;
                if(hit>serial){contacts<<=hit-serial;serial=hit;}
                contacts.set(serial-hit);
                attackerBoot=guest;generation=gen;at=now;
                return true;
            }
        } protectedMelee{};
        std::uint64_t guestDamageAt{},tinySince{};
        std::uint32_t recoveryGeneration{};
        std::uint64_t terminalFinisher{};
        std::uint64_t deathReceipt{};
        DeathAction releasedAction{};
        HostDeathOrder hostOrder{};
        std::uint32_t terminalGeneration{},observedHostGeneration{},spawnGeneration{};
        HealthParameters parameters{};
        bool namedBody{},scriptBody{},lateScriptPair{};
        std::uintptr_t deathHealthBinding{},deathActorBody{},deathActorEntry{};
        bool terminalVictimReleased{}, settlementAttempted{};
        std::uint64_t boundHostBoot{},boundGuestBoot{};
        std::uint64_t boundPeer{},deathTarget{},deathDispatchAt{},pairHeldAt{},mirroredGuest{},mirroredShot{};
        std::uint64_t directorTarget{},pairedAt{},diedAt{};
        bool directorMember{},directorSettlement{};
        std::uint64_t bulletSerial{},bulletAt{};bool bulletOpen{};
        std::uint32_t sentIn{},leashes{},walks{};
        bool seen{},alive{},dead{},gone{},friendly{},factionRead{},dirty{true},moveDone{},moved{},gaveUp{},paired{},located{};
        float x{},y{},z{},health{},drift{},maxDrift{};
        std::int64_t leadMs{};
    };
    struct Theirs {
        PairOwner partner{};
        std::uint64_t partnerAt{};
        std::uint64_t spawner{},location{},id{},firstSeen{},receivedAt{};
        std::uint64_t firstDeadAt{},repairAt{},deathTarget{};
        // A fresh living observation may outlive its position lease. Never carry
        // that witness through a change of body, recipe, friendliness or receiver.
        std::uint64_t scriptLiveReceiver{},scriptLiveAt{};
        HealthParameters parameters{};
        bool scriptConflict{};
        std::uint64_t bulletSerial{},proofAt{};
        std::uint16_t occurrence{};
        std::uint8_t flags{},recipe{};
        std::uint32_t serial{},sampleAgeMs{};
        float x{},y{},z{},health{};
    };
    struct Plan {
        MeleeBody melee{};
        PairOwner partner{};
        std::uintptr_t actor{};
        std::uint32_t slot{};
        std::uint64_t id{},moveTo{},peerId{},peerBoot{},deathShot{};
        bool deathIssued{},deathHeld{},hostOrder{},recheckDeath{};
        DeathAction previousAction{},releasedAction{};
        PeerDeathDamage damage{};
        bool die{},readFaction{},friendly{},moveWorked{},leash{},leashHidden{},leashWorked{},walk{},walkWorked{},lowered{};
        bool pairedRoot{},skipCommit{},namedRetired{};std::uint32_t finisherGeneration{},namedGeneration{};
        float toX{},toY{},toZ{},lowerTo{};
        EnemyReading reading{};
    };
    mutable std::shared_mutex lock_;
    // Keep the last bound pair available to reaction checks during a roster update.
    struct PairedIds {
        std::atomic<std::uint64_t> sample{},local{},peer{};
        std::atomic<std::uint32_t> book{},pairVersion{},binding{},serial{};
        static constexpr std::uint64_t Living=1ull<<13;
        static constexpr unsigned TimeShift=14;
        static PairOwner FreshOwner(std::uint64_t sample,std::uint64_t now){
            const auto received=sample>>PairedIds::TimeShift,age=(sample>>2)&2047;
            if(!sample||now<received||now-received>EnemyFreshMs-age)return {};
            return static_cast<PairOwner>(sample&3);
        }
    };
    std::array<PairedIds,MaxEnemies> pairedIds_{};
    // Candidate addresses only. A health callback must verify the current
    // actor, component and registered participants again before using one.
    std::array<std::atomic<std::uintptr_t>,MaxEnemies> hostBodies_{};
    std::atomic<bool> haveNamedBodies_{};
    void PublishPartner(const Mine& m,const Theirs* peer){
        auto& out=pairedIds_[&m-mine_.data()];
        const bool bound=peer&&PeerLive()&&peer->flags==EnemyAlive&&m.boundPeer==peer->id&&
            m.boundHostBoot==theirSender_&&m.boundGuestBoot==ourBoot_&&!m.dead&&!m.gone&&!m.friendly;
        // A signed death withdraws the binding even if the local fight is still playing.
        if(!bound){out.local=0;++out.binding;}
        // Publish the owner and its own age together. No roster lock is needed
        // in a health callback, even while the next page is being decoded.
        static_assert(EnemyFreshMs<2048);
        // A release or a gap between checks ends the old wait even if the
        // same two players are reported again before the next callback.
        if(!bound||!following_||peer->sampleAgeMs>EnemyFreshMs||
           PairedIds::FreshOwner(out.sample,peer->partnerAt)!=peer->partner)++out.pairVersion;
        out.serial=bound?peer->serial:0;
        out.sample=bound&&following_&&peer->sampleAgeMs<=EnemyFreshMs?
            (peer->partnerAt<<PairedIds::TimeShift)|
            (peer->health>=1.f&&std::isfinite(peer->health)?PairedIds::Living:0)|(std::uint64_t(peer->sampleAgeMs)<<2)|unsigned(peer->partner):0;
        if(bound){out.peer=peer->id;out.book=generation_;out.local=m.id;}
    }
    void ClearPartnerIds(){
        for(auto& ids:pairedIds_){ids.local=0;ids.sample=0;++ids.pairVersion;++ids.binding;}
    }
    std::array<nr_enemy::Key,MaxEnemies> trialMovements_{};
    nr_enemy::Key trialMovement_{};
    Role role_{Role::Join};bool hostAuthority_{};
    bool act_{true},stopped_{},following_{},haveTheirs_{};
    EnemyFollow followMode_{EnemyFollow::EveryOtherStart};
    std::uint32_t seq_{},epoch_{},theirEpoch_{},peerTotal_{},serial_{},cursor_{},liveCursor_{},generation_{},starts_{};
    std::uint64_t theirSender_{},sentAt_{};
    std::uint32_t mineCount_{},theirCount_{};
    std::array<Mine,MaxEnemies> mine_{};
    std::array<Theirs,MaxEnemies> theirs_{};
    struct Ordinal {std::uint64_t spawner{};std::uint16_t next{};};
    std::array<Ordinal,MaxEnemies> natural_{};
    std::vector<EnemyEvent> events_;
    std::vector<unsigned> hostOrderSlots_;
    std::atomic<bool> haveHostOrders_{};
    bool standaloneEncounter_{};
    std::uint64_t lastHostFrame_{};
    struct DeathRecord {
        EnemyEvent event{};
        std::uint64_t hostBoot{},guestBoot{},hostId{},guestId{};
        bool host{};
        std::array<std::uint64_t,HostDeathMaxOffers> hostQueueTicks{};
        PeerDeathDamage damage{};
        bool hostCredit{};
        std::uint32_t victimGeneration{};
        const char* roleEvidence{};
    };
    static_assert(MaxEnemies<=NativeDeathDelays::Slots);
    DeathSettlements settlements_{};
    HostDeathPages hostDeathPages_{};
    NativeDeathDelays nativeDeathDelays_{};
    std::atomic<bool> haveHeldGuestDeaths_{};
    std::atomic<bool> newGuestCredit_{};
    GuestDeathNotices guestNotices_;
    GuestDeathAuthority deathAuthority_{GuestDeathAuthority::BoundNotice};
    NoticeVisual noticeVisual_{};
    std::uint64_t lastHeldGuestFrame_{};
    std::array<DeathRecord,128> deathHistory_{};
    std::uint64_t deathCount_{},ourBoot_{};
    std::uint64_t polls_{},pagesSent_{},pagesReceived_{},pagesOther_{},ignoredSpawns_{},failedSpawns_{},overflow_{},eventsLost_{};
    std::uint64_t killsOrdered_{},killsLanded_{},killsFailed_{},moves_{},movesLate_{},movesFailed_{},leashes_{},leashesFailed_{},leashesHeld_{},driftLoggedAt_{},walks_{},walksFailed_{},healthLowered_{};
    std::uint64_t stalePlans_{},duplicateEntries_{},terminalRegressions_{},guestDeathsReceived_{},pairDeathHolds_{},pairedLethalShots_{};
    float maxDrift_{},driftSum_{},driftLargest_{};
    std::uint32_t driftCount_{};
    struct RosterReport {
        bool act{},following{},haveTheirs{},stopped{},followOn{},retained{};
        std::uint32_t epoch{},seq{},mineCount{},theirCount{},theirEpoch{},peerTotal{};
        std::uint64_t deathCount{},duplicateEntries{},eventsLost{},failedSpawns{},guestDeathsReceived{},healthLowered{};
        std::uint64_t ignoredSpawns{},killsFailed{},killsLanded{},killsOrdered{},leashesFailed{},leashesHeld{};
        std::uint64_t leashes{},movesFailed{},movesLate{},moves{},overflow{},pagesOther{};
        std::uint64_t pagesReceived{},pagesSent{},pairDeathHolds{},pairedLethalShots{},polls{},stalePlans{};
        std::uint64_t terminalRegressions{},walksFailed{},walks{};
        Role role{};
        float maxDrift{};
        decltype(deathHistory_) deathHistory;
        decltype(mine_) mine;
        decltype(theirs_) theirs;
        decltype(hostDeathPages_) hostDeathPages;
        decltype(settlements_) settlements;
        GuestDeathNotices notices;
        const Theirs* Find(std::uint64_t spawner,std::uint16_t occurrence) const {
            for(unsigned i=0;i<theirCount;++i)
                if(theirs[i].spawner==spawner&&theirs[i].occurrence==occurrence)return &theirs[i];
            return nullptr;
        }
        std::string Json() const {
            static constexpr const char* NoState="\"none\"";
            const auto num=[](std::uint64_t v){return std::to_string(v);};
            const auto real=[](float v){return std::isfinite(v)?std::to_string(v):std::string("0");};
            const auto yes=[](bool v){return std::string(v?"true":"false");};
            const auto state=[](std::uint8_t flags) {
                return std::string((flags&EnemyDead)?"\"dead\"":(flags&EnemyGone)?"\"gone\"":(flags&EnemyAlive)?"\"alive\"":"\"pending\"");
            };
            std::uint32_t alive=0,dead=0,gone=0,friendly=0,paired=0,nativeDead=0;
            for(std::uint32_t i=0;i<mineCount;++i) {
                const auto& m=mine[i];
                const auto flags=Flags(m);
                alive+=(flags&EnemyAlive)!=0;dead+=(flags&EnemyDead)!=0;gone+=(flags&EnemyGone)!=0;friendly+=m.friendly?1:0;
                nativeDead+=m.dead?1:0;
                paired+=Find(m.spawner,m.occurrence)?1:0;
            }
            std::string out="{\"act\":"+yes(act)+",\"stopped\":"+yes(stopped)+",\"following\":"+yes(following&&!retained)+",\"seq\":"+num(seq)+",\"epoch\":"+num(epoch)
                +",\"peerEpoch\":"+(haveTheirs?num(theirEpoch):std::string("null"))+",\"spawned\":"+num(mineCount)+",\"peerSpawned\":"+num(peerTotal)
                +",\"alive\":"+num(alive)+",\"dead\":"+num(dead)+",\"gone\":"+num(gone)+",\"friendly\":"+num(friendly)+",\"paired\":"+num(paired)
                +",\"unpaired\":"+num(mineCount-paired)+",\"polls\":"+num(polls)+",\"pagesSent\":"+num(pagesSent)+",\"pagesReceived\":"+num(pagesReceived)
                +",\"pagesOther\":"+num(pagesOther)+",\"ignoredSpawns\":"+num(ignoredSpawns)+",\"failedSpawns\":"+num(failedSpawns)+",\"overflow\":"+num(overflow)
                +",\"eventsLost\":"+num(eventsLost)+",\"killsOrdered\":"+num(killsOrdered)+",\"killsLanded\":"+num(killsLanded)+",\"killsFailed\":"+num(killsFailed)
                +",\"guestNativeDeathsReceived\":"+num(guestDeathsReceived)+",\"peerDeathsHeldForLocalPair\":"+num(pairDeathHolds)
                +",\"pairedLethalShotsLinked\":"+num(pairedLethalShots)
                +",\"moves\":"+num(moves)+",\"movesLate\":"+num(movesLate)+",\"movesFailed\":"+num(movesFailed)+",\"followOn\":"+yes(followOn)+",\"walks\":"+num(walks)+",\"walksFailed\":"+num(walksFailed)+",\"healthLowered\":"+num(healthLowered)+",\"leashes\":"+num(leashes)+",\"leashesHeld\":"+num(leashesHeld)+",\"leashesFailed\":"+num(leashesFailed)
                +",\"stalePlans\":"+num(stalePlans)+",\"duplicateEntries\":"+num(duplicateEntries)+",\"terminalRegressions\":"+num(terminalRegressions)
                +",\"role\":\""+(role==Role::Host?"host":"guest")+"\",\"retained\":"+yes(retained)+",\"nativeDead\":"+num(nativeDead)+",\"wireVersion\":"+num(EnemyVersion)+",\"maxDrift\":"+real(maxDrift)+",\"list\":[";
            for(std::uint32_t i=0;i<mineCount && i<64;++i) {
                const auto& m=mine[i];
                const auto* t=Find(m.spawner,m.occurrence);
                out+=i?",":"";
                out+="{\"spawner\":"+Hex(m.spawner)+",\"occurrence\":"+num(m.occurrence)+",\"location\":"+Hex(m.location)+",\"id\":"+Hex(m.id)+",\"state\":"+state(Flags(m))
                    +",\"friendly\":"+yes(m.friendly)+",\"health\":"+real(m.health)+",\"drift\":"+real(m.drift)+",\"maxDrift\":"+real(m.maxDrift)
                    +",\"leadMs\":"+std::to_string(m.leadMs)+",\"dieAttempts\":"+num(m.dieAttempts)+",\"moved\":"+yes(m.moved)+",\"walks\":"+num(m.walks)+",\"leashes\":"+num(m.leashes)+",\"peerState\":"+(t?state(t->flags):std::string(NoState));
                if(t)out+=",\"peerLocation\":"+Hex(t->location)+",\"peerId\":"+Hex(t->id)+",\"peerHealth\":"+real(t->health);
                if(m.protectedMelee.serial)out+=",\"protectedGuestMelee\":{\"serial\":"+num(m.protectedMelee.serial)+
                    ",\"attackerBoot\":"+num(m.protectedMelee.attackerBoot)+",\"generation\":"+num(m.protectedMelee.generation)+
                    ",\"tick\":"+num(m.protectedMelee.at)+"}";
                if(m.guestRosterCredit)out+=",\"guestDeathCredited\":true,\"nativeDead\":"+yes(m.dead);
                if(m.deathTarget||m.pairHeldAt||m.deathDispatchAt||m.mirroredGuest){
                    out+=",\"guestReportedTarget\":"+Hex(m.deathTarget)+",\"localPairHeldAt\":"+num(m.pairHeldAt)+
                        ",\"terminalDispatchAt\":"+num(m.deathDispatchAt)+",\"mirroredGuest\":"+Hex(m.mirroredGuest)+",\"heldForLocalPair\":"+yes(m.deathHeld);
                    if(m.deathTarget)out+=",\"guestDeathShot\":"+num(m.bulletSerial);
                    if(m.mirroredGuest)out+=",\"mirroredDeathShot\":"+num(m.mirroredShot);
                }
                out+='}';
            }
            out+="],\"hostDeathPages\":"+hostDeathPages.Json()+",\"deathSettlements\":"+settlements.Json()+",\"deathHistoryTotal\":"+num(deathCount)+",\"deathHistory\":[";
            const auto first=deathCount>(deathHistory.size())?deathCount-deathHistory.size():0;
            for(auto i=first;i<deathCount;++i){
                const auto& r=deathHistory[i%deathHistory.size()];const auto& e=r.event;
                if(i!=first)out+=',';
                out+="{\"host\":"+yes(r.host)+",\"hostBoot\":"+num(r.hostBoot)+",\"guestBoot\":"+num(r.guestBoot)+
                     ",\"run\":"+num(e.seq)+",\"encounter\":"+num(e.epoch)+",\"spawner\":"+num(e.spawner)+
                     ",\"occurrence\":"+num(e.occurrence)+",\"hostId\":"+num(r.hostId)+",\"guestId\":"+num(r.guestId)+
                     ",\"tick\":"+num(e.tick)+",\"event\":\""+EnemyEventName(e.kind)+"\"";
                if(r.victimGeneration)out+=",\"victimGeneration\":"+num(r.victimGeneration);
                if(r.roleEvidence)out+=",\"terminalVictimObservation\":\""+std::string(r.roleEvidence)+"\"";
                if(e.kind==EnemyEventKind::GuestProof)out+=",\"advancedRoster\":"+yes(r.hostCredit)+",\"advancedPeerRoster\":"+yes(e.value!=0);
                if(r.damage.amount>0.f){
                    out+=",\"peerDeathDamage\":{\"requested\":"+real(r.damage.amount)+",\"beforeHp\":"+std::to_string(r.damage.before);
                    if(r.damage.after)out+=",\"afterHp\":"+std::to_string(*r.damage.after);
                    out+='}';
                }
                if(r.hostQueueTicks[0]){
                    out+=",\"hostDeathQueueTicks\":[";
                    for(unsigned n=0;n<r.hostQueueTicks.size()&&r.hostQueueTicks[n];++n){
                        if(n)out+=',';
                        out+=num(r.hostQueueTicks[n]);
                    }
                    out+=']';
                }
                if(e.kind==EnemyEventKind::ReplicaReleased||NativeDeathEvent(e.kind))out+=",\"move\":"+num(e.value);
                out+='}';
            }
            return out+"],\"guestDeathNotices\":"+notices.Json()+"}";
        }
    };
    std::shared_ptr<const RosterReport> retainedRoster_;
    void CaptureRosterLocked(RosterReport& row,bool retained) const {
        row.retained=retained;row.followOn=FollowOn();row.notices=guestNotices_;
        row.act=act_;row.deathCount=deathCount_;row.deathHistory=deathHistory_;
        row.duplicateEntries=duplicateEntries_;row.epoch=epoch_;row.eventsLost=eventsLost_;
        row.failedSpawns=failedSpawns_;row.following=following_;row.guestDeathsReceived=guestDeathsReceived_;
        row.haveTheirs=haveTheirs_;row.healthLowered=healthLowered_;row.hostDeathPages=hostDeathPages_;
        row.ignoredSpawns=ignoredSpawns_;row.killsFailed=killsFailed_;row.killsLanded=killsLanded_;
        row.killsOrdered=killsOrdered_;row.leashesFailed=leashesFailed_;row.leashesHeld=leashesHeld_;
        row.leashes=leashes_;row.maxDrift=maxDrift_;row.mineCount=mineCount_;
        row.mine=mine_;row.movesFailed=movesFailed_;row.movesLate=movesLate_;
        row.moves=moves_;row.overflow=overflow_;row.pagesOther=pagesOther_;
        row.pagesReceived=pagesReceived_;row.pagesSent=pagesSent_;row.pairDeathHolds=pairDeathHolds_;
        row.pairedLethalShots=pairedLethalShots_;row.peerTotal=peerTotal_;row.polls=polls_;
        row.role=role_;row.seq=seq_;row.settlements=settlements_;
        row.stalePlans=stalePlans_;row.stopped=stopped_;row.terminalRegressions=terminalRegressions_;
        row.theirCount=theirCount_;row.theirEpoch=theirEpoch_;row.theirs=theirs_;
        row.walksFailed=walksFailed_;row.walks=walks_;
    }
    // Only the one thread inside AfterFrame touches these.
    std::atomic<bool> polling_{};
    std::uint64_t lastSymbol_{},polledAt_{};
    std::array<Plan,MaxEnemies> plans_{}; // here, not on a script thread's stack

    void Note(EnemyEventKind kind,const Mine& m,std::uint64_t now,std::uint64_t value=0,PeerDeathDamage damage={},const char* roleEvidence=nullptr) {
        if(kind==EnemyEventKind::Dead){
            settlements_.Dead(m.deathReceipt,now);
            if(scoreDeath&&role_==Role::Host&&hostAuthority_&&m.factionRead&&!m.friendly&&ourBoot_&&theirSender_){
                const nr_enemy::Key key{seq_,epoch_,generation_,m.spawner,m.id,m.occurrence};
                scoreDeath(ourBoot_,theirSender_,key,m.deathOrderCanConfirm&&m.mirroredGuest&&m.mirroredGuest==m.boundPeer);
            }
            if(presentationDeath&&m.boundHostBoot&&m.boundGuestBoot)
                presentationDeath(m.boundHostBoot,m.boundGuestBoot,ViewLocked(static_cast<unsigned>(&m-mine_.data())),
                    role_==Role::Host,m.terminalGeneration?m.terminalGeneration:m.observedHostGeneration,now);
            if(m.terminalFinisher&&terminalObservation)
                terminalObservation(ViewLocked(static_cast<unsigned>(&m-mine_.data())),TerminalObservation::NativeDeath,now);
        }
        if(kind==EnemyEventKind::Ordered)settlements_.Issued(m.deathReceipt,now);
        const bool terminal=NativeDeathEvent(kind)||kind==EnemyEventKind::Dead||kind==EnemyEventKind::Held||kind==EnemyEventKind::ReplicaReleased||
                            kind==EnemyEventKind::Ordered||kind==EnemyEventKind::Landed||kind==EnemyEventKind::GaveUp||
                            kind==EnemyEventKind::GuestProof||kind==EnemyEventKind::GuestProofChecked;
        if(terminal&&m.boundPeer&&ourBoot_&&theirSender_&&PeerLive()&&m.factionRead&&!m.friendly){
            const bool host=role_==Role::Host;
            deathHistory_[deathCount_++%deathHistory_.size()]={
                {now,seq_,epoch_,kind,m.spawner,m.id,value,m.occurrence},
                host?ourBoot_:theirSender_,host?theirSender_:ourBoot_,
                host?m.id:m.boundPeer,host?m.boundPeer:m.id,host,m.hostOrder.ticks,damage,m.guestRosterCredit,m.terminalGeneration,roleEvidence};
        }
        if(events_.size()>=MaxEnemyEvents){++eventsLost_;return;}
        events_.push_back({now,seq_,epoch_,kind,m.spawner,m.id,value,m.occurrence});
    }
    void ClearMine() {
        ClearPartnerIds();
        haveNamedBodies_=false;
        for(auto& body:hostBodies_)body=0;
        nativeDeathDelays_={};haveHeldGuestDeaths_=false;
        newGuestCredit_=false;
        mineCount_=0;cursor_=liveCursor_=0;maxDrift_=0;natural_={};++generation_;
        hostOrderSlots_.clear();haveHostOrders_=false;standaloneEncounter_=false;
    }
    bool FollowOn() const {return followMode_==EnemyFollow::On || (followMode_==EnemyFollow::EveryOtherStart && starts_%2==1);}
    static float Distance(float ax,float ay,float az,float bx,float by,float bz) {
        const auto dx=ax-bx,dy=ay-by,dz=az-bz;
        return std::sqrt(dx*dx+dy*dy+dz*dz);
    }
    static bool Placed(const Theirs& t) {return t.x!=0.0f || t.y!=0.0f || t.z!=0.0f;}
    const Theirs* Find(std::uint64_t spawner,std::uint16_t occurrence) const {
        for(std::uint32_t i=0;i<theirCount_;++i)if(theirs_[i].spawner==spawner && theirs_[i].occurrence==occurrence)return &theirs_[i];
        return nullptr;
    }
    bool PeerLive() const {return haveTheirs_ && theirEpoch_==epoch_;}
    static bool Fresh(const Theirs& t,std::uint64_t now) {
        return now>=t.receivedAt && t.sampleAgeMs<=EnemyFreshMs && now-t.receivedAt<=EnemyFreshMs-t.sampleAgeMs;
    }
    static std::uint8_t Flags(const Mine& m) {
        if(m.guestRosterCredit)return EnemyDead;
        return static_cast<std::uint8_t>((m.alive?EnemyAlive:0)|(m.dead?EnemyDead:0)|(m.gone?EnemyGone:0)|(m.friendly?EnemyFriendly:0));
    }
    static bool ReserveTerminalCall(Mine& m,std::uint64_t now){
        if(!now||(m.deathDispatchAt&&(now<m.deathDispatchAt||now-m.deathDispatchAt<EnemyDieRetryMs)))return false;
        m.deathDispatchAt=now;return true;
    }
    void BindPeer(Mine& m,std::uint64_t id,std::uint64_t now) {
        m.guestDamageAt=m.tinySince=0;m.protectedMelee={};
        m.boundPeer=id;
        if(!m.pairedAt)m.pairedAt=now;
        m.boundHostBoot=role_==Role::Host?ourBoot_:theirSender_;
        m.boundGuestBoot=role_==Role::Join?ourBoot_:theirSender_;
        if(role_==Role::Join)PublishPartner(m,Find(m.spawner,m.occurrence));
    }
    void Notice(GuestNoticeKey key,const Mine* m,const Theirs* t,std::uint64_t now,const char* reason,
                bool receipt,bool advanced=false) {
        GuestNoticeDecision d{};
        d.reason=reason;d.authority=role_==Role::Host&&hostAuthority_&&act_&&!stopped_;
        d.bookGeneration=generation_;d.peerAlreadyDead=t&&t->flags==EnemyDead;
        if(m){
            d.registeredHost=m->id;d.boundGuest=m->boundPeer;
            if(t&&m->playerLethal.Matches(key.shot,m->observedHostGeneration,t->proofAt,now))d.cause=m->playerLethal;
            d.registeredGeneration=m->terminalGeneration;d.observedGeneration=m->observedHostGeneration;
            d.bound=following_&&PeerLive()&&key.run==seq_&&key.encounter==epoch_&&key.hostBoot==ourBoot_&&
                key.guestBoot==theirSender_&&m->boundHostBoot==ourBoot_&&m->boundGuestBoot==theirSender_&&
                t&&m->id==key.hostId&&t->id==key.guestId&&m->boundPeer&&m->boundPeer==t->id;
            if(noticeVisual_&&d.authority&&d.bound&&d.registeredGeneration&&d.registeredGeneration==d.observedGeneration){
                const unsigned slot=static_cast<unsigned>(m-mine_.data());
                d.visual=noticeVisual_({seq_,epoch_,generation_,m->spawner,m->id,m->occurrence},slot,
                                       m->boundPeer,d.registeredGeneration,now);
            }
        }
        guestNotices_.RecordDecision(key,d,now,receipt,advanced);
    }
    void BeginDeathReceipt(Mine& m,const Theirs& peer,std::uint64_t at){
        if(m.deathReceipt||!at||!m.id||!peer.id||!PeerLive()||!ourBoot_||!theirSender_)return;
        const bool host=role_==Role::Host;
        m.deathReceipt=settlements_.Begin(host?ourBoot_:theirSender_,host?theirSender_:ourBoot_,seq_,epoch_,
            m.spawner,m.occurrence,host?m.id:peer.id,host?peer.id:m.id,at);
        if(m.dead)settlements_.Dead(m.deathReceipt,m.diedAt);
    }
    void ApplyBoundGuestProof(Mine& m,Theirs& t,std::uint64_t now,bool receipt=false,bool tinyRecovery=false) {
        if(!t.deathTarget||t.deathTarget!=m.id)return;
        const GuestNoticeKey key{ourBoot_,theirSender_,m.spawner,m.id,t.id,t.bulletSerial,seq_,epoch_,m.occurrence};
        const auto record=[&](const char* reason,bool advanced=false){Notice(key,&m,&t,now,reason,receipt,advanced);};
        if(!hostAuthority_||role_!=Role::Host||!act_||stopped_){record("host authority unavailable");return;}
        if(!PeerLive()||!ourBoot_||!theirSender_||!m.boundPeer||m.boundPeer!=t.id||
           m.boundHostBoot!=ourBoot_||m.boundGuestBoot!=theirSender_){record("awaiting exact peer binding");return;}
        if(!m.seen||!m.factionRead||m.friendly||m.gone||m.dead||
           (t.flags!=EnemyAlive&&t.flags!=EnemyDead)){record("body no longer eligible");return;}
        if(m.guestRosterCredit){record("already credited");return;}
        if(m.terminalGeneration&&m.observedHostGeneration&&m.terminalGeneration!=m.observedHostGeneration){
            record("host body generation changed");return;
        }
        if(!t.bulletSerial&&m.protectedMelee.serial&&!m.terminalFinisher&&!tinyRecovery&&
           !m.playerLethal.bullet&&m.playerLethal.serial<=m.protectedMelee.serial&&
           (m.playerLethal.received<m.protectedMelee.at||m.protectedMelee.Excludes(m.playerLethal.serial))){
            record("protected guest melee cannot prove death");return;
        }
        if(deathAuthority_==GuestDeathAuthority::PlayerLethal&&!tinyRecovery&&
           !m.terminalFinisher&&!m.playerLethal.Matches(t.bulletSerial,m.observedHostGeneration,t.proofAt,now)){
            record("no linked player lethal wound or finisher");return;
        }
        const bool peerAdvanced=t.flags==EnemyAlive;
        const bool credit=standaloneEncounter_&&m.terminalGeneration&&m.observedHostGeneration==m.terminalGeneration;
        record(credit?(tinyRecovery?"settled persistent one HP after guest damage":"credited bound host occurrence"):"awaiting host body generation",credit);
        BeginDeathReceipt(m,t,t.proofAt);
        if(credit){
            if(tinyRecovery)m.recoveryGeneration=m.observedHostGeneration;
            m.guestRosterCredit=true;m.dirty=true;newGuestCredit_=true;haveHeldGuestDeaths_=true;}
        // The ordinary peer row may already say dead. It never supplies host credit.
        if(peerAdvanced){t.firstDeadAt=t.proofAt;t.flags=EnemyDead;}
        if(!m.guestProofRecorded){
            m.guestProofRecorded=true;Note(EnemyEventKind::GuestProof,m,t.proofAt,peerAdvanced);
        }
    }
    void ReceiveGuestNotice(const EnemyPage& page,const EnemyEntry& e,std::uint64_t now) {
        const GuestNoticeKey key{page.receiver,page.sender,e.spawner,e.deathTarget,e.id,e.bulletSerial,page.seq,page.epoch,e.occurrence};
        auto* t=const_cast<Theirs*>(Find(e.spawner,e.occurrence));
        auto end=mine_.begin()+mineCount_;
        auto it=std::find_if(mine_.begin(),end,[&](const Mine& m){return m.spawner==e.spawner&&m.occurrence==e.occurrence;});
        Mine* m=it!=end?&*it:nullptr;
        const char* why=nullptr;
        if(page.role!=Role::Join||role_!=Role::Host||!hostAuthority_||!act_||stopped_)why="host authority unavailable";
        else if(!following_||page.seq!=seq_||page.epoch!=epoch_||!PeerLive())why="run or encounter differs";
        else if(!ourBoot_||!theirSender_||page.receiver!=ourBoot_||page.sender!=theirSender_)why="boot pair differs";
        else if(!e.id||!e.deathTarget||e.flags!=EnemyDead)why="invalid death notice";
        else if(!m||m->id!=e.deathTarget)why="host occurrence or body differs";
        else if(!t||t->id!=e.id||(t->flags&(EnemyGone|EnemyFriendly)))why="guest occurrence or body differs";
        else if(m->boundPeer&&(m->boundPeer!=e.id||m->boundHostBoot!=ourBoot_||m->boundGuestBoot!=theirSender_))why="bound pair differs";
        else if(t->deathTarget&&(t->deathTarget!=e.deathTarget||t->bulletSerial!=e.bulletSerial))why="notice conflicts with original death";
        else if(m->guestRosterCredit)why="already credited";
        else if(m->dead)why="host native death already counted";
        else if(!m->seen||!m->factionRead||m->friendly||m->gone)why="host body unavailable or friendly";
        else if(m->terminalGeneration&&m->observedHostGeneration&&m->terminalGeneration!=m->observedHostGeneration)
            why="host body generation changed";
        if(why){
            if(m&&m->terminalFinisher&&terminalObservation&&t&&key.hostId==m->id&&key.guestId==m->boundPeer&&
               key.hostBoot==m->boundHostBoot&&key.guestBoot==m->boundGuestBoot&&!key.shot&&page.seq==seq_&&page.epoch==epoch_)
                terminalObservation(ViewLocked(static_cast<unsigned>(m-mine_.data())),TerminalObservation::Notice,now);
            Notice(key,m,t,now,why,true);return;
        }
        // A director member may die before its first ordinary guest page. The signed
        // death names both bodies, and the ordinary roster independently names the guest.
        if(!m->boundPeer&&m->directorMember&&t->flags==EnemyDead&&t->recipe==WaveSpawnRecipe&&
           m->terminalGeneration&&m->terminalGeneration==m->observedHostGeneration)
            BindPeer(*m,t->id,now);
        if(!t->deathTarget){
            ++guestDeathsReceived_;t->proofAt=now;t->bulletSerial=e.bulletSerial;t->deathTarget=m->id;
        }
        ApplyBoundGuestProof(*m,*t,now,true);
    }
    bool HostDeathPair(const Mine& m,const Theirs* peer) const {
        return standaloneEncounter_ && following_ && act_ && !stopped_ && hostAuthority_ && role_==Role::Join &&
               PeerLive() && m.boundHostBoot==theirSender_ && m.boundGuestBoot==ourBoot_ && ourBoot_ && theirSender_ &&
               m.seen && m.factionRead && !m.friendly && !m.dead && !m.gone && peer &&
               peer->flags==EnemyDead && m.boundPeer && m.boundPeer==peer->id &&
               (!m.lateScriptPair||(!peer->scriptConflict&&peer->scriptLiveReceiver==ourBoot_));
    }
    void TrackHostDeath(unsigned slot,const Theirs* peer) {
        auto& m=mine_[slot];
        if(m.hostOrder.tracked)return;
        if(peer&&peer->flags==EnemyDead&&(!m.directorTarget||m.directorTarget==peer->id)&&
           (!m.boundPeer||m.boundPeer==peer->id)){
            BeginDeathReceipt(m,*peer,peer->firstDeadAt);
            if(!m.boundPeer)settlements_.Sample(m.deathReceipt,DeathGate::Unbound,peer->receivedAt);
        }
        if(!HostDeathPair(m,peer))return;
        m.hostOrder.tracked=true;
        if(std::find(hostOrderSlots_.begin(),hostOrderSlots_.end(),slot)==hostOrderSlots_.end())
            hostOrderSlots_.push_back(slot);
        haveHostOrders_=true;
    }
    static EnemyEntry Entry(const Mine& m,std::uint64_t now) {
        EnemyEntry e;
        e.spawner=m.spawner;e.location=m.location;e.id=m.id;e.occurrence=m.occurrence;e.flags=Flags(m);e.recipe=m.recipe;
        if(m.recipe!=WaveSpawnRecipe||!m.alive||m.positionAt==m.sampleAt){e.x=m.x;e.y=m.y;e.z=m.z;}
        e.health=m.health;
        if(e.flags==EnemyAlive&&m.namedBody&&m.parameters.Valid(e.health))e.parameters=m.parameters;
        e.sampleAgeMs=(!m.sampleAt || now<m.sampleAt)?UINT32_MAX:static_cast<std::uint32_t>((std::min)(now-m.sampleAt,static_cast<std::uint64_t>(UINT32_MAX)));
        return e;
    }
    void Decide(Mine& m,Plan& plan,std::uint64_t now,bool nativePlacement) {
        const auto* t=Find(m.spawner,m.occurrence);
        if(!t || (t->flags&EnemyFriendly)||(m.directorTarget&&m.directorTarget!=t->id))return;
        if(t->flags&EnemyDead) {
            if(!t->id||!m.factionRead||(m.boundPeer&&m.boundPeer!=t->id))return;
            if(hostAuthority_&&role_==Role::Host&&(t->deathTarget!=m.id||
               (deathAuthority_==GuestDeathAuthority::PlayerLethal&&!m.guestRosterCredit)))return;
            if(role_==Role::Host&&standaloneEncounter_&&m.observedHostGeneration&&!m.guestProofRecorded)return;
            if(role_==Role::Host&&m.terminalGeneration&&m.observedHostGeneration&&m.terminalGeneration!=m.observedHostGeneration)return;
            if(m.guestProofRecorded&&!m.guestProofChecked){
                m.guestProofChecked=true;
                Note(EnemyEventKind::GuestProofChecked,m,now);
            }
            if(m.guestRosterCredit&&!m.terminalFinisher&&noticeVisual_){
                // The roster runs before the signed-stage script. Leave an already received
                // finisher its original window, even on a priority death poll.
                const nr_enemy::Key key{seq_,epoch_,generation_,m.spawner,m.id,m.occurrence};
                const auto visual=noticeVisual_(key,plan.slot,m.boundPeer,m.terminalGeneration,now);
                m.awaitingQueuedFinisher=visual.queued.value_or(true);
                if(m.awaitingQueuedFinisher){
                    settlements_.Sample(m.deathReceipt,DeathGate::QueuedFinisher,now);
                    if(!NativeDeathDelays::Expired(t->proofAt,now)){newGuestCredit_=true;return;}
                    settlements_.Sample(m.deathReceipt,DeathGate::Deadline,now);
                    m.awaitingQueuedFinisher=false;
                }
            }
            const bool pairedShot=m.guestRosterCredit&&m.playerLethal.pairedBullet&&m.playerLethal.serial==t->bulletSerial;
            if(hostAuthority_&&role_==Role::Host&&t->bulletSerial&&m.bulletSerial!=t->bulletSerial&&!pairedShot&&
               (now<t->proofAt||now-t->proofAt<GuestBulletWaitMs))return;
            if(role_==Role::Join&&m.replacement&&!m.boundPeer)return;
            plan.peerId=t->id;plan.peerBoot=theirSender_;plan.deathShot=t->bulletSerial;plan.previousAction=m.releasedAction;
            #if defined(NR_NATIVE_COMBAT_R1) && defined(NR_NATIVE_ENEMY_CANDIDATE1)
            if(peerDeathPending){
                if(!m.terminalFinisher&&peerDeathPending(m.id,now))return;
                // The roster and the authenticated cause travel independently. A duplicate page
                // must never restart this short wait. A missing cause still reaches the stock death.
                if(hostAuthority_&&role_==Role::Join&&!m.dieAttempts&&WaitingForDeathCause(t->firstDeadAt,now))return;
            }
#endif
            if(nativePlacement && standaloneEncounter_ && hostAuthority_ && role_==Role::Join && m.boundPeer){
                TrackHostDeath(plan.slot,t);
                return;
            }
            if(m.settlementAttempted||(m.terminalVictimReleased&&m.dieAttempts))return;
            if(m.dieAttempts<MaxDieAttempts)plan.die=!m.lastDie || now-m.lastDie>=EnemyDieRetryMs;
            else if(!m.gaveUp && now-m.lastDie>=EnemyDieRetryMs){m.gaveUp=true;++killsFailed_;Note(EnemyEventKind::GaveUp,m,now);}
            return;
        }
        if(hostAuthority_&&role_==Role::Host)return;
        // A retransmitting network worker is not proof that the game is still sampling.
        // A confirmed death is durable; positions and damage observations are leased.
        if(!Fresh(*t,now)){++stalePlans_;return;}
        if(t->flags&EnemyAlive)plan.lowerTo=t->health;
        if(role_!=Role::Join)return;
        plan.pairedRoot=nativePlacement&&m.boundPeer&&m.boundPeer==t->id;
        // Replaying just the scalar would bypass fallback and reset ordering.
        if(plan.pairedRoot&&m.namedBody&&t->parameters.sequence)plan.lowerTo=0;
        // Pairing may reset while the independent native lease still owns this
        // process. Keep legacy movement off until the generation-aware manager
        // releases it; a reused ID can at most be conservatively held one poll.
        for(const auto& key:trialMovements_)if(key.id&&key.id==m.id)return;
        if(trialMovement_.id&&trialMovement_.id==m.id)return;
        // The standalone renderer follows the host's live body. Its original spawn marker
        // may now be occupied, behind the body, or visible to a player already in combat.
        if(!nativePlacement && !m.moveDone && !(t->flags&EnemyGone) && t->location && t->location!=m.location) {
            if(now-m.spawnTick<=EnemyMoveWindowMs){plan.moveTo=t->location;return;}
            m.moveDone=true;++movesLate_;Note(EnemyEventKind::MoveLate,m,now,t->location);
        }
        if(!FollowOn() || !(t->flags&EnemyAlive) || !m.located || !Placed(*t))return;
        const auto gap=Distance(m.x,m.y,m.z,t->x,t->y,t->z);
        plan.leash=gap>EnemyLeashUnits && (!m.lastLeash || now-m.lastLeash>=EnemyLeashEveryMs);
        plan.walk=gap>EnemyWalkUnits && (!m.lastWalk || now-m.lastWalk>=EnemyWalkEveryMs);
        plan.toX=t->x;plan.toY=t->y;plan.toZ=t->z;
    }
    void RecordDeathAttempt(Mine& m,const Plan& plan,std::uint64_t now) {
        if(plan.deathHeld&&!m.deathHeld){m.deathHeld=true;m.pairHeldAt=now;++pairDeathHolds_;if(!nativeDeathDelays_.Holding(m.id))Note(EnemyEventKind::Held,m,now,plan.peerId);}
        if(plan.releasedAction.instance){
            m.releasedAction=plan.releasedAction;
            Note(plan.releasedAction.actionGeneration?EnemyEventKind::NativeReleased:EnemyEventKind::ReplicaReleased,m,now,plan.releasedAction.move);
        }
        if(plan.deathIssued){
            m.deathOrderCanConfirm=plan.damage.CanConfirmDeath();
            if(hostAuthority_&&role_==Role::Host){
                m.mirroredGuest=m.deathOrderCanConfirm?plan.peerId:0;
                m.mirroredShot=m.deathOrderCanConfirm?plan.deathShot:0;
            }
            m.deathHeld=false;++m.dieAttempts;m.lastDie=now;++killsOrdered_;Note(EnemyEventKind::Ordered,m,now,plan.peerId,plan.damage);
        }
    }
    void Commit(const Plan& plan,std::uint64_t now) {
        auto& m=mine_[plan.slot];
        if(plan.skipCommit||m.id!=plan.id||m.dead||m.gone)return;
        if(plan.namedRetired){
            m.gone=true;m.alive=false;m.dirty=true;hostBodies_[plan.slot]=0;
            PublishPartner(m,nullptr);Note(EnemyEventKind::Gone,m,now);return;
        }
        const auto& r=plan.reading;
        const auto previousSample=m.sampleAt;
        m.sampleAt=now;
        if(!m.melee.slot&&r.alive)m.melee=plan.melee;
        if(role_==Role::Host)hostBodies_[plan.slot]=r.alive?plan.actor:0;
        if(m.partner!=plan.partner){m.partner=plan.partner;m.dirty=true;}
        if(plan.readFaction && r.alive) {
            m.factionRead=true;m.friendly=plan.friendly;
            if(m.friendly)Note(EnemyEventKind::Friendly,m,now);
        }
        auto* t=const_cast<Theirs*>(Find(m.spawner,m.occurrence));
        const bool peerAlive=t&&PeerLive()&&t->id&&t->flags==EnemyAlive;
        if(!m.boundPeer&&peerAlive&&(!m.directorTarget||m.directorTarget==t->id)&&Fresh(*t,now)&&(m.seen||r.alive)&&m.factionRead&&!m.friendly){
            BindPeer(m,t->id,now);
            ApplyBoundGuestProof(m,*t,now);
        }
        m.alive=r.alive;
        if(r.alive) {
            m.absentSince=0;
            if(!m.seen){m.seen=true;m.dirty=true;Note(EnemyEventKind::Alive,m,now);}
            const auto sampled=plan.lowered?plan.lowerTo:r.health;
            // Keep the verified maximum across ordinary wounds. The next
            // signed row carries the new current HP at the same host step.
            if(m.parameters.sequence&&!m.parameters.Valid(sampled))m.parameters={};
            m.health=sampled;
            if(plan.lowered)++healthLowered_;
            if(r.located){m.located=true;m.positionAt=now;m.x=r.x;m.y=r.y;m.z=r.z;}
        }
        else if(m.seen) {
            m.dirty=true;
            if(r.killed) {
                if(role_==Role::Join&&hostAuthority_&&peerAlive&&m.boundPeer==t->id&&!m.dieAttempts&&!m.directorSettlement){
                    m.deathTarget=t->id;
                    if(now>=m.bulletAt&&now-m.bulletAt>=GuestBulletWaitMs){m.bulletSerial=0;m.bulletOpen=false;}
                }
                m.dead=true;m.diedAt=now;m.deathHeld=false;Note(EnemyEventKind::Dead,m,now);
                if(m.deathOrderCanConfirm){++killsLanded_;Note(EnemyEventKind::Landed,m,now);}
            }
            else{
                // NPCs can leave the alive list before npc-killed? updates. Keep
                // polling the same ID across that transition, without killing a despawn.
                if(!m.absentSince)m.absentSince=now;
                if(!m.terminalFinisher&&!m.directorMember&&(!hostAuthority_||(now>=m.absentSince&&now-m.absentSince>=1000))){
                    m.gone=true;Note(EnemyEventKind::Gone,m,now);
                }
            }
        }
        else if(!m.directorMember&&now-m.spawnTick>=EnemyNeverMs){m.gone=true;m.dirty=true;Note(EnemyEventKind::Gone,m,now);}
        if(m.guestDamageAt){
            // Only a fresh host poll can open this exception. Network retries cannot age it.
            constexpr std::uint64_t damageWindow=30000,lowWait=2000,maxSampleGap=1000;
            if(!r.alive||!std::isfinite(r.health)||r.health<=0||now<m.guestDamageAt||now-m.guestDamageAt>damageWindow||
               (m.tinySince&&r.health>1)){
                m.guestDamageAt=m.tinySince=0;
            }else if(r.health<=1){
                if(!m.tinySince||now<previousSample||now-previousSample>maxSampleGap)m.tinySince=now;
                if(t&&t->flags==EnemyDead&&t->deathTarget==m.id&&!t->bulletSerial&&!m.guestRosterCredit&&
                   t->proofAt&&now>=t->proofAt&&now-t->proofAt<=damageWindow&&now-m.tinySince>=lowWait&&
                   m.terminalGeneration&&m.terminalGeneration==m.observedHostGeneration)
                    ApplyBoundGuestProof(m,*t,now,false,true);
            }
        }
        if(m.dead||m.gone)nativeDeathDelays_.Forget(m.id);
        RecordDeathAttempt(m,plan,now);
        if(plan.moveTo && r.alive) {
            m.moveDone=true;
            if(plan.moveWorked){m.moved=true;++moves_;Note(EnemyEventKind::Moved,m,now,plan.moveTo);}
            else{++movesFailed_;Note(EnemyEventKind::MoveFailed,m,now,plan.moveTo);}
        }
        if(plan.leash && r.alive) {
            if(!plan.leashHidden)++leashesHeld_;
            else if(plan.leashWorked){m.lastLeash=now;++m.leashes;++leashes_;Note(EnemyEventKind::Leashed,m,now,static_cast<std::uint64_t>(Distance(m.x,m.y,m.z,plan.toX,plan.toY,plan.toZ)*1000.0f));}
            else{m.lastLeash=now;++leashesFailed_;Note(EnemyEventKind::LeashFailed,m,now);}
        }
        if(plan.walk && r.located && !plan.leashWorked) {
            m.lastWalk=now;
            if(plan.walkWorked){++m.walks;++walks_;}
            else ++walksFailed_;
        }
        if(!t)return;
        if(!m.paired) {
            m.paired=true;m.leadMs=static_cast<std::int64_t>(m.spawnTick)-static_cast<std::int64_t>(t->firstSeen);
            Note(EnemyEventKind::Paired,m,now,static_cast<std::uint64_t>(m.leadMs));
        }
        if(r.alive && r.located && (t->flags&EnemyAlive) && PeerLive() && Fresh(*t,now) && Placed(*t)) {
            m.drift=Distance(m.x,m.y,m.z,t->x,t->y,t->z);
            m.maxDrift=(std::max)(m.maxDrift,m.drift);
            maxDrift_=(std::max)(maxDrift_,m.drift);
            driftSum_+=m.drift;driftLargest_=(std::max)(driftLargest_,m.drift);++driftCount_;
        }
    }
    // How far apart the living pairs are, every few seconds. spawner holds how many.
    void LogDrift(std::uint64_t now) {
        if(!driftCount_ || now-driftLoggedAt_<EnemyDriftLogMs)return;
        driftLoggedAt_=now;
        Mine sample;
        sample.spawner=driftCount_;sample.id=static_cast<std::uint64_t>(driftSum_/static_cast<float>(driftCount_)*1000.0f);
        Note(EnemyEventKind::Drift,sample,now,static_cast<std::uint64_t>(driftLargest_*1000.0f));
    }
    bool CurrentPeerDeath(const Plan& plan,std::uint32_t generation,std::uint64_t reserveAt=0,std::uint32_t actorGeneration=0,bool attemptingDebit=false,bool abandoned=false){
        std::lock_guard guard(lock_);
        if(!following_||generation!=generation_||!PeerLive()||theirSender_!=plan.peerBoot||plan.slot>=mineCount_)return false;
        auto& m=mine_[plan.slot];
        const auto* t=Find(m.spawner,m.occurrence);
        if(m.id!=plan.id||!m.alive||m.dead||m.gone||!m.factionRead||m.friendly||!t||t->id!=plan.peerId||
           (m.boundPeer&&m.boundPeer!=t->id)||t->flags!=EnemyDead||
           (hostAuthority_&&role_==Role::Host&&(t->deathTarget!=m.id||t->bulletSerial!=plan.deathShot)))return false;
        if(hostAuthority_&&role_==Role::Host&&deathAuthority_==GuestDeathAuthority::PlayerLethal){
            const auto creditedGeneration=m.recoveryGeneration?m.recoveryGeneration:m.playerLethal.generation;
            if(!m.guestRosterCredit||!creditedGeneration||creditedGeneration!=m.observedHostGeneration||
               (actorGeneration&&actorGeneration!=creditedGeneration))return false;
        }
        if(plan.hostOrder&&(!HostDeathPair(m,t)||!m.hostOrder.tracked))return false;
        if(role_==Role::Host&&m.terminalGeneration&&m.observedHostGeneration&&m.terminalGeneration!=m.observedHostGeneration)return false;
        if(actorGeneration){
            if(m.terminalGeneration&&m.terminalGeneration!=actorGeneration){
                settlements_.Sample(m.deathReceipt,DeathGate::TargetGenerationChanged,plan.hostOrder?lastHostFrame_:polledAt_,actorGeneration);
                return false;
            }
            m.terminalGeneration=actorGeneration;
        }
        if(abandoned&&role_==Role::Host&&m.guestRosterCredit){
            if(!actorGeneration||!m.settlementAttempted||m.dieAttempts)return false;
            m.settlementAttempted=false;return true;
        }
        if(attemptingDebit&&role_==Role::Host&&m.guestRosterCredit){
            if(!actorGeneration||m.settlementAttempted||m.dieAttempts)return false;
            m.settlementAttempted=true;
            if(!m.terminalVictimReleased)
                Note(EnemyEventKind::NativeHoldEnded,m,m.deathDispatchAt,0,{},"no remaining victim role before debit");
        }
        if(plan.hostOrder){
            if(reserveAt){
                if(!m.hostOrder.pending || reserveAt==m.deathDispatchAt)return false;
                m.hostOrder.pending=false;m.deathDispatchAt=reserveAt;
            }
            return true;
        }
        return !reserveAt||ReserveTerminalCall(m,reserveAt);
    }
    static void SnapshotBody(Plan& plan,const Mine& m){
        plan.melee=m.melee;
        if(m.namedBody||m.scriptBody)plan.namedGeneration=m.spawnGeneration;
    }
    // Life queries use the script name. Bracket them with independent live
    // lookups, outside the book lock. Only a readable conflict retires a row.
    template<class Natives> static bool CheckNamed(Natives& natives,Plan& plan){
        if(!plan.namedGeneration)return true;
        if(plan.skipCommit||plan.namedRetired)return false;
        MeleeBody body{};
        if constexpr(requires{natives.MeleeBinding(plan.id,std::uintptr_t{});})
            body=natives.MeleeBinding(plan.id,0);
        if(!body.slot||!body.generation){plan.skipCommit=true;return false;}
        nr_enemy::View enrolled{};
        enrolled.key.id=plan.id;enrolled.enrolledHandle=plan.melee.slot;enrolled.enrolledGeneration=plan.namedGeneration;
        if(enrolled.AdmitsBody(plan.id,body.slot,body.generation))return true;
        plan.namedRetired=true;return false;
    }
    template<class Natives> void ApplyPeerDeath(Natives& natives,Plan& plan,std::uint32_t generation,std::uint64_t now){
        if(!CheckNamed(natives,plan)||!CurrentPeerDeath(plan,generation))return;
        const auto current=[&](bool reserve,std::uint32_t actorGeneration=0,bool attemptingDebit=false,bool abandoned=false){
            if(!abandoned&&(reserve||attemptingDebit)&&!CheckNamed(natives,plan))return false;
            return CurrentPeerDeath(plan,generation,reserve?now:0,actorGeneration,attemptingDebit,abandoned);
        };
        if constexpr(requires{natives.MirrorPeerDeath(plan.id,plan.peerId,plan.previousAction,current);}){
            const auto action=natives.MirrorPeerDeath(plan.id,plan.peerId,plan.previousAction,current);
            plan.recheckDeath=action.recheckBeforeDamage;plan.deathHeld=action.held;plan.deathIssued=action.issued;plan.releasedAction=action.released;plan.damage=action.damage;
        }else{
            const auto state=natives.PeerDeathState(plan.id);
            plan.deathHeld=state==PeerDeath::Paired;
            if(state==PeerDeath::Ready&&current(true))plan.deathIssued=natives.Die(plan.id);
        }
    }
    bool WatchingHostDeath(unsigned slot) const {
        if(slot>=mineCount_)return false;
        const auto& m=mine_[slot];
        return m.hostOrder.tracked && (m.hostOrder.pending || m.hostOrder.count<HostDeathMaxOffers) &&
               HostDeathPair(m,Find(m.spawner,m.occurrence));
    }
    template<class Natives> void PollHostDeaths(Natives& natives,std::uint64_t now){
        if(!haveHostOrders_ || !now || lastHostFrame_==now)return;
        lastHostFrame_=now;
        if(natives.Paused()||natives.Faulted())return;
        unsigned count{};
        std::uint32_t generation{};
        std::array<unsigned,MaxEnemies> slots;
        {
            std::lock_guard guard(lock_);
            std::erase_if(hostOrderSlots_,[&](unsigned slot){return !WatchingHostDeath(slot);});
            count=static_cast<unsigned>(hostOrderSlots_.size());
            haveHostOrders_=count!=0;
            std::copy(hostOrderSlots_.begin(),hostOrderSlots_.end(),slots.begin());
            generation=generation_;
        }
        for(unsigned i=0;i<count&&!natives.Faulted();++i){
            Plan plan{};
            {
                std::lock_guard guard(lock_);
                plan.slot=slots[i];
                if(generation!=generation_||!WatchingHostDeath(plan.slot))continue;
                const auto& m=mine_[plan.slot];
                SnapshotBody(plan,m);
                plan.hostOrder=true;plan.id=m.id;plan.peerId=m.boundPeer;plan.peerBoot=theirSender_;plan.previousAction=m.releasedAction;
            }
            if(CheckNamed(natives,plan)){
                if constexpr(requires{natives.ReadEnemyLife(plan.id);})plan.reading=natives.ReadEnemyLife(plan.id);
                else plan.reading=natives.ReadEnemy(plan.id);
                CheckNamed(natives,plan);
            }
            if(natives.Faulted())break;
            {
                std::lock_guard guard(lock_);
                if(generation!=generation_||!WatchingHostDeath(plan.slot))continue;
                auto& m=mine_[plan.slot];
                if(m.id!=plan.id||m.boundPeer!=plan.peerId||theirSender_!=plan.peerBoot)continue;
                if(plan.namedRetired){Commit(plan,now);continue;}
                if(plan.skipCommit||(!plan.reading.alive&&!plan.reading.killed)){
                    settlements_.Sample(m.deathReceipt,DeathGate::LifeUnavailable,now,m.terminalGeneration);continue;
                }
                if(plan.reading.killed){Commit(plan,now);continue;}
                auto& order=m.hostOrder;
                if(order.count<HostDeathMaxOffers && (!order.count ||
                   (now>order.ticks[order.count-1] && now-order.ticks[order.count-1]>HostDeathRetryMs))){
                    order.ticks[order.count++]=now;order.pending=true;
                    Note(EnemyEventKind::HostQueued,m,now,order.count);
                }
                if(!order.pending)continue;
            }
            ApplyPeerDeath(natives,plan,generation,now);
            std::lock_guard guard(lock_);
            if(generation!=generation_||plan.slot>=mineCount_)continue;
            auto& m=mine_[plan.slot];
            if(m.id!=plan.id||m.boundPeer!=plan.peerId||theirSender_!=plan.peerBoot||!HostDeathPair(m,Find(m.spawner,m.occurrence)))continue;
            if(plan.namedRetired){Commit(plan,now);continue;}
            // An unreadable identity check is transient: it may follow a reservation that consumed the
            // pending offer without any native call. Restore that offer so the next good frame retries.
            if(plan.skipCommit){if(!plan.deathIssued)m.hostOrder.pending=true;Commit(plan,now);continue;}
            // Several offers can arrive during one local move. Only a single stock call waits for its release.
            // A controller can change after reserving the last offer, before any native damage.
            if(!plan.deathIssued&&m.deathDispatchAt==now&&!m.hostOrder.pending)
                settlements_.Sample(m.deathReceipt,DeathGate::ReservedWithoutBlow,now,m.terminalGeneration);
            if(plan.deathHeld||plan.recheckDeath)m.hostOrder.pending=true;
            RecordDeathAttempt(m,plan,now);
        }
        if(natives.Faulted()){std::lock_guard guard(lock_);stopped_=true;}
    }
    bool CurrentHeldGuest(const NativeDeathDelays::Subject& subject,std::uint32_t generation)const{
        if(generation!=generation_||!standaloneEncounter_||!following_||!act_||stopped_||
           role_!=Role::Host||!hostAuthority_||!PeerLive()||subject.slot>=mineCount_)return false;
        const auto& m=mine_[subject.slot];
        const auto* t=Find(m.spawner,m.occurrence);
        return m.seen&&m.alive&&!m.dead&&!m.gone&&m.factionRead&&!m.friendly&&m.id==subject.id&&
               m.terminalGeneration==subject.generation&&(!m.guestRosterCredit||m.observedHostGeneration==subject.generation)&&m.boundPeer==subject.peer&&ourBoot_&&theirSender_&&
               m.boundHostBoot==ourBoot_&&m.boundGuestBoot==theirSender_&&t&&t->flags==EnemyDead&&
               t->id==subject.peer&&t->deathTarget==m.id;
    }
    // The normal roster discovers a guest kill. Once native playback holds it,
    // check those few exact infected at the next eligible game frame. The guest's
    // existing receive path already services its pending host orders every frame.
    template<class Natives> void PollHeldGuestDeaths(Natives& natives,std::uint64_t now){
        if(!haveHeldGuestDeaths_||now<=polledAt_||now<=lastHeldGuestFrame_||natives.Paused()||natives.Faulted())return;
        lastHeldGuestFrame_=now;
        std::array<NativeDeathDelays::Subject,MaxEnemies> subjects{};
        unsigned count{};std::uint32_t generation{};
        {
            std::lock_guard guard(lock_);
            generation=generation_;
            std::array<bool,MaxEnemies> queued{};
            NativeDeathDelays::Subjects held{};
            const auto heldCount=nativeDeathDelays_.PendingSubjects(held);
            for(unsigned i=0;i<heldCount;++i){
                const auto& subject=held[i];
                if(CurrentHeldGuest(subject,generation)&&!queued[subject.slot]){
                    queued[subject.slot]=true;subjects[count++]=subject;
                }
            }
            // Strongly bound credit is also pending when no native victim action was registered.
            for(unsigned i=0;i<mineCount_;++i){
                const auto& m=mine_[i];
                const NativeDeathDelays::Subject subject{m.id,m.boundPeer,m.terminalGeneration,i};
                if(!queued[i]&&m.guestRosterCredit&&CurrentHeldGuest(subject,generation))subjects[count++]=subject;
            }
            if(!count){haveHeldGuestDeaths_=false;return;}
        }
        for(unsigned i=0;i<count&&!natives.Faulted();++i){
            const auto& subject=subjects[i];
            Plan plan{};
            {
                std::lock_guard guard(lock_);
                if(!CurrentHeldGuest(subject,generation))continue;
                plan.slot=subject.slot;plan.id=subject.id;
                SnapshotBody(plan,mine_[plan.slot]);
                Decide(mine_[plan.slot],plan,now,true);
            }
            if(plan.peerId!=subject.peer||!CurrentPeerDeath(plan,generation,0,subject.generation))continue;
            if(CheckNamed(natives,plan)){
                const auto life=natives.ReadHeldEnemyLife(plan.id,subject.generation);
                if(natives.Faulted())break;
                if(CheckNamed(natives,plan)){
                    if(!life)continue;
                    plan.reading=*life;
                }
            }
            if(plan.die&&plan.reading.alive&&!plan.reading.killed)ApplyPeerDeath(natives,plan,generation,now);
            std::lock_guard guard(lock_);
            if(!CurrentHeldGuest(subject,generation)||plan.skipCommit)continue;
            if(plan.namedRetired||(plan.reading.killed&&!plan.reading.alive))Commit(plan,now);
            else if(plan.reading.alive&&!plan.reading.killed)RecordDeathAttempt(mine_[plan.slot],plan,now);
        }
        if(natives.Faulted()){std::lock_guard guard(lock_);stopped_=true;}
    }
    template<class Natives> void Poll(Natives& natives,std::uint64_t now,bool nativePlacement=false,bool newCreditsOnly=false) {
        const bool paused=natives.Paused();
        std::uint32_t count=0,generation{};
        {
            std::lock_guard guard(lock_);
            if(!following_ || stopped_ || (newCreditsOnly&&paused))return;
            if(!paused)newGuestCredit_=false;
            ++polls_;
            generation=generation_;
            for(std::uint32_t i=0;i<mineCount_;++i) {
                auto& m=mine_[i];
                if(m.dead || m.gone)continue;
                if(newCreditsOnly&&(!m.guestRosterCredit||(m.guestProofChecked&&!m.awaitingQueuedFinisher)))continue;
                auto& plan=plans_[count++];
                plan={};plan.slot=i;plan.id=m.id;plan.readFaction=!m.factionRead;SnapshotBody(plan,m);
                if(m.terminalFinisher)plan.finisherGeneration=m.terminalGeneration;
                if(act_ && !paused && PeerLive() && m.seen && !m.friendly)Decide(m,plan,now,nativePlacement);
            }
        }
        bool havePlayer=false;
        std::uint64_t playerFaction{};
        for(std::uint32_t i=0;i<count && !natives.Faulted();++i) {
            auto& plan=plans_[i];
            if(!CheckNamed(natives,plan))continue;
            if constexpr(requires{natives.ReadHeldEnemyLife(plan.id,plan.finisherGeneration);}){
                if(plan.finisherGeneration){
                    const auto original=natives.ReadHeldEnemyLife(plan.id,plan.finisherGeneration);
                    if(!original){plan.skipCommit=true;continue;}
                    plan.reading=*original;
                }else plan.reading=natives.ReadEnemy(plan.id);
            }else plan.reading=natives.ReadEnemy(plan.id);
            if(!CheckNamed(natives,plan))continue;
            if constexpr(requires{natives.RegisteredPartner(plan.id,plan.actor);})
                if(plan.reading.alive)plan.partner=natives.RegisteredPartner(plan.id,plan.actor);
            if constexpr(requires{natives.MeleeBinding(plan.id,plan.actor);}){
                if(nativePlacement&&plan.reading.alive&&!plan.melee.slot)
                    plan.melee=natives.MeleeBinding(plan.id,plan.actor);
            }
            if constexpr(requires{natives.FollowMelee(plan.slot,plan.id,plan.reading,now);}){
                if(role_==Role::Join&&plan.reading.alive&&!plan.die&&!paused&&!natives.Faulted()&&
                   natives.FollowMelee(plan.slot,plan.id,plan.reading,natives.Tick()))plan.lowerTo=0;
            }
            if(!plan.reading.alive){
                if constexpr(requires{natives.ReleaseKilledHumanGrab(plan.id);}){
                    if(plan.reading.killed&&!natives.Faulted())natives.ReleaseKilledHumanGrab(plan.id);
                }
                continue;
            }
            if(plan.readFaction) {
                if(!havePlayer){playerFaction=natives.Faction(PlayerSymbol);havePlayer=true;}
                plan.friendly=natives.Faction(plan.id)==playerFaction;
            }
            if(plan.die&&!plan.reading.killed)ApplyPeerDeath(natives,plan,generation,now);
            if(plan.namedRetired||plan.skipCommit)continue;
            // Never to nothing: a copy at nothing there dies by itself, or by the kill that reports.
            // Only a living, bound script copy follows a host increase (phase
            // clamp or reset). FollowMelee above can veto either direction.
            bool mirror=false;
            if constexpr(requires{natives.ScriptedHealth(plan.id);})
                mirror=plan.namedGeneration&&plan.pairedRoot&&plan.lowerTo>0&&plan.reading.health>0&&
                    plan.lowerTo!=plan.reading.health&&natives.ScriptedHealth(plan.id);
            if(mirror||(plan.lowerTo>0.0f && plan.reading.health-plan.lowerTo>=EnemyDamageMin)){
                if(!CheckNamed(natives,plan))continue;
                natives.SetHealth(plan.id,plan.lowerTo);plan.lowered=true;
                if constexpr(requires{natives.ObserveRosterHealth(plan.id,plan.reading.health,plan.lowerTo);})
                    natives.ObserveRosterHealth(plan.id,plan.reading.health,plan.lowerTo);
            }
            if(plan.moveTo&&CheckNamed(natives,plan)){plan.moveWorked=natives.MoveTo(plan.id,plan.moveTo);continue;}
            if(!plan.reading.located)continue;
            if constexpr(requires{natives.HostWillDriveRoot(plan.id,now);}){
                if(plan.pairedRoot&&(plan.leash||plan.walk)&&natives.HostWillDriveRoot(plan.id,now)){
                    plan.leash=plan.walk=false;continue;
                }
            }
            if(plan.leash) {
                const auto& r=plan.reading;
                plan.leashHidden=!natives.OnScreen(r.x,r.y,r.z) && !natives.OnScreen(r.x,r.y+EnemyHeadUnits,r.z)
                    && !natives.OnScreen(plan.toX,plan.toY,plan.toZ) && !natives.OnScreen(plan.toX,plan.toY+EnemyHeadUnits,plan.toZ);
                if(plan.leashHidden&&CheckNamed(natives,plan))plan.leashWorked=natives.LeashTo(plan.id,plan.toX,plan.toY,plan.toZ);
            }
            if(plan.walk&&!plan.leashWorked&&CheckNamed(natives,plan))plan.walkWorked=natives.WalkTo(plan.id,plan.toX,plan.toY,plan.toZ);
        }
        // Another actor's native work may have changed an earlier reading.
        if(HasNamedBodies()&&!natives.Faulted())for(unsigned i=0;i<count;++i){
            auto& plan=plans_[i];
            if(!plan.skipCommit&&!plan.namedRetired)CheckNamed(natives,plan);
        }
        std::lock_guard guard(lock_);
        if(natives.Faulted()){stopped_=true;return;}
        if(generation!=generation_)return; // the table was reset while the game was being called
        if(!newCreditsOnly){driftSum_=0;driftLargest_=0;driftCount_=0;}
        for(std::uint32_t i=0;i<count;++i)Commit(plans_[i],now);
        if(!newCreditsOnly)LogDrift(now);
    }
public:
    void NoteBullet(const nr_enemy::Key& key,std::uint64_t peer,std::uint64_t serial,std::uint64_t now,BulletPhase phase){
        std::lock_guard guard(lock_);
        if(!serial||!peer||!following_||seq_!=key.run||epoch_!=key.encounter||generation_!=key.book||
           (role_==Role::Host)!=(phase==BulletPhase::HostApplied))return;
        for(std::uint32_t i=0;i<mineCount_;++i){
            auto& m=mine_[i];
            if(m.id!=key.id||m.spawner!=key.spawner||m.occurrence!=key.occurrence||m.friendly||m.gone)continue;
            if(!m.boundPeer&&phase==BulletPhase::Begin&&m.seen&&m.factionRead&&m.alive){
                const auto* other=Find(m.spawner,m.occurrence);
                if(other&&PeerLive()&&Fresh(*other,now)&&other->id==peer&&other->flags==EnemyAlive&&
                   (!m.directorTarget||m.directorTarget==peer))BindPeer(m,peer,now);
            }
            if(m.boundPeer!=peer)return;
            if(phase==BulletPhase::HostApplied){m.bulletSerial=serial;return;}
            if(phase==BulletPhase::Begin){
                if(!m.alive||m.dead)return;
                m.bulletSerial=serial;m.bulletAt=now;m.bulletOpen=true;return;
            }
            if(m.bulletSerial!=serial)return;
            m.bulletOpen=false;
            if(phase==BulletPhase::Survived)m.bulletSerial=0;
            if(m.deathTarget)m.dirty=true;
            return;
        }
    }
#ifdef NR_NATIVE_COMBAT_R1
    inline static bool(*peerDeathPending)(std::uint64_t,std::uint64_t){};
#endif
    bool HasLivingEnemies()const{
        std::lock_guard guard(lock_);
        for(unsigned i=0;i<mineCount_;++i){
            const auto& m=mine_[i];
            if(!m.friendly&&!m.dead&&!m.gone&&(!m.seen||m.alive))return true;
        }
        return false;
    }
    std::uint32_t TrialEpoch()const{std::lock_guard guard(lock_);return epoch_;}
private:
    nr_enemy::View ViewLocked(unsigned slot)const{
        nr_enemy::View v;
        if(slot>=mineCount_||!following_||!seq_||!epoch_)return v;
        const auto& m=mine_[slot];const auto* t=Find(m.spawner,m.occurrence);
        v.key={seq_,epoch_,generation_,m.spawner,m.id,m.occurrence};v.sampled=m.sampleAt;v.following=following_;v.slot=slot;
        v.health=m.health;v.killed=m.dead;v.observedHostGeneration=m.observedHostGeneration;v.terminalFinisher=m.terminalFinisher;
        if(m.namedBody||m.scriptBody){v.enrolledHandle=m.melee.slot;v.enrolledGeneration=m.spawnGeneration;}
        v.paired=t&&PeerLive()&&(!m.directorTarget||m.directorTarget==t->id);v.alive=m.seen&&m.alive&&!m.gone&&!m.dead;v.friendly=!m.factionRead||m.friendly;
        if(v.paired){
            v.peerId=t->id;
            v.peerKilled=t->id&&m.boundPeer==t->id&&t->flags==EnemyDead;
            if(role_==Role::Host&&t->deathTarget==m.id&&m.boundPeer==t->id)v.reportedShot=t->bulletSerial;
            v.guestDeathReported=t->id&&(role_==Role::Join?m.deathTarget==t->id:(t->deathTarget==m.id&&t->flags==EnemyDead));
        }
        v.peerAlive=t&&(t->flags&EnemyAlive)&&!(t->flags&EnemyFriendly);return v;
    }
public:
    // One network reader publishes its oldest unfinished receive. The value
    // orders expiry against authentication. It never supplies a roster verdict.
    std::atomic<std::uint64_t> pendingReceive{};
    bool PendingAt(std::uint64_t start)const{
        const auto at=pendingReceive.load();
        return at&&(at<=start||at-start<=EnemyFreshMs);
    }
    template<class Matches> std::uintptr_t HostBody(Matches matches)const{
        for(const auto& slot:hostBodies_)
            if(const auto body=slot.load();body&&matches(body))return body;
        return 0;
    }
    struct GuestLife {
        unsigned slot{},book{};
        std::uint64_t peer{};
        unsigned pairVersion{},binding{};
        bool operator==(const GuestLife&)const=default;
    };
    GuestLife BoundGuest(std::uint64_t id)const{
        if(id)for(unsigned i=0;i<pairedIds_.size();++i){
            const auto& ids=pairedIds_[i];
            if(ids.local!=id)continue;
            const GuestLife life{i,ids.book,ids.peer,ids.pairVersion,ids.binding};
            if(ids.local==id&&ids.book==life.book&&ids.peer==life.peer)return life;
        }
        return {};
    }
    std::uint64_t PartnerExpiry(GuestLife life)const{
        const auto sample=pairedIds_[life.slot].sample.load();
        return sample?(sample>>PairedIds::TimeShift)+EnemyFreshMs-((sample>>2)&2047)+1:0;
    }
    PairOwner HostPartner(std::uint64_t id,std::uint64_t now)const{
        const auto life=BoundGuest(id);
        if(!life.peer)return {};
        const auto& ids=pairedIds_[life.slot];
        const auto owner=PairedIds::FreshOwner(ids.sample,now);
        if(ids.local!=id||ids.peer!=life.peer||ids.book!=life.book||ids.pairVersion!=life.pairVersion)return {};
        return owner;
    }
    // Death checks can run while the roster is locked. Use the latest signed
    // receipt, including its own sample age, without taking that lock.
    bool TimelyLiving(GuestLife life,PairOwner prior,std::uint64_t released,std::uint64_t waitAt,
                      std::uint64_t changedAt=0,unsigned changedPage=0)const{
        const auto sample=pairedIds_[life.slot].sample.load();
        if(!released||!(sample&PairedIds::Living))return false;
        const auto received=sample>>PairedIds::TimeShift,age=(sample>>2)&2047;
        if(received>waitAt&&received-waitAt>EnemyFreshMs)return false;
        if(changedAt&&(PageSerial(life)==changedPage||received<=changedAt||received-changedAt<=age))return false;
        const auto owner=static_cast<PairOwner>(sample&3);
        // A different partner can corroborate a locally observed release.
        // Otherwise the observation itself must postdate local release.
        if(owner==prior||owner==PairOwner::Unknown)return received>released&&received-released>age;
        return received>=released||released-received<=EnemyFreshMs-age;
    }
    struct LivingPage {float health{};unsigned serial{};std::uint64_t received{},age{};};
    unsigned PageSerial(GuestLife life)const{return pairedIds_[life.slot].serial.load();}
    bool CurrentPage(GuestLife life,unsigned serial)const{
        return serial&&PageSerial(life)==serial;
    }
    // Script thread only. Read HP and ownership from the same accepted page.
    std::optional<LivingPage> LivingVerdict(GuestLife life,std::uint64_t id,PairOwner prior,
                                            std::uint64_t released,std::uint64_t waitAt)const{
        std::shared_lock guard(lock_);
        if(role_!=Role::Join||!following_||!PeerLive()||life.slot>=mineCount_||life.book!=generation_||
           BoundGuest(id)!=life||!TimelyLiving(life,prior,released,waitAt))return {};
        const auto& m=mine_[life.slot];
        const auto* peer=Find(m.spawner,m.occurrence);
        if(m.id!=id||m.dead||m.gone||m.friendly||!peer||peer->id!=life.peer||peer->flags!=EnemyAlive||
           !CurrentPage(life,peer->serial))return {};
        return LivingPage{peer->health,peer->serial,peer->partnerAt,peer->sampleAgeMs};
    }
    void DeathSample(const nr_enemy::View& expected,DeathGate gate,std::uint64_t now,unsigned generation){
        std::lock_guard guard(lock_);
        if(expected.slot>=mineCount_)return;
        const auto current=ViewLocked(expected.slot);
        if(current.key==expected.key&&current.peerId==expected.peerId&&current.peerKilled)
            settlements_.Sample(mine_[expected.slot].deathReceipt,gate,now,generation);
    }
    std::optional<NativeDeathDelays::Decision> ObserveNativeDeath(const nr_enemy::View& expected,
            std::uint32_t actorGeneration, NativeDeathObservation observed, std::uint64_t now) {
        std::lock_guard guard(lock_);
        const auto v=ViewLocked(expected.slot);
        if(!actorGeneration||!v.key||v.key!=expected.key||!v.alive||v.friendly||!v.peerKilled||
           v.peerId!=expected.peerId||!ourBoot_||!theirSender_)return {};
        auto& m=mine_[expected.slot];
        const bool host=role_==Role::Host;
        if(m.terminalGeneration!=actorGeneration||m.boundHostBoot!=(host?ourBoot_:theirSender_)||
           m.boundGuestBoot!=(host?theirSender_:ourBoot_)||(host&&!v.guestDeathReported))return {};
        if(observed.healthBinding){
            if(m.deathHealthBinding&&m.deathHealthBinding!=observed.healthBinding){
                settlements_.Sample(m.deathReceipt,DeathGate::HealthBindingChanged,now,actorGeneration);
                const bool moved=!host&&!m.dieAttempts&&MovedDeathBinding(m.deathActorBody,m.deathActorEntry,
                    m.deathHealthBinding,observed.verifiedBody,observed.verifiedEntry,observed.healthBinding);
                const bool hostReleased=host&&m.guestRosterCredit&&!m.settlementAttempted&&!m.dieAttempts&&
                    (!observed.victim.instance||observed.victimFinished);
                if(!moved&&!hostReleased)return {};
                if(moved)settlements_.Sample(m.deathReceipt,DeathGate::MovedRoleBinding,now,actorGeneration);
                m.deathActorBody=m.deathActorEntry=0;
            }
            if(observed.verifiedBody&&!m.deathActorBody){
                m.deathActorBody=observed.verifiedBody;m.deathActorEntry=observed.verifiedEntry;
            }
            m.deathHealthBinding=observed.healthBinding;
        }
        const auto* peer=Find(m.spawner,m.occurrence);
        const auto notice=host?peer->proofAt:peer->firstDeadAt;
        const auto decision=nativeDeathDelays_.Observe({m.id,m.boundPeer,actorGeneration,expected.slot},observed,now,notice);
        const auto sample=[&](DeathGate gate){settlements_.Sample(m.deathReceipt,gate,now,actorGeneration);};
        if(decision.startedOn&1)sample(DeathGate::NativePhysical);
        if(decision.startedOn&2)sample(DeathGate::NativePartner);
        if(observed.signedReservation)sample(DeathGate::SignedReservation);
        if(observed.signedPlayback)sample(DeathGate::SignedPlayback);
        if(decision.continued)sample(DeathGate::ControllerChanged);
        if(decision.blockedRearm)sample(DeathGate::RearmBlocked);
        if(decision.expired&&(observed.sharedSeats||observed.terminalSeat||observed.signedPlayback||observed.signedReservation))
            sample(DeathGate::Deadline);
        m.terminalVictimReleased|=decision.victimReleased;
        if(host&&(decision.startedOn||decision.victimReleased))haveHeldGuestDeaths_=true;
        if(decision.endedMove)Note(decision.limit?EnemyEventKind::NativeHoldLimit:EnemyEventKind::NativeHoldEnded,
                                   m,now,decision.endedMove,{},decision.roleExit);
        if(decision.startedOn){
            const auto kind=decision.startedOn==1?EnemyEventKind::PhysicalActionHeld:
                            decision.startedOn==2?EnemyEventKind::PartnerActionHeld:EnemyEventKind::BothActionsHeld;
            Note(kind,m,now,observed.victim.move,{},observed.terminalVictim?"registered terminal victim":nullptr);
        }
        return decision;
    }
    unsigned RootCandidates(std::span<std::uint64_t> ids)const{
        std::lock_guard guard(lock_);unsigned count{};
        for(unsigned i=0;i<mineCount_&&count<ids.size();++i){
            const auto v=ViewLocked(i);
            if(v.key&&v.alive&&v.paired&&v.peerAlive&&!v.friendly)ids[count++]=v.key.id;
        }
        return count;
    }
    // Capture diagnostics may run inside a stock callback. Never wait for the roster.
    template<class Visit> bool TryCaptureRoster(unsigned run,unsigned encounter,Visit&& visit)const{
        std::shared_lock guard(lock_,std::try_to_lock);
        if(!guard||!following_||!run||seq_!=run||!encounter||epoch_!=encounter)return false;
        for(unsigned i=0;i<mineCount_;++i){
            const auto& m=mine_[i];
            visit(ViewLocked(i),m.spawnGeneration,m.gone,m.diedAt,m.deathReceipt,m.guestRosterCredit);
        }
        return true;
    }
    template<class Visit> void VisitAnimationRoster(Visit&& visit)const{
        std::lock_guard guard(lock_);
        for(unsigned i=0;i<mineCount_;++i){
            const auto v=ViewLocked(i);
            if(v.key)visit(v,mine_[i].gone);
        }
    }
    nr_enemy::View TrialAt(unsigned slot)const{
        std::lock_guard guard(lock_);return ViewLocked(slot);
    }
    bool HasNamedBodies()const{return haveNamedBodies_.load(std::memory_order_relaxed);}
    void ObserveHostGeneration(const nr_enemy::View& view,std::uint32_t actorGeneration,std::uint64_t now){
        std::lock_guard guard(lock_);
        if(!actorGeneration||role_!=Role::Host||!following_||!view.key||view.slot>=mineCount_||
           view.key.run!=seq_||view.key.encounter!=epoch_||view.key.book!=generation_)return;
        auto& m=mine_[view.slot];
        if(m.id!=view.key.id||m.spawner!=view.key.spawner||m.occurrence!=view.key.occurrence||m.dead||m.gone)return;
        if((m.namedBody||m.scriptBody)&&actorGeneration!=m.spawnGeneration)return;
        if(!m.terminalGeneration)m.terminalGeneration=actorGeneration;
        if(m.observedHostGeneration==actorGeneration)return;
        if(m.terminalFinisher&&m.observedHostGeneration&&terminalObservation)
            terminalObservation(ViewLocked(view.slot),TerminalObservation::Recycled,now);
        m.guestDamageAt=m.tinySince=0;m.protectedMelee={};
        m.observedHostGeneration=actorGeneration;
        auto* t=const_cast<Theirs*>(Find(m.spawner,m.occurrence));
        if(t&&PeerLive()&&m.boundPeer==t->id&&t->deathTarget&&!m.guestRosterCredit)ApplyBoundGuestProof(m,*t,now);
    }
    nr_enemy::View TryTrialAt(unsigned slot)const{
        std::unique_lock guard(lock_,std::try_to_lock);
        return guard?ViewLocked(slot):nr_enemy::View{};
    }
    // The authenticated stage and physical zero are one independent proof of the guest death.
    // Publish it through the same occurrence latch and pending-native service as a death notice.
    TerminalCredit AcceptTerminalFinisher(const nr_enemy::View& expected,std::uint64_t host,std::uint64_t guest,
                                          std::uint64_t serial,std::uint32_t generation,std::uint64_t now,bool numberedShot=false){
        using R=TerminalCredit;
        std::lock_guard guard(lock_);
        if(!serial||!now||!generation||!host||!guest||host!=ourBoot_||guest!=theirSender_||
           !hostAuthority_||role_!=Role::Host||!standaloneEncounter_||!following_||!act_||stopped_||
           !PeerLive()||expected.slot>=mineCount_)return R::Unavailable;
        const auto row=ViewLocked(expected.slot);
        auto& m=mine_[expected.slot];
        if(!expected.key||row.key!=expected.key||row.friendly||!row.paired||!row.peerId||row.peerId!=expected.peerId||
           m.boundHostBoot!=host||m.boundGuestBoot!=guest||m.boundPeer!=row.peerId)return R::Unavailable;
        if(m.terminalGeneration!=generation||m.observedHostGeneration!=generation)return R::Conflict;
        if(!numberedShot&&m.protectedMelee.Excludes(serial))return R::Conflict;
        if(m.terminalFinisher)return m.terminalFinisher==serial?R::Duplicate:R::Conflict;
        auto* t=const_cast<Theirs*>(Find(m.spawner,m.occurrence));
        if(!t||(t->deathTarget&&(t->deathTarget!=m.id||(t->bulletSerial&&(!numberedShot||t->bulletSerial!=serial)))))return R::Conflict;
        if(m.dead){m.terminalFinisher=serial;return R::AlreadyDead;}
        if(!row.alive||m.gone||(t->flags!=EnemyAlive&&t->flags!=EnemyDead))return R::Unavailable;
        const bool credited=m.guestRosterCredit;
        m.playerLethal={serial,now,generation,numberedShot,!numberedShot,false,numberedShot};
        if(!t->deathTarget){t->deathTarget=m.id;t->bulletSerial=numberedShot?serial:0;t->proofAt=now;}
        // An older uncredited notice may have exhausted its short cause-matching window.
        // Only this authenticated terminal result may settle it after that window.
        m.terminalFinisher=serial;
        if(credited){m.guestProofChecked=false;newGuestCredit_=true;haveHeldGuestDeaths_=true;}
        ApplyBoundGuestProof(m,*t,now);
        return credited?R::Existing:R::New;
    }
    bool ReserveHostHitDeath(const nr_enemy::View& view,std::uint64_t guestId,std::uint64_t now,std::uint64_t bullet=0){
        std::lock_guard guard(lock_);
        if(!guestId||role_!=Role::Host||!hostAuthority_||view.slot>=mineCount_)return false;
        const auto current=ViewLocked(view.slot);
        if(!current.key||current.key!=view.key||!current.paired||current.peerId!=guestId||!current.alive||current.friendly)return false;
        const auto& m=mine_[view.slot];
        if(m.terminalFinisher)return false;
        // Once the measured shot and notice join, the common death path owns its native debit.
        if(bullet&&m.guestRosterCredit&&m.playerLethal.pairedBullet&&m.playerLethal.serial==bullet)return false;
        const auto* peer=Find(view.key.spawner,view.key.occurrence);
        if(peer&&peer->bulletSerial&&peer->bulletSerial!=bullet&&(now<peer->proofAt||now-peer->proofAt<GuestBulletWaitMs))return false;
        return ReserveTerminalCall(mine_[view.slot],now);
    }
    bool MirroredGuestKill(const nr_enemy::View& view,std::uint64_t guestId)const{
        std::lock_guard guard(lock_);
        if(!guestId||role_!=Role::Host||view.slot>=mineCount_)return false;
        const auto current=ViewLocked(view.slot);
        return current.key&&current.key==view.key&&current.paired&&current.peerId==guestId&&current.killed&&mine_[view.slot].mirroredGuest==guestId;
    }
    // A measured request supplies an attribution only if the same NPC returned terminal HP. Zero
    // means the guest proved a death without naming a shot. The caller still
    // needs an independent native killed readback to acknowledge the hit.
    std::optional<std::uint64_t> MirroredGuestShot(const nr_enemy::View& view,std::uint64_t guestId)const{
        std::lock_guard guard(lock_);
        if(!guestId||!following_||!hostAuthority_||role_!=Role::Host||view.slot>=mineCount_)return {};
        const auto current=ViewLocked(view.slot);
        const auto& m=mine_[view.slot];
        if(!current.key||current.key!=view.key||!current.paired||current.friendly||
           current.peerId!=guestId||m.mirroredGuest!=guestId)return {};
        return m.mirroredShot;
    }
    bool ConfirmHostDeath(const nr_enemy::Key& key,std::uint64_t now){
        std::lock_guard guard(lock_);
        if(!key||!hostAuthority_||role_!=Role::Host||!following_||key.run!=seq_||key.encounter!=epoch_||key.book!=generation_)return false;
        for(unsigned i=0;i<mineCount_;++i){
            auto& m=mine_[i];
            if(m.spawner!=key.spawner||m.occurrence!=key.occurrence||m.id!=key.id)continue;
            if(!m.seen||!m.factionRead||m.friendly)return false;
            if(m.dead)return true;
            nativeDeathDelays_.Forget(m.id);
        m.dead=true;m.diedAt=now;m.alive=m.gone=m.deathHeld=false;m.health=0;m.sampleAt=now;m.dirty=true;
            Note(EnemyEventKind::Dead,m,now);return true;
        }
        return false;
    }
    nr_enemy::View TrialChoice(unsigned start)const{
        for(unsigned i=0;i<MaxEnemies;++i){auto v=TrialAt((start+i)%MaxEnemies);if(v.key&&v.paired&&v.alive&&v.peerAlive&&!v.friendly)return v;}return {};
    }
private:
    nr_enemy::View SpawnerViewLocked(std::uint64_t spawner,std::uint16_t occurrence)const{
        for(unsigned i=0;i<mineCount_;++i)if(mine_[i].spawner==spawner&&mine_[i].occurrence==occurrence)return ViewLocked(i);
        return {};
    }
public:
    nr_enemy::View TrialView(std::uint64_t spawner,std::uint16_t occurrence)const{
        if(!spawner)return {};std::lock_guard guard(lock_);return SpawnerViewLocked(spawner,occurrence);
    }
    nr_enemy::View TryTrialView(std::uint64_t spawner,std::uint16_t occurrence,bool* busy=nullptr)const{
        std::unique_lock guard(lock_,std::try_to_lock);
        if(busy)*busy=!guard;
        return guard&&spawner?SpawnerViewLocked(spawner,occurrence):nr_enemy::View{};
    }
    void TrialMovementLeases(const std::array<nr_enemy::Key,MaxEnemies>& keys){std::lock_guard guard(lock_);trialMovements_=keys;}
    void TrialMovementLease(const nr_enemy::Key& key){std::lock_guard guard(lock_);trialMovement_=key;}
    void HostAuthority(bool value,GuestDeathAuthority policy=GuestDeathAuthority::BoundNotice){
        std::lock_guard guard(lock_);hostAuthority_=value;deathAuthority_=policy;
    }
    // Reserve before entering stock, including a zero debit and an uncertain return.
    // A later signed lethal result has its own independent proof path.
    bool ProtectGuestMelee(const nr_enemy::View& view,std::uint64_t host,std::uint64_t guest,std::uint64_t peer,
                           std::uint32_t generation,std::uint64_t serial,std::uint64_t now){
        if(!serial||!now||!generation||!host||!guest||!peer||!view.key)return false;
        std::lock_guard guard(lock_);
        if(!hostAuthority_||role_!=Role::Host||!standaloneEncounter_||!act_||stopped_||!following_||!PeerLive()||
           host!=ourBoot_||guest!=theirSender_||view.slot>=mineCount_)return false;
        auto& m=mine_[view.slot];
        const auto row=ViewLocked(view.slot);
        if(row.key!=view.key||!row.alive||row.friendly||!row.paired||m.boundPeer!=peer||m.guestRosterCredit||
           m.boundHostBoot!=host||m.boundGuestBoot!=guest||m.terminalGeneration!=generation||
           m.observedHostGeneration!=generation||!m.protectedMelee.Reserve(guest,generation,serial,now))return false;
        m.guestDamageAt=m.tinySince=0;
        return true;
    }
    bool NoteGuestDamage(const nr_enemy::View& view,std::uint64_t host,std::uint64_t guest,std::uint64_t peer,
                         std::uint32_t generation,float before,float after,std::uint64_t now,std::uint64_t serial=0){
        if(!now||!generation||!std::isfinite(before)||!std::isfinite(after)||after<=0||before<=after)return false;
        std::lock_guard guard(lock_);
        if(!hostAuthority_||role_!=Role::Host||!standaloneEncounter_||!act_||stopped_||!following_||!PeerLive()||
           !host||!guest||host!=ourBoot_||guest!=theirSender_||!view.key||view.slot>=mineCount_)return false;
        auto& m=mine_[view.slot];
        const auto row=ViewLocked(view.slot);
        if(row.key!=view.key||!row.alive||row.friendly||!row.paired||!peer||m.boundPeer!=peer||
           m.boundHostBoot!=host||m.boundGuestBoot!=guest||m.terminalGeneration!=generation||
           m.observedHostGeneration!=generation||m.guestRosterCredit||now<m.guestDamageAt)return false;
        const auto& held=m.protectedMelee;
        // A death notice identifies this life, not a melee contact. An
        // independently read back loss can arrive on either side of it.
        if(held.serial&&held.attackerBoot==guest&&held.generation==generation&&
           (held.Excludes(serial)||now<held.at))return false;
        if(before>1)m.tinySince=0;
        m.guestDamageAt=now;
        return true;
    }
    // A game-thread-verified, signed player wound can arrive on either side of the independent death page.
    bool NotePlayerLethal(const nr_enemy::View& view,std::uint64_t host,std::uint64_t guest,std::uint64_t guestId,
                          PlayerLethal cause,std::uint64_t now){
        std::lock_guard guard(lock_);
        if(role_!=Role::Host||!hostAuthority_||!standaloneEncounter_||!act_||stopped_||!following_||
           !host||!guest||host!=ourBoot_||guest!=theirSender_||!PeerLive()||view.slot>=mineCount_||
           !cause.Matches(cause.relocated||cause.pairedBullet?cause.serial:0,cause.generation,now,now))return false;
        const auto row=ViewLocked(view.slot);
        auto& m=mine_[view.slot];
        if(!view.key||row.key!=view.key||!row.alive||row.friendly||!row.paired||row.peerId!=guestId||
           !guestId||m.boundPeer!=guestId||m.boundHostBoot!=host||m.boundGuestBoot!=guest||
           m.terminalGeneration!=cause.generation||m.observedHostGeneration!=cause.generation)return false;
        if(m.guestRosterCredit)return m.playerLethal.serial==cause.serial;
        // A relocated binding can authorize only its already received, numbered notice.
        if(cause.relocated&&(row.reportedShot!=cause.serial||m.dead||m.gone||!m.alive))return false;
        if(!cause.bullet&&m.protectedMelee.Excludes(cause.serial))return false;
        if(m.playerLethal.serial>cause.serial)return false;
        if(m.playerLethal.serial!=cause.serial||cause.relocated){
            if(cause.pairedBullet)++pairedLethalShots_;
            m.playerLethal=cause;
        }
        if(auto* t=const_cast<Theirs*>(Find(m.spawner,m.occurrence));t&&t->deathTarget)ApplyBoundGuestProof(m,*t,now);
        return !cause.relocated||m.guestRosterCredit;
    }
    bool HostReportsLivingCopy(const nr_enemy::Key& key,std::uint64_t host,std::uint64_t guest,
                               std::uint64_t hostId,std::uint64_t now)const{
        std::lock_guard guard(lock_);
        if(role_!=Role::Join||!hostAuthority_||!following_||!act_||stopped_||!PeerLive()||
           host!=theirSender_||guest!=ourBoot_||!key||!hostId||!host||!guest)return false;
        const auto* t=Find(key.spawner,key.occurrence);
        if(!t||t->id!=hostId||t->flags!=EnemyAlive||!Fresh(*t,now)||!(t->health>0))return false;
        for(unsigned i=0;i<mineCount_;++i){
            const auto& m=mine_[i];
            if(m.id==key.id&&ViewLocked(i).key==key)return m.seen&&m.alive&&!m.dead&&!m.gone&&m.factionRead&&
                !m.friendly&&!m.directorSettlement&&m.boundPeer==hostId&&m.boundHostBoot==host&&m.boundGuestBoot==guest;
        }
        return false;
    }
    void Configure(Role role,bool act,EnemyFollow follow=EnemyFollow::EveryOtherStart,NoticeVisual visual=nullptr) {
        std::lock_guard guard(lock_);
        role_=role;act_=act;followMode_=follow;noticeVisual_=visual;guestNotices_.Reserve();
        hostOrderSlots_.reserve(MaxEnemies);
        events_.reserve(MaxEnemyEvents); // the script thread never allocates
    }
    // Network thread: the start both PCs are following now. A new one starts a new table.
    void Link(std::uint32_t seq,bool following) {
        std::lock_guard guard(lock_);
        if(following_&&seq_&&epoch_&&(mineCount_||(role_==Role::Join&&theirCount_))&&(!following||seq!=seq_)){
            auto report=std::make_shared<RosterReport>();
            CaptureRosterLocked(*report,true);retainedRoster_=std::move(report);
        }
        if(following_&&!following)for(auto& ids:pairedIds_){ids.sample=0;++ids.pairVersion;}
        if(!following||seq!=seq_)pendingReceive=0;
        following_=following;
        if(seq==seq_)return;
        seq_=seq;epoch_=0;serial_=0;sentAt_=0;haveTheirs_=false;theirCount_=0;peerTotal_=0;++starts_;ClearMine();
    }
    struct SpawnReservation {
        std::uint32_t run{}, encounter{}, generation{};
        std::uint64_t spawner{}; std::uint16_t occurrence{};
    };
    struct WaveSpawn {
        SpawnReservation key{};
        std::uint64_t location{},existingId{},hostId{};
        bool terminal{};
    };
    // Each signed board start selects one encounter. The two PCs can sample a
    // different number of empty task frames while loading it.
    void EnterStandaloneEncounter(){
        std::lock_guard guard(lock_);
        if(following_&&seq_){standaloneEncounter_=true;if(!epoch_)epoch_=1;}
    }
    template<class Natives> void AfterStandaloneFrame(Natives& natives,std::uint64_t caller,std::uint64_t symbol){
        if(!symbol||caller!=VmCallSite||polling_.exchange(true))return;
        const auto now=natives.Tick();
        if(now>=polledAt_&&now-polledAt_>=EnemyPollMs){polledAt_=now;Poll(natives,now,true);}
        else if(newGuestCredit_)Poll(natives,now,true,true);
        PollHostDeaths(natives,now);
        if constexpr(requires{natives.ReadHeldEnemyLife(std::uint64_t{},std::uint32_t{});})
            PollHeldGuestDeaths(natives,now);
        polling_.store(false);
    }
private:
    nr_enemy::View LocalLocked(std::uint64_t id)const{
        for(unsigned i=0;i<mineCount_;++i)if(mine_[i].id==id)return ViewLocked(i);
        return {};
    }
public:
    // A descriptor has a body handle but no spawn ordinal. Never borrow a
    // peer verdict from the first of two lives sharing a local number.
    nr_enemy::View SelectionView(std::uint64_t id,MeleeBody* finished=nullptr)const{
        if(finished)*finished={};
        std::shared_lock guard(lock_);
        nr_enemy::View result{};
        for(unsigned i=0;i<mineCount_;++i)if(mine_[i].id==id){
            if(result.key)return {};
            result=ViewLocked(i);
        }
        if(finished&&result.key&&!result.friendly&&standaloneEncounter_&&hostAuthority_){
            const auto& m=mine_[result.slot];
            // Use the same host verdict the roster sends, even before native zero.
            // A guest's local zero, its outbound notice and a signed start are not proof.
            const bool confirmed=role_==Role::Host?
                Flags(m)==EnemyDead&&(!m.observedHostGeneration||m.melee.generation==m.observedHostGeneration)&&
                    (!m.guestRosterCredit||m.melee.generation==m.terminalGeneration):
                result.peerKilled&&m.boundHostBoot==theirSender_&&m.boundGuestBoot==ourBoot_;
            if(confirmed)*finished=m.melee;
        }
        return result;
    }
    nr_enemy::View Local(std::uint64_t id)const{
        if(!id)return {};
        std::lock_guard guard(lock_);return LocalLocked(id);
    }
    // Read-only post-pose observers can sample different humans concurrently.
    bool TryObserveLocal(std::uint64_t id,nr_enemy::View& view)const{
        std::shared_lock guard(lock_,std::try_to_lock);
        if(!guard)return false;
        view=id?LocalLocked(id):nr_enemy::View{};return true;
    }
    bool TryLocal(std::uint64_t id,nr_enemy::View& view)const{
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard)return false;
        view=id?LocalLocked(id):nr_enemy::View{};return true;
    }
    // Natural ordinals count retail calls only. A late wave-manager call can
    // adopt the already-created local body for exactly this spawner and ordinal.
    SpawnReservation PeekNaturalSpawn(std::uint64_t spawner) const {
        std::lock_guard guard(lock_);
        if(!following_||!seq_||!epoch_||!spawner)return {};
        for(const auto& slot:natural_)if(slot.spawner==spawner)
            return slot.next<MaxEnemies?SpawnReservation{seq_,epoch_,generation_,spawner,slot.next}:SpawnReservation{};
        return {seq_,epoch_,generation_,spawner,0};
    }
    // A signed copy which ended before its local birth keeps its number.
    bool SpendNaturalSpawn(std::uint64_t run,std::uint64_t encounter,std::uint64_t spawner,std::uint16_t occurrence){
        std::lock_guard guard(lock_);
        if(role_!=Role::Join||!following_||!run||run!=seq_||!encounter||encounter!=epoch_||!spawner)return false;
        for(auto& slot:natural_)if(slot.spawner==spawner){
            if(slot.next!=occurrence||slot.next>=MaxEnemies)return false;
            ++slot.next;return true;
        }
        return false;
    }
    std::optional<EnemyEntry> HostWave(const SpawnReservation& key,std::uint64_t now,bool needLocation=true) const {
        std::lock_guard guard(lock_);
        if(role_!=Role::Join||!following_||!PeerLive()||!key.run||key.run!=seq_||
           key.encounter!=epoch_||key.generation!=generation_)return {};
        const auto* t=Find(key.spawner,key.occurrence);
        if(!t||!t->id||(needLocation&&!t->location)||t->flags!=EnemyAlive||t->recipe!=WaveSpawnRecipe||!Fresh(*t,now))return {};
        EnemyEntry e{};e.spawner=t->spawner;e.occurrence=t->occurrence;e.location=t->location;e.id=t->id;
        e.flags=t->flags;e.recipe=t->recipe;e.x=t->x;e.y=t->y;e.z=t->z;return e;
    }
    // The host's id for this name while its enemy is reported alive and hostile, otherwise 0.
    std::uint64_t LivingHost(const SpawnReservation& key,std::uint64_t now) const {
        std::lock_guard guard(lock_);
        if(role_!=Role::Join||!following_||!PeerLive()||!key.run||key.run!=seq_||
           key.encounter!=epoch_||key.generation!=generation_)return 0;
        const auto* t=Find(key.spawner,key.occurrence);
        return t&&t->flags==EnemyAlive&&!t->firstDeadAt&&Fresh(*t,now)?t->id:0;
    }
    SpawnReservation OrderedKey(std::uint32_t run,std::uint32_t encounter,std::uint64_t spawner,std::uint16_t occurrence) const {
        std::lock_guard guard(lock_);
        if(!following_||seq_!=run||epoch_!=encounter||!epoch_||!spawner||occurrence>=MaxEnemies)return {};
        return {seq_,epoch_,generation_,spawner,occurrence};
    }
    bool WaveTerminal(const SpawnReservation& key,std::uint64_t id,bool peer) const {
        std::lock_guard guard(lock_);
        if(!following_||!id||key.run!=seq_||key.encounter!=epoch_||key.generation!=generation_)return false;
        if(peer){
            const auto* t=Find(key.spawner,key.occurrence);
            return PeerLive()&&t&&t->id==id&&(t->flags&(EnemyGone|EnemyDead|EnemyFriendly));
        }
        for(unsigned i=0;i<mineCount_;++i){const auto& m=mine_[i];
            if(m.spawner==key.spawner&&m.occurrence==key.occurrence&&m.id==id)return m.gone||m.dead||m.guestRosterCredit||m.friendly;
        }
        return false;
    }
    enum class ScriptWitness { Missing, Living, Closed };
    ScriptWitness ScriptHost(const SpawnReservation& key,std::uint64_t id,std::uint64_t host,
                             std::uint64_t guest,std::uint64_t now)const{
        std::lock_guard guard(lock_);
        if(!following_||stopped_||!act_||!hostAuthority_||role_!=Role::Join||key.run!=seq_||
           key.encounter!=epoch_||key.generation!=generation_||!id)return ScriptWitness::Closed;
        if(!PeerLive())return ScriptWitness::Missing;
        if(theirSender_!=host||ourBoot_!=guest)return ScriptWitness::Closed;
        const auto* t=Find(key.spawner,key.occurrence);
        if(!t)return ScriptWitness::Missing;
        if(t->scriptConflict||t->id!=id||t->location||t->recipe||t->firstDeadAt||
           (t->flags&(EnemyDead|EnemyGone|EnemyFriendly)))return ScriptWitness::Closed;
        return t->flags==EnemyAlive&&t->scriptLiveReceiver==guest&&t->scriptLiveAt&&Fresh(*t,now)?
            ScriptWitness::Living:ScriptWitness::Missing;
    }
    unsigned ScriptFree()const{
        std::lock_guard guard(lock_);
        return static_cast<unsigned>(MaxEnemies-mineCount_);
    }
    WaveSpawn NaturalSpawn(std::uint64_t spawner){
        std::lock_guard guard(lock_);
        if(!following_||!seq_||!epoch_||!spawner)return {};
        for(auto& slot:natural_)if(!slot.spawner||slot.spawner==spawner){
            if(slot.next>=MaxEnemies)return {};
            slot.spawner=spawner;
            WaveSpawn req{{seq_,epoch_,generation_,spawner,slot.next++}};
            if(const auto* t=Find(spawner,req.key.occurrence);t&&PeerLive()){
                req.location=t->location;req.hostId=t->id;
                req.terminal=(t->flags&(EnemyDead|EnemyGone))!=0;
            }
            for(unsigned i=0;i<mineCount_;++i){const auto& m=mine_[i];
                if(m.spawner==spawner&&m.occurrence==req.key.occurrence&&m.repaired){req.existingId=m.id;break;}}
            return req;
        }
        return {};
    }
    // Give the retail wave manager first opportunity. A fresh signed hostile
    // roster may fill an absent locally known wave template after that grace.
    WaveSpawn MissingWave(std::uint64_t now,bool (*orderedTemplate)(std::uint64_t)=nullptr){
        std::lock_guard guard(lock_);
        if(role_!=Role::Join||!following_||!PeerLive()||mineCount_>=MaxEnemies)return {};
        for(unsigned i=0;i<theirCount_;++i){auto& t=theirs_[i];
            if((orderedTemplate&&orderedTemplate(t.spawner))||t.recipe!=WaveSpawnRecipe||t.flags!=EnemyAlive||!t.id||!t.location||!Fresh(t,now)
               ||now<t.firstSeen||now-t.firstSeen<1200||(t.repairAt&&now-t.repairAt<2000))continue;
            bool existing=false;
            for(unsigned j=0;j<mineCount_;++j)if(mine_[j].spawner==t.spawner&&mine_[j].occurrence==t.occurrence){existing=true;break;}
            if(existing)continue;
            t.repairAt=now;
            return {{seq_,epoch_,generation_,t.spawner,t.occurrence},t.location,0,t.id};
        }
        return {};
    }
    bool RecordSpawn(const SpawnReservation& key,std::uint64_t location,std::uint64_t id,std::uint8_t recipe,bool repaired,std::uint64_t now,bool ordered=false,std::uint64_t expectedHost=0,bool requireSample=true,std::uint32_t actorGeneration=0,bool directorMember=false,std::uintptr_t namedHandle=0,std::uintptr_t scriptHandle=0){
        std::lock_guard guard(lock_);
        const bool namedBody=namedHandle!=0;
        if(!key.run||!following_||seq_!=key.run||epoch_!=key.encounter||generation_!=key.generation||!key.spawner||!id)return false;
        if(scriptHandle){
            if(!standaloneEncounter_||!act_||stopped_||!hostAuthority_||!actorGeneration||namedBody||!ordered||
               location||recipe||repaired||expectedHost||directorMember)return false;
            for(unsigned i=0;i<mineCount_;++i)if(mine_[i].id==id||
                (mine_[i].spawner==key.spawner&&mine_[i].occurrence==key.occurrence))return false;
        }
        if(namedBody){
            if(!standaloneEncounter_||!act_||stopped_||!hostAuthority_||!actorGeneration||location||recipe||
               key.occurrence||ordered||expectedHost||directorMember||repaired)return false;
            for(unsigned i=0;i<mineCount_;++i)if(mine_[i].id==id||mine_[i].spawner==key.spawner)return false;
            if(PeerLive())for(unsigned i=0;i<theirCount_;++i){
                const auto& t=theirs_[i];
                if((t.id==id||t.spawner==key.spawner)&&(t.id!=id||t.spawner!=key.spawner||
                   t.occurrence||t.recipe||t.location||(t.flags&(EnemyGone|EnemyFriendly))))return false;
            }
        }
        if(expectedHost){
            if(role_!=Role::Join)return false;
            const auto* peer=PeerLive()?Find(key.spawner,key.occurrence):nullptr;
            if(peer&&((peer->id&&peer->id!=expectedHost)||(peer->flags&EnemyFriendly)||
               (!directorMember&&(peer->flags&(EnemyGone|EnemyDead)))))return false;
            if(requireSample&&(!peer||peer->id!=expectedHost||peer->recipe!=WaveSpawnRecipe||peer->flags!=EnemyAlive||!Fresh(*peer,now)))return false;
        }
        if(ordered)for(unsigned i=0;i<mineCount_;++i){
            if(mine_[i].id==id&&(mine_[i].spawner!=key.spawner||mine_[i].occurrence!=key.occurrence))return false;
        }
        if(!namedBody)for(unsigned i=0;i<mineCount_;++i)
            if(mine_[i].namedBody&&(mine_[i].id==id||mine_[i].spawner==key.spawner))return false;
        Mine* slot=nullptr;
        for(unsigned i=0;i<mineCount_;++i)if(mine_[i].spawner==key.spawner&&mine_[i].occurrence==key.occurrence){
            if(mine_[i].scriptBody)return false;
            if(mine_[i].id==id){
                auto& m=mine_[i];
                if(directorMember){
                    if(m.repaired||(m.boundPeer&&m.boundPeer!=expectedHost)||(m.directorTarget&&m.directorTarget!=expectedHost))return false;
                    m.directorMember=true;m.directorTarget=expectedHost;
                }
                return true;
            }
            if(directorMember||mine_[i].directorMember)return false;
            if(role_==Role::Host&&standaloneEncounter_&&(mine_[i].guestRosterCredit||mine_[i].dead))return false;
            if(!mine_[i].gone&&!mine_[i].dead)return false;
            slot=&mine_[i];break;
        }
        const bool replacement=slot!=nullptr;
        if(!slot){if(mineCount_>=MaxEnemies){++overflow_;return false;}slot=&mine_[mineCount_++];}
        *slot={};slot->spawner=key.spawner;slot->occurrence=key.occurrence;slot->location=location;
        slot->id=id;slot->recipe=recipe;slot->repaired=repaired;slot->replacement=replacement;slot->spawnTick=now;
        slot->directorMember=directorMember;slot->directorTarget=directorMember?expectedHost:0;
        slot->spawnGeneration=actorGeneration;slot->namedBody=namedBody;
        slot->scriptBody=scriptHandle!=0;
        if(namedBody||scriptHandle){
            slot->melee={namedBody?namedHandle:scriptHandle,actorGeneration};
            haveNamedBodies_=true;
        }
        if(role_==Role::Host)slot->terminalGeneration=slot->observedHostGeneration=actorGeneration;
        else if(namedBody||scriptHandle)slot->terminalGeneration=actorGeneration;
        if(ordered)for(auto& ordinal:natural_)if(!ordinal.spawner||ordinal.spawner==key.spawner){
            ordinal.spawner=key.spawner;ordinal.next=(std::max)(ordinal.next,static_cast<std::uint16_t>(key.occurrence+1));break;
        }
        Note(EnemyEventKind::Spawned,*slot,now,location);
        return true;
    }
    struct Parameters {
        HealthParameters stamp{};
        float hp{};
        std::uint32_t serial{};
        bool operator==(const Parameters&)const=default;
    };
    // Called from a verified script action with a fresh actor resolution. No
    // native calls while the roster is locked. A replacement never inherits HP.
    Parameters ScriptParameters(const nr_enemy::Key& key,MeleeBody body,std::uint64_t host,std::uint64_t guest,
                                std::uint64_t now,bool publish=false,Parameters result={}){
        std::lock_guard guard(lock_);
        if(!key||!body.slot||!body.generation||!host||!guest||!hostAuthority_||stopped_||!act_||
           !PeerLive()||publish!=(role_==Role::Host)||ourBoot_!=(publish?host:guest)||theirSender_!=(publish?guest:host))return {};
        const auto v=LocalLocked(key.id);
        if(v.key!=key||!v.enrolledHandle||!v.AdmitsBody(key.id,body.slot,body.generation)||
           !v.alive||v.friendly||!v.peerAlive||v.peerId!=key.id||v.terminalFinisher)return {};
        auto& m=mine_[v.slot];
        const auto* t=Find(key.spawner,key.occurrence);
        if(!m.namedBody||m.replacement||m.repaired||m.location||m.recipe||m.occurrence||m.guestRosterCredit||
           !m.pairedAt||m.boundPeer!=key.id||m.boundHostBoot!=host||m.boundGuestBoot!=guest||
           !t||!Fresh(*t,now)||t->location||t->recipe||t->scriptConflict||t->firstDeadAt)return {};
        if(!publish){
            if(t->scriptLiveReceiver!=guest)return {};
            // A live pair can have schedule evidence before its first HP row.
            if(!t->parameters.Valid(t->health))return {{},0,t->serial};
            return {t->parameters,t->health,t->serial};
        }
        if(!result.stamp.sequence)return {{},0,t->serial};
        if(!result.stamp.Valid(result.hp)||result.stamp.OlderThan(m.parameters))return {};
        m.dirty|=m.parameters!=result.stamp||m.health!=result.hp;
        m.parameters=result.stamp;m.health=result.hp;m.sampleAt=now;
        return result;
    }
    struct ScriptLife {bool valid{},named{};std::uint64_t pairedAt{},hostLive{},hostDeath{};};
    ScriptLife ScriptBody(const nr_enemy::Key& key,std::uint32_t actorGeneration,std::uintptr_t handle)const{
        std::shared_lock guard(lock_);
        if(!key||!actorGeneration)return {};
        const auto v=LocalLocked(key.id);
        if(v.key!=key||!v.AdmitsBody(key.id,handle,actorGeneration))return {};
        const auto& m=mine_[v.slot];
        if(m.spawnGeneration!=actorGeneration||m.directorMember||m.replacement||m.repaired||
           m.recipe||m.location||m.gone||m.friendly)return {};
        const auto* peer=role_==Role::Join&&PeerLive()?Find(key.spawner,key.occurrence):nullptr;
        return {true,m.namedBody,m.pairedAt,peer?peer->scriptLiveAt:0,peer?peer->firstDeadAt:0};
    }
    // A scripted constructor can run long after the host life ended. Only the
    // exact local birth may recover its missing live binding. Never spawn, set
    // health, issue a death or grant guest credit here. Normal orders own all of it.
    enum class ScriptPair {Waiting,Conflict,NoLiveHost,Bound,Recovered};
    ScriptPair BindScriptDeath(const nr_enemy::Key& key,std::uint32_t actorGeneration,bool namedBody,
                               std::uint64_t host,std::uint64_t guest,std::uint64_t now,std::uintptr_t handle){
        std::lock_guard guard(lock_);
        if(!key||!host||!guest||host==guest||!actorGeneration||!now||!standaloneEncounter_||!following_||
           !act_||stopped_||!hostAuthority_||role_!=Role::Join||key.run!=seq_||key.encounter!=epoch_||
           key.book!=generation_)return ScriptPair::Conflict;
        if(!PeerLive())return ScriptPair::Waiting;
        if(theirSender_!=host||ourBoot_!=guest)return ScriptPair::Conflict;
        const auto* t=Find(key.spawner,key.occurrence);
        if(!t)return ScriptPair::Waiting;
        if(t->id!=key.id||t->recipe||t->location||t->scriptConflict)return ScriptPair::Conflict;
        const auto v=LocalLocked(key.id);
        if(v.key!=key||!v.AdmitsBody(key.id,handle,actorGeneration))return ScriptPair::Conflict;
        auto& m=mine_[v.slot];
        if(m.recipe||m.location||m.directorMember||m.replacement||m.repaired||m.namedBody!=namedBody||
           m.spawnGeneration!=actorGeneration||(m.melee.generation&&m.melee.generation!=actorGeneration)||
           (m.terminalGeneration&&m.terminalGeneration!=actorGeneration)||
           m.dead||m.gone||m.friendly)return ScriptPair::Conflict;
        if(m.boundPeer)return m.boundPeer==key.id&&m.boundHostBoot==host&&m.boundGuestBoot==guest?
            ScriptPair::Bound:ScriptPair::Conflict;
        if(!v.alive||!m.factionRead||t->flags!=EnemyDead||!t->firstDeadAt)return ScriptPair::Waiting;
        if(t->scriptLiveReceiver!=guest)return ScriptPair::NoLiveHost;
        for(unsigned i=0;i<mineCount_;++i)if(i!=v.slot&&mine_[i].id==key.id)return ScriptPair::Conflict;
        for(unsigned i=0;i<theirCount_;++i)if(&theirs_[i]!=t&&theirs_[i].id==key.id)return ScriptPair::Conflict;
        m.terminalGeneration=actorGeneration;m.lateScriptPair=true;
        BindPeer(m,key.id,now);
        TrackHostDeath(v.slot,t);
        return ScriptPair::Recovered;
    }
    struct MemberTimes {std::uint64_t registered{},peerSeen{},paired{},dead{};};
    void DirectorSettlement(const SpawnReservation& key,std::uint64_t local,bool ordered){
        std::lock_guard guard(lock_);
        if(role_!=Role::Join||!following_||!key.run||key.run!=seq_||key.encounter!=epoch_||key.generation!=generation_)return;
        for(unsigned i=0;i<mineCount_;++i){auto& m=mine_[i];
            if(m.directorMember&&m.spawner==key.spawner&&m.occurrence==key.occurrence&&m.id==local&&!m.dead){
                m.directorSettlement=ordered;return;}
        }
    }
    MemberTimes DirectorTimes(const SpawnReservation& key,std::uint64_t local)const {
        std::lock_guard guard(lock_);
        if(!following_||!key.run||key.run!=seq_||key.encounter!=epoch_||key.generation!=generation_)return {};
        const auto* t=PeerLive()?Find(key.spawner,key.occurrence):nullptr;
        for(unsigned i=0;i<mineCount_;++i){const auto& m=mine_[i];
            if(m.id==local&&m.spawner==key.spawner&&m.occurrence==key.occurrence)
                return {m.spawnTick,t&&(!m.directorTarget||t->id==m.directorTarget)?t->firstSeen:0,m.pairedAt,m.diedAt};
        }
        return {};
    }
    bool DirectorGuestDeath(const SpawnReservation& key,std::uint64_t hostBoot,std::uint64_t guestBoot,
                            std::uint64_t hostId,std::uint64_t local,std::uint64_t eventAt,std::uint64_t now){
        std::lock_guard guard(lock_);
        if(!eventAt||!hostId||!local||!following_||!standaloneEncounter_||role_!=Role::Join||!hostAuthority_||
           key.run!=seq_||key.encounter!=epoch_||key.generation!=generation_||
           !PeerLive()||theirSender_!=hostBoot||ourBoot_!=guestBoot)return false;
        const auto* peer=Find(key.spawner,key.occurrence);
        if(!peer||peer->id!=hostId||peer->recipe!=WaveSpawnRecipe||(peer->flags&EnemyFriendly))return false;
        for(unsigned i=0;i<mineCount_;++i){auto& m=mine_[i];
            if(!m.directorMember||m.directorTarget!=hostId||m.id!=local||m.spawner!=key.spawner||m.occurrence!=key.occurrence)continue;
            if(m.friendly||(m.boundPeer&&m.boundPeer!=hostId))return false;
            if(!m.boundPeer)BindPeer(m,hostId,now);
            if(!m.dieAttempts&&!m.directorSettlement&&!(peer->flags&(EnemyGone|EnemyDead)))m.deathTarget=hostId;
            if(!m.dead){m.dead=true;m.diedAt=eventAt;m.alive=m.gone=m.deathHeld=false;m.health=0;
                nativeDeathDelays_.Forget(m.id);Note(EnemyEventKind::Dead,m,eventAt);}
            m.dirty=true;return true;
        }
        return false;
    }
    SpawnReservation ReserveSpawn(std::uint64_t spawner) const {
        std::lock_guard guard(lock_);
        if(!following_ || !seq_ || !epoch_ || !spawner || mineCount_>=MaxEnemies)return {};
        std::uint16_t occurrence{};
        for(std::uint32_t i=0;i<mineCount_;++i)if(mine_[i].spawner==spawner)++occurrence;
        return {seq_,epoch_,generation_,spawner,occurrence};
    }
    bool SpawnRecorded(const SpawnReservation& r,std::uint64_t id) const {
        std::lock_guard guard(lock_);
        if(!r.run || !id || !following_ || r.run!=seq_ || r.encounter!=epoch_ || r.generation!=generation_)return false;
        for(std::uint32_t i=0;i<mineCount_;++i){const auto& m=mine_[i];
            if(m.spawner==r.spawner&&m.occurrence==r.occurrence)return m.id==id;}
        return false;
    }
    // Script thread, after c-spawn-npc. id is the spawned process's user id.
    void Spawned(std::uint64_t spawner,std::uint64_t location,std::uint64_t id,std::uint64_t now) {
        std::lock_guard guard(lock_);
        if(!following_ || !epoch_){++ignoredSpawns_;return;}
        if(!spawner || !id){++failedSpawns_;return;}
        if(mineCount_>=MaxEnemies){++overflow_;return;}
        std::uint16_t occurrence=0;
        for(std::uint32_t i=0;i<mineCount_;++i)if(mine_[i].spawner==spawner)++occurrence;
        auto& m=mine_[mineCount_++];
        m={};
        m.spawner=spawner;m.location=location;m.id=id;m.occurrence=occurrence;m.spawnTick=now;
        Note(EnemyEventKind::Spawned,m,now,location);
    }
    // Script thread, after the once-a-frame native. Stops here on all but a few frames.
    template<class Natives> void AfterFrame(Natives& natives,std::uint64_t caller,std::uint64_t symbol) {
        if(caller!=VmCallSite || polling_.exchange(true))return;
        const auto now=natives.Tick();
        // The task goes to nothing as each load starts, so what was spawned before is over.
        if(lastSymbol_ && !symbol) {
            std::lock_guard guard(lock_);
            Note(EnemyEventKind::Encounter,Mine{},now,static_cast<std::uint64_t>(maxDrift_*1000.0f)); // the largest gap in the load that just ended
            ++epoch_;ClearMine();
        }
        lastSymbol_=symbol;
        if(symbol && now-polledAt_>=EnemyPollMs){polledAt_=now;Poll(natives,now);}
        polling_.store(false);
    }
    // Network thread: changes go first, then in turn, so a lost page is made up for.
    bool Build(std::uint64_t now,bool peerPresent,std::uint64_t sender,std::uint64_t receiver,EnemyPage& page,EnemyPage* deaths=nullptr,bool pairReady=false) {
        std::lock_guard guard(lock_);
        if(!following_ || !peerPresent || !mineCount_ || serial_==UINT32_MAX || (sentAt_ && now-sentAt_<EnemySendMs))return false;
        sentAt_=now;
        page={};
        page.role=role_;page.sender=sender;page.receiver=receiver;page.seq=seq_;page.epoch=epoch_;page.serial=++serial_;page.total=mineCount_;
        if(deaths){*deaths=page;deaths->guestDeaths=true;}
        auto take=[&](Mine& m){
            m.sentIn=serial_;m.dirty=false;auto& entry=page.entries[page.count++];entry=Entry(m,now);
            if(pairReady&&role_==Role::Host&&entry.flags==EnemyAlive)entry.partner=m.partner;
            if(standaloneEncounter_&&role_==Role::Host&&entry.flags==EnemyDead)
                hostDeathPages_.Note(page,entry,HostDeathPages::Stage::Built,now,m.boundPeer);
            if(!deaths||!m.deathTarget||!PeerLive())return;
            if(m.bulletOpen){
                if(now<m.bulletAt||now-m.bulletAt<GuestBulletWaitMs)return;
                m.bulletSerial=0;m.bulletOpen=false;
            }
            const auto* t=Find(m.spawner,m.occurrence);
            if(!t||t->id!=m.deathTarget||t->flags!=EnemyAlive)return;
            auto& fact=deaths->entries[deaths->count++];
            fact.spawner=m.spawner;fact.occurrence=m.occurrence;fact.id=m.id;fact.deathTarget=m.deathTarget;fact.flags=EnemyDead;
            fact.bulletSerial=m.bulletSerial;
        };
        for(std::uint32_t i=0;i<mineCount_ && page.count<EnemiesPerPage;++i)if(mine_[i].dirty)take(mine_[i]);
        // Reserve most regular bandwidth for living copies. Keep two slots for history so
        // lost death pages are still repaired; new deaths already go first via dirty.
        for(std::uint32_t step=0;step<mineCount_ && page.count<EnemiesPerPage-2;++step) {
            auto& m=mine_[liveCursor_++%mineCount_];
            if(m.alive && !m.dead && !m.gone && m.sentIn!=serial_)take(m);
        }
        for(std::uint32_t step=0;step<mineCount_ && page.count<EnemiesPerPage;++step) {
            auto& m=mine_[cursor_++%mineCount_];
            if(m.sentIn!=serial_)take(m);
        }
        ++pagesSent_;
        return true;
    }
    // Network thread, for a page already checked as being from the other PC, to this boot.
    void Receive(const EnemyPage& page,std::uint64_t now,std::uint64_t readAt=0) {
        std::lock_guard guard(lock_);
        ++pagesReceived_;
        if(page.guestDeaths){
            for(unsigned i=0;i<page.count;++i)ReceiveGuestNotice(page,page.entries[i],now);
            return;
        }
        if(hostAuthority_&&role_==Role::Join&&page.role==Role::Host){
            for(unsigned i=0;i<page.count;++i)if(page.entries[i].flags==EnemyDead)
                hostDeathPages_.Note(page,page.entries[i],HostDeathPages::Stage::Received,now);
        }
        if(page.role==role_ || !following_ || page.seq!=seq_){++pagesOther_;return;}
        const bool sameSender=haveTheirs_ && page.sender==theirSender_;
        if(sameSender && page.epoch<theirEpoch_){++pagesOther_;return;}
        if(!sameSender || page.epoch!=theirEpoch_){ClearPartnerIds();theirCount_=0;theirEpoch_=page.epoch;theirSender_=page.sender;haveTheirs_=true;}
        ourBoot_=page.receiver;
        peerTotal_=page.total;
        for(std::size_t i=0;i<page.count;++i) {
            const auto& e=page.entries[i];
            auto* t=const_cast<Theirs*>(Find(e.spawner,e.occurrence));
            if(!t||t->id!=e.id||t->recipe!=e.recipe||t->location!=e.location){
                bool collision=false;
                for(unsigned slot=0;slot<mineCount_;++slot){
                    const auto& local=mine_[slot];
                    if(local.scriptBody&&((local.spawner==e.spawner&&local.occurrence==e.occurrence)||local.id==e.id)&&
                       (local.spawner!=e.spawner||local.occurrence!=e.occurrence||e.id!=local.id||e.recipe||e.location)){collision=true;break;}
                    if(local.namedBody&&(local.spawner==e.spawner||local.id==e.id)&&
                       (local.spawner!=e.spawner||e.occurrence||e.id!=local.id||e.recipe||e.location)){collision=true;break;}
                }
                if(collision)continue;
            }
            if(!t) {
                if(theirCount_>=MaxEnemies){++overflow_;continue;}
                t=&theirs_[theirCount_++];
                *t={};t->spawner=e.spawner;t->occurrence=e.occurrence;t->firstSeen=now;
            }
            else if(page.serial<=t->serial){++duplicateEntries_;continue;}
            // A newer envelope cannot replace an unconsumed host result
            // with an earlier step or generation. Death keeps its own path.
            if(e.parameters.sequence&&e.parameters.OlderThan(t->parameters)){++duplicateEntries_;continue;}
            if(role_==Role::Join&&hostAuthority_&&page.role==Role::Host){
                if(!e.id||e.recipe||e.location||(e.flags&(EnemyFriendly|EnemyGone))||
                   (t->serial&&t->id!=e.id)||(t->scriptLiveReceiver&&t->scriptLiveReceiver!=page.receiver)||
                   ((t->flags&EnemyDead)&&e.flags!=EnemyDead))t->scriptConflict=true;
                if(!t->scriptConflict&&e.flags==EnemyAlive&&e.sampleAgeMs<=EnemyFreshMs&&!t->scriptLiveAt){
                    t->scriptLiveReceiver=page.receiver;t->scriptLiveAt=now;
                }
            }
            // A late roster update cannot undo death or redirect an accepted guest kill to a different corpse.
            if((t->flags&EnemyDead) && (!(e.flags&EnemyDead) ||
               (t->deathTarget&&(e.id!=t->id||e.flags!=EnemyDead)))){++terminalRegressions_;continue;}
            ObserveDeathFlag(t->firstDeadAt,(t->flags&EnemyDead)!=0,(e.flags&EnemyDead)!=0,now);
            if(t->id!=e.id){t->deathTarget=0;t->bulletSerial=0;t->proofAt=0;}
            t->parameters=e.parameters;
            t->serial=page.serial;t->location=e.location;t->id=e.id;t->flags=e.flags;t->recipe=e.recipe;
            t->receivedAt=now;t->sampleAgeMs=e.sampleAgeMs;
            // Ordinary HP, death and movement retain the network pass clock.
            t->partner=e.partner;t->partnerAt=readAt?readAt:now;
            t->x=e.x;t->y=e.y;t->z=e.z;t->health=e.health;
            if(role_==Role::Join)for(unsigned slot=0;slot<mineCount_;++slot){
                const auto& m=mine_[slot];
                if(m.spawner==e.spawner&&m.occurrence==e.occurrence){PublishPartner(m,t);break;}
            }
            if(standaloneEncounter_&&role_==Role::Join&&e.flags==EnemyDead){
                std::uint64_t local{};
                for(unsigned slot=0;slot<mineCount_;++slot){
                    const auto& m=mine_[slot];
                    if(m.spawner!=e.spawner||m.occurrence!=e.occurrence)continue;
                    local=m.id;TrackHostDeath(slot,t);break;
                }
                hostDeathPages_.Note(page,e,HostDeathPages::Stage::Admitted,now,local);
            }
        }
    }
    void Drain(std::vector<EnemyEvent>& out) {
        std::lock_guard guard(lock_);
        out.insert(out.end(),events_.begin(),events_.end());
        events_.clear();
    }
    // Copy the current bounded roster under its existing lock. The network and
    // script workers can use the book throughout JSON formatting.
    std::string Json() const {
        auto live=std::make_unique<RosterReport>();
        std::shared_ptr<const RosterReport> retained;
        {
            std::shared_lock guard(lock_);
            if(!following_&&retainedRoster_)retained=retainedRoster_;
            else CaptureRosterLocked(*live,false);
        }
        return retained?retained->Json():live->Json();
    }
};
}
