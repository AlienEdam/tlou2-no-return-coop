#pragma once
#include "enemy_shots.hpp"
#include "lib/join-run/native_memory.hpp"

namespace standalone::enemy_shots {
namespace mem=native_join::native;
// No stock pointer, object handle or bound locator is serialized. The native handles and the guest's in-hand weapon
// always belong to the receiving process.
struct alignas(32) Parameters {
    std::array<std::uint8_t,0x160> bytes{};
    template<class T> T Get(std::size_t offset)const{T v{};std::memcpy(&v,bytes.data()+offset,sizeof(v));return v;}
    template<class T> void Put(std::size_t offset,const T& value){std::memcpy(bytes.data()+offset,&value,sizeof(value));}
};
template<class Resolve,class Root>
inline bool ReadShot(const Parameters& local,Id weapon,std::uintptr_t source,std::uint32_t generation,
                     const std::array<std::uintptr_t,2>& hostSeats,Resolve resolve,Root root,Shot& shot,Gate* why=nullptr,const std::optional<Launch>& launch={}){
    const auto shooter=local.Get<mem::Handle>(0x40),target=local.Get<mem::Handle>(0x50),tracking=local.Get<mem::Handle>(0x100);
    if(resolve(shooter)!=source||shooter.generation!=generation){if(why)*why=Gate::SourceHandle;return false;}
    shot.launch=launch;
    const auto targetBody=resolve(target);
    shot.weapon=weapon;
    shot.player=targetBody==hostSeats[0]?Player::Host:targetBody==hostSeats[1]?Player::Guest:Player::World;
    shot.hasAim=local.Get<std::uint8_t>(0x10)!=0;shot.hasDirection=local.Get<std::uint8_t>(0x30)!=0;
    if(shot.hasAim)shot.aim=local.Get<Vec>(0);
    if(shot.hasDirection)shot.direction=local.Get<Vec>(0x20);
    if(shot.hasAim&&shot.player==Player::Guest){
        if(const auto at=root(targetBody)){shot.anchor=*at;shot.hasAnchor=true;}
    }
    shot.trackTarget=shot.player!=Player::World&&tracking.slot&&resolve(tracking)==targetBody;
    shot.counts=local.Get<decltype(shot.counts)>(0x60);shot.tuning=local.Get<decltype(shot.tuning)>(0x68);
    shot.flags=local.Get<std::uint32_t>(0x88)&0x1ffff;
    if(shot.Valid())return true;
    if(why)*why=Gate::ShotFields;return false;
}
// The host fires before it hears about the guest's strike. The late shot would
// come from an enemy that is already in this player's melee move.
template<class Handle> bool OwnMelee(const std::array<Handle,2>& roles,const Handle& self,const Handle& shooter){
    const auto same=[](const Handle& a,const Handle& b){return a.slot&&a.slot==b.slot&&a.generation==b.generation;};
    return (same(roles[0],self)&&same(roles[1],shooter))||(same(roles[1],self)&&same(roles[0],shooter));
}
inline std::optional<Launch> Restore(Parameters& params,const Shot& shot,const Vec& aim,mem::Handle shooter,mem::Handle target){
    params.Put(0x40,shooter);params.Put(0x50,target);params.Put(0x100,shot.trackTarget?target:mem::Handle{});
    params.Put(0x10,static_cast<std::uint8_t>(shot.hasAim));
    params.Put(0x30,static_cast<std::uint8_t>(!shot.hasAim&&shot.hasDirection));
    if(shot.hasAim){params.Put(0,aim);params.Put(0xc,1.f);}
    if(!shot.hasAim&&shot.hasDirection){params.Put(0x20,shot.direction);params.Put(0x2c,0.f);}
    // Both optional locators can belong to an earlier use of this local gun.
    // An ordinary aimed bullet uses its explicit world point and current target.
    params.Put(0xa0,std::uint8_t{});params.Put(0x120,std::uint8_t{});
    params.Put(0x60,shot.counts);params.Put(0x68,shot.tuning);params.Put(0x88,shot.flags);
    return shot.launch;
}
// The stock assignment returns its destination. Check the actor and weapon again
// before the discharge, since the engine may have replaced either object.
template<class Current,class Copy,class Fire>
bool Issue(const Parameters& params,Current current,Copy copy,Fire fire){
    if(!current()||!copy(params)||!current())return false;
    fire();return true;
}
// Restore only the same live local weapon. A failed final recheck cannot fire.
template<class Arm,class Current,class Emit,class RestoreLatch>
bool WithLaunch(Arm arm,Current current,Emit emit,RestoreLatch restore){
    if(!current()||!arm())return false;
    const bool called=current()&&emit();
    if(current())restore();
    return called;
}
inline bool LocalPlayerContact(bool ordinary,bool paired,std::uintptr_t caller,unsigned attack,Id weapon){
    return ordinary&&paired&&caller==0x11a0af3&&attack==0&&weapon;
}
}
