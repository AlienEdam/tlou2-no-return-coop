#pragma once
#include "equipment_inventory.hpp"
#include "equipment_observation.hpp"
#include "tw_player_inputs.hpp"
#include <memory>

namespace standalone::equipment::upgrade_native {
using Pin=tw_player_inputs::detail::Pin;
#include "equipment_upgrade_pins.inl"
inline constexpr std::uintptr_t ProfileRva=0x4120690,InstanceMask=0x878;
inline bool Verify(std::uintptr_t base){
    return std::all_of(Pins.begin(),Pins.end(),[&](const Pin& p){return tw_player_inputs::detail::Matches(base,p);});
}
struct Head {
    std::uint32_t count{},capacity{};
    std::uintptr_t entries{};
    bool operator==(const Head&)const=default;
};
struct Item {
    GearId id{};
    mem::Handle handle{};
    std::uintptr_t object{};
    unsigned index{};
    bool operator==(const Item&)const=default;
};
inline bool SameHandle(const mem::Handle& a,const mem::Handle& b){return a.slot==b.slot&&a.generation==b.generation;}
inline bool SaneHead(const Head& h){return h.count<=InventoryLimit&&h.count<=h.capacity&&(!h.count||Pointer(h.entries));}
template<class Read> bool Entry(Read& read,const Head& h,unsigned index,GearId& id,mem::Handle& handle){
    if(index>=h.count)return false;
    const auto at=h.entries+0x38*index;
    if(!read(at,id)||!read(at+0x28,handle))return false;
    handle.reserved=0;return true;
}
template<class Read> bool SameItem(Read& read,std::uintptr_t base,const Head& h,const Item& item){
    GearId id{};mem::Handle handle{};std::uintptr_t self{};std::uint8_t flags{};
    return item.object&&Entry(read,h,item.index,id,handle)&&id==item.id&&SameHandle(handle,item.handle)&&
        Live(read,handle.slot,handle.generation)==item.object&&read(item.object+0x80,self)&&self==handle.slot&&
        read(item.object+0xc,flags)&&!(flags&1)&&IsWeapon(read,base,item.object)&&read(item.object+0x840,id)&&id==item.id;
}
template<class Read> bool Excludes(Read& read,const Head& local,const Item& item){
    // Even a corrupt duplicate entry under a different ID must preserve the owner's item.
    for(unsigned i=0;i<local.count;++i){
        mem::Handle h{};
        if(!read(local.entries+0x38*i+0x28,h)||SameHandle(h,item.handle))return false;
    }
    return true;
}
struct Routes {
    std::uint64_t lease{},until{};
    Inventory inventory{};
    mem::Handle local{},partner{};
    std::uintptr_t localActor{},partnerActor{},localInventory{},partnerInventory{};
    unsigned count{};
    std::array<Item,InventoryLimit> items{};
    bool (*current)(std::uint64_t){};
};
template<class Read> bool HasSeats(Read& read,std::uintptr_t base,const Routes& r,Head& local,Head& partner){
    auto seat=[&](unsigned index,mem::Handle expected,std::uintptr_t actor,std::uintptr_t inventory,Head& head){
        mem::Handle got{};std::uintptr_t gotInv{},table{};std::uint8_t flags{};
        return read(base+0x41227b0+16*index,got)&&SameHandle(got,expected)&&Live(read,got.slot,got.generation)==actor&&
            read(actor+0xc,flags)&&!(flags&1)&&read(actor+0x2ec8,gotInv)&&gotInv==inventory&&
            read(inventory,table)&&table==base+0x2cb9600&&read(inventory+0x10,head)&&SaneHead(head);
    };
    return r.localActor&&r.partnerActor&&r.localActor!=r.partnerActor&&r.localInventory!=r.partnerInventory&&
        seat(0,r.local,r.localActor,r.localInventory,local)&&seat(1,r.partner,r.partnerActor,r.partnerInventory,partner);
}
template<class Read> bool IsPartnerItem(Read& read,std::uintptr_t base,const Routes& routes,const Item& row){
    Head local{},partner{};
    return HasSeats(read,base,routes,local,partner)&&SameItem(read,base,partner,row)&&Excludes(read,local,row);
}
template<class Read> std::uintptr_t PartnerMask(Read& read,std::uintptr_t base,const Routes& routes,std::uintptr_t weapon,std::uint64_t now){
    if(!weapon||now>=routes.until||!routes.current||routes.count>routes.items.size())return 0;
    for(unsigned i=0;i<routes.count;++i){
        const auto& item=routes.items[i];
        if(item.object==weapon&&routes.current(routes.lease)&&IsPartnerItem(read,base,routes,item))return weapon+InstanceMask;
    }
    return 0;
}
using Getter=std::uint64_t*(__fastcall*)(std::uintptr_t);
inline Getter original{};
inline std::atomic<std::shared_ptr<const Routes>> published{};
// The display copy is deliberately absent from both inventories. Keep the
// renderer on its instance word even when the same ID is in a local profile.
// Publish a stable slot, never a cached body address. Only the serialized
// actor callback writes the route. A racing reader declines a torn snapshot.
struct DisplayRoute {
    std::atomic<GearId> version{},process{};
    std::atomic<std::uintptr_t> slot{};
    std::atomic<unsigned> generation{};
    void Set(std::uintptr_t entry=0,unsigned gen=0,GearId id=0){
        ++version;slot=entry;generation=gen;process=id;++version;
    }
    template<class Read> bool Matches(Read& read,std::uintptr_t object)const{
        const auto before=version.load(),entry=slot.load();
        if(!entry||!object||(before&1))return false;
        const auto gen=generation.load();
        std::uintptr_t self{};GearId id{};std::uint8_t flags{};
        return Live(read,entry,gen)==object&&read(object+0x80,self)&&self==entry&&
            read(object+0xc0,id)&&id&&id==process.load()&&read(object+0xc,flags)&&!(flags&1)&&
            Live(read,entry,gen)==object&&version.load()==before;
    }
};
inline DisplayRoute displayRoute;
inline std::uint64_t* __fastcall GetMask(std::uintptr_t weapon){
    Reader displayRead;
    if(displayRoute.Matches(displayRead,weapon))return reinterpret_cast<std::uint64_t*>(weapon+InstanceMask);
    const auto routes=published.load(std::memory_order_acquire);
    if(routes){
        Reader read;
        const auto word=PartnerMask(read,mem::game,*routes,weapon,GetTickCount64());
        if(word)return reinterpret_cast<std::uint64_t*>(word);
    }
    return original(weapon);
}
inline bool Install(std::uintptr_t base){
    return Verify(base)&&MH_CreateHook(reinterpret_cast<void*>(base+Pins[0].rva),
        reinterpret_cast<void*>(&GetMask),reinterpret_cast<void**>(&original))==MH_OK;
}
}
