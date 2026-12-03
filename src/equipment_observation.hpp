#pragma once
#include "equipment_state.hpp"
#include "native-join-run/native_memory.hpp"

namespace standalone::equipment {
namespace mem=native_join::native;
inline bool Pointer(std::uintptr_t p){return p>=0x10000&&!(p&7);}
struct Reader {template<class T> bool operator()(std::uintptr_t addr,T& value)const{return mem::Read(addr,value);}};
template<class Read> std::uintptr_t Live(Read& read,std::uintptr_t entry,std::uint32_t generation){
    std::uintptr_t object{};std::uint32_t actual{};
    return Pointer(entry)&&generation&&read(entry+8,object)&&Pointer(object)&&
        read(object+0x94,actual)&&actual==generation?object:0;
}
template<class Read> bool IsWeapon(Read& read,std::uintptr_t base,std::uintptr_t object){
    std::uint32_t index{};std::uintptr_t table{};std::uint64_t bits{};
    return Pointer(object)&&read(base+0x4194b68,index)&&index<4096&&
        read(object+0x40,table)&&Pointer(table)&&read(table+0x28+(index/64)*8,bits)&&((bits>>(index%64))&1u);
}
// Reproduce get-player-weapon-id's typed current handle without its process-mark
// write. An empty handle is distinct from a stale generation or an incomplete lookup.
template<class Read> Observation ObserveOnce(Read& read,std::uintptr_t base,mem::Handle seat,std::uintptr_t actor,std::uintptr_t component,bool inspectProp){
    std::uintptr_t owner{},pending{},entry{},link{},part{};
    std::uint32_t pendingGen{},gen{},linkedGen{};std::int32_t order{};std::uint8_t flag{};
    if(!Pointer(component)||!read(component+0x68,owner)||owner!=actor||
       !read(component+0x90,pending)||!read(component+0x98,pendingGen)||
       !read(component+0xa8,order)||!read(component+0xb0,flag)||
       !read(component+0x70,entry)||!read(component+0x78,gen))return {};
    if(flag&&order>=0&&Live(read,pending,pendingGen))return {true,true,false,0,0};
    if(!entry&&!gen)return {true,false,false,0,0};
    const auto selected=Live(read,entry,gen);
    if(!IsWeapon(read,base,selected)||!read(selected+0x80,link)||!read(selected+0x94,linkedGen))return {};
    const auto weapon=Live(read,link,linkedGen);
    Observation out{true,false,false,0,weapon};
    if(!IsWeapon(read,base,weapon)||!read(weapon+0x840,out.id)||!out.id)return {};
    if(!inspectProp)return out;
    // r97 verified this attachment layout on these three weapon classes. Other
    // retail subclasses still use the typed draw path and expose their selected ID.
    std::uintptr_t vtable{};
    if(!read(weapon,vtable))return {};
    if(vtable!=base+0x2db01a8&&vtable!=base+0x2da1520&&vtable!=base+0x2dab1f8){out.propLayout=false;return out;}
    if(!read(weapon+0x4b0,part))return {};
    if(!part)return out;
    std::uintptr_t back{},actorEntry{};std::uint32_t backGen{},actorGen{};
    if(!Pointer(part)||!read(part,back)||!read(part+8,backGen)||back!=link||backGen!=linkedGen||
       !read(part+0x10,actorEntry)||!read(part+0x18,actorGen))return {};
    if(!actorEntry&&!actorGen)return out; // item exists while the model is attaching
    if(actorEntry!=seat.slot||actorGen!=seat.generation||Live(read,actorEntry,actorGen)!=actor)return {};
    out.attached=true;return out;
}
template<class Read> Observation Observe(Read& read,std::uintptr_t base,mem::Handle seat,std::uintptr_t actor,std::uintptr_t component,bool inspectProp=true){
    const auto a=ObserveOnce(read,base,seat,actor,component,inspectProp);
    return a.valid&&a==ObserveOnce(read,base,seat,actor,component,inspectProp)?a:Observation{};
}
inline Observation Selected(native_join::native::Handle seat,std::uintptr_t actor){
    std::uintptr_t component{};
    if(!actor||mem::Resolve(seat)!=actor||!mem::Read(actor+0x2f60,component))return {};
    equipment::Reader read;
    return equipment::Observe(read,mem::game,seat,actor,component,false);
}
}
