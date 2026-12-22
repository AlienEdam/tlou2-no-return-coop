#pragma once
#include "enemy_wound_protocol.hpp"
#include "audio_identity.hpp"
#include <bit>
#include <mutex>

namespace standalone::enemy_wounds {
struct Body {
    nr_enemy::Key key{};std::uintptr_t actor{};std::uint32_t generation{};
    bool refused{};std::uintptr_t handle{};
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
    Body Remember(const nr_enemy::Key& key,std::uintptr_t actor,std::uint32_t generation,std::uintptr_t verifiedHandle=0){
        if(!key||key.book!=book_||!actor||!generation)return {};
        auto* b=Slot(key);if(!b)return {};
        if(b->refused)return *b;
        if(b->handle&&verifiedHandle&&b->handle!=verifiedHandle){b->refused=true;return *b;}
        if(b->key&&b->actor==actor&&b->generation==generation&&b->handle)return *b;
        const auto live=r15_audio::identity::BodyOf(actor);
        if(!b->key)*b={key,actor,generation};
        if(b->generation!=generation||(live&&(live.id!=key.id||live.generation!=generation))||
           (b->handle&&live&&live.entry!=b->handle))b->refused=true;
        else if(live){b->handle=live.entry;b->actor=actor;}
        return *b;
    }
    void SelectBook(unsigned book,Id epoch){
        if(epoch!=epoch_||book!=book_){rows_={};epoch_=epoch;book_=book;}
    }
public:
    // Enemies already publishes address, native generation and full roster key for these sources. Keep the first
    // binding across the lethal transition, even when the source no longer qualifies for the animation roster.
    template<class Sources> void Observe(const Sources& sources,unsigned count,Id epoch){
        if(!count||!epoch)return;
        const auto book=sources[0].key.book;
        std::lock_guard lock(lock_);
        SelectBook(book,epoch);
        for(unsigned i=0;i<count;++i)Remember(sources[i].key,sources[i].actor,sources[i].generation);
    }
    Body Bind(const nr_enemy::Key& key,const r15_audio::identity::Body& identity,Id epoch){
        const auto actor=r15_audio::identity::Resolve(identity);
        if(!epoch||!key||key.id!=identity.id||!actor)return {};
        std::lock_guard lock(lock_);
        // A delayed capture must never roll the registry back into an older encounter.
        if(epoch<epoch_||(epoch==epoch_&&book_&&book_!=key.book))return {};
        SelectBook(key.book,epoch);
        return Remember(key,actor,identity.generation,identity.entry);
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
inline Verdict CheckRow(const nr_enemy::View& row,const nr_enemy::Link& link,const hits::Target& target){
    if(!row.key||!row.sampled||!row.following||!row.paired||!row.peerId)return {Decision::Pending,"paired roster unavailable"};
    if(row.key.run!=link.run||row.key.encounter!=link.encounter)return {Decision::Refused,"roster encounter changed"};
    if(row.friendly)return {Decision::Refused,"friendly or unidentified faction"};
    if(Target(row,link.host)!=target)return {Decision::Refused,"signed occurrence or enemy IDs differ"};
    // A partner or local death flag can precede removal of the matching local body from the world.
    return row.alive||row.killed||row.peerKilled||row.guestDeathReported?Verdict{Decision::Presented}:Verdict{Decision::Pending,"enemy life state unavailable"};
}
inline Verdict BindContact(Pins& registry,const nr_enemy::View& row,const nr_enemy::Link& link,
                           const r15_audio::identity::Body& actor,Id epoch){
    const auto check=CheckRow(row,link,Target(row,link.host));
    if(check!=Decision::Presented)return check;
    if(!actor||row.key.id!=actor.id||!row.AdmitsBody(actor.id,actor.entry,actor.generation))return {Decision::Refused,"physical victim differs from paired roster"};
    const auto binding=registry.Bind(row.key,actor,epoch);
    if(binding.refused)return {Decision::Refused,"physical contact handle or generation changed"};
    if(!binding||binding.handle!=actor.entry)return {Decision::Pending,"physical contact binding unavailable"};
    return Decision::Presented;
}
// A signed damage read already resolves the NPC before a lethal debit can retire
// its script components. Preserve that exact identity for later visual delivery.
inline bool BindMeasuredObserver(Pins& registry,const hits::Event& event,const nr_enemy::View& row,
                                const nr_enemy::Link& link,std::uintptr_t address,Id epoch){
    if(!event.serial||!event.health.Valid()||
       (event.cause!=hits::Cause::MeasuredBullet&&!hits::HasMeasuredImpact(event))||
       Scope(link)!=event.scope||CheckRow(row,link,event.target)!=Decision::Presented)return false;
    return BindContact(registry,row,link,r15_audio::identity::BodyOf(address),epoch)==Decision::Presented;
}
}
