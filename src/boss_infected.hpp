#pragma once
#include "boss_rooms.hpp"
#include "wave_identity.hpp"
#include "dog_jobs.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace standalone::boss_infected {
using Id=std::uint64_t;
using encounter_start::Sid;
using boss_rooms::Theater;
using boss_rooms::Resort;
using boss_rooms::Assault;
using boss_rooms::Rattler;
using boss_rooms::Arcade;
using boss_rooms::Special;
using boss_rooms::Captain;
using boss_rooms::Names;
inline constexpr Id SpecialType=0x29306a49de3afe22ULL;
constexpr bool SupportedRoom(Id node,Id sub){
    const auto* room=boss_rooms::Find(sub);
    return room&&node==boss_rooms::Boss&&room->node==node;
}
// Dogs have no family of their own in the shared animation tables. The census
// takes this value from the class table. The script pass verifies the type.
inline constexpr unsigned DogClass=0x2b925b8,DogFamily=0x100;
inline constexpr Id DogType=Sid("nr-boss-dog");
constexpr bool HasDogs(Id sub){return sub==Resort;}
constexpr unsigned Family(Id sub){
    const auto* room=boss_rooms::Find(sub);
    return room?room->family:0;
}
constexpr unsigned NameIndex(Id id){
    const auto at=std::lower_bound(Names.begin(),Names.end(),id);
    return static_cast<unsigned>((at!=Names.end()&&*at==id?at:Names.end())-Names.begin());
}
constexpr bool Known(Id id){return NameIndex(id)<Names.size();}
constexpr bool OrdinaryRoom(Id node,Id sub){const auto* room=boss_rooms::Find(sub);return room&&node==Assault&&room->node==node;}
// Every encounter that is not a boss fight shares one set of rules for its chained
// infected. The run, encounter, attempt and scope keep the rooms apart.
constexpr bool ChainedRoom(Id node,Id sub){
    const auto* room=boss_rooms::Find(sub);
    return node&&sub&&node!=boss_rooms::Boss&&(!room||room->node==node);
}
struct Encounter {
    Id node{},sub{},attempt{};
    std::uint32_t start{};
    bool Matches(std::uint32_t run)const{return start&&start==run;}
    bool operator==(const Encounter&)const=default;
};
inline std::atomic<Encounter> current{};
constexpr Encounter Context(Id node,Id sub,std::uint32_t start,Id attempt,bool ready,bool samePlace){
    if(!ready||!start)return {};
    if(SupportedRoom(node,sub))return {node,sub,attempt,start};
    return ChainedRoom(node,sub)&&attempt&&samePlace?Encounter{Assault,Rattler,attempt,start}:Encounter{};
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
// Bound the accepted suffixes by the number of authored uses of that source.
constexpr const boss_rooms::Role* ExactRole(Id sub,Id id){
    using namespace boss_rooms;
    const auto* room=Find(sub);
    if(!room||!id||room->arrivals!=Arrivals::Host)return nullptr;
    for(const auto& role:room->roles){
        if(role.identity!=Identity::Returned){
            if(id==role.source)return &role;
        }else{
            std::uint16_t ordinal{};
            for(auto phases=role.phases;phases;phases&=phases-1)
                if(ScriptId(role.source,ordinal++)==id)return &role;
        }
    }
    return nullptr;
}
constexpr bool ScriptRoom(Id sub){return sub==boss_rooms::Court||sub==boss_rooms::Duo||sub==boss_rooms::Rat;}
constexpr bool MatchesType(const boss_rooms::Role& role,Id archetype){
    using namespace boss_rooms;
    const auto kind=infected_archetype::FromActor(archetype);
    if(!archetype)return false;
    if(role.kind==Kind::SuperStalker)return kind==Kind::Stalker||kind==Kind::Unknown;
    if(role.kind==Kind::Bloater)return kind==Kind::Bloater||(kind==Kind::Unknown&&archetype!=SpecialType);
    return kind==role.kind;
}
// A named map actor has no c-spawn-npc ordinal. Give its regular roster row
// a domain separate from the retail spawners. Handles, generation, position,
// discovery order and local time are deliberately absent from this key.
constexpr Id NamedKey(Id sub,Id id,Id archetype,unsigned npcClass=0,unsigned skeleton=0){
    const auto* exact=ExactRole(sub,id);
    if(ScriptRoom(sub)&&(!exact||!skeleton||!MatchesType(*exact,archetype)))return 0;
    if(npcClass==DogClass)return HasDogs(sub)&&archetype==DogType&&skeleton?dog::NamedKey(sub,id):0;
    if(boss_rooms::HasNames(sub,boss_rooms::Identity::HumanName)){
        if(!id||!archetype||!skeleton||(npcClass!=0x2badd30&&npcClass!=0x2b9c020)||
           infected_archetype::FromActor(archetype)!=infected_archetype::Kind::Unknown||
           archetype==SpecialType||SuperStalker(id))return 0;
        Id hash=Sid("nr-boss-named-human");
        for(const auto word:{sub,id,archetype,Id{npcClass},Id{skeleton}})for(unsigned i=0;i<8;++i)
            hash=(hash^static_cast<std::uint8_t>(word>>(i*8)))*1099511628211ULL;
        return hash;
    }
    const bool infected=boss_rooms::HasNames(sub,boss_rooms::Identity::InfectedName);
    if(exact&&infected){
        if(npcClass!=0x2b9e658)return 0;
        Id hash=Sid("nr-boss-exact-infected");
        for(const auto word:{sub,id,archetype,Id{skeleton}})for(unsigned i=0;i<8;++i)
            hash=(hash^static_cast<std::uint8_t>(word>>(i*8)))*1099511628211ULL;
        return hash;
    }
    if(infected){
        if(!SupportedBody(id,archetype))return 0;
    }else{
        if(sub!=Rattler||!Known(id)||!archetype||archetype==DogType)return 0;
        Id hash=Sid("nr-encounter-chained-infected");
        for(unsigned i=0;i<8;++i)hash=(hash^static_cast<std::uint8_t>(id>>(i*8)))*1099511628211ULL;
        return hash;
    }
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

// Only exact constructor/return IDs are eligible in rooms with no named fallback.
constexpr const boss_rooms::Role* ArcadeRole(Id id){
    for(const auto& role:boss_rooms::arcade){
        if(role.identity==boss_rooms::Identity::Constructor){
            if(id==role.source)return &role;
        }else if(ScriptId(role.source,0)==id||((role.phases&boss_rooms::Third)&&
                 (role.phases&boss_rooms::First)&&ScriptId(role.source,1)==id))return &role;
    }
    return nullptr;
}
constexpr bool EligibleId(Id sub,Id id){
    if(ScriptRoom(sub))return ExactRole(sub,id)!=nullptr;
    if(sub==Rattler)return Known(id);
    return sub!=Arcade||ArcadeRole(id);
}
constexpr bool RattlerKey(Id spawner,Id id){
    return Known(id)&&spawner==NamedKey(Rattler,id,Sid("infected-clicker"));
}
struct Room {
    Id scope{},host{},guest{},sub{};
    std::uint32_t run{},encounter{};
    bool hosting{};
    Id node{Sid("t2r-bosses")},attempt{};
    bool operator==(const Room&) const=default;
};
struct Candidate {
    Id id{},handle{};
    std::uint32_t generation{};
    bool operator==(const Candidate&) const=default;
};
// Protected by spawnCalls. Reserve by ID, even before the first draw or
// activation, so a dropped worker offer cannot hide a failed constructor.
enum class Registration {Absent,Pending,Recorded,Refused,Wave};
class Reservations {
    Id scope_{};
    std::array<Registration,Names.size()> entries_{};
public:
    void Set(Id scope,Id id,Registration value){
        if(!scope||!Known(id))return;
        if(scope_!=scope){scope_=scope;entries_={};}
        entries_[NameIndex(id)]=value;
    }
    Registration Get(Id scope,Id id)const{
        return scope_==scope&&Known(id)?entries_[NameIndex(id)]:Registration::Absent;
    }
};
inline Reservations reservations;
// Only the script pass samples stock parenting. Command workers can
// publish ordinary roots only for the same recently released host life.
struct Release {
    Id scope{},handle{},at{};
    unsigned generation{};
};
inline std::array<std::atomic<Release>,Names.size()> releases{};
inline bool PublishRoot(Id scope,Candidate body,Id now,bool independent){
    const auto i=NameIndex(body.id);
    if(i>=Names.size())return false;
    releases[i].store(independent?Release{scope,body.handle,now,body.generation}:Release{});
    return independent;
}
inline bool Released(Id scope,Candidate body,Id now){
    const auto i=NameIndex(body.id);
    if(i>=Names.size())return false;
    const auto r=releases[i].load();
    return r.scope==scope&&r.handle==body.handle&&r.generation==body.generation&&r.at&&now>=r.at&&now-r.at<=150;
}
// Set once this PC's own body is off its chain and under free AI. Until then the
// body stays where the map holds it. Hits and deaths do not wait for this.
inline std::array<std::atomic<Release>,Names.size()> freed{};
inline void Free(Id scope,Candidate body,Id now){
    const auto i=NameIndex(body.id);
    if(i<Names.size())freed[i].store({scope,body.handle,now,body.generation});
}
inline bool Freed(Id scope,Candidate body){
    const auto i=NameIndex(body.id);
    if(i>=Names.size())return false;
    const auto r=freed[i].load();
    return scope&&r.scope==scope&&r.handle==body.handle&&r.generation==body.generation;
}
inline bool MayMove(Id spawner,Id scope,Candidate body){return !RattlerKey(spawner,body.id)||Freed(scope,body);}
struct Motion {
    Id received{},age{},beforeAt{},afterAt{};
    wave_spawns::Point host{},before{},after{};
    const char* owner{"unobserved"};
};
struct Row {
    Candidate body{};
    wave_spawns::Signature signature{};
    unsigned skeleton{};
    Id first{},last{},checked{},registered{},paired{},recovered{},dead{},spawner{},peer{},hostLive{},hostDeath{};
    std::uint16_t occurrence{};
    bool constructor{},draw{},named{},peerAlive{},peerDead{};
    const char* gate{"pending"};
    Id firstDraw{},verified{},released{},held{},faction{},playerFaction{},initialAt{};
    wave_spawns::Point initial{};
    Registration registration{};
    Motion motion{};
    const char* restraint{"unobserved"};
    Id chain{},chainedAt{},unchainedAt{}; // The infected's own script state.
    bool ambiguous{};
};
struct Snapshot {
    Room room{};
    std::array<Row,48> rows{};
    unsigned count{},full{},busy{};
};
// Animation jobs run on workers. Only copy identities there, never query the VM,
// take a blocking lock, or keep an actor pointer. Re-resolve on the script pass.
class Census {
    mutable std::mutex mutex_;
    Snapshot snapshot_{},previous_{};
    std::atomic<Id> sub_{};
    std::atomic<Id> enabled_{};
    std::atomic<unsigned> busy_{};
    unsigned next_{};
public:
    Id Enabled()const{return enabled_.load(std::memory_order_acquire);}
    bool Active(Id scope,Id sub)const{return scope&&Enabled()==scope&&sub_.load()==sub;}
    bool Accepts(Id scope,unsigned family)const{
        const auto sub=sub_.load();
        return scope&&scope==Enabled()&&family&&(family==Family(sub)||(family==DogFamily&&HasDogs(sub)));
    }
    bool UniqueName(Room room,Candidate body)const{
        std::lock_guard guard(mutex_);
        if(snapshot_.room!=room||Enabled()!=room.scope)return false;
        for(unsigned i=0;i<snapshot_.count;++i){
            const auto& other=snapshot_.rows[i].body;
            if(other.id==body.id&&other!=body)return false;
        }
        return true;
    }
    void Activate(Room r){
        std::lock_guard guard(mutex_);
        if(!r.scope){
            enabled_=0;
            for(unsigned i=0;i<snapshot_.count;++i)snapshot_.rows[i].verified=0;
            return;
        }
        if(snapshot_.room!=r){
            previous_=snapshot_;previous_.busy=busy_.load();snapshot_={};snapshot_.room=r;next_=0;busy_=0;
        }
        sub_=r.sub;enabled_=r.scope;
    }
    bool AcceptsId(Id scope,Id id)const{
        return scope&&Enabled()==scope&&EligibleId(sub_.load(),id);
    }
    void Draw(Id scope,Candidate body,Id now,unsigned family){
        if(Accepts(scope,family)&&AcceptsId(scope,body.id))Offer(scope,body,false,now);
    }
    void Offer(Id scope,Candidate body,bool constructor,Id now){
        if(!body.id||!body.handle||!body.generation||!scope||!now||scope!=Enabled())return;
        std::unique_lock guard(mutex_,std::try_to_lock);
        if(!guard){++busy_;return;}
        if(scope!=snapshot_.room.scope||scope!=Enabled()||
           !EligibleId(snapshot_.room.sub,body.id))return;
        unsigned i=0;
        while(i<snapshot_.count&&snapshot_.rows[i].body!=body)++i;
        if(i==snapshot_.rows.size()){++snapshot_.full;return;}
        auto& row=snapshot_.rows[i];
        if(i==snapshot_.count){
            if(snapshot_.room.sub==Rattler||snapshot_.room.sub==Arcade||ScriptRoom(snapshot_.room.sub))for(unsigned j=0;j<i;++j)
                if(snapshot_.rows[j].body.id==body.id)row.ambiguous=snapshot_.rows[j].ambiguous=true;
            ++snapshot_.count;row.body=body;row.first=now;
        }
        if(!constructor&&!row.firstDraw)row.firstDraw=now;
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
        if(snapshot_.room!=room||Enabled()!=room.scope)return;
        for(unsigned i=0;i<snapshot_.count;++i){
            auto& r=snapshot_.rows[i];
            if(r.body!=row.body||r.checked!=row.checked)continue;
            const auto saved=r;r=row;r.last=saved.last;r.constructor=saved.constructor;r.draw=saved.draw;
            r.firstDraw=saved.firstDraw;r.ambiguous=saved.ambiguous;r.motion=saved.motion;
            break;
        }
    }
    // Recheck a competing draw after the native reads. A second handle or
    // generation is never a second opportunity to allocate this name.
    bool Unique(Room room,const Row& row)const{
        std::lock_guard guard(mutex_);
        if(snapshot_.room!=room||Enabled()!=room.scope)return false;
        for(unsigned i=0;i<snapshot_.count;++i){
            const auto& r=snapshot_.rows[i];
            if(r.body==row.body)return !r.ambiguous&&r.constructor==row.constructor;
        }
        return false;
    }
    template<class Note> void Observe(Id scope,Candidate body,Id key,Note note){
        if(!RattlerKey(key,body.id)||scope!=Enabled())return;
        std::unique_lock guard(mutex_,std::try_to_lock);
        if(!guard){++busy_;return;}
        if(snapshot_.room.scope!=scope||snapshot_.room.sub!=Rattler)return;
        for(unsigned i=0;i<snapshot_.count;++i){
            auto& r=snapshot_.rows[i];
            if(r.body==body&&r.spawner==key){note(r.motion);return;}
        }
    }
    unsigned TheaterFree(Id scope,bool& opening)const{
        std::lock_guard guard(mutex_);
        opening=false;
        if(!scope||Enabled()!=scope||snapshot_.room.scope!=scope||snapshot_.room.sub!=Theater)return 0;
        unsigned mask{};
        for(unsigned i=0;i<snapshot_.count;++i){
            const auto& r=snapshot_.rows[i];
            if(!r.named||!r.registered||!r.paired||r.peer!=r.body.id)continue;
            unsigned bit=1;
            for(const auto& role:boss_rooms::theater)if(role.phases==boss_rooms::Opening&&role.source){
                if(r.body.id==role.source)mask|=bit;
                bit<<=1;
            }
        }
        opening=mask==15;
        return static_cast<unsigned>(snapshot_.rows.size()-snapshot_.count)/2;
    }
    Snapshot Copy()const{std::lock_guard guard(mutex_);return snapshot_;}
    static std::string Position(wave_spawns::Point p){
        return "["+std::to_string(p[0])+","+std::to_string(p[1])+","+std::to_string(p[2])+"]";
    }
    static std::string Describe(const Snapshot& data,unsigned busy){
        const auto& room=data.room;
        using std::to_string;
        std::string out="{\"scope\":"+to_string(room.scope)+",\"hostBoot\":"+to_string(room.host)+
            ",\"guestBoot\":"+to_string(room.guest)+",\"sub\":"+to_string(room.sub)+",\"run\":"+to_string(room.run)+
            ",\"encounter\":"+to_string(room.encounter)+",\"hosting\":"+to_string(room.hosting)+
            ",\"busy\":"+to_string(busy)+",\"full\":"+to_string(data.full)+",\"rows\":[";
        for(unsigned i=0;i<data.count;++i){
            const auto& r=data.rows[i];
            if(i)out+=',';
            const auto* role=ScriptRoom(room.sub)?ExactRole(room.sub,r.body.id):room.sub==Arcade?ArcadeRole(r.body.id):boss_rooms::Actor(room.sub,r.body.id,r.spawner);
            const auto source=role&&role->source?role->source:r.named?r.body.id:r.spawner;
            out+="{\"role\":\""+std::string(role?role->name:"unknown")+"\",\"roleSource\":"+to_string(source)+
                ",\"paired\":"+to_string(r.paired!=0)+",\"refused\":\""+(r.paired?"":r.gate)+"\",";
            if(room.sub==Rattler){
                const auto& m=r.motion;
                out+="\"initialAt\":"+to_string(r.initialAt)+",\"initial\":"+Position(r.initial)+",\"firstDraw\":"+to_string(r.firstDraw)+",\"registration\":"+to_string(unsigned(r.registration))+
                    ",\"registrationRefused\":"+to_string(r.registration==Registration::Refused)+
                    ",\"ambiguous\":"+to_string(r.ambiguous)+",\"faction\":"+to_string(r.faction)+
                    ",\"playerFaction\":"+to_string(r.playerFaction)+",\"restraint\":\""+r.restraint+
                    "\",\"chainState\":"+to_string(r.chain)+",\"chainedAt\":"+to_string(r.chainedAt)+
                    ",\"unchainedAt\":"+to_string(r.unchainedAt)+",\"heldAt\":"+to_string(r.held)+",\"releasedAt\":"+to_string(r.released)+
                    ",\"hostRootAt\":"+to_string(m.received)+",\"ageMs\":"+to_string(m.age)+
                    ",\"hostRoot\":"+Position(m.host)+",\"beforeAt\":"+to_string(m.beforeAt)+
                    ",\"before\":"+Position(m.before)+",\"afterAt\":"+to_string(m.afterAt)+
                    ",\"after\":"+Position(m.after)+",\"owner\":\""+m.owner+"\",";
            }
            out+="\"id\":"+to_string(r.body.id)+",\"generation\":"+to_string(r.body.generation)+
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
    std::string Status()const{
        Snapshot data,previous;unsigned busy{};
        {std::lock_guard guard(mutex_);data=snapshot_;previous=previous_;busy=busy_.load();}
        auto result=Describe(data,busy);
        if(previous.room.sub==Rattler){
            result.pop_back();result+=",\"previousAssault\":"+Describe(previous,previous.busy)+"}";
        }
        return result;
    }
};
inline Census census;
}
