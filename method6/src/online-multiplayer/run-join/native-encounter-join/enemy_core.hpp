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
#include <cmath>
#include <mutex>
#include <vector>
#include "join_core.hpp"
#ifdef NR_NATIVE_ENEMY_CANDIDATE14
#include "../../world-sync/native-enemy-candidate-v15/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE13)
#include "../../world-sync/native-enemy-candidate-v13/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE12)
#include "../../world-sync/native-enemy-candidate-v12/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE11)
#include "../../world-sync/native-enemy-candidate-v11/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE10)
#include "../../world-sync/native-enemy-candidate-v10/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE9)
#include "../../world-sync/native-enemy-candidate-v9/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE8)
#include "../../world-sync/native-enemy-candidate-v8/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE7)
#include "../../world-sync/native-enemy-candidate-v7/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE6)
#include "../../world-sync/native-enemy-candidate-v6/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE5)
#include "../../world-sync/native-enemy-candidate-v5/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE4)
#include "../../world-sync/native-enemy-candidate-v4/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE3)
#include "../../world-sync/native-enemy-candidate-v3/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE2)
#include "../../world-sync/native-enemy-candidate-v2/types.hpp"
#elif defined(NR_NATIVE_ENEMY_CANDIDATE1)
#include "../../world-sync/native-enemy-candidate-v1/types.hpp"
#endif

namespace encounter_join {
inline constexpr std::uint32_t EnemyMagic=0x3145524eU; // "NRE1"
inline constexpr std::uint64_t EnemyDeathCauseGraceMs=300;
inline bool WaitingForDeathCause(std::uint64_t first,std::uint64_t now){return now<first||now-first<EnemyDeathCauseGraceMs;}
inline void ObserveDeathFlag(std::uint64_t& first,bool wasDead,bool dead,std::uint64_t now){if(dead&&!wasDead)first=now;}
inline constexpr std::uint16_t EnemyVersion=2; // includes the age of the script-thread observation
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
inline constexpr std::size_t MaxEnemyEvents=1024;
inline constexpr float EnemyLeashUnits=12.0f,EnemyWalkUnits=3.0f,EnemyHeadUnits=1.0f,EnemyDamageMin=0.5f;
inline constexpr std::uint64_t EnemyLeashEveryMs=3000,EnemyWalkEveryMs=1000,EnemyDriftLogMs=5000;
enum class EnemyFollow : unsigned {Off=0,On=1,EveryOtherStart=2};
inline constexpr std::uint8_t EnemyAlive=1,EnemyDead=2,EnemyGone=4,EnemyFriendly=8,EnemyFlagBits=15;
inline constexpr std::uint64_t PlayerSymbol=Sid("player");

struct EnemyEntry {
    std::uint64_t spawner{},location{},id{};
    std::uint16_t occurrence{};
    std::uint8_t flags{};
    float x{},y{},z{},health{};
    std::uint32_t sampleAgeMs{};
    bool operator==(const EnemyEntry&) const=default;
};
struct EnemyPage {
    Role role{Role::Host};
    std::uint64_t sender{},receiver{};
    std::uint32_t seq{},epoch{},serial{},total{};
    std::uint8_t count{};
    std::array<EnemyEntry,EnemiesPerPage> entries{};
    bool operator==(const EnemyPage&) const=default;
};
using EnemyPayload=std::array<std::uint8_t,EnemyPayloadBytes>;
inline EnemyPayload EncodeEnemies(const EnemyPage& p) {
    EnemyPayload out{};std::size_t at=0;
    auto put=[&](std::uint64_t value,std::size_t bytes){for(std::size_t i=0;i<bytes;++i)out[at++]=static_cast<std::uint8_t>(value>>(i*8));};
    auto real=[&](float value){put(std::bit_cast<std::uint32_t>(value),4);};
    put(EnemyMagic,4);put(EnemyVersion,2);put(p.count,1);put(static_cast<std::uint8_t>(p.role),1);
    put(p.sender,8);put(p.receiver,8);put(p.seq,4);put(p.epoch,4);put(p.serial,4);put(p.total,4);
    for(const auto& e:p.entries) {
        put(e.spawner,8);put(e.location,8);put(e.id,8);put(e.occurrence,2);put(e.flags,1);put(0,1);
        real(e.x);real(e.y);real(e.z);real(e.health);put(e.sampleAgeMs,4);
    }
    return out;
}
inline bool DecodeEnemies(std::span<const std::uint8_t> in,EnemyPage& p) {
    if(in.size()!=EnemyPayloadBytes)return false;
    std::size_t at=0;
    auto get=[&](std::size_t bytes){std::uint64_t value=0;for(std::size_t i=0;i<bytes;++i)value|=static_cast<std::uint64_t>(in[at++])<<(i*8);return value;};
    auto real=[&]{return std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));};
    if(get(4)!=EnemyMagic || get(2)!=EnemyVersion)return false;
    const auto count=get(1),role=get(1);
    if(count>EnemiesPerPage || role<1 || role>2)return false;
    EnemyPage d;
    d.count=static_cast<std::uint8_t>(count);d.role=static_cast<Role>(role);
    d.sender=get(8);d.receiver=get(8);
    if(!d.sender)return false;
    d.seq=static_cast<std::uint32_t>(get(4));d.epoch=static_cast<std::uint32_t>(get(4));d.serial=static_cast<std::uint32_t>(get(4));d.total=static_cast<std::uint32_t>(get(4));
    if(!d.seq || !d.epoch || !d.serial || d.total>MaxEnemies || d.total<count)return false;
    for(std::size_t i=0;i<EnemiesPerPage;++i) {
        auto& e=d.entries[i];
        e.spawner=get(8);e.location=get(8);e.id=get(8);e.occurrence=static_cast<std::uint16_t>(get(2));
        const auto flags=get(1),padding=get(1);
        e.x=real();e.y=real();e.z=real();e.health=real();e.sampleAgeMs=static_cast<std::uint32_t>(get(4));
        if(padding || flags>EnemyFlagBits)return false;
        e.flags=static_cast<std::uint8_t>(flags);
        const auto life=e.flags&(EnemyAlive|EnemyDead|EnemyGone);
        if(life && (life&(life-1)))return false;
        if(!std::isfinite(e.x) || !std::isfinite(e.y) || !std::isfinite(e.z) || !std::isfinite(e.health))return false;
        // The rest of a page is empty, so a page reads only one way.
        if(i<count?!e.spawner:!(e==EnemyEntry{}))return false;
        for(std::size_t j=0;j<i && i<count;++j)if(e.spawner==d.entries[j].spawner && e.occurrence==d.entries[j].occurrence)return false;
    }
    p=d;
    return true;
}

// What one poll of one copy found.
struct EnemyReading {
    bool alive{},killed{},located{};
    float x{},y{},z{},health{};
};
enum class EnemyEventKind : std::uint8_t {Spawned,Alive,Friendly,Dead,Gone,Paired,Ordered,Landed,GaveUp,Moved,MoveLate,MoveFailed,Leashed,LeashFailed,Drift,Encounter};
inline const char* EnemyEventName(EnemyEventKind k) {
    switch(k) {
    case EnemyEventKind::Spawned:return "spawned";
    case EnemyEventKind::Alive:return "alive";
    case EnemyEventKind::Friendly:return "friendly";
    case EnemyEventKind::Dead:return "dead";
    case EnemyEventKind::Gone:return "gone";
    case EnemyEventKind::Paired:return "paired";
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

class EnemyBook {
    struct Mine {
        std::uint64_t spawner{},location{},id{},spawnTick{},lastDie{},lastLeash{},lastWalk{},sampleAt{};
        std::uint16_t occurrence{};
        std::uint8_t dieAttempts{};
        std::uint32_t sentIn{},leashes{},walks{};
        bool seen{},alive{},dead{},gone{},friendly{},factionRead{},dirty{true},moveDone{},moved{},gaveUp{},paired{},located{};
        float x{},y{},z{},health{},drift{},maxDrift{};
        std::int64_t leadMs{};
    };
    struct Theirs {
        std::uint64_t spawner{},location{},id{},firstSeen{},receivedAt{};
        std::uint64_t firstDeadAt{};
        std::uint16_t occurrence{};
        std::uint8_t flags{};
        std::uint32_t serial{},sampleAgeMs{};
        float x{},y{},z{},health{};
    };
    struct Plan {
        std::uint32_t slot{};
        std::uint64_t id{},moveTo{};
        bool die{},readFaction{},friendly{},moveWorked{},leash{},leashHidden{},leashWorked{},walk{},walkWorked{},lowered{};
        float toX{},toY{},toZ{},lowerTo{};
        EnemyReading reading{};
    };
    mutable std::mutex lock_;
#ifdef NR_NATIVE_ENEMY_CANDIDATE1
#ifdef NR_NATIVE_ENEMY_CANDIDATE3
    std::array<nr_enemy::Key,MaxEnemies> trialMovements_{};
#endif
    nr_enemy::Key trialMovement_{};
#endif
    Role role_{Role::Join};bool hostAuthority_{};
    bool act_{true},stopped_{},following_{},haveTheirs_{};
    EnemyFollow followMode_{EnemyFollow::EveryOtherStart};
    std::uint32_t seq_{},epoch_{},theirEpoch_{},peerTotal_{},serial_{},cursor_{},liveCursor_{},generation_{},starts_{};
    std::uint64_t theirSender_{},sentAt_{};
    std::uint32_t mineCount_{},theirCount_{};
    std::array<Mine,MaxEnemies> mine_{};
    std::array<Theirs,MaxEnemies> theirs_{};
    std::vector<EnemyEvent> events_;
    std::uint64_t polls_{},pagesSent_{},pagesReceived_{},pagesOther_{},ignoredSpawns_{},failedSpawns_{},overflow_{},eventsLost_{};
    std::uint64_t killsOrdered_{},killsLanded_{},killsFailed_{},moves_{},movesLate_{},movesFailed_{},leashes_{},leashesFailed_{},leashesHeld_{},driftLoggedAt_{},walks_{},walksFailed_{},healthLowered_{};
    std::uint64_t stalePlans_{},duplicateEntries_{},terminalRegressions_{};
    float maxDrift_{},driftSum_{},driftLargest_{};
    std::uint32_t driftCount_{};
    // Only the one thread inside AfterFrame touches these.
    std::atomic<bool> polling_{};
    std::uint64_t lastSymbol_{},polledAt_{};
    std::array<Plan,MaxEnemies> plans_{}; // here, not on a script thread's stack

    void Note(EnemyEventKind kind,const Mine& m,std::uint64_t now,std::uint64_t value=0) {
        if(events_.size()>=MaxEnemyEvents){++eventsLost_;return;}
        events_.push_back({now,seq_,epoch_,kind,m.spawner,m.id,value,m.occurrence});
    }
    void ClearMine() {mineCount_=0;cursor_=liveCursor_=0;maxDrift_=0;++generation_;}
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
        return static_cast<std::uint8_t>((m.alive?EnemyAlive:0)|(m.dead?EnemyDead:0)|(m.gone?EnemyGone:0)|(m.friendly?EnemyFriendly:0));
    }
    static EnemyEntry Entry(const Mine& m,std::uint64_t now) {
        EnemyEntry e;
        e.spawner=m.spawner;e.location=m.location;e.id=m.id;e.occurrence=m.occurrence;e.flags=Flags(m);
        e.x=m.x;e.y=m.y;e.z=m.z;e.health=m.health;
        e.sampleAgeMs=(!m.sampleAt || now<m.sampleAt)?UINT32_MAX:static_cast<std::uint32_t>((std::min)(now-m.sampleAt,static_cast<std::uint64_t>(UINT32_MAX)));
        return e;
    }
    void Decide(Mine& m,Plan& plan,std::uint64_t now) {
        const auto* t=Find(m.spawner,m.occurrence);
        if(!t || (t->flags&EnemyFriendly))return;
        // r3: client replica death/health never authorizes a host mutation.
        if(hostAuthority_&&role_==Role::Host)return;
        if(t->flags&EnemyDead) {
            #if defined(NR_NATIVE_COMBAT_R1) && defined(NR_NATIVE_ENEMY_CANDIDATE1)
            if(peerDeathPending){
                if(peerDeathPending(m.id,now))return;
                // The roster and the authenticated cause travel independently. A duplicate page
                // must never restart this short wait. A missing cause still reaches the stock death.
                if(hostAuthority_&&role_==Role::Join&&!m.dieAttempts&&WaitingForDeathCause(t->firstDeadAt,now))return;
            }
#endif
            if(m.dieAttempts<MaxDieAttempts)plan.die=!m.lastDie || now-m.lastDie>=EnemyDieRetryMs;
            else if(!m.gaveUp && now-m.lastDie>=EnemyDieRetryMs){m.gaveUp=true;++killsFailed_;Note(EnemyEventKind::GaveUp,m,now);}
            return;
        }
        // A retransmitting network worker is not proof that the game is still sampling.
        // A confirmed death is durable; positions and damage observations are leased.
        if(!Fresh(*t,now)){++stalePlans_;return;}
        if(t->flags&EnemyAlive)plan.lowerTo=t->health;
        if(role_!=Role::Join)return;
#ifdef NR_NATIVE_ENEMY_CANDIDATE1
        // Pairing may reset while the independent native lease still owns this
        // process. Keep legacy movement off until the generation-aware manager
        // releases it; a reused ID can at most be conservatively held one poll.
#ifdef NR_NATIVE_ENEMY_CANDIDATE3
        for(const auto& key:trialMovements_)if(key.id&&key.id==m.id)return;
#endif
        if(trialMovement_.id&&trialMovement_.id==m.id)return;
#endif
        if(!m.moveDone && !(t->flags&EnemyGone) && t->location && t->location!=m.location) {
            if(now-m.spawnTick<=EnemyMoveWindowMs){plan.moveTo=t->location;return;}
            m.moveDone=true;++movesLate_;Note(EnemyEventKind::MoveLate,m,now,t->location);
        }
        if(!FollowOn() || !(t->flags&EnemyAlive) || !m.located || !Placed(*t))return;
        const auto gap=Distance(m.x,m.y,m.z,t->x,t->y,t->z);
        plan.leash=gap>EnemyLeashUnits && (!m.lastLeash || now-m.lastLeash>=EnemyLeashEveryMs);
        plan.walk=gap>EnemyWalkUnits && (!m.lastWalk || now-m.lastWalk>=EnemyWalkEveryMs);
        plan.toX=t->x;plan.toY=t->y;plan.toZ=t->z;
    }
    void Commit(const Plan& plan,std::uint64_t now) {
        auto& m=mine_[plan.slot];
        const auto& r=plan.reading;
        m.sampleAt=now;
        if(plan.readFaction && r.alive) {
            m.factionRead=true;m.friendly=plan.friendly;
            if(m.friendly)Note(EnemyEventKind::Friendly,m,now);
        }
        m.alive=r.alive;
        if(r.alive) {
            if(!m.seen){m.seen=true;m.dirty=true;Note(EnemyEventKind::Alive,m,now);}
            m.health=plan.lowered?plan.lowerTo:r.health;
            if(plan.lowered)++healthLowered_;
            if(r.located){m.located=true;m.x=r.x;m.y=r.y;m.z=r.z;}
        }
        else if(m.seen) {
            m.dirty=true;
            if(r.killed) {
                m.dead=true;Note(EnemyEventKind::Dead,m,now);
                if(m.dieAttempts){++killsLanded_;Note(EnemyEventKind::Landed,m,now);}
            }
            else{m.gone=true;Note(EnemyEventKind::Gone,m,now);}
        }
        else if(now-m.spawnTick>=EnemyNeverMs){m.gone=true;m.dirty=true;Note(EnemyEventKind::Gone,m,now);}
        if(plan.die && r.alive){++m.dieAttempts;m.lastDie=now;++killsOrdered_;Note(EnemyEventKind::Ordered,m,now);}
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
        const auto* t=Find(m.spawner,m.occurrence);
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
    template<class Natives> void Poll(Natives& natives,std::uint64_t now) {
        const bool paused=natives.Paused();
        std::uint32_t count=0,generation{};
        {
            std::lock_guard guard(lock_);
            if(!following_ || stopped_)return;
            ++polls_;
            generation=generation_;
            for(std::uint32_t i=0;i<mineCount_;++i) {
                auto& m=mine_[i];
                if(m.dead || m.gone)continue;
                auto& plan=plans_[count++];
                plan={};plan.slot=i;plan.id=m.id;plan.readFaction=!m.factionRead;
                if(act_ && !paused && PeerLive() && m.seen && !m.friendly)Decide(m,plan,now);
            }
        }
        bool havePlayer=false;
        std::uint64_t playerFaction{};
        for(std::uint32_t i=0;i<count && !natives.Faulted();++i) {
            auto& plan=plans_[i];
            plan.reading=natives.ReadEnemy(plan.id);
            if(!plan.reading.alive)continue;
            if(plan.readFaction) {
                if(!havePlayer){playerFaction=natives.Faction(PlayerSymbol);havePlayer=true;}
                plan.friendly=natives.Faction(plan.id)==playerFaction;
            }
            if(plan.die)natives.Die(plan.id);
            // Never to nothing: a copy at nothing there dies by itself, or by the kill that reports.
            if(plan.lowerTo>0.0f && plan.reading.health-plan.lowerTo>=EnemyDamageMin){natives.SetHealth(plan.id,plan.lowerTo);plan.lowered=true;}
            if(plan.moveTo){plan.moveWorked=natives.MoveTo(plan.id,plan.moveTo);continue;}
            if(!plan.reading.located)continue;
            if(plan.leash) {
                const auto& r=plan.reading;
                plan.leashHidden=!natives.OnScreen(r.x,r.y,r.z) && !natives.OnScreen(r.x,r.y+EnemyHeadUnits,r.z)
                    && !natives.OnScreen(plan.toX,plan.toY,plan.toZ) && !natives.OnScreen(plan.toX,plan.toY+EnemyHeadUnits,plan.toZ);
                if(plan.leashHidden)plan.leashWorked=natives.LeashTo(plan.id,plan.toX,plan.toY,plan.toZ);
            }
            if(plan.walk && !plan.leashWorked)plan.walkWorked=natives.WalkTo(plan.id,plan.toX,plan.toY,plan.toZ);
        }
        std::lock_guard guard(lock_);
        if(natives.Faulted()){stopped_=true;return;}
        if(generation!=generation_)return; // the table was reset while the game was being called
        driftSum_=0;driftLargest_=0;driftCount_=0;
        for(std::uint32_t i=0;i<count;++i)Commit(plans_[i],now);
        LogDrift(now);
    }
public:
#ifdef NR_NATIVE_ENEMY_CANDIDATE1
#ifdef NR_NATIVE_COMBAT_R1
    inline static bool(*peerDeathPending)(std::uint64_t,std::uint64_t){};
#endif
    std::uint32_t TrialEpoch()const{std::lock_guard guard(lock_);return epoch_;}
    nr_enemy::View TrialAt(unsigned slot)const{
        std::lock_guard guard(lock_);nr_enemy::View v;
        if(slot>=mineCount_||!following_||!seq_||!epoch_)return v;
        const auto& m=mine_[slot];const auto* t=Find(m.spawner,m.occurrence);
        v.key={seq_,epoch_,generation_,m.spawner,m.id,m.occurrence};v.sampled=m.sampleAt;v.following=following_;v.slot=slot;
#ifdef NR_NATIVE_ENEMY_CANDIDATE2
        v.health=m.health;
#endif
        v.paired=t&&PeerLive();v.alive=m.seen&&m.alive&&!m.gone&&!m.dead;v.friendly=!m.factionRead||m.friendly;
#ifdef NR_NATIVE_ENEMY_CANDIDATE14
        if(v.paired)v.peerId=t->id;
#endif
        v.peerAlive=t&&(t->flags&EnemyAlive)&&!(t->flags&EnemyFriendly);return v;
    }
    nr_enemy::View TrialChoice(unsigned start)const{
        for(unsigned i=0;i<MaxEnemies;++i){auto v=TrialAt((start+i)%MaxEnemies);if(v.key&&v.paired&&v.alive&&v.peerAlive&&!v.friendly)return v;}return {};
    }
    nr_enemy::View TrialView(std::uint64_t spawner,std::uint16_t occurrence)const{
        if(!spawner)return {};for(unsigned i=0;i<MaxEnemies;++i){auto v=TrialAt(i);if(v.key.spawner==spawner&&v.key.occurrence==occurrence)return v;}return {};
    }
#ifdef NR_NATIVE_ENEMY_CANDIDATE3
    void TrialMovementLeases(const std::array<nr_enemy::Key,MaxEnemies>& keys){std::lock_guard guard(lock_);trialMovements_=keys;}
#endif
    void TrialMovementLease(const nr_enemy::Key& key){std::lock_guard guard(lock_);trialMovement_=key;}
#endif
    void HostAuthority(bool value){std::lock_guard guard(lock_);hostAuthority_=value;}
    void Configure(Role role,bool act,EnemyFollow follow=EnemyFollow::EveryOtherStart) {
        std::lock_guard guard(lock_);
        role_=role;act_=act;followMode_=follow;
        events_.reserve(MaxEnemyEvents); // the script thread never allocates
    }
    // Network thread: the start both PCs are following now. A new one starts a new table.
    void Link(std::uint32_t seq,bool following) {
        std::lock_guard guard(lock_);
        following_=following;
        if(seq==seq_)return;
        seq_=seq;epoch_=0;serial_=0;sentAt_=0;haveTheirs_=false;theirCount_=0;peerTotal_=0;++starts_;ClearMine();
    }
    struct SpawnReservation {
        std::uint32_t run{}, encounter{}, generation{};
        std::uint64_t spawner{}; std::uint16_t occurrence{};
    };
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
    bool Build(std::uint64_t now,bool peerPresent,std::uint64_t sender,std::uint64_t receiver,EnemyPage& page) {
        std::lock_guard guard(lock_);
        if(!following_ || !peerPresent || !mineCount_ || serial_==UINT32_MAX || (sentAt_ && now-sentAt_<EnemySendMs))return false;
        sentAt_=now;
        page={};
        page.role=role_;page.sender=sender;page.receiver=receiver;page.seq=seq_;page.epoch=epoch_;page.serial=++serial_;page.total=mineCount_;
        auto take=[&](Mine& m){m.sentIn=serial_;m.dirty=false;page.entries[page.count++]=Entry(m,now);};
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
    void Receive(const EnemyPage& page,std::uint64_t now) {
        std::lock_guard guard(lock_);
        ++pagesReceived_;
        if(page.role==role_ || !following_ || page.seq!=seq_){++pagesOther_;return;}
        const bool sameSender=haveTheirs_ && page.sender==theirSender_;
        if(sameSender && page.epoch<theirEpoch_){++pagesOther_;return;}
        if(!sameSender || page.epoch!=theirEpoch_){theirCount_=0;theirEpoch_=page.epoch;theirSender_=page.sender;haveTheirs_=true;}
        peerTotal_=page.total;
        for(std::size_t i=0;i<page.count;++i) {
            const auto& e=page.entries[i];
            auto* t=const_cast<Theirs*>(Find(e.spawner,e.occurrence));
            if(!t) {
                if(theirCount_>=MaxEnemies){++overflow_;continue;}
                t=&theirs_[theirCount_++];
                *t={};t->spawner=e.spawner;t->occurrence=e.occurrence;t->firstSeen=now;
            }
            else if(page.serial<=t->serial){++duplicateEntries_;continue;}
            // A spawner occurrence cannot become living again after a confirmed death.
            if((t->flags&EnemyDead) && !(e.flags&EnemyDead)){++terminalRegressions_;continue;}
            ObserveDeathFlag(t->firstDeadAt,(t->flags&EnemyDead)!=0,(e.flags&EnemyDead)!=0,now);
            t->serial=page.serial;t->location=e.location;t->id=e.id;t->flags=e.flags;
            t->receivedAt=now;t->sampleAgeMs=e.sampleAgeMs;
            t->x=e.x;t->y=e.y;t->z=e.z;t->health=e.health;
        }
    }
    void Drain(std::vector<EnemyEvent>& out) {
        std::lock_guard guard(lock_);
        out.insert(out.end(),events_.begin(),events_.end());
        events_.clear();
    }
    // For the status file: no address, port or key. Lists the first 64 copies.
    std::string Json() const {
        static constexpr const char* NoState="\"none\"";
        const auto num=[](std::uint64_t v){return std::to_string(v);};
        const auto real=[](float v){return std::isfinite(v)?std::to_string(v):std::string("0");};
        const auto yes=[](bool v){return std::string(v?"true":"false");};
        const auto state=[](std::uint8_t flags) {
            return std::string((flags&EnemyDead)?"\"dead\"":(flags&EnemyGone)?"\"gone\"":(flags&EnemyAlive)?"\"alive\"":"\"pending\"");
        };
        std::lock_guard guard(lock_);
        std::uint32_t alive=0,dead=0,gone=0,friendly=0,paired=0;
        for(std::uint32_t i=0;i<mineCount_;++i) {
            const auto& m=mine_[i];
            alive+=m.alive?1:0;dead+=m.dead?1:0;gone+=m.gone?1:0;friendly+=m.friendly?1:0;
            paired+=Find(m.spawner,m.occurrence)?1:0;
        }
        std::string out="{\"act\":"+yes(act_)+",\"stopped\":"+yes(stopped_)+",\"following\":"+yes(following_)+",\"seq\":"+num(seq_)+",\"epoch\":"+num(epoch_)
            +",\"peerEpoch\":"+(haveTheirs_?num(theirEpoch_):std::string("null"))+",\"spawned\":"+num(mineCount_)+",\"peerSpawned\":"+num(peerTotal_)
            +",\"alive\":"+num(alive)+",\"dead\":"+num(dead)+",\"gone\":"+num(gone)+",\"friendly\":"+num(friendly)+",\"paired\":"+num(paired)
            +",\"unpaired\":"+num(mineCount_-paired)+",\"polls\":"+num(polls_)+",\"pagesSent\":"+num(pagesSent_)+",\"pagesReceived\":"+num(pagesReceived_)
            +",\"pagesOther\":"+num(pagesOther_)+",\"ignoredSpawns\":"+num(ignoredSpawns_)+",\"failedSpawns\":"+num(failedSpawns_)+",\"overflow\":"+num(overflow_)
            +",\"eventsLost\":"+num(eventsLost_)+",\"killsOrdered\":"+num(killsOrdered_)+",\"killsLanded\":"+num(killsLanded_)+",\"killsFailed\":"+num(killsFailed_)
            +",\"moves\":"+num(moves_)+",\"movesLate\":"+num(movesLate_)+",\"movesFailed\":"+num(movesFailed_)+",\"followOn\":"+yes(FollowOn())+",\"walks\":"+num(walks_)+",\"walksFailed\":"+num(walksFailed_)+",\"healthLowered\":"+num(healthLowered_)+",\"leashes\":"+num(leashes_)+",\"leashesHeld\":"+num(leashesHeld_)+",\"leashesFailed\":"+num(leashesFailed_)
            +",\"stalePlans\":"+num(stalePlans_)+",\"duplicateEntries\":"+num(duplicateEntries_)+",\"terminalRegressions\":"+num(terminalRegressions_)
            +",\"wireVersion\":"+num(EnemyVersion)+",\"maxDrift\":"+real(maxDrift_)+",\"list\":[";
        for(std::uint32_t i=0;i<mineCount_ && i<64;++i) {
            const auto& m=mine_[i];
            const auto* t=Find(m.spawner,m.occurrence);
            out+=i?",":"";
            out+="{\"spawner\":"+Hex(m.spawner)+",\"occurrence\":"+num(m.occurrence)+",\"location\":"+Hex(m.location)+",\"id\":"+Hex(m.id)+",\"state\":"+state(Flags(m))
                +",\"friendly\":"+yes(m.friendly)+",\"health\":"+real(m.health)+",\"drift\":"+real(m.drift)+",\"maxDrift\":"+real(m.maxDrift)
                +",\"leadMs\":"+std::to_string(m.leadMs)+",\"dieAttempts\":"+num(m.dieAttempts)+",\"moved\":"+yes(m.moved)+",\"walks\":"+num(m.walks)+",\"leashes\":"+num(m.leashes)+",\"peerState\":"+(t?state(t->flags):std::string(NoState));
            if(t)out+=",\"peerLocation\":"+Hex(t->location)+",\"peerId\":"+Hex(t->id)+",\"peerHealth\":"+real(t->health);
            out+='}';
        }
        out+="]}";
        return out;
    }
};
}
