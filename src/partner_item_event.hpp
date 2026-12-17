// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <map>
#include <shared_mutex>
#include "inventory_trace.hpp"
#include "lib/join-run/menu_document.hpp"
#include "lib/join-run/native_memory.hpp"
#include "retail_pins.hpp"

namespace standalone::partner_item {
namespace mem=native_join::native;
namespace pins=retail::inventory_event;
using Address=std::uintptr_t;
using Id=std::uint64_t;
using native_join::menu::Sid;
inline constexpr Id Given=Sid("item-given");
extern "C" void ItemEventEntry(void*,void*,void*);

// Only construction can confer ownership. Stock writes the spawn index
// before creating the inventory and passes the actor to its initializer.
// The late name registration and the public seats need not exist yet.
inline mem::Handle CreatedOwner(Address inventory,Address actor,Address registering){
    Address table{},installed{};unsigned seat{};
    mem::Handle owner{};
    if(!actor||actor!=registering||!inventory||
       !mem::Read(actor+0x5528,seat)||seat!=1||
       !mem::Read(actor+0x2ec8,installed)||installed!=inventory||
       !mem::Read(inventory,table)||table!=mem::game+0x2cb9600||
       !mem::Read(actor+0x80,owner.slot)||!owner.slot||
       !mem::Read(actor+0x94,owner.generation)||!owner.generation)return {};
    return owner;
}

// Several retiring copies may coexist. No stock routine, script or trace
// runs under the table lock.
class Inventories {
    std::shared_mutex mutex_;
    std::map<Address,mem::Handle> copies_;
public:
    void Initialize(Address inventory,mem::Handle owner){
        std::unique_lock lock(mutex_);
        if(owner.slot)copies_[inventory]=owner;
        else copies_.erase(inventory);
    }
    bool Relocate(Address inventory,Address delta,Address first,Address end){
        if(!delta||inventory<first||inventory>=end)return false;
        std::unique_lock lock(mutex_);
        const auto destination=inventory+delta;
        auto node=copies_.extract(inventory);
        if(node.empty()){
            // An unmarked arrival must not inherit an old copy's identity.
            copies_.erase(destination);
            return false;
        }
        node.key()=destination;
        auto result=copies_.insert(std::move(node));
        if(result.inserted)return true;
        // An occupied destination still belongs to a different copy. Keep
        // both identities intact. Only a successful transfer retires the key.
        result.node.key()=inventory;
        copies_.insert(std::move(result.node));
        return false;
    }
    mem::Handle Owner(Address rows){
        std::shared_lock lock(mutex_);
        const auto it=copies_.find(rows-0x10);
        return it==copies_.end()?mem::Handle{}:it->second;
    }
};
inline Inventories inventories;
using InitFn=Address(*)(Address,Address);
using MoveFn=Address(*)(Address,Address,Address,Address);
inline InitFn init{},destroy{};
inline MoveFn moveInventory{};
inline const std::atomic<Address>* registeringActor{};
inline Address Initialize(Address inventory,Address actor){
    const auto error=GetLastError();
    inventories.Initialize(inventory,CreatedOwner(inventory,actor,registeringActor->load()));
    SetLastError(error);
    return init(inventory,actor);
}
inline Address Destroy(Address inventory,Address flags){
    const auto error=GetLastError();
    inventories.Initialize(inventory,{});
    SetLastError(error);
    return destroy(inventory,flags);
}
inline Address Move(Address inventory,Address delta,Address first,Address end){
    const auto result=moveInventory(inventory,delta,first,end);
    const auto error=GetLastError();
    inventories.Relocate(inventory,delta,first,end);
    SetLastError(error);
    return result;
}

using AddFn=Address(*)(Address,Address,Address,Address,Address,Address);
extern "C" {
    Address InventoryAddEntry(Address,Address,Address,Address,Address,Address);
    extern AddFn OriginalInventoryAdd;
    extern unsigned char InventoryAddReturn;
}
static_assert(sizeof(mem::Handle)==16);
inline void Capture(Address rows,mem::Handle* mark){
    const auto error=GetLastError();
    *mark=inventories.Owner(rows);
    SetLastError(error);
}

// The pinned addition's return address identifies our adapter. It owns a
// value on this exact call frame, independent of seat changes, other fibers,
// nested additions and reuse of the inventory address before publication.
inline bool Suppress(void* event,Address caller,Address base,Address frame){
    const auto site=caller-base;
    if(!event||(site!=pins::Existing&&site!=pins::New)||*static_cast<const Id*>(event)!=Given)return false;
    Address resume{};
    mem::Handle owner{};
    if(!mem::Read(frame,resume)||resume!=reinterpret_cast<Address>(&InventoryAddReturn)||
       !mem::Read(frame+0x38,owner)||!owner.slot)return false;
    if(inventory_trace::enabled.load(std::memory_order_relaxed)){
        const auto packet=reinterpret_cast<Address>(event);
        Id item{};std::int16_t count{};std::uint32_t tag{};
        if(!mem::Read(packet+0x128,count)||count<1||count>16||
           !mem::Read(packet+0x34,tag)||tag!=7||!mem::Read(packet+0x28,item))item=0;
        inventory_trace::suppressed.Add(GetTickCount64(),item,owner.slot,owner.generation,site==pins::New);
    }
    return true;
}
}
