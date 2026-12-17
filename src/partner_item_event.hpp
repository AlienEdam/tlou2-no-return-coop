// SPDX-License-Identifier: GPL-3.0-only
#pragma once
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

// The addition receives the embedded rows. Stock initializes both links
// before granting items and adjusts each if its target moves. Retirement
// can invalidate the public handle before the player deletes its inventory.
// Slot and generation are trace data only, never the suppression decision.
struct Recipient {
    Address slot{};
    unsigned generation{},partner{};
};
static_assert(sizeof(Recipient)==16); // storage in InventoryAddEntry
inline Recipient Owner(Address rows){
    if(rows<0x10)return {};
    const Address inventory=rows-0x10;
    Address table{},actor{},installed{};
    unsigned index{};
    Id name{};
    if(!mem::Read(inventory,table)||table!=mem::game+0x2cb9600||
       !mem::Read(inventory+8,actor)||!actor||
       !mem::Read(actor,table)||table!=mem::game+0x2cfc988||
       !mem::Read(actor+0x2ec8,installed)||installed!=inventory||
       !mem::Read(actor+0x5528,index)||index!=1||
       !mem::Read(actor+0xc0,name)||name!=Sid("player-2"))return {};
    Recipient owner{};
    mem::Read(actor+0x80,owner.slot);
    mem::Read(actor+0x94,owner.generation);
    owner.partner=1;
    return owner;
}

using AddFn=Address(*)(Address,Address,Address,Address,Address,Address);
extern "C" {
    Address InventoryAddEntry(Address,Address,Address,Address,Address,Address);
    extern AddFn OriginalInventoryAdd;
    extern unsigned char InventoryAddReturn;
}
inline void Capture(Address rows,Recipient* owner){
    const auto error=GetLastError();
    *owner=Owner(rows);
    SetLastError(error);
}

// The pinned addition's return address identifies our adapter. It owns a
// value on this exact call frame, independent of seat changes, other fibers,
// nested additions and reuse of the inventory address before publication.
inline bool Suppress(void* event,Address caller,Address base,Address frame){
    const auto site=caller-base;
    if(!event||(site!=pins::Existing&&site!=pins::New)||*static_cast<const Id*>(event)!=Given)return false;
    Address resume{};
    Recipient owner{};
    if(!mem::Read(frame,resume)||resume!=reinterpret_cast<Address>(&InventoryAddReturn)||
       !mem::Read(frame+0x38,owner)||owner.partner!=1)return false;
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
