#pragma once
#include <cmath>
#include <cstdint>
#include <optional>

namespace standalone::coop_revive_health {
enum class Exposure { None, ShamblerGas, Fire };
struct ExposureWindow {
    std::uint64_t at{},frame{};
    bool Current(std::uint64_t now,std::uint64_t currentFrame)const{
        // Event::Send may queue the health decision for the next simulation frame.
        return at&&frame&&now>=at&&now-at<=100&&currentFrame>=frame&&currentFrame-frame<=1;
    }
};
inline bool DepletedPrimary(int before,int after,bool actorDead,bool hasSecondary){
    return before>0&&after==0&&!actorDead&&hasSecondary;
}
inline bool OwnsDamageNotice(bool npc,std::uint64_t id,std::uintptr_t slot,unsigned generation,
        std::uint64_t victim,std::uintptr_t sender,unsigned senderGeneration){
    if(!id||!slot||!generation)return false;
    // Stock npc-died names the victim in argument zero. Its sender can be the
    // killer. player-died instead identifies the player by its sender handle.
    return npc?victim&&victim==id:sender==slot&&senderGeneration==generation;
}
enum class DeathFloor { Alive, Ineligible, Failed, Covered };
template<class Channel,class Current,class Dead,class Write> DeathFloor CoverPhysicalDeath(
        Channel& channel,std::uint64_t now,std::uint64_t binding,Current current,Dead dead,Write write){
    if(!current())return DeathFloor::Ineligible;
    const std::optional<bool> initial=dead();
    if(!initial)return DeathFloor::Ineligible;
    if(!*initial)return DeathFloor::Alive;
    bool attempted{};
    const bool covered=channel.CoverNativeDeath(now,binding,[&]{
        if(!current()||dead()!=true)return false;
        attempted=true;
        return write()&&dead()==false;
    });
    return covered?DeathFloor::Covered:attempted?DeathFloor::Failed:DeathFloor::Ineligible;
}
inline constexpr std::uintptr_t AcidAttackTable=0x2b1c318,FireAttackTable=0x2b1c328;
inline constexpr std::uint64_t AttackSymbol=0x41431f2bbdc5fd3dULL;

// The stock cloud and fire updates send exactly one borrowed AttackInfo parameter.
// Its concrete type and damage kind must agree before touching either player's HP.
template<class Read> Exposure ReadExposure(std::uintptr_t base,std::uintptr_t event,Read read){
    std::int16_t count{};std::uint16_t tag{};std::uintptr_t info{},table{};
    int kind{};float damage{};
    if(!base||!event||!read(event+0x128,count)||count!=1||!read(event+0x34,tag)||tag!=0x18||
       !read(event+0x28,info)||!info||!read(info,table)||
       (table!=base+AcidAttackTable&&table!=base+FireAttackTable)||!read(info+0x18,kind)||
       !read(info+0x40,damage)||!std::isfinite(damage)||damage<=0.f)return Exposure::None;
    if(table==base+AcidAttackTable&&kind==3)return Exposure::ShamblerGas;
    if(table==base+FireAttackTable&&kind==4)return Exposure::Fire;
    return Exposure::None;
}

// Retail can deliver nested events synchronously. An unrelated nested actor or
// event must never inherit its caller's authority to convert a native death.
template<class T> struct DeliveryScope {
    static inline thread_local const T* current{};
    const T* previous;
    explicit DeliveryScope(const T* next):previous(current){current=next;}
    ~DeliveryScope(){current=previous;}
    DeliveryScope(const DeliveryScope&)=delete;
    DeliveryScope& operator=(const DeliveryScope&)=delete;
    template<class Work> static auto Invoke(const T* next,Work&& work)->decltype(work()){
        const T* prior=current;current=next;
        __try{return work();}
        __finally{current=prior;}
    }
};
}
