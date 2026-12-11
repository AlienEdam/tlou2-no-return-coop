#pragma once
#include "guest_hit_owners.hpp"
#include "runner_swing_names.hpp"
#include "runner_contact_evidence.hpp"
#include "lib/enemy/types.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <sstream>

namespace standalone::player_feedback {
using Id=std::uint64_t;
enum class Owner {Unknown,Physical,Partner};
enum class Kind {Hit,Shake,Post,Indicator};
inline Owner ForBody(std::uintptr_t body,std::uintptr_t physical,std::uintptr_t partner){
    if(!body||!physical||!partner||physical==partner)return Owner::Unknown;
    return body==physical?Owner::Physical:body==partner?Owner::Partner:Owner::Unknown;
}
inline Owner ForAction(bool containsPhysical,bool containsPartner){
    if(containsPhysical)return Owner::Physical;
    return containsPartner?Owner::Partner:Owner::Unknown;
}
// Explicit HUD targets take precedence. Nested physical work can select its own screen.
template<class Context>
Owner EffectOwner(Owner explicitSubject,Owner hit,Owner action,Context context){
    for(const auto owner:{explicitSubject,hit,action})if(owner!=Owner::Unknown)return owner;
    return context();
}
struct HealthKey {
    Id scope{};
    guest_combat::Actor partner{};
    std::uintptr_t body{},component{};
    bool operator==(const HealthKey&)const=default;
};
class PriorHealth {
    std::mutex mutex_;
    HealthKey key_{};
    int high_{};
public:
    int Before(const HealthKey& key,int now){
        if(!key.scope||!key.body||!key.component||!key.partner.id)return 0;
        std::lock_guard lock(mutex_);
        if(key.scope<key_.scope)return 0;
        if(key!=key_){key_=key;high_=0;}
        if(now>high_&&now<=10000)high_=now;
        return now>0&&now<high_?high_:0;
    }
};
struct Amount {
    float original{},prior{},presented{};
    bool known{},wrote{};
};
// A nested pass can share its caller's event. The physical player still sees the
// original amount. Each return restores the amount its own caller supplied.
template<class Read,class Write>
Amount EnterAmount(Owner who,const Amount* outer,Read read,Write write){
    Amount a{};
    if(!read(a.prior)||!std::isfinite(a.prior))return a;
    a.known=true;
    a.original=outer&&outer->known&&a.prior==outer->presented?outer->original:a.prior;
    a.presented=who==Owner::Partner&&a.original>1.f?1.f:a.original;
    if(a.presented!=a.prior){
        a.wrote=write(a.presented);
        if(!a.wrote)a.presented=a.prior;
    }
    return a;
}
template<class Write> void ExitAmount(const Amount& a,Write write){
    if(a.wrote)write(a.prior);
}
// Keep the temporary amount scoped even if the stock response unwinds.
template<class Read,class Write,class Stock>
std::uintptr_t PresentHit(Amount& amount,Owner who,const Amount* outer,Read read,Write write,Stock invoke){
    amount=EnterAmount(who,outer,read,write);
    __try{return invoke();}
    __finally{
        const auto error=GetLastError();
        ExitAmount(amount,write);
        SetLastError(error);
    }
}
inline bool PatientHitResponse(bool down,Id spawner,Id hostActor,Id guestActor,float amount){
    return down&&spawner&&hostActor&&guestActor&&std::isfinite(amount)&&amount>0.f;
}
struct Record {
    nr_enemy::Link link{};Id serial{},hit{},cue{},attackerHost{},attackerGuest{},spawner{};
    unsigned occurrence{};Kind kind{};Owner owner{};
    float original{},presented{};int hpBefore{-1},hpAfter{-1},restored{};
    bool skipped{},amountKnown{},authored{};
    Id began{},finished{};
    victim_roots::PhysicalContactEvidence ownerContact{};
};
inline const char* Name(Kind kind){
    switch(kind){case Kind::Hit:return "hit";case Kind::Shake:return "shake";case Kind::Post:return "post";default:return "indicator";}
}
inline const char* Name(Owner o){return o==Owner::Physical?"physical":o==Owner::Partner?"partner":"unresolved";}
class Journal {
    std::mutex mutex_;
    std::array<Record,48> hits_{},effects_{};
    std::array<Record,48> runnerHits_{};
    std::array<Id,4> played_{},skipped_{};
    Id last_{},hits{},effects{},runnerHits{},authoredPhysical_{},authoredPartner_{};
public:
    void Add(Record r){
        std::lock_guard lock(mutex_);
        (r.skipped?skipped_:played_)[static_cast<unsigned>(r.kind)]++;
        if(r.authored)(r.skipped?authoredPartner_:authoredPhysical_)++;
        // Frequent ambient work has no proven subject. Totals still count it.
        if(r.kind!=Kind::Hit&&r.owner==Owner::Unknown)return;
        r.serial=++last_;
        if(r.kind==Kind::Hit){
            hits_[hits++%hits_.size()]=r;
            if(infected_archetype::Runner(r.spawner)&&r.attackerHost&&r.attackerGuest&&r.began&&r.finished>=r.began&&
               ((r.amountKnown&&r.original>=1.f)||(r.hpAfter>=0&&r.hpBefore>r.hpAfter)))
                runnerHits_[runnerHits++%runnerHits_.size()]=r;
        }
        else effects_[effects++%effects_.size()]=r;
    }
    std::string Json(){
        std::array<Record,96> combined{};unsigned n{};
        std::array<Record,48> runnerRows{};
        std::array<Id,4> played{},skipped{};Id hitCount{},effectCount{},runnerCount{},physical{},partner{};
        {
            std::lock_guard lock(mutex_);
            played=played_;skipped=skipped_;hitCount=hits;effectCount=effects;
            runnerRows=runnerHits_;runnerCount=runnerHits;physical=authoredPhysical_;partner=authoredPartner_;
            for(const auto& rows:{&hits_,&effects_})for(const auto& r:*rows)if(r.serial)combined[n++]=r;
        }
        std::ostringstream out;out<<"{\"hitsTotal\":"<<hitCount<<",\"effectsTotal\":"<<effectCount<<",\"counts\":[";
        for(unsigned i=0;i<4;++i){if(i)out<<',';out<<"{\"kind\":\""<<Name(static_cast<Kind>(i))<<"\",\"played\":"<<played[i]<<",\"skipped\":"<<skipped[i]<<'}';}
        out<<"],\"authoredPhysicalPosts\":"<<physical<<",\"authoredPartnerPostsSuppressed\":"<<partner<<",\"history\":[";
        const auto write=[&](const Record& r){
            out<<"{\"serial\":"<<r.serial<<",\"hit\":"<<r.hit<<",\"hostBoot\":"<<r.link.hostBoot<<",\"guestBoot\":"<<r.link.joinBoot
               <<",\"run\":"<<r.link.run<<",\"encounter\":"<<r.link.encounter<<",\"host\":"<<(r.link.host?"true":"false")
               <<",\"kind\":\""<<Name(r.kind)<<"\",\"subject\":\""<<Name(r.owner)<<"\",\"skipped\":"<<(r.skipped?"true":"false")
               <<",\"cue\":\""<<r.cue<<"\",\"hostId\":"<<r.attackerHost<<",\"guestId\":"<<r.attackerGuest
               <<",\"spawner\":"<<r.spawner<<",\"occurrence\":"<<r.occurrence;
            if(r.authored)out<<",\"authoredSubject\":true";
            if(r.amountKnown)out<<",\"original\":"<<r.original<<",\"presented\":"<<r.presented;
            if(r.hpBefore>=0)out<<",\"hpBefore\":"<<r.hpBefore;
            if(r.hpAfter>=0)out<<",\"hpAfter\":"<<r.hpAfter;
            if(r.restored)out<<",\"restoredTo\":"<<r.restored;
            if(r.began&&r.finished>=r.began)out<<",\"beginTick\":"<<r.began<<",\"endTick\":"<<r.finished;
            r.ownerContact.Write(out);
            out<<'}';
        };
        std::sort(combined.begin(),combined.begin()+n,[](const Record& a,const Record& b){return a.serial<b.serial;});
        for(unsigned i=0;i<n;++i){if(i)out<<',';write(combined[i]);}
        out<<"],\"runnerHitsTotal\":"<<runnerCount<<",\"runnerHitHistory\":[";
        const auto retained=(std::min)(runnerCount,static_cast<Id>(runnerRows.size()));
        for(Id i=0;i<retained;++i){
            if(i)out<<',';
            write(runnerRows[(runnerCount-retained+i)%runnerRows.size()]);
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
}
