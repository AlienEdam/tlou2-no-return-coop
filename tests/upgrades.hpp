#pragma once
#include "../src/equipment_native.hpp"
#include <map>
#include <stdexcept>

namespace r257_upgrades {
namespace eq=standalone::equipment;
namespace up=eq::upgrade_native;
namespace oi=eq::owner_inventory;
using Id=std::uint64_t;
using Handle=native_join::native::Handle;
inline constexpr Id Stick=0xcae096b9f46d66d0ULL,Beretta=0x226cdcf298320a8cULL,Revolver=0x21d2b5c6f7ea3877ULL;
inline void Check(bool pass,const char* why){if(!pass)throw std::runtime_error(why);}
struct Memory {
    std::map<std::uintptr_t,std::vector<std::uint8_t>> words;
    template<class T> void Put(std::uintptr_t at,T value){auto& bytes=words[at];bytes.resize(sizeof(T));std::memcpy(bytes.data(),&value,sizeof(T));}
    template<class T> bool operator()(std::uintptr_t at,T& value)const{
        const auto i=words.find(at);if(i==words.end()||i->second.size()!=sizeof(T))return false;
        std::memcpy(&value,i->second.data(),sizeof(T));return true;
    }
};
struct Fixture {
    static constexpr std::uintptr_t base=0x10000000,types=0x90000;
    static constexpr std::array<std::uintptr_t,2> actors{0x10000,0x18000},inventories{0x30000,0x34000},entries{0x40000,0x41000};
    static constexpr std::array<Handle,2> seats{{{0x20000,10},{0x20100,11}}};
    Memory memory;
    up::Routes routes;
    Fixture(){
        for(unsigned i=0;i<2;++i){
            memory.Put(base+0x41227b0+16*i,seats[i]);memory.Put(seats[i].slot+8,actors[i]);
            memory.Put(actors[i]+0x94,seats[i].generation);memory.Put(actors[i]+0xc,std::uint8_t{0});
            memory.Put(actors[i]+0x2ec8,inventories[i]);memory.Put(inventories[i],base+eq::InventoryVtable);
            memory.Put(inventories[i]+0x10,up::Head{2,6,entries[i]});
        }
        memory.Put(base+0x4194b68,1u);memory.Put(types+0x28,Id{2});
        for(unsigned i=0;i<16;++i)memory.Put(base+up::ProfileRva+16*i,Id{});
        routes.local=seats[0];routes.partner=seats[1];routes.localActor=actors[0];routes.partnerActor=actors[1];
        routes.localInventory=inventories[0];routes.partnerInventory=inventories[1];routes.lease=99;routes.until=300;
        routes.current=[](Id serial){return serial==99;};
    }
    up::Item Add(unsigned seat,unsigned idx,Id id,bool materialized,Id bits=0){
        up::Item row{id,{},0,idx};const auto at=entries[seat]+idx*0x38;
        if(materialized){
            row.handle={0x50000+seat*0x1000u+idx*0x20u,30+seat*4+idx};row.object=0x60000+seat*0x10000u+idx*0x2000u;
            memory.Put(row.handle.slot+8,row.object);memory.Put(row.object+0x94,row.handle.generation);
            memory.Put(row.object+0x80,row.handle.slot);memory.Put(row.object+0x40,types);memory.Put(row.object+0xc,std::uint8_t{0});
            memory.Put(row.object+0x840,id);memory.Put(row.object+up::InstanceMask,bits);
        }
        memory.Put(at,id);memory.Put(at+0x28,row.handle);return row;
    }
};
inline void Run(){
    Fixture f;
    const auto own=f.Add(0,0,Stick,true),remote=f.Add(1,0,Stick,true,1);
    const auto unloaded=f.Add(0,1,Beretta,false);f.Add(1,1,Revolver,true);
    f.memory.Put(f.base+up::ProfileRva,Beretta);f.memory.Put(f.base+up::ProfileRva+8,Id{17});
    f.routes.count=1;f.routes.items[0]=remote;
    auto uncertain=[](const up::Item&){return false;};
    auto word=[&](const up::Item& item,Id& out){return oi::OwnerWordFrom(f.memory,f.base,item,out,[](auto){return std::uintptr_t{};},uncertain);};
    auto page=oi::Capture(f.memory,f.base,f.seats[0],f.actors[0],word);
    Check(page.Sane()&&page.count==2&&page.Find(Stick)->upgradesKnown&&page.Find(Stick)->upgrades==0,"local board has its own stock mask");
    Check(page.Find(Beretta)->upgradesKnown&&page.Find(Beretta)->upgrades==17,"stowed and unmaterialized pickup reads its own existing profile before first draw");
    Check(!oi::ReadyToRemove(page,Beretta,{true,0},{true,false,false,0,0})&&oi::ReadyToRemove(page,Revolver,{true,0},{true,false,false,0,0}),"retire only absent inventory, including unworn items");
    Check(!oi::ReadyToRemove(page,Revolver,{true,Revolver},{true,false,false,0,0})&&!oi::ReadyToRemove(page,Revolver,{true,0},{true,false,false,Revolver,0})&&
        !oi::ReadyToRemove(page,Revolver,{true,0},{true,true,false,0,0})&&!oi::ReadyToRemove(page,eq::HealthKit,{true,0},{true,false,false,0,0}),"defer removal during draw, in the hand, and for active healing");
    auto pending=unloaded;pending.handle={0xaff00,8};Id got{};
    Check(!word(pending,got),"a stale object handle cannot borrow the save-slot mask");
    f.memory.Put(f.base+up::ProfileRva,Stick);f.memory.Put(f.base+up::ProfileRva+8,Id{1});
    Check(oi::OwnerWordFrom(f.memory,f.base,own,got,[&](auto){return f.base+up::ProfileRva+8;},uncertain)&&got==1,"the physical owner's profile-backed real item reads from the selected profile slot");
    Check(oi::OwnerWordFrom(f.memory,f.base,own,got,[&](auto){return own.object+up::InstanceMask;},uncertain)&&got==0,"per-instance stock getter branch on the same weapon ID is respected");
    Check(!oi::OwnerWordFrom(f.memory,f.base,own,got,[&](auto){return remote.object+up::InstanceMask;},uncertain),"reject an unrelated mask returned during teardown");
    auto noSaved=[&](const up::Item& row,bool instanceOnly){return oi::OwnerWordFrom(f.memory,f.base,row,got,[](auto){return std::uintptr_t{};},[&](const auto&){return instanceOnly;});};
    f.memory.Put(f.base+up::ProfileRva,Id{});
    f.memory.Put(own.object+up::InstanceMask,Id{1});
    Check(!noSaved(own,false)&&noSaved(own,true)&&got==1,"an unallocated save must not turn a pending gun mask into an upgrade; an instance-only blade is immediately known");
    for(unsigned i=0;i<16;++i)f.memory.Put(f.base+up::ProfileRva+16*i,Id{19+i});
    Check(noSaved(own,false)&&got==1,"a full native save table falls back to an object's construction mask");
    f.memory.Put(f.base+up::ProfileRva,Id{});f.memory.Put(own.object+up::InstanceMask,Id{});
    Check(noSaved(own,false)&&got==0,"an unallocated save and a plain instance agree on zero");
    auto route=[&](std::uintptr_t ptr,Id at){return up::PartnerMask(f.memory,f.base,f.routes,ptr,at);};
    Check(route(remote.object,250)==remote.object+up::InstanceMask&&!route(own.object,250)&&!route(remote.object,300),"same-ID local saves remain native; expired partner render data is revoked");
    f.memory.Put(f.entries[0]+0x28,remote.handle);Check(!route(remote.object,250),"exclude any item appearing in seat zero");f.memory.Put(f.entries[0]+0x28,own.handle);
    f.memory.Put(remote.object+0x94,remote.handle.generation+1);Check(!route(remote.object,250),"handle recycling invalidates prior renderer routing");f.memory.Put(remote.object+0x94,remote.handle.generation);
    f.memory.Put(f.base+0x41227b0+16,f.seats[0]);Check(!route(remote.object,250),"partner seat replacement falls back to stock");f.memory.Put(f.base+0x41227b0+16,f.seats[1]);
    f.routes.lease=100;Check(!route(remote.object,250),"discard superseded leases");
    for(Id t=1000;t<3000;t+=125)Check(oi::RetainedUntil(true,page,page,t+240,t)==t+240,"independently fresh signed inventory retains a known blade throughout an unknown hand");
    auto changed=page;changed.items[0].upgrades=0;
    Check(!oi::RetainedUntil(true,page,changed,3500,3200)&&!oi::RetainedUntil(false,page,page,3500,3200)&&
        !oi::RetainedUntil(true,page,page,3200,3200),"changed inventory, lost authority and expired inventory revoke isolated render state");
    eq::OwnedWeapon plain{Stick,0,true},unknown{Stick,0,false},bladed{Stick,1,true};
    Check(oi::RetainItem(&bladed,1)&&oi::RetainItem(&unknown,1)&&oi::RetainItem(&bladed,1)&&!oi::RetainItem(&plain,1)&&!oi::RetainItem(nullptr,1),
        "known to unknown to known preserves the partner's blades; an actual removal or downgrade revokes that render route");
    eq::Inventory needs;needs.Add({Stick,0,true});needs.Add({Revolver,0,true});needs.Add({Beretta,0,true});needs.valid=true;
    unsigned cursor=0,probes=0;
    auto resident=[&](Id id){++probes;return id==Stick;};
    Check(oi::ReadyGrant(needs,cursor,[](unsigned){return true;},resident)==needs.count&&probes==2&&
        oi::ReadyGrant(needs,cursor,[](unsigned){return true;},resident)<needs.count&&probes==3,
        "two cold plans cannot starve a later ready pickup or synchronously request any model");
    const auto* blade=eq::FindUpgradePlan(Stick);const auto* gun=eq::FindUpgradePlan(Beretta);
    Check(blade&&blade->count==1&&blade->bundles[0]==native_join::menu::Sid("melee-upgrade")&&gun&&gun->count==5&&eq::AllowedUpgradeMask(Revolver)==0,"stock per-weapon bundle ordering");
    Id dirty=0,levels=0;unsigned gates{};
    auto set=[&](unsigned n,bool on){if(on)levels|=1ULL<<n;else levels&=~(1ULL<<n);return true;};
    Check(!oi::ReconcileBundles(*gun,0,17,dirty,[&]{return ++gates==1;},set)&&dirty==1&&levels==1,"remember partially applied levels if a peer changes during a two-bundle update");
    Check(oi::ReconcileBundles(*gun,0,0,dirty,[]{return true;},set)&&levels==0,"new zero snapshot repairs a previous uncommitted level");
    dirty=0;Check(oi::ReconcileBundles(*blade,0,1,dirty,[]{return true;},set)&&levels==1,"blade add");
    dirty=0;Check(oi::ReconcileBundles(*blade,1,0,dirty,[]{return true;},set)&&levels==0,"blade removal");
    alignas(16) std::array<std::uint64_t,0x900/8> instance{};auto& mask=instance[up::InstanceMask/8];mask=0x100;
    const auto object=reinterpret_cast<std::uintptr_t>(instance.data());
    Check(oi::CommitMask(object,0x100,1,1)&&mask==0x101&&!oi::CommitMask(object,0x100,1,0)&&mask==0x101&&
        oi::CommitMask(object,0x101,1,0)&&mask==0x100,"atomic instance commit preserves other bits and rejects concurrent changes");
    std::puts("PASS r257 owned pickups, isolated render masks, native blade tiers and recoverable upgrade changes");
}
}
