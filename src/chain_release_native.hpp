#pragma once
#include "chain_release.hpp"
#include "door_sync_native.hpp"

namespace standalone::chains::native {
using Ptr=std::uintptr_t;
namespace identity=r15_audio::identity;
// What the stock script-in-state? compares: the actor's own script, then its state.
inline doors::State ReadName(Id name){
    const Ptr actor=boss_infected::Known(name)?breakables::native::Lookup(name):0;
    Ptr table{},script{};Id actual{},state{};
    if(!actor||!identity::Read(actor,table)||table!=doors::native::image+0x2b9e658||
       !identity::Read(actor+0xc0,actual)||actual!=name||
       !identity::Read(actor+0x220,script)||!script||!identity::Read(script+0x38,state))return doors::State::Unavailable;
    return Read(state);
}
inline bool Free(Id name,void* context){
    using Native=Id*(__fastcall*)(Id*,Id,const Id*,void*);
    __try{
        Id out[8]{};
        return doors::Dispatch({name,name},Release,[&](Id type,Id value){
            const Id args[]{type,value};
            doors::native::Stock<Native>(retail::door::Box.rva)(out,2,args,context);return out[0];
        },[&](const std::array<Id,3>& args){
            const Id post[]{args[0],args[2]}; // A broadcast has no recipient.
            doors::native::Stock<Native>(encounter_start_pin::Send.rva)(out,2,post,context);return true;
        });
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline void Script(void* context,Id now){
    const auto seat=breakables::BoundSeat(player_shots::channel.BoundBodies(),now);
    seen.Drain(now,[&](Id name){
        if(!seat.room||channel.Current(now)!=seat)return false;
        channel.Publish(seat,{name,0},now);return true;
    });
    if(!channel.Pending()&&!channel.WatchingLocal())return;
    channel.ObserveLocal(seat,now,ReadName);
    channel.Drain(seat,now,[&](doors::Delivery& d){
        return doors::Reconcile(d,now,ReadName,[&](doors::Opening e){return channel.Current(now)==seat&&Free(e.door,context);});
    });
}
}
