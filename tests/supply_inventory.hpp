#pragma once
#include "world_loot.hpp"
#include "owner_equipment.hpp"
#include <fstream>
#include <iterator>

namespace supply_inventory_tests {
using namespace world_loot_tests;
namespace supply=w::supply;
namespace trace=standalone::inventory_trace;
inline Ptr frameAddress{};
inline bool Has(unsigned slot){return slot==6;}
inline void Get(unsigned,Ptr* frame){*frame=frameAddress;}
inline void Physical(){
    namespace eq=standalone::equipment;
    using Actor=r256_owner_equipment_tests::Actor;
    Actor a(trace::Brick,true);
    eq::upgrade_native::Head head{2,8,Actor::table};
    a.memory.Put(Actor::inv+0x10,head);
    a.memory.Put(Actor::table,trace::Brick);a.memory.Put(Actor::table+0x10,1);
    a.memory.Put(Actor::table+0x28,native_join::native::Handle{});
    a.memory.Put(Actor::table+0x38,trace::Bottle);a.memory.Put(Actor::table+0x48,0);
    trace::Owner before;
    Need(eq::physical_trace::ReadRows(a.memory,Actor::inv,before)&&before.brick==1&&!before.materialized[0]&&
         !before.bottle&&before.count==2,"stock count can occupy the slot without a live brick handle");
    a.memory.Put(Actor::table+0x10,0);a.memory.Put(Actor::inv+0x48+0x28,Id{989});
    trace::Owner after;
    Need(eq::physical_trace::ReadRows(a.memory,Actor::inv,after)&&after.slots[1]==989&&!after.brick&&!after.bottle,
         "empty throwable and changed second-slot assignment are independently observable");
    trace::Journal<trace::Owner,2> ring;
    ring.Add(1,before,true);ring.Add(2,before,true);ring.Add(3,after,true);
    ring.Add(4,before,true);
    std::ostringstream out;ring.Write(out,[](auto&,const auto&){});
    Need(out.str().find("\"overwritten\":1")!=std::string::npos&&out.str().find("\"ms\":3")!=std::string::npos,
         "a bounded history counts eviction without duplicating identical observations");
    std::puts("PASS r388 physical throwable quantities, absent handles and second holster assignment across travel");
}
inline void Supply(){
    Need(supply::Witness(0xa2,supply::Ammo[0],0x305051c,l::Domain("spawn-entity-at"),l::Domain("grp-lockbox-ammo-pickups"))&&
         !supply::Witness(0xa2,supply::Materials[1],0x305051c,l::Domain("spawn-entity-at"),l::Domain("grp-lockbox-ammo-pickups")),
         "a stock ingredient cannot attest an ammunition call");
    const auto previousGame=native_join::native::game,previousImage=n::image;
    const auto previousData=n::stockData;const auto previousTake=n::stockPickup;
    const auto previousPose=n::stockPose;
    n::image=0x140000000;n::stockData=Init;n::stockPickup=Take;n::stockPose=f::Pose;
    fixture::Body physical(900,12),replica(901,13);
    alignas(16) std::array<Id,4> seats{};physical.Bind(At(seats),0);replica.Bind(At(seats),16);
    native_join::native::game=At(seats)-0x41227b0;
    wchar_t input[32768]{};
    const auto length=GetEnvironmentVariableW(L"NR_SUPPLY_DROP_STOCK",input,static_cast<DWORD>(std::size(input)));
    Need(length<std::size(input),"stock archive path fits the Windows path buffer");
    std::vector<char> module;
    if(length){
        std::ifstream file(input,std::ios::binary);module.assign(std::istreambuf_iterator<char>(file),{});
        Need(module.size()>0x2f70,"archived Assault supply script available");
    }
    for(bool ammunition:{true,false})for(bool host:{true,false}){
        Link(host);
        Need(!l::catalog.Personal(),"ordinary r385 loot offer keeps shared claims");
        auto offer=l::Encode(f::Signer(),{l::Type::PersonalOffer,{},f::peers,!host});
        l::Receive(f::Signer(),offer);Need(l::catalog.Personal(),"signed per-player support");
        const auto name=ammunition?supply::Ammo[2]:supply::Materials[1];
        Object item(802,4,0,false,name);
        Args a{host?hostRoll:guestRoll,l::Scavenge};
        supply::Spawn from{f::room,f::peers,name};
        if(!module.empty()){
            std::array<Id,12> fn{};std::array<Id,3> frame{};std::array<Id,3> args{name,17,0};
            std::memcpy(fn.data(),module.data()+0x1560,80);
            fn[0]=reinterpret_cast<Id>(module.data()+0x15b0);fn[1]=reinterpret_cast<Id>(module.data()+0x2d78);
            frame[0]=ammunition?0xa2:0x1ff;frame[1]=At(fn);frameAddress=At(frame);
            from=supply::Begin(args.data(),Has,Get);Need(from.spawner==name,"real stock script and post-call PC");
            ++frame[0];Need(!supply::Begin(args.data(),Has,Get).spawner,"next VM instruction cannot claim a spawn");
        }
        if(host)supply::producing=&from;
        else{Id returned=802;supply::End(from,true,&returned);}
        std::array<Id,2> storage{};n::DataInit(item.p(),At(storage),At(a.frame.bytes));supply::producing=nullptr;
        Frame();
        auto binding=n::Lookup(n::ident::BodyOf(item.p()));
        Need(binding.origin.family==n::Family::Personal&&!binding.key.Valid()&&l::catalog.Rows().empty(),
             "synchronous and deferred stock crate contents stay outside host rolls and claims");
        bool result=true;const auto priorAwards=awards;
        Need(n::Intercept(At(item.control),seats.data()+2,0,&result)&&!result&&awards==priorAwards,
             "the replica cannot collect local crate contents");
        Need(n::Intercept(At(item.control),seats.data(),0,&result)&&awards==priorAwards+1&&
             lastAward==(host?hostRoll.item:guestRoll.item)&&w::book.History().empty(),
             "each physical seat receives its own stock roll once with no peer retirement");
        w::Link({}, {},host,false,false,true);Frame();
    }
    n::stockData=previousData;n::stockPickup=previousTake;n::stockPose=previousPose;
    n::image=previousImage;native_join::native::game=previousGame;
    std::puts("PASS r388 signed Assault supply-drop rewards remain collectible by both physical seats");
}
inline void Run(){Physical();Supply();}
}
