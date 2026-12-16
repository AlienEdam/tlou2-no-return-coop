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

struct Receiver {
    mem::Handle local{},copy{};
    Address physical{},actor{},localInventory{},inventory{};
    bool operator==(const Receiver&)const=default;
};

// Read only through the two current seats. The common addition also serves
// non-player containers, so never follow a presumed owner from its argument.
inline bool Snapshot(Address rows,Receiver& r){
    r.local=mem::Seat(0);r.copy=mem::Seat(1);
    if(!r.local.slot||!r.copy.slot||r.local.slot==r.copy.slot)return false;
    r.physical=mem::Resolve(r.local);r.actor=mem::Resolve(r.copy);
    if(!r.physical||!r.actor||r.physical==r.actor)return false;
    if(!mem::Read(r.physical+0x2ec8,r.localInventory)||!r.localInventory||r.localInventory+0x10==rows||
       !mem::Read(r.actor+0x2ec8,r.inventory)||!r.inventory||r.inventory+0x10!=rows)return false;
    const auto owns=[](Address body,mem::Handle seat,unsigned index,Address inventory,Id expected){
        Address table{},slot{},owner{};unsigned actual{};Id id{};
        return mem::Read(body,table)&&table==mem::game+0x2cfc988&&
            mem::Read(body+0x80,slot)&&slot==seat.slot&&mem::Read(body+0xc0,id)&&id==expected&&
            mem::Read(body+0x5528,actual)&&actual==index&&
            mem::Read(inventory,table)&&table==mem::game+0x2cb9600&&
            mem::Read(inventory+8,owner)&&owner==body&&mem::Resolve(seat)==body;
    };
    return owns(r.actor,r.copy,1,r.inventory,Sid("player-2"))&&
        owns(r.physical,r.local,0,r.localInventory,Sid("player"))&&
        mem::Seat(1)==r.copy&&mem::Seat(0)==r.local;
}

template<class Read> bool Verified(Address rows,Receiver& receiver,Read read){
    Receiver again{};
    return rows>=0x10010&&!(rows&7)&&read(rows,receiver)&&read(rows,again)&&receiver==again;
}

// At both pinned calls the addition has already updated stock. Return to
// its normal cleanup before the router can queue or deliver the announcement.
template<class Next> void Route(void* router,void* target,void* event,Address existingRows,
                              Address newField,Address caller,Address base,Next next){
    const auto site=caller-base;
    if(event&&(site==pins::Existing||site==pins::New)&&*static_cast<const Id*>(event)==Given){
        const auto error=GetLastError();
        const auto rows=site==pins::Existing?existingRows:newField-0x10;
        Receiver receiver{};
        const bool copy=Verified(rows,receiver,Snapshot);
        if(copy&&inventory_trace::enabled.load(std::memory_order_relaxed)){
            const auto packet=reinterpret_cast<Address>(event);
            Id item{};std::int16_t count{};std::uint32_t tag{};
            if(!mem::Read(packet+0x128,count)||count<1||count>16||
               !mem::Read(packet+0x34,tag)||tag!=7||!mem::Read(packet+0x28,item))item=0;
            inventory_trace::suppressed.Add(GetTickCount64(),item,receiver.copy.slot,
                                            receiver.copy.generation,site==pins::New);
        }
        SetLastError(error);
        if(copy)return;
    }
    next(router,target,event);
}
}
