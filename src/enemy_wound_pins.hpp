#pragma once
#include "enemy_wound_protocol.hpp"
#include <bit>
#include <mutex>

namespace standalone::enemy_wounds {
struct Body {
    nr_enemy::Key key{};std::uintptr_t actor{};std::uint32_t generation{};
    bool refused{};
    explicit operator bool()const{return key&&actor&&generation&&!refused;}
};
class Pins {
    static constexpr unsigned Slots=256;
    mutable std::mutex lock_;
    std::array<Body,Slots> rows_{};
    Id epoch_{};
    unsigned book_{};
    static unsigned Start(const nr_enemy::Key& key){
        const Id x=key.id+0x9e3779b97f4a7c15ULL*key.occurrence+std::rotl(key.spawner,23);
        return static_cast<unsigned>(((x^(x>>29))*0xbf58476d1ce4e5b9ULL)>>56);
    }
    Body* Slot(const nr_enemy::Key& key){
        const unsigned first=Start(key);
        for(unsigned i=0;i<Slots;++i){auto& b=rows_[(first+i)%Slots];if(!b.key||b.key==key)return &b;}
        return nullptr;
    }
    void Remember(const nr_enemy::Key& key,std::uintptr_t actor,std::uint32_t generation){
        if(!key||key.book!=book_||!actor||!generation)return;
        auto* b=Slot(key);if(!b)return;
        if(!b->key)*b={key,actor,generation};
        else if(b->actor!=actor||b->generation!=generation)b->refused=true;
    }
public:
    // Enemies already publishes address, native generation and full roster key for these sources. Keep the first
    // binding across the lethal transition, even when the source no longer qualifies for the animation roster.
    template<class Sources> void Observe(const Sources& sources,unsigned count,Id epoch){
        if(!count||!epoch)return;
        const auto book=sources[0].key.book;
        std::lock_guard lock(lock_);
        if(epoch!=epoch_||book!=book_){rows_={};epoch_=epoch;book_=book;}
        for(unsigned i=0;i<count;++i)Remember(sources[i].key,sources[i].actor,sources[i].generation);
    }
    Body Lookup(const nr_enemy::Key& key,Id epoch){
        std::lock_guard lock(lock_);if(!epoch||epoch!=epoch_||book_!=key.book)return {};
        const auto* b=Slot(key);return b&&b->key==key?*b:Body{};
    }
};
inline Pins pins;
inline hits::Target Target(const nr_enemy::View& row,bool isHost){
    const auto& k=row.key;
    return {k.spawner,k.occurrence,isHost?row.peerId:k.id,isHost?k.id:row.peerId};
}
inline Decision CheckRow(const nr_enemy::View& row,const nr_enemy::Link& link,const hits::Target& target){
    if(!row.key||!row.sampled||!row.following||!row.paired||!row.peerId)return Decision::Pending;
    if(row.key.run!=link.run||row.key.encounter!=link.encounter||row.friendly||Target(row,link.host)!=target)return Decision::Refused;
    // A partner or local death flag can precede removal of the matching local body from the world.
    return row.alive||row.killed||row.peerKilled||row.guestDeathReported?Decision::Presented:Decision::Pending;
}
}
