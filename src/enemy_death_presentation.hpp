#pragma once
#include <algorithm>
#include <atomic>
#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

namespace standalone::enemy_death {
using Id=std::uint64_t;
struct Room {
    Id hostBoot{},guestBoot{};std::uint32_t run{},encounter{},book{};
    explicit operator bool()const{return hostBoot&&guestBoot&&hostBoot!=guestBoot&&run&&encounter&&book;}
    bool operator==(const Room&)const=default;
};
struct Identity {
    Room room{};Id scope{},spawner{},hostId{},guestId{},look{};std::uint16_t occurrence{};
    std::uintptr_t actor{};std::uint32_t generation{};
    explicit operator bool()const{return room&&scope&&spawner&&hostId&&guestId&&look&&actor&&generation;}
    bool operator==(const Identity&)const=default;
};
enum class Life {Unknown,Alive,Dead};
enum class Event {Waiting,DrawnWhileWaiting,LocalDeath,NativeReturned,Released};
inline const char* Name(Event e){
    switch(e){
    case Event::Waiting:return "host-death-while-drawing";
    case Event::DrawnWhileWaiting:return "drawn-while-alive";
    case Event::LocalDeath:return "local-death";
    case Event::NativeReturned:return "native-returned";
    default:return "binding-released";
    }
}
class Journal {
    struct Row {Id seq{},at{},epoch{};Identity who{};Event event{};};
    std::mutex lock_;std::array<Row,96> rows_{};Id count_{};
public:
    void Note(const Identity& who,Id epoch,Id now,Event event){
        std::lock_guard lock(lock_);const auto seq=++count_;rows_[(seq-1)%rows_.size()]={seq,now,epoch,who,event};
    }
    std::string Json(){
        std::array<Row,96> copy;Id count{};
        {std::lock_guard lock(lock_);copy=rows_;count=count_;}
        std::string out="{\"total\":"+std::to_string(count)+",\"history\":[";
        const auto first=count>copy.size()?count-copy.size()+1:1;
        for(auto seq=first;seq<=count;++seq){
            const auto& r=copy[(seq-1)%copy.size()];const auto& k=r.who;if(seq!=first)out+=",";
            out+="{\"serial\":"+std::to_string(seq)+",\"timeMs\":"+std::to_string(r.at)+",\"binding\":"+std::to_string(r.epoch)+
                ",\"hostBoot\":"+std::to_string(k.room.hostBoot)+",\"guestBoot\":"+std::to_string(k.room.guestBoot)+
                ",\"run\":"+std::to_string(k.room.run)+",\"encounter\":"+std::to_string(k.room.encounter)+
                ",\"spawner\":"+std::to_string(k.spawner)+",\"occurrence\":"+std::to_string(k.occurrence)+
                ",\"hostId\":"+std::to_string(k.hostId)+",\"guestId\":"+std::to_string(k.guestId)+
                ",\"event\":\""+Name(r.event)+"\"}";
        }
        return out+"]}";
    }
};
inline Journal journal;
// The render callback and network worker share one entry per bound enemy. Only transitions enter the journal.
class Frames {
    struct Slot {
        std::mutex lock;Identity key{};Id epoch{};std::atomic<Id> published{},deadEpoch{},eventEpoch{};bool waiting{},drawn{},dead{},returned{};
    };
    std::array<Slot,32> slots_{};
public:
    void Bind(unsigned i,Identity key,Id epoch,bool waiting,Id now){
        auto& s=slots_.at(i);std::lock_guard lock(s.lock);
        if(s.epoch!=epoch||s.key!=key){
            if(s.epoch&&(s.waiting||s.dead))journal.Note(s.key,s.epoch,now,Event::Released);
            s.key=key;s.epoch=epoch;s.waiting=s.drawn=s.dead=s.returned=false;
            s.deadEpoch.store(0,std::memory_order_release);s.eventEpoch.store(0,std::memory_order_release);s.published.store(epoch,std::memory_order_release);
        }
        if(key&&epoch&&waiting&&!s.waiting&&!s.dead){
            s.waiting=true;s.eventEpoch.store(epoch,std::memory_order_release);journal.Note(key,epoch,now,Event::Waiting);
        }
    }
    void Clear(unsigned i,Id now){Bind(i,{},0,false,now);}
    bool DrawingMayContinue(unsigned i,const Identity& key,Id epoch){
        auto& s=slots_.at(i);std::lock_guard lock(s.lock);return key&&epoch&&s.epoch==epoch&&s.key==key&&!s.dead;
    }
    bool Dead(unsigned i,Id epoch){
        return epoch&&slots_.at(i).deadEpoch.load(std::memory_order_acquire)==epoch;
    }
    // Before lists are written, sample the local body's stock life predicate. An old epoch can never act on a new occupant.
    template<class Read> bool UseNative(unsigned i,std::uintptr_t actor,Id epoch,Id now,Read read,bool verifiedMove=false){
        if(!epoch||i>=slots_.size())return false;
        auto& s=slots_[i];if(!s.published.load(std::memory_order_acquire))return false;
        Identity key;
        {std::unique_lock lock(s.lock,std::try_to_lock);if(!lock)return true;
         if(!s.epoch)return false;
         if(s.epoch!=epoch||(s.key.actor!=actor&&(!verifiedMove||s.waiting)))return true;
         if(s.dead)return true;
         key=s.key;}
        auto current=key;
        current.actor=actor;
        const auto life=read(current);
        if(life==Life::Unknown)return true;
        if(life==Life::Alive)return s.published.load(std::memory_order_acquire)!=epoch||Dead(i,epoch);
        std::unique_lock lock(s.lock,std::try_to_lock);
        if(!lock||s.epoch!=epoch||s.key!=key)return true;
        if(!s.dead){s.dead=true;s.deadEpoch.store(epoch,std::memory_order_release);s.eventEpoch.store(epoch,std::memory_order_release);journal.Note(key,epoch,now,Event::LocalDeath);}
        return s.dead;
    }
    void Result(unsigned i,std::uintptr_t actor,Id epoch,Id now,bool native){
        if(!epoch||i>=slots_.size())return;
        auto& s=slots_[i];if(s.eventEpoch.load(std::memory_order_acquire)!=epoch)return;
        std::unique_lock lock(s.lock,std::try_to_lock);
        if(!lock||s.epoch!=epoch||s.key.actor!=actor)return;
        if(native&&s.dead&&!s.returned){s.returned=true;s.eventEpoch.store(0,std::memory_order_release);journal.Note(s.key,epoch,now,Event::NativeReturned);}
        if(!native&&s.waiting&&!s.dead&&!s.drawn){s.drawn=true;s.eventEpoch.store(0,std::memory_order_release);journal.Note(s.key,epoch,now,Event::DrawnWhileWaiting);}
    }
};
template<class Actor>Identity OnGuest(const Actor& a){
    return {a.room,a.key.scope,a.key.spawner,a.peerId,a.id,a.look,a.key.occurrence,a.actor,a.generation};
}
template<class View>bool SameBody(const Identity& id,const View& v){
    return id&&v.key&&v.paired&&!v.friendly&&v.peerId==id.hostId&&v.key.id==id.guestId&&v.key.run==id.room.run&&
        v.key.encounter==id.room.encounter&&v.key.book==id.room.book&&v.key.spawner==id.spawner&&v.key.occurrence==id.occurrence;
}
// Preserve only a previously drawn ordinary stream during an authenticated, same-enemy host death.
template<class Actor,std::size_t N>class Roster {
    std::array<Actor,N> previous_{};unsigned count_{};
public:
    void Clear(){count_=0;}
    template<class Lookup,class Drawing>
    void Submit(std::array<Actor,N>& jobs,unsigned& count,Id scope,Id hostBoot,Id guestBoot,std::uint32_t run,std::uint32_t encounter,Lookup lookup,Drawing drawing){
        std::array<Actor,N> selected{};unsigned held{};
        for(unsigned i=0;i<count_;++i){
            auto a=previous_[i];const auto k=OnGuest(a);
            if(!k||k.scope!=scope||k.room.hostBoot!=hostBoot||k.room.guestBoot!=guestBoot||k.room.run!=run||k.room.encounter!=encounter||a.ownedHere)continue;
            const auto v=lookup(a);
            if(!SameBody(k,v)||!v.alive||v.peerAlive||!v.peerKilled)continue;
            if(std::any_of(jobs.begin(),jobs.begin()+count,[&](const Actor& j){return j.key==a.key||j.actor==a.actor;}))continue;
            const auto epoch=drawing(a,v);
            if(!epoch||(a.deathEpoch&&a.deathEpoch!=epoch))continue;
            a.deathEpoch=epoch;selected[held++]=a;
        }
        for(unsigned i=0;i<count&&held<N;++i)selected[held++]=jobs[i];
        jobs=selected;count=held;previous_=selected;count_=held;
    }
};
}
