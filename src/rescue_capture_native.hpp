#pragma once
#include "enemy_leaves.hpp"
#include "retail_pins.hpp"
#include "rescue_event_native.hpp"
namespace standalone::rescue_capture_native {
namespace sc=search_capture;
namespace pins=retail::rescue_capture;
using W=sc::W;
extern "C" {
void NrPairVeto();void NrStateVetoA();void NrStateVetoB();
void NrRescueVmStep();
extern void* NrSearchStock[4];
}
inline void LookupSource(const char* observed){
    const DWORD error=GetLastError();
    if(const auto* key=sc::finds.Current())sc::Note(*key,[&](auto& s){s.gatherSource=observed;});
    SetLastError(error);
}
inline void* __fastcall Move(W id,unsigned char mode){
    auto* value=r24_enemy_leaves::nativeTyped(id,mode);
    LookupSource(value?"explicit move":"explicit move missing");return value;
}
inline void* __fastcall Set(W id,unsigned char mode,void* ctx){
    auto* value=r24_enemy_leaves::nativeSet(id,mode,ctx);
    LookupSource(value?"named set":"named set missing");return value;
}
inline bool Prepare(W base){
    if(sc::fitVm&&(!scheduler_waits::verifiedImage.load()||!pin_match::Matches(base,pins::RatingWorker)))return false;
    if(!pin_match::Matches(base,pins::RescueVmDispatch)||!pin_match::Matches(base,pins::VmPredicateReturn)||
       (sc::rescue&&!rescue_condition::frames.Prepare())||
       MH_CreateHook(reinterpret_cast<void*>(base+pins::RescueVmDispatch.rva),reinterpret_cast<void*>(&NrRescueVmStep),&NrSearchStock[3])!=MH_OK)return false;
    if(!sc::rescue)return true;
    if(!rescue_event_native::Prepare(base))return false;
    for(const auto& pin:r24_enemy_leaves::Pins)if(!enemies::Matches(base,pin))return false;
    for(const auto& pin:pins::NamedLookups)if(!pin_match::Matches(base,pin))return false;
    const std::array observers{&NrPairVeto,&NrStateVetoA,&NrStateVetoB};
    for(unsigned i=0;i<pins::Gates.size();++i){
        const auto& pin=pins::Gates[i];
        if(!pin_match::Matches(base,pin)||MH_CreateHook(reinterpret_cast<void*>(base+pin.rva),
           reinterpret_cast<void*>(observers[i]),&NrSearchStock[i])!=MH_OK)return false;
    }
    return MH_CreateCallHook(reinterpret_cast<void*>(base+pins::NamedLookups[0].rva),reinterpret_cast<void*>(r24_enemy_leaves::nativeTyped),
           reinterpret_cast<void*>(&Move))==MH_OK&&MH_CreateCallHook(reinterpret_cast<void*>(base+pins::NamedLookups[1].rva),
           reinterpret_cast<void*>(r24_enemy_leaves::nativeSet),reinterpret_cast<void*>(&Set))==MH_OK;
}
}
