#pragma once
#include "r20_off_guard_core.hpp"
#include <array>
#include <atomic>
#include <cstdint>

namespace standalone::r21_enemy_evaluation {
using Id=std::uint64_t;
using Identity=r20_off_guard::Identity;
inline constexpr Id PlayerId=0x4580fab03b7eb9c0ULL,PartnerId=0x212e1df85a0298ffULL;
inline constexpr Id Lifetime=420;
inline constexpr unsigned Capacity=r20_off_guard::Slots;

struct Encounter {
    Id version{},host{},guest{};
    std::uint32_t run{},room{};
    explicit operator bool()const{return version&&host&&guest&&host!=guest&&run&&room;}
    bool operator==(const Encounter&)const=default;
};
struct Mapping {
    Id spawner{},hostId{},guestId{};
    std::uint32_t book{};
    std::uint16_t ordinal{};
    bool operator==(const Mapping&)const=default;
};
struct Subject {
    Identity enemy{},host{},partner{};
    Id epoch{},revision{};
    std::uintptr_t hostSeat{},partnerSeat{};
    explicit operator bool()const{return enemy&&host&&partner&&epoch&&revision;}
    bool operator==(const Subject&)const=default;
};

inline unsigned TargetSeat(const Subject& subject,std::uintptr_t resolved,unsigned generation){
    if(!subject||!resolved||!generation)return 0;
    if(resolved==subject.host.body&&generation==subject.host.generation)return 1;
    if(resolved==subject.partner.body&&generation==subject.partner.generation)return 2;
    return 0;
}

inline std::uintptr_t SelectPlayer(Id name,std::uintptr_t original,const Subject& entered,const Subject& current,
                                   unsigned nativeSeat){
    if(name!=PlayerId||!entered||!entered.hostSeat||!entered.partnerSeat||entered.hostSeat==entered.partnerSeat||
       entered!=current||nativeSeat!=2||original!=entered.host.body)return original;
    return entered.partner.body;
}

// One script-frame writer maintains the same indexed, lock-free identity table used by the guest
// selector. A distinct epoch also invalidates a held evaluation across a book or participant reset.
class Roster {
    struct Entry {Mapping mapping{};Id revision{};};
    r20_off_guard::Candidates rows_;
    std::array<Entry,Capacity> keys_{};
    Encounter encounter_{};
    Id nextEpoch_{},nextRevision_{};
    std::atomic<Id> version_{};
    std::atomic<std::uint32_t> run_{};
public:
    void Begin(Encounter next){
        if(!next)next={};
        if(next==encounter_)return;
        version_.store(0,std::memory_order_release);
        rows_.Begin(0);keys_={};encounter_=next;
        run_.store(next.run,std::memory_order_release);
        if(next){rows_.Begin(++nextEpoch_);version_.store(next.version,std::memory_order_release);}
    }
    Id Version()const{return version_.load(std::memory_order_acquire);}
    unsigned Run()const{return run_.load(std::memory_order_acquire);}
    void Forget(unsigned index){
        if(index>=Capacity)return;
        rows_.Forget(index);keys_[index]={};
    }
    bool Publish(unsigned index,const Encounter& encounter,const Mapping& map,const Identity& enemy,
                 const Identity& host,const Identity& partner,Id now,Id expires){
        if(index>=Capacity)return false;
        if(!encounter||encounter!=encounter_||!now||expires<=now||!map.book||!map.spawner||!map.guestId||
           !enemy||!host||!partner||enemy.body==host.body||enemy.body==partner.body||host.body==partner.body||
           map.hostId!=enemy.id||enemy.id==host.id||enemy.id==partner.id||host.id!=PlayerId||partner.id!=PartnerId){
            Forget(index);return false;
        }
        auto& entry=keys_[index];
        if(entry.mapping!=map){entry.mapping=map;entry.revision=++nextRevision_;}
        r20_off_guard::Candidate row{};
        row.npc=enemy;row.player=host;row.partner=partner;row.scope=rows_.Scope();
        row.sampled=now;row.expires=expires;row.proofRevision=entry.revision;
        rows_.Publish(index,row);
        return true;
    }
    Subject Read(std::uintptr_t enemy,std::uintptr_t host,Id version,Id now)const{
        if(!version||version!=Version())return {};
        Subject subject{};
        rows_.Evaluate(enemy,host,rows_.Scope(),now,false,
            [now](unsigned,const r20_off_guard::Candidate& row){
                return row.sampled&&now>=row.sampled&&now-row.sampled<=Lifetime&&now<row.expires;
            },
            [&](unsigned,const r20_off_guard::Candidate& row,r20_off_guard::Outcome,Id){
                subject={row.npc,row.player,row.partner,row.scope,row.proofRevision};
            });
        if(Version()!=version)return {};
        return subject;
    }
};
}
