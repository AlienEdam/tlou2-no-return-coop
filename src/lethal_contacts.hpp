#pragma once
#include "hit_types.hpp"
#include "lib/enemy/types.hpp"
#include <atomic>
#include <mutex>
#include <string>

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
inline void Remember(const Event& e,const Stamp& stamp,const nr_enemy::View& row,bool host){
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
    if(s->serial&&s->serial!=e.serial&&!row.reportedShot){s->ambiguous=true;return;}
    if(row.reportedShot==e.serial)s->ambiguous=false;
    s->serial=e.serial;s->hit=hit;
}
inline bool Ready(unsigned index,const Key& key,std::uint64_t shot,std::uint64_t now,Blow& hit){
    std::lock_guard guard(lock);auto* s=Bound(index,key);
    if(!s||s->issued)return false;
    if(s->serial&&!s->ambiguous&&(!shot||shot==s->serial)){hit=s->hit;return true;}
    if(!s->waiting)s->waiting=now;
    return now>=s->waiting&&now-s->waiting>=250;
}
inline bool Claim(unsigned index,const Key& key){
    std::lock_guard guard(lock);auto* s=Bound(index,key);
    if(!s||s->issued)return false;
    s->issued=true;return true;
}
inline std::array<std::atomic<unsigned>,static_cast<unsigned>(BlowCause::Count)> causes{},weaponOnly{},nativeDeaths{};
inline std::array<std::atomic<unsigned>,static_cast<unsigned>(BlowDetail::Count)> details{};
inline std::atomic<unsigned> returned{},accepted{},faulted{},nativeZero{},heldWeapon{},stockWeapon{};
inline std::string Status(){
    constexpr std::array causeNames{"unknown","gun","headshot","melee","finisher","explosive"};
    constexpr std::array detailNames{"complete","missing body part","missing position","missing direction","missing killing weapon","missing terminal contact","ambiguous body part"};
    const auto counts=[](const auto& names,const auto& totals){
        std::string out="{";
        for(unsigned i=0;i<names.size();++i){if(i)out+=",";out+="\""+std::string(names[i])+"\":"+std::to_string(totals[i].load());}
        return out+"}";
    };
    return "{\"issuedByCause\":"+counts(causeNames,causes)+",\"weaponOnlyByCause\":"+counts(causeNames,weaponOnly)+
        ",\"zeroHpByCause\":"+counts(causeNames,nativeDeaths)+",\"detail\":"+counts(detailNames,details)+
        ",\"returned\":"+std::to_string(returned.load())+",\"acceptedByStock\":"+std::to_string(accepted.load())+",\"faulted\":"+std::to_string(faulted.load())+
        ",\"zeroHpReadbacks\":"+std::to_string(nativeZero.load())+",\"heldWeaponFallback\":"+
        std::to_string(heldWeapon.load())+",\"berettaFallback\":"+std::to_string(stockWeapon.load())+"}";
}
}
