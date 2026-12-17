#pragma once
#include "grapple_rescue_cast.hpp"
#include "ordinary_frame.hpp"
#include "rescue_turn.hpp"

namespace standalone::grapple_rescue::turn {
namespace trace=rescue_turn;

// Record the address in the receipt without dereferencing it. A slot reuse
// is evidence of a different life, never permission to follow the occupant.
inline void Lost(const Cast& cast,const Attempt& id,Id scope,bool localVictim,
                 const char* stage,const char* lost,const RescueDraws* samples=nullptr){
    const auto& prior=cast.actor[2];
    const auto slot=prior.handle.slot;
    Id body{},again{};
    if(!slot||!cast.body[2]||!mem::Read(slot+8,body)||!body||body==cast.body[2])return;
    const auto observed=guest_combat::Identify(body);
    if(!observed.id||observed.handle.slot!=slot||!mem::Read(slot+8,again)||again!=body)return;
    const auto& target=id.grab.target;
    const float phase=samples&&(*samples)[2].clip?(*samples)[2].phase:-1.f;
    trace::relocations.Add({{scope,id.grab.token,id.press,ordinary_transition::Frame(),GetTickCount64(),
        localVictim,localVictim==id.grab.victimHost},target.spawner,target.occurrence,slot,cast.body[2],body,
        prior.id,observed.id,prior.handle.generation,observed.handle.generation,stage,lost,phase,observed==prior});
}

// No action lookup or script call. The caller supplies a previously measured
// or signed sample. The displayed root reader only copies the skeleton matrix.
template<class Display>
inline bool ReadPoses(const Cast& cast,bool local,trace::Row& row,const RescueDraws* draws,Display display){
    if(!cast.Bound(local))return false;
    for(unsigned i=0;i<3;++i){
        const auto& actor=cast.actor[i];const auto body=cast.body[i];
        auto& role=row.roles[i];
        role.entity=actor.id;role.generation=actor.handle.generation;
        trace::Frame f{};
        if(mem::Read(body+0x100,f)&&f.tags==0x7fcccccc7fccccccULL){
            if(i==1)row.bound=f;
            if(!f.binding&&trace::Finite(f.local))role.body=f.local;
        }
        Pose pose{};
        if(display(actor,body,pose))role.rendered=pose;
        if(draws&&(*draws)[i].clip){
            role.clip=(*draws)[i].clip;role.phase=(*draws)[i].phase;
        }
    }
    return cast.Bound(local);
}
}
