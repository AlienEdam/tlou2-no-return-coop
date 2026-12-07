#pragma once
#include "enemies.hpp"
#include "guest_hit_owners.hpp"

namespace standalone::peer_death_damage {
namespace mem=native_join::native;
using Id=std::uint64_t;
using Receipt=encounter_join::PeerDeathDamage;
using Pin=encounter_start_pin::Target;
inline constexpr std::uintptr_t Amount=0x2affea8,DebitMethod=0x1d4fbb0,CurrentHp=0x1fec030,MaxHp=0x1fec2c0;
inline constexpr std::uintptr_t Services=0x1270a80,FindProcess=0x4a8d90;
inline constexpr std::array Pins{
    Pin{"npc-alive script ID lookup",0x6304c1,66,0x8743a077bb68cd02ULL},
    Pin{"service lookup",Services,14,0xa5a5ddf8cfb071fcULL},
    Pin{"process registry lookup",FindProcess,760,0xf0d043dc640727e2ULL},
    Pin{"NPC health debit",DebitMethod,65,0x6e5f7965137648f2ULL},
    Pin{"NPC current HP",CurrentHp,149,0x8f053e39976b60a1ULL},
    Pin{"NPC maximum HP",MaxHp,10,0xf97e1b226db3544cULL}
};
inline bool Verify(std::uintptr_t base){
    float amount{};
    if(!mem::Read(base+Amount,amount)||amount!=10000.f)return false;
    if(!std::all_of(Pins.begin(),Pins.end(),[&](const auto& pin){return enemies::Matches(base,pin);}))return false;
    return tw_player_locator::MatchImagePointers(base,[&](std::uintptr_t image){
        std::uintptr_t fn{};
        for(auto table:enemy_death::retail::Classes)
            if(!mem::Read(base+table+0x12f0,fn)||fn!=image+DebitMethod)return false;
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
inline bool Invoke(std::uintptr_t base,std::uintptr_t body,float amount,int& after){
    using Debit=int(__fastcall*)(std::uintptr_t,float,std::uint8_t,std::uint8_t,std::uint8_t);
    __try{after=reinterpret_cast<Debit>(base+DebitMethod)(body,amount,0,1,0);return true;}
    __except(NR_FREEZE_FILTER(110, r15_context::NativeException(GetExceptionCode()))){return false;}
}
template<class Current,class Attempt,class Abandon> bool Apply(std::uintptr_t base,const Target& target,Current current,Receipt& receipt,Attempt attempt,Abandon abandon){
    if(!Supported(base,target)||!current()||!target.Same())return false;
    std::uintptr_t healthTable{},hp{},max{};float amount{};
    if(!mem::Read(target.component,healthTable)||!healthTable||
       !mem::Read(healthTable+0xb8,hp)||!mem::Read(healthTable+0xc8,max)||
       !tw_player_locator::MatchImagePointers(base,[&](auto image){return hp==image+CurrentHp&&max==image+MaxHp;})||
       !mem::Read(base+Amount,amount)||!std::isfinite(amount)||amount<=0.f)return false;
    const auto before=ReadHp(base,target.component);
    std::uintptr_t tableAgain{};
    if(before<=0||!current()||!target.Same()||!mem::Read(target.component,tableAgain)||tableAgain!=healthTable)return false;
    if(!attempt())return false;
    if(!target.Same()){abandon();return false;}
    const enemies::HealthScope mirror(target.actor.id);
    // The confirmed-death helper marks the resolved NPC before the health call.
    mem::Write(target.body+0x32,std::uint8_t{1});
    int after{};
    if(!Invoke(base,target.body,amount,after))return false;
    receipt={amount,before,target.Same()?std::optional<int>{after}:std::nullopt};
    return true;
}
template<class Current> bool Apply(std::uintptr_t base,const Target& target,Current current,Receipt& receipt){
    return Apply(base,target,current,receipt,[]{return true;},[]{});
}
}
