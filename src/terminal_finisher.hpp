#pragma once
#include "hit_types.hpp"
#include "finisher_presentation.hpp"
#include "lib/enemy/types.hpp"
#include <mutex>
#include <vector>
#include <sstream>

namespace standalone::terminal_finisher {
using namespace hits;
enum class Physical { Unavailable, Target, Role, Released, Captive };
struct PhysicalWitness {
    std::uint64_t player{},slot{},action{};unsigned generation{},actionGeneration{};std::uintptr_t infectedAction{};
    bool operator==(const PhysicalWitness&)const=default;
};
using ProbePhysical=Physical(*)(std::uintptr_t,std::uint64_t,PhysicalWitness*);
inline ProbePhysical probePhysical{};

struct Life {
    Scope scope{};Target target{};
    unsigned book{},generation{};
    bool operator==(const Life&)const=default;
};
inline Life Identity(const Scope& scope,const Target& target,const nr_enemy::View& row){
    if(!scope||!target||!row.key||!row.paired||row.friendly||row.key.run!=scope.run||
       row.key.encounter!=scope.encounter||row.key.spawner!=target.spawner||row.key.occurrence!=target.occurrence||
       row.key.id!=target.hostId||row.peerId!=target.guestId)return {scope,target};
    return {scope,target,row.key.book,row.observedHostGeneration};
}
using Lookup=nr_enemy::View(*)(std::uint64_t,std::uint16_t);
inline Lookup lookup{};
inline Life Snapshot(const Scope& scope,const Target& target){
    return Identity(scope,target,lookup?lookup(target.spawner,target.occurrence):nr_enemy::View{});
}
struct Stage {
    Life life{};std::uint64_t episode{},wire{},move{};
    unsigned phase{},playerRole{},guestGeneration{};
    bool operator==(const Stage&)const=default;
};
enum class Join { Missing, Mismatch, Recycled, Exact };
enum class Note { Joined, Missing, Mismatch, StageDuplicate, HitDuplicate, NoticeDuplicate, HpAbove, TargetHold,
    RoleHold, CreditedAlive, Binding, Claimed, Ambiguous, Serial, Timer, Unavailable, Rebound, Entry, Zero,
    Dead, Transition, Retired, PriorEntry, ExistingCredit, VictimHit, VictimEntry, GrabEnded, ControlRestored, Count };
inline constexpr std::array names{"joinedPhysicalZeros","missingStageIdentity","mismatchedStageIdentity","duplicateStage",
    "duplicateHit","duplicateNotice","hostHpAboveOwnerLoss","physicalTargetHold","otherPhysicalRoleHold","creditedAlive",
    "readyBinding","readyClaim","readyAmbiguous","readySerial","readyTimer","unavailable","sameLifeRebind","stockEntry",
    "attributableZero","nativeDeath","rosterTransition","generationRetired","priorStockEntry","existingCredit","guestLethalOnP1Victim","appliedImmediately","grabsEndedByDeath","p1ControlRestored"};
static_assert(names.size()==static_cast<unsigned>(Note::Count));
struct Binding {Stamp stamp{};std::uintptr_t body{};bool operator==(const Binding&)const=default;};
struct Claim {Life life{};Event event{};Binding original{},current{};bool retired{};bool relocatedHuman{};};
struct Evidence {
    Life life{};std::uint64_t hit{},episode{},wire{},tick{};
    unsigned phase{};Binding old{},current{};const char* last{};
    std::uint64_t readySerial{},requestedSerial{},waitingSince{};
    std::array<unsigned,names.size()> counts{};
    std::array<unsigned,64> refusals{};
    unsigned changedStamp{};
};
class Journal {
    std::mutex mutex_;
    std::array<Stage,1024> stages_{};
    std::array<Claim,128> claims_{};
    std::array<Evidence,256> rows_{};
    unsigned next_{};
    std::array<std::uint64_t,names.size()> totals_{};
    Evidence& Row(const Life& life){
        for(auto& r:rows_)if(r.life==life)return r;
        auto& r=rows_[next_++%rows_.size()];r={};r.life=life;return r;
    }
    void Count(Evidence& r,Note n,bool once){
        const auto i=static_cast<unsigned>(n);
        if(!once||!r.counts[i]){++r.counts[i];++totals_[i];}
    }
public:
    void StageReceived(Stage stage,bool retransmit){
        if(!stage.life.book||!stage.life.generation||!stage.wire)return;
        std::lock_guard guard(mutex_);
        auto& s=stages_[stage.wire%stages_.size()];
        if(retransmit){if(s==stage)Count(Row(stage.life),Note::StageDuplicate,false);return;}
        s=stage;
    }
    Join Match(const Life& life,const FinisherStage& p){
        std::lock_guard guard(mutex_);
        const auto& s=stages_[p.wire%stages_.size()];
        if(!s.wire||s.wire!=p.wire||s.life.scope!=life.scope)return Join::Missing;
        if(s.life.target!=life.target||s.episode!=p.episode||s.move!=p.move||s.phase!=p.phase||s.playerRole!=p.playerRole||
           (s.guestGeneration&&s.guestGeneration!=p.guestGeneration))
            return Join::Mismatch;
        return s.life==life?Join::Exact:Join::Recycled;
    }
    void StampChange(const Life& life,const Event& e,const Stamp& old,const Stamp& current,std::uint64_t now,bool captureOperands=false){
        std::lock_guard guard(mutex_);auto& r=Row(life);
        if(captureOperands){
            if(r.hit!=e.serial)r.changedStamp=0;
            r.old={old,0};r.current={current,0};
        }
        r.tick=now;r.hit=e.serial;
        r.changedStamp|=unsigned(old.book!=current.book)|(unsigned(old.generation!=current.generation)<<1)|
            (unsigned(old.entry!=current.entry)<<2)|(unsigned(old.component!=current.component)<<3);
    }
    void Record(const Life& life,Note n,std::uint64_t at,const Event* event=nullptr,bool once=false){
        std::lock_guard guard(mutex_);auto& r=Row(life);r.tick=at;
        if(event){r.hit=event->serial;r.episode=event->finisher.episode;r.wire=event->finisher.wire;r.phase=event->finisher.phase;}
        Count(r,n,once);
    }
    void Retain(unsigned slot,const Claim& c){
        if(slot>=claims_.size())return;
        std::lock_guard guard(mutex_);auto& existing=claims_[slot];
        if(existing.life!=c.life||existing.event.serial!=c.event.serial){
            existing=c;auto& r=Row(c.life);r.old=c.original;r.current=c.current;
        }
    }
    Claim Get(unsigned slot,const Life& life,std::uint64_t serial){
        std::lock_guard guard(mutex_);
        if(slot>=claims_.size())return {};
        const auto& c=claims_[slot];return c.life==life&&c.event.serial==serial?c:Claim{};
    }
    void Bind(unsigned slot,const Claim& claim,Binding next){
        std::lock_guard guard(mutex_);auto& c=claims_[slot];
        if(c.life!=claim.life||c.event.serial!=claim.event.serial)return;
        if(c.current.stamp&&c.current!=next){auto& r=Row(c.life);r.old=c.current;r.current=next;
            r.last="verified same-life binding";Count(r,Note::Rebound,false);}
        if(!c.original.stamp){c.original=next;Row(c.life).current=next;}
        c.current=next;
    }
    void Predicate(const Life& life,Binding prior,Binding current,Note n,const char* why,std::uint64_t now,unsigned predicate=0,std::uint64_t serial=0,std::uint64_t requested=0,std::uint64_t waiting=0){
        std::lock_guard guard(mutex_);auto& r=Row(life);
        r.old=prior;r.current=current;r.last=why;r.tick=now;Count(r,n,false);
        r.readySerial=serial;r.requestedSerial=requested;r.waitingSince=waiting;
        if(predicate&&predicate<r.refusals.size())++r.refusals[predicate];
    }
    Claim ForComponent(std::uintptr_t component){
        std::lock_guard guard(mutex_);Claim match{};
        for(const auto& c:claims_)if(c.event.serial&&!c.retired&&component==c.current.stamp.component){
            if(match.event.serial)return {};
            match=c;
        }
        return match;
    }
    void Retire(unsigned slot,const Claim& claim,std::uint64_t now){
        std::lock_guard guard(mutex_);auto& c=claims_[slot];
        if(c.life!=claim.life||c.event.serial!=claim.event.serial)return;
        c.retired=true;auto& r=Row(c.life);r.tick=now;Count(r,Note::Retired,true);
    }
    void Observe(const nr_enemy::View& row,Note n,std::uint64_t at){
        std::lock_guard guard(mutex_);if(row.slot>=claims_.size())return;
        auto& c=claims_[row.slot];
        if(!row.terminalFinisher||c.event.serial!=row.terminalFinisher||c.life!=Identity(c.life.scope,c.life.target,row))return;
        if(n==Note::Retired)c.retired=true;
        auto& r=Row(c.life);r.tick=at;Count(r,n,n!=Note::NoticeDuplicate);
    }
    std::array<unsigned,names.size()> Counts(const Life& life){
        std::lock_guard guard(mutex_);for(const auto& r:rows_)if(r.life==life)return r.counts;return {};
    }
    template<class Labels> std::string Json(const Labels& labels){
        std::vector<Evidence> rows;rows.reserve(rows_.size());decltype(totals_) totals;
        {std::lock_guard guard(mutex_);totals=totals_;
            for(const auto& r:rows_)if(r.life.scope)rows.push_back(r);}
        std::ostringstream out;
        const auto binding=[&](Binding b){out<<'['<<b.stamp.book<<','<<b.stamp.generation<<','<<b.stamp.entry<<','<<b.body<<','<<b.stamp.component<<']';};
        const auto counts=[&](const auto& c){out<<'{';bool comma=false;for(unsigned i=0;i<c.size();++i)if(c[i]){
            if(comma)out<<',';comma=true;out<<'"'<<names[i]<<"\":"<<c[i];}out<<'}';};
        out<<"{\"totals\":";counts(totals);out<<",\"rows\":[";bool comma=false;
        for(const auto& r:rows){
            if(comma)out<<',';comma=true;const auto& l=r.life;const auto& t=l.target;
            out<<"{\"hostBoot\":"<<l.scope.hostBoot<<",\"guestBoot\":"<<l.scope.guestBoot<<",\"run\":"<<l.scope.run
               <<",\"encounter\":"<<l.scope.encounter<<",\"spawner\":"<<t.spawner<<",\"occurrence\":"<<t.occurrence
               <<",\"guestId\":"<<t.guestId<<",\"hostId\":"<<t.hostId<<",\"book\":"<<l.book<<",\"generation\":"<<l.generation
               <<",\"hit\":"<<r.hit<<",\"episode\":"<<r.episode<<",\"phase\":"<<r.phase<<",\"wire\":"<<r.wire
               <<",\"tick\":"<<r.tick<<",\"slotSerial\":"<<r.readySerial<<",\"requestedSerial\":"<<r.requestedSerial
               <<",\"waitingSince\":"<<r.waitingSince<<",\"lastPredicate\":\""<<(r.last?r.last:"")<<"\",\"oldBinding\":";
            binding(r.old);out<<",\"changedStampMembers\":[";bool any=false;
            constexpr std::array members{"book","generation","handleSlot","healthComponent"};
            for(unsigned i=0;i<members.size();++i)if(r.changedStamp&(1u<<i)){if(any)out<<',';any=true;out<<'"'<<members[i]<<'"';}
            out<<"],\"currentBinding\":";binding(r.current);out<<",\"events\":";counts(r.counts);
            out<<",\"refusals\":{";bool sep=false;
            for(unsigned i=1;i<labels.size()&&i<r.refusals.size();++i)if(r.refusals[i]){
                if(sep)out<<',';sep=true;out<<'"'<<labels[i]<<"\":"<<r.refusals[i];}
            out<<"}}";
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
struct ReleaseWatch {
    Life life{};PhysicalWitness initial{};std::uint64_t hit{};bool ended{};
};
class ReleaseReadbacks {
    std::mutex mutex_;std::array<ReleaseWatch,128> slots_{};
    std::atomic<unsigned> pending_{};
public:
    bool Pending()const{return pending_.load(std::memory_order_relaxed)!=0;}
    void Arm(unsigned slot,const Life& life,std::uint64_t hit,PhysicalWitness initial){
        if(slot>=slots_.size()||!hit||!initial.player||(!initial.action&&!initial.infectedAction))return;
        std::lock_guard guard(mutex_);auto& w=slots_[slot];
        if(w.hit==hit&&w.life==life)return;
        if(!w.hit)++pending_;
        w={life,initial,hit};
    }
    template<class LookupLife,class PairEnded>
    void OrdinaryInput(const Scope& scope,const PhysicalWitness& player,LookupLife resolve,PairEnded pairEnded,std::uint64_t now){
        if(!Pending())return;
        std::array<unsigned,128> active{};unsigned count{};
        {std::lock_guard guard(mutex_);for(unsigned i=0;i<slots_.size();++i)if(slots_[i].hit)active[count++]=i;}
        for(unsigned n=0;n<count;++n){
            const auto i=active[n];ReleaseWatch w;{std::lock_guard guard(mutex_);w=slots_[i];}
            if(!w.hit)continue;
            const auto row=resolve(i);
            const bool same=scope==w.life.scope&&w.life==Identity(scope,w.life.target,row)&&player.player==w.initial.player&&
                player.slot==w.initial.slot&&player.generation==w.initial.generation;
            const auto& t=w.life.target;
            const bool replaced=scope!=w.life.scope||player.player!=w.initial.player||player.slot!=w.initial.slot||
                player.generation!=w.initial.generation||(row.key&&(row.key.book!=w.life.book||row.key.id!=t.hostId||
                row.key.spawner!=t.spawner||row.key.occurrence!=t.occurrence))||
                (row.paired&&row.peerId!=t.guestId)||(row.observedHostGeneration&&row.observedHostGeneration!=w.life.generation);
            if(!same&&!replaced)continue;
            const bool departed=same&&row.killed&&(!w.initial.action||player.action!=w.initial.action||
                player.actionGeneration!=w.initial.actionGeneration)&&(w.ended||pairEnded(w));
            std::lock_guard guard(mutex_);auto& slot=slots_[i];
            if(slot.life!=w.life||slot.hit!=w.hit)continue;
            if(departed&&!slot.ended){slot.ended=true;journal.Record(w.life,Note::GrabEnded,now,nullptr,true);}
            if(departed&&!player.action)journal.Record(w.life,Note::ControlRestored,now,nullptr,true);
            if(!same||(departed&&!player.action)){slot={};--pending_;}
        }
    }
};
inline ReleaseReadbacks releases;
inline void (*observePhysicalInput)(std::uintptr_t){};

inline bool SupportedVictim(unsigned family,bool practice,bool friendly){
    return (family==1||family==2)&&!practice&&!friendly;
}
inline bool PossiblePairHit(const Event& e){
    if(e.health.Valid())return e.health.after==0&&(e.cause==Cause::Bullet||e.cause==Cause::MeasuredBullet||
        e.cause==Cause::MeasuredMelee||e.cause==Cause::SwitchbladeFinishHealth);
    return e.cause==Cause::Bullet; // An older impact needs its independently numbered death notice.
}
template<class Book> Result ReserveContact(Book& book,const Event& e,const nr_enemy::View& row,const Life& life,
                                           Binding first,float hp,std::uint64_t now,bool numberedShot,bool relocatedHuman=false){
    using R=typename Book::TerminalCredit;
    const auto result=book.AcceptTerminalFinisher(row,e.scope.hostBoot,e.scope.guestBoot,e.serial,life.generation,now,numberedShot);
    if(result==R::Unavailable){journal.Record(life,Note::Unavailable,now,&e);return Result::Retry;}
    if(result==R::Conflict){journal.Record(life,Note::Serial,now,&e);return Result::Refused;}
    if(e.finisher)journal.Record(life,Note::Joined,now,&e,true);
    if(result==R::Duplicate){journal.Record(life,Note::HitDuplicate,now,&e);return Result::Applied;}
    journal.Retain(row.slot,{life,e,first,first,false,relocatedHuman});
    if(result==R::AlreadyDead){journal.Record(life,Note::Dead,now,&e,true);return Result::Applied;}
    journal.Record(life,result==R::Existing?Note::ExistingCredit:Note::Transition,now,&e,true);
    if(hp>0)journal.Record(life,Note::CreditedAlive,now,&e,true);
    if(e.health.Valid()&&hp>e.health.before)journal.Record(life,Note::HpAbove,now,&e,true);
    return Result::Applied;
}
// Admission needs both the original pre-entry contact and the independently
// numbered death notice. Reserve through the same durable roster latch as finishers.
template<class Book,class Proof>
Result ReserveRelocatedHuman(Book& book,const Proof& shot,const nr_enemy::View& row,
                             Binding live,float hp,bool ready,bool priorVacantOrCurrent,std::uint64_t now){
    if(!priorVacantOrCurrent||!shot.CanSettle(row,live.stamp,hp,ready)||!live.body)return Result::Retry;
    auto e=shot.contact;
    if(!TerminalImpact(e)||e.serial!=shot.serial||e.scope!=shot.scope||e.target!=shot.target)return Result::Refused;
    if(!e.blow.Valid()){
        e.blow={};e.blow.weapon=e.bullet.weapon;e.blow.cause=BlowCause::Gun;
        e.blow.detail=e.blow.weapon?BlowDetail::MissingPart:BlowDetail::MissingWeapon;
    }
    const auto life=Identity(e.scope,e.target,row);
    journal.StampChange(life,e,shot.original,live.stamp,now);
    return ReserveContact(book,e,row,life,{shot.original,0},hp,now,true,true);
}
// Only a numbered physical hit or a measured terminal HP write can enter this route.
// Sparse P1 readings retain the existing stock gates. The signed finisher uses its own stage join.
template<class Book,class Observe,class Roles>
std::optional<Result> AdmitPair(Book& book,const Event& e,Progress& p,const nr_enemy::View& row,std::uint64_t now,
                                Observe observe,Roles roles){
    if(e.finisher||!PossiblePairHit(e))return {};
    const auto life=Identity(e.scope,e.target,row);
    if(!life.generation||!row.alive)return {};
    if(p.finisherGeneration&&(p.finisherBook!=life.book||p.finisherGeneration!=life.generation))return Result::Refused;
    if(!e.health.Valid()&&(!row.guestDeathReported||row.reportedShot!=e.serial))return {};
    Binding b{};float hp=-1;observe(b,hp);
    if(!b.stamp||b.stamp.generation!=life.generation||!(hp>0)||!std::isfinite(hp))return {};
    const auto role=roles(b);
    if(role!=Physical::Target&&role!=Physical::Role)return {};
    p.finisherBook=life.book;p.finisherGeneration=life.generation;
    auto signedHit=e;
    const bool gun=e.cause==Cause::Bullet||e.cause==Cause::MeasuredBullet;
    if(!signedHit.blow.Valid()){
        signedHit.blow={};
        const bool knife=e.cause==Cause::SwitchbladeFinishHealth;
        signedHit.blow.weapon=e.hostContact.weapon?e.hostContact.weapon:knife?SwitchbladeWeapon:gun?e.bullet.weapon:e.melee.weapon;
        signedHit.blow.cause=gun?BlowCause::Gun:knife?BlowCause::Finisher:BlowCause::Melee;
        signedHit.blow.detail=signedHit.blow.weapon?BlowDetail::MissingPart:BlowDetail::MissingWeapon;
    }
    if(role==Physical::Target)journal.Record(life,Note::VictimHit,now,&e,true);
    return ReserveContact(book,signedHit,row,life,b,hp,now,gun);
}
// The hit channel acknowledges transfer to the durable roster reservation. The roster
// independently observes native death, including after the channel's ACK has expired.
template<class Book,class ObserveBinding>
std::optional<Result> Admit(Book& book,const Event& e,Progress& p,const nr_enemy::View& row,
                            std::uint64_t now,ObserveBinding observe){
    if(!e.finisher||p.ordinaryFinisher)return {};
    auto life=Identity(e.scope,e.target,row);
    if(!life.generation)return Result::Retry;
    if(!p.finisherGeneration){p.finisherBook=life.book;p.finisherGeneration=life.generation;}
    const auto match=journal.Match(life,e.finisher);
    if(p.finisherBook!=life.book||p.finisherGeneration!=life.generation||match==Join::Recycled){
        journal.Record(life,Note::Retired,now,&e,true);return Result::Refused;
    }
    if(match!=Join::Exact){
        journal.Record(life,match==Join::Missing?Note::Missing:Note::Mismatch,now,&e,true);
        // Keep the ordinary measured path for an unverified contact. Give the two streams
        // the full original hit window to meet; a later receipt is never a second write.
        const auto received=p.service.received;
        if(match==Join::Missing&&received&&now>=received&&
           now-received+p.service.senderAge+ObserveMs<LifeMs)return Result::Retry;
        p.ordinaryFinisher=true;return {};
    }
    Binding first{};float hp{};
    observe(first,hp);
    if(first.stamp&&first.stamp.generation!=life.generation){
        journal.Record(life,Note::Retired,now,&e,true);return Result::Refused;
    }
    return ReserveContact(book,e,row,life,first,hp,now,false);
}
}
