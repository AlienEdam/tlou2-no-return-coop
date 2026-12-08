#pragma once
#include "enemies.hpp"
#include "guest_hit_owners.hpp"

namespace standalone::peer_death_damage {
namespace mem=native_join::native;
using Id=std::uint64_t;
using Receipt=encounter_join::PeerDeathDamage;
using Pin=encounter_start_pin::Target;
inline constexpr std::uintptr_t CurrentHp=0x1fec030,MaxHp=0x1fec2c0;
inline constexpr std::uintptr_t Services=0x1270a80,FindProcess=0x4a8d90;
inline constexpr std::array Pins{
    Pin{"npc-alive script ID lookup",0x6304c1,66,0x8743a077bb68cd02ULL},
    Pin{"service lookup",Services,14,0xa5a5ddf8cfb071fcULL},
    Pin{"process registry lookup",FindProcess,760,0xf0d043dc640727e2ULL},
    Pin{"positional lethal attack caller",0x64ca50,0x29f,0xc1909141bd72ad28ULL},
    Pin{"projectile specialization and dispatch ABI",0x924077,0x7f,0x6c601b29a073c8b7ULL},
    Pin{"stock weapon ID argument",0x92c742,0x5a,0x5df4ad6012c75bc3ULL},
    Pin{"stock wound count and first joint",0x3bbc95,0x7a,0xf1efd8a33909daeaULL},
    Pin{"stock NPC reaction tests projectile headshot bit",0x48bc7b,8,0x53b3f17644657f4aULL},
    Pin{"named body region lookup",0x3bbfc3,0x10,0xb5546e71074ab1c9ULL},
    Pin{"attack constructor",0x394c10,0xd7,0x7a3d718565962519ULL},
    Pin{"attack dispatch",0x395360,0x1f3,0xdcabfb3806bd3e96ULL},
    Pin{"attack destructor",0x395010,0xb,0xaf7e947a1067fa87ULL},
    Pin{"enable NPC ragdoll",0x64a290,0xe3,0x22da69732e1f0f94ULL},
    Pin{"NPC current HP",CurrentHp,149,0x8f053e39976b60a1ULL},
    Pin{"NPC maximum HP",MaxHp,10,0xf97e1b226db3544cULL}
};
inline bool Verify(std::uintptr_t base){
    if(!std::all_of(Pins.begin(),Pins.end(),[&](const auto& pin){return enemies::Matches(base,pin);}))return false;
    return tw_player_locator::MatchImagePointers(base,[&](std::uintptr_t image){
        std::uintptr_t fn{};
        const auto table=base+guest_combat::HealthVtable;
        return mem::Read(table+0xb8,fn)&&fn==image+CurrentHp&&mem::Read(table+0xc8,fn)&&fn==image+MaxHp;
    });
}
// The stock npc-alive? lookup accepts the script ID even while AI components are detached.
template<class Manager,class Find> inline std::uintptr_t Lookup(Id id,Manager manager,Find find){
    if(!id)return 0;
    const auto registry=manager(16,0);
    return registry?find(registry,id,7):0;
}
inline std::uintptr_t Resolve(std::uintptr_t base,Id id){
    using Manager=std::uintptr_t(__fastcall*)(int,int);
    using Find=std::uintptr_t(__fastcall*)(std::uintptr_t,Id,int);
    __try{return Lookup(id,reinterpret_cast<Manager>(base+Services),reinterpret_cast<Find>(base+FindProcess));}
    __except(NR_FREEZE_FILTER(108, r15_context::NativeException(GetExceptionCode()))){return 0;}
}
// A script ID may resolve to a new actor while the original infected's death is pending.
template<class ResolveBody,class ReadLife>
std::optional<encounter_join::EnemyReading> ReadHeldLife(Id id,std::uint32_t generation,ResolveBody resolve,ReadLife read){
    if(!id||!generation)return {};
    const auto body=resolve(id);
    const auto actor=guest_combat::Identify(body);
    if(actor.id!=id||actor.handle.generation!=generation)return {};
    const auto life=read(id);
    if(resolve(id)!=body||!actor.Matches(body))return {};
    return life;
}
struct Target {
    std::uintptr_t body{},table{},component{};
    guest_combat::Actor actor{};
    bool Same()const{
        std::uintptr_t klass{},hp{};std::uint8_t flags{};
        return actor.Matches(body)&&mem::Read(body,klass)&&klass==table&&mem::Read(body+0xc,flags)&&!(flags&1)&&
               mem::Read(body+0x610,hp)&&hp==component;
    }
};
inline Target Identify(std::uintptr_t body,Id id){
    Target target{};target.body=body;target.actor=guest_combat::Identify(body);
    if(!target.actor.id||target.actor.id!=id||!mem::Read(body,target.table)||!target.table||
       !mem::Read(body+0x610,target.component)||!target.component||!target.Same())return {};
    return target;
}
inline bool Supported(std::uintptr_t base,const Target& target){
    const auto& classes=enemy_death::retail::Classes;
    return std::find(classes.begin(),classes.end(),target.table-base)!=classes.end();
}
inline int ReadHp(std::uintptr_t base,std::uintptr_t component){
    using Get=int(__fastcall*)(std::uintptr_t);
    __try{return reinterpret_cast<Get>(base+CurrentHp)(component);}
    __except(NR_FREEZE_FILTER(109, r15_context::NativeException(GetExceptionCode()))){return -1;}
}
inline std::optional<int> ReadAfter(std::uintptr_t base,std::uintptr_t hp){
    using Get=int(__fastcall*)(std::uintptr_t);
    __try{return reinterpret_cast<Get>(base+CurrentHp)(hp);}
    __except(NR_FREEZE_FILTER(110, r15_context::NativeException(GetExceptionCode()))){return {};}
}
}
