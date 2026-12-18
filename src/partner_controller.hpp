// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "lib/join-run/native_memory.hpp"
namespace standalone::partner_collision::native {
namespace mem=native_join::native;
inline constexpr std::uintptr_t ControllerTable=0x2ca41e8;
inline bool PhysicalBody(std::uintptr_t actor){
    return mem::game&&actor&&mem::Player(0)==actor;
}
// Both decisions require the same two observations. A change between them
// cannot authorize either a physical exemption or a secondary write.
enum class Relation {Unknown,Physical,Separate};
template<class ReadSeat>
inline Relation Classify(std::uintptr_t controller,ReadSeat readSeat){
    if(!mem::game||!controller)return Relation::Unknown;
    const auto seat=readSeat(0);
    const auto local=mem::Resolve(seat);
    std::uintptr_t physical{},again{};
    if(!local||!mem::Read(local+0x50c0,physical)||!physical||
       readSeat(0)!=seat||mem::Resolve(seat)!=local||
       !mem::Read(local+0x50c0,again)||again!=physical)return Relation::Unknown;
    return physical==controller?Relation::Physical:Relation::Separate;
}
inline bool SeparateController(std::uintptr_t controller){
    return Classify(controller,mem::Seat)==Relation::Separate;
}
inline bool Typed(std::uintptr_t controller,std::uintptr_t actor,mem::Handle expected){
    std::uintptr_t table{},owned{},slot{},object{},actorTable{},scaleMethod{};std::uint32_t generation{};
    return controller&&actor&&mem::Read(actor+0x50c0,owned)&&owned==controller&&
        mem::Read(controller,table)&&table==mem::game+ControllerTable&&mem::Read(controller+0xb0,slot)&&slot==expected.slot&&
        mem::Read(controller+0xb8,generation)&&generation==expected.generation&&mem::Read(slot+8,object)&&object==actor&&
        mem::Read(actor,actorTable)&&actorTable&&mem::Read(actorTable+0xb30,scaleMethod)&&scaleMethod==mem::game+0xda7960;
}
inline bool WarningOwner(std::uintptr_t controller,std::uintptr_t actor,mem::Handle expected,std::uintptr_t local){
    std::uintptr_t physical{};
    return local&&local!=actor&&mem::Read(local+0x50c0,physical)&&physical&&physical!=controller&&
           Typed(controller,actor,expected);
}
// Resolve both live seats at consumption. A published lease alone cannot
// prove that its actuator still belongs to this generation.
template<class Lease,class Session,class Allowed,class Current>
inline bool ActivePartner(std::uintptr_t actor,const Lease& lease,const Session& session,Allowed allowed,Current current,bool pairedRoom=false){
    if(!session||!lease||!lease->ticket||session->ticket!=lease->ticket||
       (!lease->place.start&&!pairedRoom)||!allowed())return false;
    const auto physical=mem::Resolve(lease->local);
    return physical&&physical!=actor&&actor&&mem::Seat(0)==lease->local&&mem::Seat(1)==lease->partner&&
        mem::Resolve(lease->partner)==actor&&allowed()&&current();
}
struct Owner {
    mem::Handle seat{};
    std::uintptr_t actor{},local{},physicalController{};
    bool operator==(const Owner&)const=default;
};
template<class Admit> inline Owner LiveOwner(std::uintptr_t controller,Admit admit){
    const auto partner=mem::Seat(1);
    const auto actor=mem::Resolve(partner),local=mem::Player(0);
    std::uintptr_t physical{};
    if(local&&actor&&actor!=local&&mem::Read(local+0x50c0,physical)&&physical!=controller&&
       Typed(controller,actor,partner)&&mem::Seat(1)==partner&&admit(actor))
        return {partner,actor,local,physical};
    return {};
}
}
