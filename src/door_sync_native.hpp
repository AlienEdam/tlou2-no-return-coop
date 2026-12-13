#pragma once
#include "door_sync.hpp"
#include "breakable_glass_native.hpp"
#include "assault_waves.hpp"

namespace standalone::doors::native {
using Ptr=std::uintptr_t;
namespace pins=retail::door;
namespace identity=r15_audio::identity;
inline Ptr image{};
using OpenFn=void(__fastcall*)(Ptr,Ptr,Id,char,float,float,float);
inline OpenFn original{};
inline thread_local bool applying{};
template<class Fn> Fn Stock(Ptr rva){return reinterpret_cast<Fn>(image+rva);}

// Both animation lookups are the lookups used by the original player controller.
inline Id Leaf(Ptr player,Ptr door,Id key){
    Ptr playerAnim{},doorAnim{};
    if(!identity::Read(player+0x1b8,playerAnim)||!playerAnim||
       !identity::Read(door+0x1b8,doorAnim)||!doorAnim)return 0;
    __try{
        Id leaf{};Stock<void*(*)(Ptr,Id*,Id)>(pins::Remap.rva)(playerAnim,&leaf,key);
        if(!leaf)return 0;
        alignas(16) std::uint8_t buffer[32]{};
        const Ptr result=Stock<Ptr(*)(Ptr,void*,Id)>(retail::human_melee::ActorAsset.rva)(doorAnim,buffer,leaf);
        Id resident{};
        return result&&identity::Read(result+16,resident)&&resident?leaf:0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
inline void Capture(Ptr controller,Ptr door,Id key){
    const Id now=GetTickCount64();
    const auto seat=channel.Current(now);
    if(!seat.room||!door||!controller)return;
    const auto bodies=player_shots::channel.BoundBodies();
    if(breakables::BoundSeat(bodies,now)!=seat)return;
    Ptr owner{};Id sid{};
    if(!identity::Read(controller+8,owner)||!owner||identity::Resolve(bodies.bodies.local)!=owner||
       !identity::Read(door+0xc0,sid)||!sid)return;
    channel.Publish(seat,{sid,Leaf(owner,door,key)},now);
}
inline void __fastcall Open(Ptr controller,Ptr door,Id key,char flags,float a,float b,float c){
    const auto error=GetLastError();
    if(!applying){try{Capture(controller,door,key);}catch(...){}}
    SetLastError(error);
    original(controller,door,key,flags,a,b,c);
}
inline Ptr ResolveAnalog(Id sid){
    const Ptr door=breakables::native::Lookup(sid);
    Ptr table{},openMethod{};Id actual{};
    if(!door||!identity::Read(door+0xc0,actual)||actual!=sid||!identity::Read(door,table)||
       !identity::Read(table+0xb98,openMethod)||openMethod!=image+pins::AnalogOpen.rva)return 0;
    return door;
}
inline State ReadOpen(Id sid){
    const Ptr door=ResolveAnalog(sid);
    if(!door)return State::Unavailable;
    __try{return Stock<bool(*)(Ptr)>(pins::IsOpen.rva)(door)?State::Open:State::Closed;}
    __except(EXCEPTION_EXECUTE_HANDLER){return State::Unavailable;}
}
inline bool SendEvent(Opening e,void* context){
    using Native=Id*(__fastcall*)(Id*,Id,const Id*,void*);
    __try{
        Id out[8]{};
        return Dispatch(e,encounter_start::Sid("open-door"),[&](Id type,Id state){
            const Id args[]{type,state};
            Stock<Native>(pins::Box.rva)(out,2,args,context);return out[0];
        },[&](const std::array<Id,3>& args){
            Stock<Native>(assault_waves::SendEvent.rva)(out,args.size(),args.data(),context);return true;
        });
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline void Script(void* context,Id now){
    if((!channel.Pending()&&!channel.WatchingLocal())||applying)return;
    const auto seat=breakables::BoundSeat(player_shots::channel.BoundBodies(),now);
    channel.ObserveLocal(seat,now,ReadOpen);
    channel.Drain(seat,now,[&](Delivery& d){
        return Reconcile(d,now,ReadOpen,[&](Opening e){
            if(channel.Current(now)!=seat||!ResolveAnalog(e.door))return false;
            applying=true;const bool sent=SendEvent(e,context);applying=false;
            return sent;
        });
    });
}
inline bool Install(Ptr base){
    if(!enabled)return true;
    for(const auto& p:pins::Required)if(!pin_match::Matches(base,p))return false;
    image=base;
    return MH_CreateHook(reinterpret_cast<void*>(base+pins::PlayerOpen.rva),reinterpret_cast<void*>(&Open),
        reinterpret_cast<void**>(&original))==MH_OK;
}
}
