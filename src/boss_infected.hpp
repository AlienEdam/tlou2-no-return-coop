#pragma once
#include "infected_archetype.hpp"
#include "wave_identity.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace standalone::boss_infected {
using Id=std::uint64_t;
using encounter_start::Sid;
inline constexpr Id Theater=Sid("t2r-theater-fight");
inline constexpr Id Resort=Sid("t2r-resort-farm-fight");
inline constexpr Id Special=Sid("npc-infected-super-stalker-3"),Captain=Sid("npc-super-slaver-1");
inline constexpr Id SpecialType=0x29306a49de3afe22ULL;
constexpr unsigned Family(Id sub){return sub==Theater?1u:sub==Resort?2u:0u;}
// Publish the signed board start and its sub-map in a single read.
constexpr Id Start(Id sub,std::uint32_t run){return run&&Family(sub)?(Id{run}<<2)|Family(sub):0;}
constexpr Id Sub(Id start,std::uint32_t run){
    return start&&start==Start(Theater,run)?Theater:start&&start==Start(Resort,run)?Resort:0;
}
constexpr bool SupportedRoom(Id node,Id sub){
    return node==Sid("t2r-bosses")&&Family(sub)!=0;
}
constexpr Id ScriptId(Id spawner,std::uint16_t occurrence);
// A named Super Stalker is distinct from an ordinary Stalker.
constexpr bool SuperStalker(Id id){
    for(std::uint16_t i=0;i<128;++i)if(ScriptId(Sid("npc-infected-super-stalker"),i)==id)return true;
    return false;
}
constexpr bool SupportedBody(Id id,Id archetype){
    if(!id||!archetype)return false;
    const auto kind=infected_archetype::FromActor(archetype);
    if(id==Special)return archetype==SpecialType;
    if(SuperStalker(id))return kind==infected_archetype::Kind::Unknown||kind==infected_archetype::Kind::Stalker;
    return infected_archetype::OrdinaryRoot(kind);
}
// A named map actor has no c-spawn-npc ordinal. Give its regular roster row
// a domain separate from the retail spawners. Handles, generation, position,
// discovery order and local time are deliberately absent from this key.
constexpr Id NamedKey(Id sub,Id id,Id archetype,unsigned npcClass=0,unsigned skeleton=0){
    if(sub==Resort){
        if(!id||!archetype||!skeleton||(npcClass!=0x2badd30&&npcClass!=0x2b9c020)||
           infected_archetype::FromActor(archetype)!=infected_archetype::Kind::Unknown||
           archetype==SpecialType||SuperStalker(id))return 0;
        Id hash=Sid("nr-boss-named-human");
        for(const auto word:{sub,id,archetype,Id{npcClass},Id{skeleton}})for(unsigned i=0;i<8;++i)
            hash=(hash^static_cast<std::uint8_t>(word>>(i*8)))*1099511628211ULL;
        return hash;
    }
    if(sub!=Theater||!SupportedBody(id,archetype))return 0;
    Id hash=Sid("nr-boss-named-infected");
    for(const auto word:{sub,id,archetype})for(unsigned i=0;i<8;++i)
        hash=(hash^static_cast<std::uint8_t>(word>>(i*8)))*1099511628211ULL;
    return hash;
}
// A retail non-wave occurrence in this fight is named "<spawner>-<decimal ordinal>".
constexpr Id ScriptId(Id spawner,std::uint16_t occurrence){
    Id hash=(spawner^'-')*1099511628211ULL;
    unsigned power=1;
    while(power<=occurrence/10u)power*=10;
    for(;power;power/=10)hash=(hash^('0'+occurrence/power%10))*1099511628211ULL;
    return hash;
}

struct Room {
    Id scope{},host{},guest{},sub{};
    std::uint32_t run{},encounter{};
    bool hosting{};
    bool operator==(const Room&) const=default;
};
struct Candidate {
    Id id{},handle{};
    std::uint32_t generation{};
    bool operator==(const Candidate&) const=default;
};
struct Row {
    Candidate body{};
    wave_spawns::Signature signature{};
    unsigned skeleton{};
    Id first{},last{},checked{},registered{},paired{},recovered{},dead{},spawner{},peer{},hostLive{},hostDeath{};
    std::uint16_t occurrence{};
    bool constructor{},draw{},named{},peerAlive{},peerDead{};
    const char* gate{"pending"};
};
struct Snapshot {
    Room room{};
    std::array<Row,48> rows{};
    unsigned count{},full{};
};
// Animation jobs run on workers. Only copy identities there, never query the VM,
// take a blocking lock, or keep an actor pointer. Re-resolve on the script pass.
class Census {
    mutable std::mutex mutex_;
    Snapshot snapshot_{};
    std::atomic<Id> enabled_{},sub_{};
    std::atomic<unsigned> busy_{};
    unsigned next_{};
public:
    Id Enabled()const{return enabled_.load(std::memory_order_acquire);}
    bool Accepts(Id scope,unsigned family)const{
        return scope&&scope==Enabled()&&family&&family==Family(sub_.load());
    }
    bool Unique(Room room,Candidate body)const{
        std::lock_guard guard(mutex_);
        if(snapshot_.room!=room||Enabled()!=room.scope)return false;
        for(unsigned i=0;i<snapshot_.count;++i){
            const auto& other=snapshot_.rows[i].body;
            if(other.id==body.id&&other!=body)return false;
        }
        return true;
    }
    void Activate(Room r){
        if(!r.scope){enabled_=0;return;} // retain the last evidence after leaving
        if(Enabled()==r.scope&&sub_==r.sub)return;
        std::lock_guard guard(mutex_);
        if(snapshot_.room!=r){snapshot_={};snapshot_.room=r;next_=0;busy_=0;}
        sub_=r.sub;enabled_=r.scope;
    }
    void Offer(Id scope,Candidate body,bool constructor,Id now){
        if(!body.id||!body.handle||!body.generation||!scope||!now||scope!=Enabled())return;
        std::unique_lock guard(mutex_,std::try_to_lock);
        if(!guard){++busy_;return;}
        if(scope!=snapshot_.room.scope||scope!=Enabled())return;
        unsigned i=0;
        while(i<snapshot_.count&&snapshot_.rows[i].body!=body)++i;
        if(i==snapshot_.rows.size()){++snapshot_.full;return;}
        auto& row=snapshot_.rows[i];
        if(i==snapshot_.count){++snapshot_.count;row.body=body;row.first=now;}
        row.last=now;
        if(constructor)row.constructor=true;else row.draw=true;
    }
    bool Take(Room room,Id now,Row& row){
        std::lock_guard guard(mutex_);
        if(snapshot_.room!=room||Enabled()!=room.scope)return false;
        for(unsigned i=0;i<snapshot_.count;++i){
            if(next_>=snapshot_.count)next_=0;
            auto& r=snapshot_.rows[next_++];
            if(r.dead||(r.checked&&(now<r.checked||now-r.checked<(r.registered?200u:100u))))continue;
            r.checked=now;row=r;return true;
        }
        return false;
    }
    void Store(Room room,const Row& row){
        std::lock_guard guard(mutex_);
        if(snapshot_.room!=room)return;
        for(unsigned i=0;i<snapshot_.count;++i){
            auto& r=snapshot_.rows[i];
            if(r.body!=row.body||r.checked!=row.checked)continue;
            const auto saved=r;r=row;r.last=saved.last;r.constructor=saved.constructor;r.draw=saved.draw;
            break;
        }
    }
    unsigned TheaterFree(Id scope,bool& opening)const{
        std::lock_guard guard(mutex_);
        opening=false;
        if(!scope||Enabled()!=scope||snapshot_.room.scope!=scope||snapshot_.room.sub!=Theater)return 0;
        constexpr Id ids[]{Special,Sid("npc-infected-clicker-2"),Sid("npc-infected-shambler-2"),Sid("npc-infected-stalker-2")};
        unsigned mask{};
        for(unsigned i=0;i<snapshot_.count;++i){
            const auto& r=snapshot_.rows[i];
            if(!r.named||!r.registered||!r.paired||r.peer!=r.body.id)continue;
            for(unsigned j=0;j<4;++j)if(r.body.id==ids[j])mask|=1u<<j;
        }
        opening=mask==15;
        return static_cast<unsigned>(snapshot_.rows.size()-snapshot_.count)/2;
    }
    Snapshot Copy()const{std::lock_guard guard(mutex_);return snapshot_;}
    std::string Status()const{
        const auto data=Copy();const auto& room=data.room;
        using std::to_string;
        std::string out="{\"scope\":"+to_string(room.scope)+",\"hostBoot\":"+to_string(room.host)+
            ",\"guestBoot\":"+to_string(room.guest)+",\"sub\":"+to_string(room.sub)+",\"run\":"+to_string(room.run)+
            ",\"encounter\":"+to_string(room.encounter)+",\"hosting\":"+to_string(room.hosting)+
            ",\"busy\":"+to_string(busy_.load())+",\"full\":"+to_string(data.full)+",\"rows\":[";
        for(unsigned i=0;i<data.count;++i){
            const auto& r=data.rows[i];
            if(i)out+=',';
            out+="{\"id\":"+to_string(r.body.id)+",\"generation\":"+to_string(r.body.generation)+
                ",\"npcClass\":"+to_string(r.signature.npcClass)+",\"source\":"+to_string(r.signature.sourceId)+",\"skeleton\":"+to_string(r.skeleton)+
                ",\"archetype\":"+to_string(r.signature.archetype)+",\"superStalker\":"+to_string(SuperStalker(r.body.id))+
                ",\"hostLiveReceived\":"+to_string(r.hostLive)+",\"hostDeathReceived\":"+to_string(r.hostDeath)+
                ",\"constructor\":"+to_string(r.constructor)+
                ",\"draw\":"+to_string(r.draw)+",\"named\":"+to_string(r.named)+
                ",\"spawner\":"+to_string(r.spawner)+",\"occurrence\":"+to_string(r.occurrence)+
                ",\"firstTick\":"+to_string(r.first)+",\"lastTick\":"+to_string(r.last)+
                ",\"registeredTick\":"+to_string(r.registered)+",\"peer\":"+to_string(r.peer)+
                ",\"peerAlive\":"+to_string(r.peerAlive)+",\"peerDead\":"+to_string(r.peerDead)+
                ",\"pairedTick\":"+to_string(r.paired)+",\"recoveredTick\":"+to_string(r.recovered)+
                ",\"deadTick\":"+to_string(r.dead)+",\"gate\":\""+r.gate+"\"}";
        }
        return out+"]}";
    }
};
inline Census census;
}
