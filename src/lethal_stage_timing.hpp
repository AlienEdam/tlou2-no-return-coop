#pragma once
#include "hit_types.hpp"
#include "host_frame_cost.hpp"
#include <set>
#include "infected_melee_frame.hpp"
#include <algorithm>
#include <deque>
#include <mutex>
#include <string>

namespace standalone::lethal_timing {
using Id=std::uint64_t;
enum class Event {Debit,Stage,HealthWrite,DeathCredit,Retired,ConfirmedStart,ReachWait};
inline const char* Name(Event e){
    switch(e){
    case Event::ConfirmedStart:return "confirmed-signed-visual-start";
    case Event::ReachWait:return "signed-contact-reach-wait";
    case Event::Debit:return "lethal-debit-arrival";
    case Event::Stage:return "signed-stage-arrival";
    case Event::HealthWrite:return "host-health-write";
    case Event::DeathCredit:return "host-death-credit";
    case Event::Retired:return "native-binding-retired";
    }
    return "unknown";
}
struct Row {
    Event event{};hits::Scope route{};hits::Target target{};
    Id tick{},serial{},move{},episode{},phase{},generation{};
    infected_melee_frame::ReachSample reach{};
};
inline bool Lethal(const hits::Event& e){
    return (e.cause==hits::Cause::MeasuredMelee||e.cause==hits::Cause::SwitchbladeFinishHealth)&&
           e.health.Valid()&&e.health.after==0.f;
}
class History {
    mutable std::mutex mutex_;
    std::deque<Row> rows_,reachRows_;
    using Key=std::array<Id,11>;
    std::set<Key> seen_;
    static Key Identity(const Row& r){
        return {r.route.hostBoot,r.route.guestBoot,r.route.run,r.route.encounter,r.target.spawner,
            r.target.occurrence,r.target.hostId,r.target.guestId,static_cast<Id>(r.event),r.serial,r.generation};
    }
public:
    void Add(const Row& row){
        host_frame::Timer cost(host_frame::Part::Journal191);
        if(!row.tick||!row.route||!row.target)return;
        std::lock_guard lock(mutex_);
        if(row.event==Event::ReachWait){
            if(reachRows_.size()>=512)reachRows_.pop_front();
            reachRows_.push_back(row);
            return;
        }
        if(!seen_.insert(Identity(row)).second)return;
        if(rows_.size()>=512){seen_.erase(Identity(rows_.front()));rows_.pop_front();}
        rows_.push_back(row);
    }
    void DebitEvent(Event kind,const hits::Event& hit,Id tick,Id generation=0){
        if(Lethal(hit))Add({kind,hit.scope,hit.target,tick,hit.serial,hit.move,0,0,generation});
    }
    std::string Json()const{
        std::deque<Row> events,reach;
        {std::lock_guard lock(mutex_);events=rows_;reach=reachRows_;}
        std::string out="[";
        for(const auto* rows:{&events,&reach})for(const auto& r:*rows){
            if(out.size()>1)out+=",";
            out+="{\"event\":\""+std::string(Name(r.event))+"\",\"tick\":"+std::to_string(r.tick)+
                 ",\"hostBoot\":"+std::to_string(r.route.hostBoot)+",\"guestBoot\":"+std::to_string(r.route.guestBoot)+
                 ",\"run\":"+std::to_string(r.route.run)+",\"encounter\":"+std::to_string(r.route.encounter)+
                 ",\"spawner\":"+std::to_string(r.target.spawner)+",\"occurrence\":"+std::to_string(r.target.occurrence)+
                 ",\"hostId\":"+std::to_string(r.target.hostId)+",\"guestId\":"+std::to_string(r.target.guestId)+
                 ",\"serial\":"+std::to_string(r.serial)+",\"episode\":"+std::to_string(r.episode)+
                 ",\"phase\":"+std::to_string(r.phase)+",\"move\":"+std::to_string(r.move)+
                 ",\"nativeGeneration\":"+std::to_string(r.generation);
            if(r.event==Event::ReachWait){
                const auto number=[](float x){return x>=0?std::to_string(x):std::string("null");};
                const auto& s=r.reach;
                out+=",\"bodyHorizontalM\":"+number(s.horizontal)+",\"bodyRiseM\":"+number(s.rise)+
                     ",\"primaryToInfectedM\":"+number(s.primaryToInfected)+",\"secondaryToInfectedM\":"+number(s.secondaryToInfected)+
                     ",\"ownerFramesCarried\":"+(s.carried?"true":"false")+",\"ownerFramesEligible\":"+(s.eligible?"true":"false")+
                     ",\"ownerFramesApplied\":false";
            }
            out+="}";
        }
        return out+"]";
    }
};
inline History history;
}
