#pragma once
#include <memory>
#include "terminal_guest_shot.hpp"
#include "terminal_finisher.hpp"
#include "lib/run-join/encounter-join/native_death_delay.hpp"
#include "lib/enemy/types.hpp"
#include <atomic>
#include <mutex>
#include <string>
#include <sstream>
#include "enemy_wound_fiber.hpp"

namespace standalone::lethal_contacts {
using namespace hits;
struct Key {
    Scope scope{};Target target{};Stamp victim{};
    bool operator==(const Key&)const=default;
};
struct Slot {
    Key key{};Blow hit{};
    std::uint64_t serial{},waiting{};
    bool issued{},ambiguous{};
    std::uintptr_t verifiedBody{};
    std::uint64_t pendingShot{};
    Stamp returnedBinding{};
    float returnedHp{};
    std::uint64_t otherDebits{},ownDebits{};
    bool returnedDeathEntered{};
    std::uintptr_t humanBlowBody{};
    std::uint64_t humanDeathFailedAt{};
};
inline std::mutex lock;
inline std::array<Slot,128> slots{};
inline Slot* Bound(unsigned index,const Key& key){
    if(index>=slots.size()||!key.scope||!key.target||!key.victim)return nullptr;
    auto& slot=slots[index];
    if(slot.key.scope!=key.scope||slot.key.target!=key.target||slot.key.victim.book!=key.victim.book)
        slot={key};
    return slot.key==key?&slot:nullptr;
}
inline void Remember(const Event& e,const Stamp& stamp,const nr_enemy::View& row,bool host,std::uintptr_t verifiedBody=0){
    if(!e.health.Valid()||e.health.after!=0||!row.paired||row.friendly||
       row.key.id!=(host?e.target.hostId:e.target.guestId)||row.peerId!=(host?e.target.guestId:e.target.hostId)||
       row.key.book!=stamp.book||row.key.spawner!=e.target.spawner||row.key.occurrence!=e.target.occurrence||
       row.key.run!=e.scope.run||row.key.encounter!=e.scope.encounter)return;
    auto hit=e.blow;
    if(!hit.weapon){
        hit.weapon=e.hostContact.weapon?e.hostContact.weapon:e.bullet.weapon;
        hit.cause=e.cause==Cause::SwitchbladeFinishHealth?BlowCause::Finisher:
            e.cause==Cause::MeasuredMelee?BlowCause::Melee:BlowCause::Gun;
        if(e.cause==Cause::SwitchbladeFinishHealth)hit.weapon=SwitchbladeWeapon;
        hit.detail=hit.weapon?BlowDetail::MissingPart:BlowDetail::MissingWeapon;
    }
    if(row.reportedShot&&row.reportedShot!=e.serial)return;
    std::lock_guard guard(lock);auto* s=Bound(row.slot,{e.scope,e.target,stamp});
    if(!s||s->issued)return;
    if(verifiedBody&&!s->verifiedBody)s->verifiedBody=verifiedBody;
    if(s->serial&&s->serial!=e.serial&&!row.reportedShot){s->ambiguous=true;return;}
    if(row.reportedShot==e.serial)s->ambiguous=false;
    s->serial=e.serial;s->hit=hit;
}
// A returned attack owns its original contact permanently. Only its numbered
// death may spend a separate stock npc-die call on the verified replacement.
inline bool RetainReturnedContact(unsigned index,const Key& original,const Stamp& fresh,std::uint64_t shot,
                                  float hp,std::uint64_t other,std::uint64_t own){
    if(index>=slots.size()||!original.victim||!fresh||!shot||!std::isfinite(hp)||hp<=0||
       original.victim.book!=fresh.book||original.victim.generation!=fresh.generation||
       original.victim.entry!=fresh.entry)return false;
    std::lock_guard guard(lock);
    auto& slot=slots[index];
    if(slot.key!=original||!slot.issued||slot.pendingShot||slot.serial!=shot||slot.ambiguous||
       slot.returnedDeathEntered)return false;
    if(slot.returnedBinding&&((slot.returnedBinding!=original.victim&&slot.returnedBinding!=fresh)||
       slot.returnedHp!=hp||slot.otherDebits!=other||slot.ownDebits!=own))return false;
    slot.returnedBinding=fresh;slot.returnedHp=hp;slot.otherDebits=other;slot.ownDebits=own;
    return true;
}
inline bool MatchReturnedContact(unsigned index,const Key& live,std::uint64_t notice,float hp,
                                 std::uint64_t other,std::uint64_t own,bool enterDeath=false){
    if(index>=slots.size()||!notice||!live.victim)return false;
    std::lock_guard guard(lock);
    auto& slot=slots[index];
    if(slot.key.scope!=live.scope||slot.key.target!=live.target||slot.returnedBinding!=live.victim||
       slot.serial!=notice||!slot.issued||slot.ambiguous||slot.returnedDeathEntered||
       slot.returnedHp!=hp||slot.otherDebits!=other||slot.ownDebits!=own)return false;
    if(enterDeath)slot.returnedDeathEntered=true;
    return true;
}
enum class BindingStatus {Current, Moved, ComponentChanged, IdentityChanged, Issued};
// Called only from a positively dead peer's roster path, with the actor resolved
// through its current retail registry entry and the stock health class verified.
inline bool SameDeathLife(const Key& prior,const Key& current){
    return prior.scope==current.scope&&prior.target==current.target&&prior.victim.book==current.victim.book&&
           prior.victim.generation==current.victim.generation&&prior.victim.entry==current.victim.entry;
}
inline bool MovedDeathContact(const Slot& slot,const Key& key,std::uintptr_t verifiedBody){
    return encounter_join::MovedDeathBinding(slot.verifiedBody,slot.key.victim.entry,slot.key.victim.component,
                                           verifiedBody,key.victim.entry,key.victim.component);
}
inline BindingStatus CheckDeathBinding(unsigned index,const Key& key,std::uintptr_t verifiedBody){
    std::lock_guard guard(lock);
    if(auto* exact=Bound(index,key)){
        if(exact->issued)return BindingStatus::Issued;
        if(!exact->verifiedBody)exact->verifiedBody=verifiedBody;
        return BindingStatus::Current;
    }
    if(index>=slots.size()||!key.victim)return BindingStatus::IdentityChanged;
    auto& slot=slots[index];
    if(!SameDeathLife(slot.key,key))
        return BindingStatus::IdentityChanged;
    if(slot.issued)return BindingStatus::Issued;
    if(!MovedDeathContact(slot,key,verifiedBody))
        return BindingStatus::ComponentChanged;
    slot.key.victim=key.victim;slot.verifiedBody=verifiedBody;
    return BindingStatus::Moved;
}
enum class Readiness { Contact, TimerElapsed, Binding, Claimed, Ambiguous, Serial, Timer };
struct ReadySample {Readiness result{};Key prior{};std::uint64_t serial{},waiting{};bool ambiguous{};std::uintptr_t body{};};
inline bool Ready(unsigned index,const Key& key,std::uint64_t shot,std::uint64_t now,Blow& hit,ReadySample* sample=nullptr){
    std::lock_guard guard(lock);
    const auto prior=index<slots.size()?slots[index]:Slot{};
    auto* s=Bound(index,key);
    const auto result=[&](Readiness why,bool ready){
        if(sample)*sample={why,prior.key,prior.serial,s?s->waiting:prior.waiting,prior.ambiguous,prior.verifiedBody};
        return ready;
    };
    if(!s)return result(Readiness::Binding,false);
    if(s->issued)return result(Readiness::Claimed,false);
    if(s->serial&&!s->ambiguous&&(!shot||shot==s->serial)){hit=s->hit;return result(Readiness::Contact,true);}
    if(!s->waiting)s->waiting=now;
    if(now>=s->waiting&&now-s->waiting>=250)return result(Readiness::TimerElapsed,true);
    return result(s->ambiguous?Readiness::Ambiguous:s->serial&&shot!=s->serial?Readiness::Serial:Readiness::Timer,false);
}
// A joined physical result resolves an ambiguous, unissued contact. A stock entry is final.
template<class Continuous>
ShotPrecondition BindFinisher(unsigned index,const Key& key,std::uintptr_t body,const Event& event,Continuous continuous){
    using P=ShotPrecondition;
    if(index>=slots.size()||!key.victim)return P::ClaimBinding;
    std::lock_guard guard(lock);
    auto& s=slots[index];
    if(s.key.scope!=key.scope||s.key.target!=key.target||s.key.victim.book!=key.victim.book)s={key};
    if(s.key.victim.generation!=key.victim.generation)return P::ObservedGeneration;
    if(s.issued)return P::ClaimIssued;
    if(s.key.victim!=key.victim&&!continuous(s.key.victim))return P::ClaimBinding;
    s.key=key;s.verifiedBody=body;s.hit=event.blow;s.serial=event.serial;s.ambiguous=false;s.waiting=0;
    return P::None;
}
// A health-only entry could not confirm zero. The ledger forbids repeating that debit.
// Return only its own reservation. Stock must freshly prove the surviving life and positive HP.
inline bool ReleaseUnconfirmedDebit(unsigned index,const Key& key,std::uint64_t serial){
    std::lock_guard guard(lock);
    if(index>=slots.size())return false;
    auto& slot=slots[index];
    if(slot.key!=key||!slot.issued||slot.pendingShot||!serial||slot.serial!=serial)return false;
    slot.issued=false;
    return true;
}
inline bool Claim(unsigned index,const Key& key){
    std::lock_guard guard(lock);auto* s=Bound(index,key);
    if(!s||s->issued)return false;
    s->issued=true;return true;
}
inline std::array<std::atomic<unsigned>,static_cast<unsigned>(BlowCause::Count)> causes{},weaponOnly{},nativeDeaths{};
inline std::array<std::atomic<unsigned>,static_cast<unsigned>(BlowDetail::Count)> details{};
inline std::atomic<unsigned> returned{},accepted{},faulted{},nativeZero{},heldWeapon{},stockWeapon{};
struct DispatchEvidence {
    Key key{};Blow blow{};std::uintptr_t event{},body{};std::uint64_t tick{};
    unsigned selectors{},suppressed{};bool zero{},returned{};
    bool physical{};unsigned injuryApplications{},changedRegions{};float hpBefore{-1},hpAfter{-1};bool writerZero{};
    unsigned debitCalls{},setCalls{};float maxDebit{};int lastSet{};
    bool guestHuman{};
    unsigned stockResult{},predictions{},negativePredictions{},passedDebits{},passedSets{};
    const char* firstBlock{};
    const char* protection{};
    void Block(const char* check){if(!firstBlock)firstBlock=check;}
    const char* Outcome()const{
        if(!returned)return "dispatcher fault";
        if(zero)return "zero HP";
        if(hpAfter<0)return "health read unavailable";
        if(firstBlock)return firstBlock;
        if(!stockResult)return "dispatcher returned false";
        if(!debitCalls&&!setCalls)return "no matching health write observed";
        return "positive HP after stock write";
    }
    void HealthRequest(std::uintptr_t component,float debit){
        if(physical&&component&&component==key.victim.component&&std::isfinite(debit)){
            ++debitCalls;if(debit>maxDebit)maxDebit=debit;
        }
    }
    void HealthSet(std::uintptr_t component,int value){
        if(physical&&component&&component==key.victim.component){++setCalls;lastSet=value;}
    }
};
inline enemy_wound_fiber::Slot<DispatchEvidence> dispatch;
inline DispatchEvidence* HumanWrite(std::uintptr_t component){
    auto* d=dispatch.Get();
    return d&&d->guestHuman&&component&&component==d->key.victim.component?d:nullptr;
}
inline std::array<DispatchEvidence,128> dispatched{};
inline std::uint64_t dispatchCount{};
inline void Selector(std::uintptr_t event,std::uintptr_t actor,bool suppressed){
    if(auto* d=dispatch.Get();d&&event==d->event&&actor==d->body){
        if(suppressed)++d->suppressed;else ++d->selectors;
    }
}
inline void Record(const DispatchEvidence& d){
    std::lock_guard guard(lock);dispatched[dispatchCount++%dispatched.size()]=d;
}
inline std::string DispatchJson(){
    decltype(dispatched) copy{};std::uint64_t count{};
    {std::lock_guard guard(lock);copy=dispatched;count=dispatchCount;}
    std::ostringstream out;out<<"{\"total\":"<<count<<",\"rows\":[";
    const auto first=count>copy.size()?count-copy.size():0;
    for(auto i=first;i<count;++i){
        const auto& d=copy[i%copy.size()];const auto& k=d.key;
        if(i!=first)out<<',';
        out<<"{\"tick\":"<<d.tick<<",\"hostBoot\":"<<k.scope.hostBoot<<",\"guestBoot\":"<<k.scope.guestBoot
           <<",\"run\":"<<k.scope.run<<",\"encounter\":"<<k.scope.encounter<<",\"spawner\":"<<k.target.spawner
           <<",\"occurrence\":"<<k.target.occurrence<<",\"hostId\":"<<k.target.hostId<<",\"guestId\":"<<k.target.guestId
           <<",\"generation\":"<<k.victim.generation<<",\"cause\":"<<unsigned(d.blow.cause)<<",\"detail\":"<<unsigned(d.blow.detail)
           <<",\"weapon\":"<<d.blow.weapon<<",\"joint\":"<<d.blow.joint<<",\"selectorCalls\":"<<d.selectors
           <<",\"physical\":"<<d.physical<<",\"stockInjuryCalls\":"<<d.injuryApplications<<",\"changedRegions\":"<<d.changedRegions
           <<",\"debitCalls\":"<<d.debitCalls<<",\"maxDebit\":"<<d.maxDebit
           <<",\"setCalls\":"<<d.setCalls<<",\"lastSet\":"<<d.lastSet
           <<",\"hpBefore\":"<<d.hpBefore<<",\"hpAfter\":"<<d.hpAfter<<",\"suppressedSelectors\":"<<d.suppressed<<",\"returned\":"<<d.returned<<",\"zeroHp\":"<<d.zero;
        if(d.guestHuman)
            out<<",\"guestHumanHit\":{\"result\":"<<d.stockResult<<",\"predictions\":"<<d.predictions
               <<",\"negativePredictions\":"<<d.negativePredictions
               <<",\"passedDebits\":"<<d.passedDebits<<",\"passedSets\":"<<d.passedSets
               <<",\"firstBlockedCheck\":\""<<(d.firstBlock?d.firstBlock:"none observed")
               <<"\",\"stockProtection\":\""<<(d.protection?d.protection:"not sampled")
               <<"\",\"outcome\":\""<<d.Outcome()<<"\"}";
        out<<'}';
    }
    out<<"]}";return out.str();
}
// Block the independent death path while revalidating the shot outside the lock.
// The roster reservation is the last fallible operation before Fire.
template<class Validate,class Reserve>
ShotPrecondition ClaimShot(unsigned index,const Key& key,std::uint64_t serial,Validate validate,Reserve reserve){
    using P=ShotPrecondition;
    {
        std::lock_guard guard(lock);auto* slot=Bound(index,key);
        if(!slot)return P::ClaimBinding;
        if(slot->issued)return P::ClaimIssued;
        if(slot->ambiguous)return P::ClaimAmbiguous;
        if(!serial||(slot->serial&&slot->serial!=serial))return P::ClaimSerial;
        slot->issued=true;slot->pendingShot=serial;
    }
    auto why=validate();
    std::lock_guard guard(lock);auto& slot=slots[index];
    if(slot.key!=key||slot.pendingShot!=serial)return P::ClaimBinding;
    if(why==P::None&&!reserve())why=P::RosterReservation;
    slot.pendingShot=0;
    if(why!=P::None){
        slot.issued=false;
        return why;
    }
    slot.serial=serial;return P::None;
}
inline std::array<std::atomic<unsigned>,static_cast<unsigned>(hits::ShotRoute::Count)> shotFallback{};
inline std::atomic<unsigned> terminalGuns{},terminalHeadshots{};
inline std::atomic<unsigned> weaponOnlyHeadshotFlag{};
struct HealthZero {
    std::uintptr_t component{},caller{},actor{};
    Scope scope{};Target target{};
    std::uint64_t tick{},weapon{},hit{};unsigned generation{};
    float before{};const char* method{};const char* module{};const char* owner{};
};
inline std::array<HealthZero,128> healthZeros{};
inline std::uint64_t zeroCount{};
inline void RecordZero(const HealthZero& z){
    std::lock_guard guard(lock);healthZeros[zeroCount++%healthZeros.size()]=z;
}
inline std::string ZeroJson(){
    std::ostringstream out;
    struct Snapshot {
        decltype(zeroCount) total;
        decltype(healthZeros) rows;
    };
    auto snapshot=std::make_unique<Snapshot>();
    {
        std::lock_guard guard(lock);
        snapshot->total=zeroCount;
        snapshot->rows=healthZeros;
    }
    out<<"{\"total\":"<<snapshot->total<<",\"rows\":[";
    const auto begin=snapshot->total>snapshot->rows.size()?snapshot->total-snapshot->rows.size():0;
    for(auto i=begin;i<snapshot->total;++i){const auto& z=snapshot->rows[i%snapshot->rows.size()];if(i!=begin)out<<',';
        out<<"{\"tick\":"<<z.tick<<",\"component\":"<<z.component<<",\"body\":"<<z.actor<<",\"generation\":"<<z.generation
           <<",\"hostBoot\":"<<z.scope.hostBoot<<",\"guestBoot\":"<<z.scope.guestBoot<<",\"run\":"<<z.scope.run
           <<",\"encounter\":"<<z.scope.encounter<<",\"hostId\":"<<z.target.hostId<<",\"guestId\":"<<z.target.guestId
           <<",\"spawner\":"<<z.target.spawner<<",\"occurrence\":"<<z.target.occurrence<<",\"settlementSerial\":"<<z.hit
           <<",\"beforeHp\":"<<z.before<<",\"afterHp\":0,\"weapon\":"<<z.weapon<<",\"method\":\""<<z.method
           <<"\",\"owner\":\""<<z.owner<<"\",\"module\":\""<<z.module<<"\",\"callerOffset\":"<<z.caller<<'}';
    }
    out<<"]}";return out.str();
}
inline std::string Status(){
    constexpr std::array causeNames{"unknown","gun","headshot","melee","finisher","explosive"};
    constexpr std::array detailNames{"complete","missing body part","missing position","missing direction","missing killing weapon","missing terminal contact","ambiguous body part"};
    const auto counts=[](const auto& names,const auto& totals){
        std::string out="{";
        for(unsigned i=0;i<names.size();++i){if(i)out+=",";out+="\""+std::string(names[i])+"\":"+std::to_string(totals[i].load());}
        return out+"}";
    };
    std::string fallback="{";
    for(unsigned i=2;i<shotFallback.size();++i){
        if(i>2)fallback+=",";
        fallback+="\""+std::string(hits::ShotReasons[i])+"\":"+std::to_string(shotFallback[i].load());
    }
    fallback+="}";
    std::string preconditions="{";
    for(unsigned i=1;i<ShotPreconditionNames.size();++i){
        if(i>1)preconditions+=",";
        preconditions+="\""+std::string(ShotPreconditionNames[i])+"\":"+std::to_string(lethalPreconditionFallback[i].load());
    }
    preconditions+="}";
    return "{\"nativeZeroWriters\":"+ZeroJson()+",\"terminalFinishers\":"+terminal_finisher::journal.Json(ShotPreconditionNames)+",\"terminalGuestShots\":{\"gun\":"+std::to_string(terminalGuns.load())+",\"headshot\":"+
        std::to_string(terminalHeadshots.load())+",\"fallbacks\":"+fallback+",\"lethalPreconditionFallback\":"+preconditions+"},\"dispatches\":"+DispatchJson()+",\"weaponOnlyHeadshotFlag\":"+std::to_string(weaponOnlyHeadshotFlag.load())+",\"issuedByCause\":"+counts(causeNames,causes)+",\"weaponOnlyByCause\":"+counts(causeNames,weaponOnly)+
        ",\"zeroHpByCause\":"+counts(causeNames,nativeDeaths)+",\"detail\":"+counts(detailNames,details)+
        ",\"returned\":"+std::to_string(returned.load())+",\"acceptedByStock\":"+std::to_string(accepted.load())+",\"faulted\":"+std::to_string(faulted.load())+
        ",\"zeroHpReadbacks\":"+std::to_string(nativeZero.load())+",\"heldWeaponFallback\":"+
        std::to_string(heldWeapon.load())+",\"berettaFallback\":"+std::to_string(stockWeapon.load())+"}";
}
}
