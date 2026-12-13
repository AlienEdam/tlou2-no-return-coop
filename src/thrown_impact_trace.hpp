#pragma once
#include "hit_types.hpp"
#include "lib/join-run/native_memory.hpp"
#include <array>
#include <atomic>
#include <mutex>
#include <string>

namespace standalone::thrown_impact_trace {
using Id=std::uint64_t;
struct Event {
    const char* outcome{};
    Id tick{},item{},owner{},victim{},projectile{},slot{},generation{},clip{},serial{};
    hits::Scope scope{};
    unsigned candidates{},index{UINT32_MAX},attackType{},amountBits{};
    bool host{},physical{},selector{},committed{},suppressed{};
};
inline void Projectile(Event& row,std::uintptr_t body){
    if(!body)return;
    native_join::native::Read(body+0xc0,row.projectile);
    native_join::native::Read(body+0x80,row.slot);
    std::uint32_t generation{};
    native_join::native::Read(body+0x94,generation);
    row.generation=generation;
}
struct Snapshot {
    std::array<Event,128> rows{};
    Id count{};
};
// Stock hand throws report the physical player as the damage source. Keep the
// scoped hand allocation separate from the diagnostic release history.
struct HandContact {
    hits::Scope scope{};
    native_join::native::Handle owner{},projectile{};
    Id item{},tick{},ownerId{};
    bool Matches(hits::Scope room,native_join::native::Handle source,Id who,Id weapon,Id now)const{
        return scope&&scope==room&&owner.slot&&owner.generation&&owner==source&&ownerId&&ownerId==who&&
            projectile.slot&&projectile.generation&&item&&item==weapon&&tick&&now>=tick&&now-tick<=30000;
    }
};
inline HandContact physicalHand{};
inline Snapshot history;
inline std::mutex mutex;
inline std::atomic<Id> lost{};
// Producers never wait for the status writer or another producer.
inline std::array<Event,8> recentReleases{};
inline unsigned nextRelease{};
inline std::atomic<Id> releaseUntil{};
inline void Note(Event row,bool release=false,HandContact hand={}){
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock){++lost;return;}
    row.tick=GetTickCount64();
    history.rows[history.count++%history.rows.size()]=row;
    if(hand.ownerId){hand.tick=row.tick;physicalHand=hand;}
    if(release&&row.slot&&row.generation){
        recentReleases[nextRelease++%recentReleases.size()]=row;
        releaseUntil.store(row.tick+30000,std::memory_order_relaxed);
    }
}
// Evidence only. An observed hand allocation never authenticates a network hit.
inline bool MatchRelease(native_join::native::Handle source,Id now,Event& hit){
    if(!source.slot||!source.generation)return false;
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock){++lost;return false;}
    for(unsigned i=0;i<recentReleases.size();++i){
        const auto& r=recentReleases[(nextRelease-1-i)%recentReleases.size()];
        if(r.slot!=source.slot||r.generation!=source.generation||now<r.tick||now-r.tick>30000)continue;
        hit.item=r.item;hit.owner=r.owner;hit.physical=r.physical;return true;
    }
    return false;
}
inline HandContact HandFor(hits::Scope scope,native_join::native::Handle source,Id owner,Id item,Id now){
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock){++lost;return {};}
    return physicalHand.Matches(scope,source,owner,item,now)?physicalHand:HandContact{};
}
inline bool ConsumeHand(const HandContact& observed,Id now){
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock){++lost;return false;}
    if(!physicalHand.Matches(observed.scope,observed.owner,observed.ownerId,observed.item,now)||
       observed.projectile!=physicalHand.projectile||observed.tick!=physicalHand.tick)return false;
    physicalHand={};
    return true;
}
inline std::string Json(){
    Snapshot copy;
    {std::lock_guard lock(mutex);copy=history;}
    const auto begin=copy.count>copy.rows.size()?copy.count-copy.rows.size():0;
    std::string out="{\"overwritten\":"+std::to_string(begin)+",\"contended\":"+std::to_string(lost.load())+",\"rows\":[";
    for(auto i=begin;i<copy.count;++i){
        const auto& r=copy.rows[i%copy.rows.size()];
        if(i!=begin)out+=",";
        out+="{\"outcome\":\""+std::string(r.outcome)+"\",\"tick\":"+std::to_string(r.tick)+
            ",\"hostBoot\":"+std::to_string(r.scope.hostBoot)+",\"guestBoot\":"+std::to_string(r.scope.guestBoot)+
            ",\"run\":"+std::to_string(r.scope.run)+",\"encounter\":"+std::to_string(r.scope.encounter)+
            ",\"host\":"+(r.scope?std::to_string(r.host):"null")+",\"physicalOwner\":"+std::to_string(r.physical)+
            ",\"item\":"+std::to_string(r.item)+",\"owner\":"+std::to_string(r.owner)+",\"victim\":"+std::to_string(r.victim)+
            ",\"projectile\":"+std::to_string(r.projectile)+",\"sourceSlot\":"+std::to_string(r.slot)+
            ",\"sourceGeneration\":"+std::to_string(r.generation)+",\"selector\":"+std::to_string(r.selector)+
            ",\"candidates\":"+std::to_string(r.candidates)+",\"index\":"+std::to_string(r.index)+
            ",\"clip\":"+std::to_string(r.clip)+",\"committed\":"+std::to_string(r.committed)+
            ",\"attackType\":"+std::to_string(r.attackType)+",\"amountBits\":"+std::to_string(r.amountBits)+
            ",\"suppressed\":"+std::to_string(r.suppressed)+",\"hitSerial\":"+std::to_string(r.serial)+"}";
    }
    return out+"]}";
}
}
