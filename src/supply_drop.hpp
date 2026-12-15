#pragma once
#include "world_resources_wire.hpp"
#include "inventory_trace.hpp"
#include "retail_pins.hpp"
#include "lib/join-run/native_memory.hpp"

namespace standalone::world_resources::supply {
using loot::Domain;
constexpr std::array<Id,4> Ammo{Domain("item-pickup-random-ammo-1"),Domain("item-pickup-random-ammo-2"),
    Domain("item-pickup-random-ammo-3"),Domain("item-pickup-random-ammo-4")};
constexpr std::array<Id,4> Materials{Domain("item-pickup-random-ingredient-1"),Domain("item-pickup-random-ingredient-2"),
    Domain("item-pickup-random-ingredient-3"),Domain("item-pickup-random-ingredient-4")};
struct Spawn {Room room{};Pair pair{};Id spawner{},process{};bool observed{},box{};};
inline thread_local Spawn* producing{};
inline std::array<Spawn,32> pending{};
inline unsigned cursor{};
inline std::atomic<Id> matched{},deferred{},overflow{};
inline bool Current(const Spawn& s){
    return s.spawner&&activeRoom&&book.World()==s.room&&book.Peers()==s.pair;
}
inline bool Witness(unsigned pc,Id spawner,Id opcode,Id spawnName,Id group){
    const auto& members=pc==0xa2?Ammo:Materials;
    return (pc==0xa2||pc==0x1ff)&&opcode==0x0305051c&&spawnName==Domain("spawn-entity-at")&&
        group==(pc==0xa2?Domain("grp-lockbox-ammo-pickups"):Domain("grp-lockbox-craft-mats-pickups"))&&
        std::find(members.begin(),members.end(),spawner)!=members.end();
}
template<class Has,class Get> Spawn Begin(const Id* args,Has has,Get get){
    namespace mem=native_join::native;
    Id spawner{};
    if(!args||!mem::Read(reinterpret_cast<Id>(args),spawner)||!has||!get||!has(6))return {};
    Id frame{},lambda{},code{},pool{},opcode{},name{},group{},marker{},kind{};
    unsigned pc{},count{};get(6,&frame);
    if(!frame||!mem::Read(frame,pc)||(pc!=0xa2&&pc!=0x1ff&&pc!=0x14)||!mem::Read(frame+8,lambda)||!lambda||
       !mem::Read(lambda,code)||!code||!mem::Read(lambda+8,pool)||!pool||
       !mem::Read(lambda+0x10,kind)||kind!=Domain("function")||
       !mem::Read(lambda+0x28,marker)||marker!=0xdeadbeef1337f00dULL||
       !mem::Read(lambda+0x34,count)||!mem::Read(code+8ULL*(pc-1),opcode))return {};
    if(pc==0x14){
        if(!inventory_trace::enabled||count!=0x1a||opcode!=0x302021c||!pin_match::Strict(code,0x1a*8,0x1dc3a234a8e185c7ULL)||
           !mem::Read(pool+2*8,name)||name!=Domain("spawn-entity-at"))return {};
        std::unique_lock lock(mutex,std::try_to_lock);
        if(!lock||!activeRoom)return {};
        return {book.World(),book.Peers(),spawner,0,false,true};
    }
    if(count!=0x2f9||!mem::Read(pool+19*8,name)||!mem::Read(pool+(pc==0xa2?20:51)*8,group)||
       !Witness(pc,spawner,opcode,name,group)||
       !pin_match::Strict(code,0x2f9*8,0xb1580b92ce6bbe5dULL))return {};
    std::lock_guard lock(mutex);
    if(!activeRoom||!book.Online()||!loot::catalog.Personal())return {};
    ++matched;return {book.World(),book.Peers(),spawner};
}
inline void FullResult(Id item,Id* result){
    if(!inventory_trace::enabled||!inventory_trace::Throwable(item))return;
    Id answer{};
    if(!result||!native_join::native::Read(reinterpret_cast<Id>(result),answer)||answer>1)return;
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock){++inventory_trace::fullQueryRoomBusy;return;}
    const auto& room=book.World();
    inventory_trace::Resource row{{room.node,room.sub,room.start},inventory_trace::Action::FullQuery};
    row.item=item;row.result=static_cast<int>(answer);row.host=book.Host();
    inventory_trace::queries.Add(GetTickCount64(),row,true);
}
// Called under the resource mutex. Match the same stock source, including after
// the VM has returned. A coincident position or an ordinary pickup never suffices.
inline bool Claim(Id spawner,Id process){
    if(!spawner)return false;
    if(producing&&Current(*producing)&&producing->spawner==spawner&&!producing->observed){
        producing->observed=true;return true;
    }
    for(auto& s:pending)if(process&&s.process==process&&s.spawner==spawner&&Current(s)){
        s={};++deferred;return true;
    }
    return false;
}
inline void End(Spawn s,bool ok,Id* result){
    if(s.observed||!ok||!result||!native_join::native::Read(reinterpret_cast<Id>(result),s.process)||!Named(s.process))return;
    std::unique_lock lock(mutex,std::defer_lock);
    if(s.box){if(!lock.try_lock())return;}else lock.lock();
    if(!Current(s))return;
    if(s.box){
        inventory_trace::Resource row{{s.room.node,s.room.sub,s.room.start},inventory_trace::Action::SupplyBoxSpawn};
        row.body=s.process;row.spawner=s.spawner;row.host=book.Host();
        inventory_trace::actions.Add(GetTickCount64(),row,false);
        return;
    }
    auto slot=std::find_if(pending.begin(),pending.end(),[](const Spawn& p){return !Current(p);});
    if(slot==pending.end()){slot=pending.begin()+cursor++%pending.size();++overflow;}
    *slot=s;
}
}
