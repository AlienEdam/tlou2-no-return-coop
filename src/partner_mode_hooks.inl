// SPDX-License-Identifier: GPL-3.0-only
// Included inside actors. These hooks never decide admission or removal.
enum class PartnerMode {Refresh,Detach,Removal};
using ModeProof=animation::OwnershipPtr;
inline bool (*partnerMode)(void*,PartnerMode,const ModeProof&){};
// A failed seat resolution ends actor ownership immediately. Retain only
// the generation for a possible reset, never for hits or another spawn.
inline Handle cleanupOnly{};
inline void ForgetMode(){
    const auto proof=animation::retained.load();
    if(proof&&proof->partner==owned&&!retiring)cleanupOnly=owned;
    animation::Retain();
}
inline void ResetBeforeRemoval(void* vm=nullptr){
    animation::Retain();
    cleanupOnly=owned;
    if(partnerMode)partnerMode(vm,PartnerMode::Removal,{});
    cleanupOnly={};
}
inline void RefreshPair(void* vm){
    if(cleanupOnly.slot){
        Handle raw{};
        if(owned.slot||partner_ownership::Removed(cleanupOnly,native::game+0x41227c0,
                [](auto at,auto& value){return native::Read(at,value);}))cleanupOnly={};
        else if(native::Read(native::game+0x41227c0,raw)){
            raw.reserved=0;
            if(raw.slot&&raw!=cleanupOnly)cleanupOnly={};
            else if(raw==cleanupOnly&&native::Resolve(raw)&&partnerMode&&
                    partnerMode(vm,PartnerMode::Removal,{}))cleanupOnly={};
        }
    }
    if(const auto proof=animation::retained.load();proof&&partnerMode)
        partnerMode(vm,PartnerMode::Refresh,proof);
}
inline void ReleasePair(void* vm){
    if(const auto proof=animation::retained.load();proof&&partnerMode)
        partnerMode(vm,PartnerMode::Detach,proof);
    animation::Retain();
}
inline void RetainPair(void* vm,Handle owner,Handle copy,Place place,std::uint64_t ticket){
    if(!place.start||!ticket||!owner.slot||!copy.slot||copy==owner){ReleasePair(vm);return;}
    animation::Retain(owner,copy,place,ticket);
}
inline void ReconcileMode(void* vm,Scene scene,Place place,Handle owner,std::uint64_t ticket,bool paired){
    if(!owned.slot)return;
    const auto action=partner_ownership::Decide(paired,departing||retiring,scene==Scene::Hub,ticket,ownedTicket,
        encounterStart.load(),encounter_outcome::journal.ClosingStart(),owner,ownerLife,scene==Scene::Encounter,place,ownedPlace);
    if(action==partner_ownership::Action::Clear)ReleasePair(vm);
    if(action==partner_ownership::Action::Publish&&native::Seat(1)==owned&&native::Resolve(owner)&&native::Resolve(owned))
        RetainPair(vm,owner,owned,place,ticket);
}
