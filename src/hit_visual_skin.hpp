#pragma once
#include "hit_visual_owner.hpp"
#include "enemy_wound_surface_geometry.hpp"
#include "enemy_wound_surface_pins.hpp"
#include "enemy_wound_actor.hpp"

namespace standalone::hit_visuals::skin {
namespace id=r15_audio::identity;
namespace fx=enemy_wound_surface;
using Frame=tw_player_locator::detail::BoundFrame;
inline Ptr Transform(Ptr base,Id key){
    Ptr row{};unsigned gen{};
    return unsigned(key)<=UINT16_MAX&&unsigned(key>>32)&&id::Read(base+0x8f0b080+sizeof(Ptr)*unsigned(key),row)&&row&&
        id::Read(row+0x40,gen)&&gen==unsigned(key>>32)?row:0;
}
inline bool OnModel(Ptr actor,Ptr row){
    Ptr collision{},entries{},rowOwner{};unsigned count{};
    return actor&&row&&id::Read(row+0x68,rowOwner)&&rowOwner==actor&&id::Read(actor+0x258,collision)&&collision&&
        id::Read(collision+0x14,count)&&count&&count<=4096&&id::Read(collision+0x60,entries)&&entries&&
        row>=entries&&(row-entries)%0x110==0&&(row-entries)/0x110<count;
}
inline Id JointName(Ptr base,Ptr actor,Ptr row){
    using Name=Id*(__fastcall*)(Ptr,Id*);
    if(!OnModel(actor,row))return 0;
    Id name{};__try{return reinterpret_cast<Name>(base+0x1c0cd80)(row,&name)==&name?name:0;}
    __except(NR_FREEZE_FILTER(130,EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
inline Ptr JointRow(Ptr base,Ptr actor,Id name){
    using Index=int(__fastcall*)(Ptr,Id,unsigned);
    Ptr collision{},entries{};unsigned count{};
    if(!name||!id::Read(actor+0x258,collision)||!collision||!id::Read(collision+0x14,count)||!count||count>4096||
       !id::Read(collision+0x60,entries)||!entries)return 0;
    __try{
        const int n=reinterpret_cast<Index>(base+0x1e04ac0)(collision,name,0);
        if(n<0||unsigned(n)>=count)return 0;
        const auto row=entries+0x110ull*unsigned(n);
        return JointName(base,actor,row)==name?row:0;
    }__except(NR_FREEZE_FILTER(130,EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
inline bool JointFrame(Ptr base,Ptr row,Frame& frame){
    namespace loc=tw_player_locator::detail;
    loc::Parent parent{};alignas(16) native_join::Body identity{};
    identity.v[3]=identity.v[7]=1;
    __try{
        if(reinterpret_cast<loc::InitParent>(base+tw_player_locator::ParentConstructor.rva)(&parent,reinterpret_cast<void*>(row))!=&parent||
           reinterpret_cast<loc::MakeFrame>(base+tw_player_locator::FrameConstructor.rva)(&frame,&identity,&parent)!=&frame)return false;
        Id key{};return id::Read(reinterpret_cast<Ptr>(&frame)+8,key)&&Transform(base,key)==row;
    }__except(NR_FREEZE_FILTER(130,EXCEPTION_EXECUTE_HANDLER)){return false;}
}

}
