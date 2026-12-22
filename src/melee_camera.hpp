#pragma once
#include "melee_camera_events.hpp"
#include "victim_camera.hpp"
#include "failed_board.hpp"
#include "partner_navigation.hpp"
#include "third_party/minhook/include/MinHook.h"

namespace standalone::r26_melee_camera {
namespace mem=native_join::native;
namespace eval=r21_enemy_evaluation;
using Pin=encounter_start_pin::Target;
using Id=std::uint64_t;
inline constexpr std::uintptr_t OwnerCall=0xeb9e78,Helper=0xeb8120,ActiveCall=0xeb828b,ResetCall=0xeb82e1,CameraSet=0x1b25190;
inline constexpr std::uintptr_t AnimatedStart=0x3744f0;
inline constexpr std::array Pins{
    Pin{"animated override creation before either camera-manager request",AnimatedStart,0x4c0,0x7272397492ee7a36ULL},
    Pin{"player post-animation passes the live director from its own component",0xdbc06e,30,0xd45be1db56a5180bULL},
    Pin{"Melee camera passes its physical player to its only update call",0xeb9e72,18,0x78b6b6cdd0dcaf2cULL},
    Pin{"Melee camera update, both selections and reset notification",Helper,0x1f5,0xd79c713e35540eefULL},
    Pin{"Active melee camera selection",ActiveCall,40,0x8e5cac51472c5d05ULL},
    Pin{"Reset melee camera selection and controller notification",ResetCall,40,0xc0f2703003b47503ULL},
    Pin{"Player camera index and melee selector before C248E2",0xc24392,0x21,0x120ee18f3610a310ULL},
    Pin{"Player camera C248E2 selection and blend",0xc248bc,0x2b,0xa6b840c90ff1bc73ULL},
    Pin{"Player camera index and melee selector before CB83C0",0xcb874b,0x2b,0x7430bd19d3c8e65cULL},
    Pin{"Player camera CB83C0 selection and blend",0xcb83a4,0x21,0x0507ca02db6281d0ULL},
    Pin{"Player camera CE95B4 owner, melee selector and call",0xce9574,0x45,0x047f4e8f3533d928ULL},
    Pin{"Controller player, melee selector and EC8CA9 call",0xec8c32,0x7c,0x976099f84186fbeeULL},
    Pin{"Stock camera selection entry",CameraSet,64,0x80e3f17f6f7281bdULL},
    Pin{"Melee camera asks for the current player",0xedd32d,39,0x48ea7d359568cae1ULL},
    Pin{"Melee camera's four-participant lookup",0xedcb90,0x65,0xe957e7654ec1161fULL},
    Pin{"Melee camera samples the requested participant",0xedd010,0xc8,0xd3b019aaa997278cULL}
};
using UpdateFn=void(__fastcall*)(void*,std::uintptr_t);
using SetFn=void*(__fastcall*)(void*,const char*,unsigned,const char*,const void*,const void*,const void*);
inline constexpr std::uintptr_t MeleeSelector=0x358bd20;
using DirectSetFn=void*(__fastcall*)(void*,const char*,unsigned,const char*,const void*,const void*,const void*,std::uintptr_t,unsigned);
extern "C" DirectSetFn NrDirectMeleeCameraDispatch;
extern "C" void NrMeleeCameraC248E2();
extern "C" void NrMeleeCameraCB83C0();
extern "C" void NrMeleeCameraCE95B4();
extern "C" void NrMeleeCameraEC8CA9();
struct DirectCall {std::uintptr_t rva;void(*entry)();};
inline const std::array<DirectCall,4> directCalls{{
    {0xc248e2,&NrMeleeCameraC248E2},{0xcb83c0,&NrMeleeCameraCB83C0},
    {0xce95b4,&NrMeleeCameraCE95B4},{0xec8ca9,&NrMeleeCameraEC8CA9}
}};
inline UpdateFn nativeUpdate{};
inline SetFn nativeSet{};
struct Request {
    std::uintptr_t player{};
    mem::Handle partner{};
    Id failedEncounter{};
};
inline eval::FiberValues<Request> remoteUpdates;
inline std::atomic<Id> setSkipped{},resetSkipped{},stockSet{},stockReset{};
inline std::atomic<Id> partnerCameraRequestsSkipped{},failedRunPartnerSetsSkipped{};

inline std::atomic<Id> seatOnlyUpdates{},lastSeatOnlyAt{};
inline std::array<std::atomic<Id>,4> directSkipped{},lastDirectAt{};
inline bool MissingAnimationBinding(mem::Handle physical,mem::Handle partner){
    const auto lease=animation::publishedBinding.load(std::memory_order_acquire);
    return !lease||!lease->ticket||!lease->place.start||!lease->look||lease->local!=physical||lease->partner!=partner;
}
// Camera ownership follows the retail seat, including a worker still using a retired partner.
inline mem::Handle CameraPartner(std::uintptr_t player,bool* seatOnly=nullptr){
    if(!player)return {};
    mem::Handle physical{};
    if(!mem::Read(mem::game+0x41227b0,physical))return {};
    physical.reserved=0;
    const auto self=navigation::Self(player);
    if(!self.slot||!self.generation||physical==self||mem::Resolve(physical)==player)return {};
    Id name{};
    std::uintptr_t type{};
    if(!mem::Read(player+0xc0,name)||name!=eval::PartnerId||!mem::Read(player,type)||type!=mem::game+0x2cfc988)return {};
    const auto partner=mem::Seat(1);
    const bool seated=partner.generation==self.generation&&mem::Resolve(partner)==player&&
                      mem::Resolve(self)==player&&mem::Seat(1)==partner;
    if(!seated&&!navigation::IsPartner(player))return {};
    mem::Handle currentPhysical{};
    if(!mem::Read(mem::game+0x41227b0,currentPhysical))return {};
    currentPhysical.reserved=0;
    if(currentPhysical==self||mem::Resolve(currentPhysical)==player||navigation::Self(player)!=self)return {};
    if(seatOnly)*seatOnly=MissingAnimationBinding(physical,partner);
    return self;
}
// Input locks, HUD and animated directors still require a live co-op seat.
inline bool IsRemoteRequester(std::uintptr_t player,bool* seatOnly=nullptr){
    if(!player||!enemies::worldActive.load(std::memory_order_acquire)||
       !native_join::shared.actorAllowed.load(std::memory_order_acquire))return false;
    const auto localSeat=mem::Seat(0),partnerSeat=mem::Seat(1);
    const auto local=mem::Resolve(localSeat);
    if(!local||local==player||localSeat==partnerSeat||mem::Resolve(partnerSeat)!=player)return false;
    const auto localActor=guest_combat::Identify(local),remoteActor=guest_combat::Identify(player);
    std::uintptr_t type{};
    if(localActor.id!=eval::PlayerId||remoteActor.id!=eval::PartnerId||
       !mem::Read(player,type)||type!=mem::game+0x2cfc988||
       !localActor.Matches(local)||!remoteActor.Matches(player)||
       mem::Seat(0)!=localSeat||mem::Seat(1)!=partnerSeat||
       mem::Resolve(localSeat)!=local||mem::Resolve(partnerSeat)!=player||
       !native_join::shared.actorAllowed.load(std::memory_order_acquire)||!enemies::worldActive.load(std::memory_order_acquire))return false;
    if(seatOnly)*seatOnly=MissingAnimationBinding(localSeat,partnerSeat);
    return true;
}
using AnimatedFn=void(__fastcall*)(std::uintptr_t,Id);
inline AnimatedFn nativeAnimated{};
inline std::atomic<Id> animatedSkipped{};
inline bool OwnedDirector(std::uintptr_t requested,std::uintptr_t local,std::uintptr_t partner,
                          mem::Handle captured,mem::Handle current){
    return requested&&requested==partner&&requested!=local&&captured.slot&&captured.generation&&captured==current;
}
template<class Owner> inline bool PartnerDirector(std::uintptr_t director,Owner owner){
    if(!director)return false;
    const auto partner=mem::Seat(1);
    const auto body=mem::Resolve(partner);
    std::uintptr_t actual{},physicalDirector{};
    const auto local=mem::Player(0);
    return local&&body&&body!=local&&partner.generation&&mem::Read(body+0x4878,actual)&&actual==director&&
           mem::Read(local+0x4878,physicalDirector)&&OwnedDirector(director,physicalDirector,actual,partner,mem::Seat(1))&&owner(body)&&
           mem::Seat(1)==partner&&mem::Resolve(partner)==body&&mem::Player(0)==local&&
           mem::Read(body+0x4878,actual)&&actual==director;
}
inline void __fastcall StartAnimated(std::uintptr_t director,Id clip){
    const auto error=GetLastError();
    const bool partner=PartnerDirector(director,[](auto actor){return IsRemoteRequester(actor);});
    auto row=impact::Begin(impact::Site::Animated,reinterpret_cast<Id>(_ReturnAddress())-mem::game);
    row.target=director;row.cue=clip;row.skipped=partner;row.seat=partner?2u:0u;impact::Save(row,partner);
    if(partner){
        ++animatedSkipped;SetLastError(error);return;
    }
    victim_camera::Request(victim_camera::Kind::Animated,director,clip,
        reinterpret_cast<Id>(_ReturnAddress()));
    SetLastError(error);nativeAnimated(director,clip);
}
struct UpdateCall {void* controller;std::uintptr_t player;DWORD error;};
inline void __fastcall StockUpdate(void* data){
    const auto& call=*static_cast<UpdateCall*>(data);
    SetLastError(call.error);nativeUpdate(call.controller,call.player);
}
inline void __fastcall Update(void* controller,std::uintptr_t player){
    UpdateCall call{controller,player,GetLastError()};
    // The pending camera request belongs to the player that began this update.
    // A nested local update masks that ownership, including after a seat change.
    bool seatOnly=false;
    Request request{player,CameraPartner(player,&seatOnly)};
    if(seatOnly){++seatOnlyUpdates;lastSeatOnlyAt=GetTickCount64();}
    if(request.partner.slot&&!enemies::worldActive.load(std::memory_order_acquire))
        request.failedEncounter=failed_board::lifetime.Active();
    remoteUpdates.Within(&request,&StockUpdate,&call);
    // For a reset the original function notifies the controller after the
    // selection returns. Keep the outer return separate from the setter.
    if(impact::ring.enabled&&rescue_camera_trace::Watching(GetTickCount64())){
        const auto saved=GetLastError();
        const auto h=mem::Seat(0);
        if(player&&player==mem::Resolve(h)){
            const auto r=impact::Begin(impact::Site::Reset);
            if(h.slot==r.cast.seats[0]&&h.generation==r.cast.lives[0]){
                rescue_camera_trace::Sample s{};s.event="update-return";s.tick=r.tick;
                s.us=r.us;s.frame=r.frame;s.seat=h.slot;s.life=h.generation;s.owner=1;
                s.target=reinterpret_cast<Id>(controller);
                rescue_camera_trace::Publish(r.scope,s);
            }
        }
        SetLastError(saved);
    }
}
inline void RecordPartnerSkip(melee_camera_events::Decision& decision){
    // A retiring seat can disappear between its last scheduled update and the journal read.
    decision.event.seat=melee_camera_events::Seat::Partner;
    decision.event.requester=eval::PartnerId;
    ++partnerCameraRequestsSkipped;
    melee_camera_events::Finish(decision,true);
}
template<bool Reset>
inline void* __fastcall Select(void* camera,const char* file,unsigned line,const char* caller,
                               const void* selector,const void* blend,const void* start){
    const auto error=GetLastError();
    const auto* request=remoteUpdates.Any()?remoteUpdates.Current():nullptr;
    const auto site=Reset?melee_camera_events::Site::Reset:melee_camera_events::Site::Set;
    auto decision=melee_camera_events::Begin(site,request?request->player:0);
    decision.Request(camera,caller,line,selector,blend,start);
    if(request&&request->partner.slot&&CameraPartner(request->player)==request->partner){
        if constexpr(!Reset){
            if(request->failedEncounter&&!enemies::worldActive.load(std::memory_order_acquire)&&
               failed_board::lifetime.Active()==request->failedEncounter){
                decision.event.failedEncounter=request->failedEncounter;
                ++failedRunPartnerSetsSkipped;
            }
        }
        (Reset?resetSkipped:setSkipped).fetch_add(1,std::memory_order_relaxed);
        RecordPartnerSkip(decision);
        SetLastError(error);return nullptr;
    }
    (Reset?stockReset:stockSet).fetch_add(1,std::memory_order_relaxed);
    if(victim_camera::beforeSet)victim_camera::beforeSet(reinterpret_cast<Id>(camera));
    SetLastError(error);
    auto* result=nativeSet(camera,file,line,caller,selector,blend,start);
    decision.detail.returned=reinterpret_cast<Id>(result);
    // Keep the existing decision and journal reads in order. Only the history
    // copy waits for the physical journal to validate its selector sample.
    const bool physical=decision.event.seat==melee_camera_events::Seat::Physical;
    impact::Row history{};
    melee_camera_events::Finish(decision,false,result!=nullptr,physical?&history:nullptr);
    if(physical){
        history.selector=victim_camera::Request(Reset?victim_camera::Kind::Reset:victim_camera::Kind::Set,
            decision.event.physicalActor,decision.physical.generation,Reset?ResetCall:ActiveCall,
            reinterpret_cast<Id>(caller),line,selector,blend,start,result!=nullptr,true,decision.event.tick);
        camera_history::Capture(history,false,false,Reset,decision.detail);
    }
    return result;
}
inline void* __fastcall SelectDirect(void* camera,const char* file,unsigned line,const char* caller,
                                    const void* selector,const void* blend,const void* start,
                                    std::uintptr_t source,unsigned site){
    const auto error=GetLastError();
    std::uintptr_t choice{},player=source;
    if(site<directCalls.size()&&mem::Read(reinterpret_cast<std::uintptr_t>(selector),choice)&&choice==mem::game+MeleeSelector){
        // The EC8CA9 caller holds its requesting player on the controller. The other three supply the player directly.
        if(directCalls[site].rva==0xec8ca9&&(!source||!mem::Read(source+0x118,player)))player=0;
        const bool skip=CameraPartner(player).slot!=0;
        const auto sourceSite=static_cast<melee_camera_events::Site>(static_cast<unsigned>(melee_camera_events::Site::Direct0)+site);
        auto decision=melee_camera_events::Begin(sourceSite,player);
        decision.Request(camera,caller,line,selector,blend,start);decision.selector=MeleeSelector;
        if(skip){
            ++directSkipped[site];lastDirectAt[site]=GetTickCount64();
            RecordPartnerSkip(decision);
            SetLastError(error);return nullptr;
        }
        if(victim_camera::beforeSet)victim_camera::beforeSet(reinterpret_cast<Id>(camera));
        SetLastError(error);
        auto* result=nativeSet(camera,file,line,caller,selector,blend,start);
        decision.detail.returned=reinterpret_cast<Id>(result);
        melee_camera_events::Finish(decision,false,result!=nullptr);
        if(decision.event.seat==melee_camera_events::Seat::Physical)
            victim_camera::Request(victim_camera::Kind::Direct,decision.event.physicalActor,
                decision.physical.generation,directCalls[site].rva,reinterpret_cast<Id>(caller),line,
                selector,blend,start,result!=nullptr,true,decision.event.tick);
        return result;
    }
    SetLastError(error);
    auto* result=nativeSet(camera,file,line,caller,selector,blend,start);
    if(camera_history::On()){
        melee_camera_events::Decision d{};d.Request(camera,caller,line,selector,blend,start);
        camera_history::Event event{};event.kind=camera_history::Kind::Setter;event.extra=d.detail;
        auto& row=event.row;row.site=impact::Site::Direct;row.manager=d.manager;row.known=true;
        row.result=event.extra.returned=reinterpret_cast<Id>(result);
        row.caller=site<directCalls.size()?directCalls[site].rva:0;
        if(choice>mem::game&&choice-mem::game<0x4000000)row.selector=choice-mem::game;
        camera_history::Publish(event);
    }
    return result;
}
extern "C" {
    void NrMeleeSampleParticipant();
    extern void* NrMeleeSamplePresent;
    extern void* NrMeleeSampleAbsent;
}
// The sampler pin above covers the lookup, the normal virtual call, and the neutral output.
inline constexpr std::uintptr_t SampleParticipantResult=0xedd0bc, SampleNeutralPose=0xedd06b;
inline bool Prepare(std::uintptr_t base){
    if(!base||!remoteUpdates.Prepare())return false;
    nativeUpdate=reinterpret_cast<UpdateFn>(base+Helper);
    nativeSet=reinterpret_cast<SetFn>(base+CameraSet);
    NrDirectMeleeCameraDispatch=&SelectDirect;
    const auto stock=reinterpret_cast<void*>(nativeSet);
    NrMeleeSampleAbsent=reinterpret_cast<void*>(base+SampleNeutralPose);
    if(MH_CreateHook(reinterpret_cast<void*>(base+SampleParticipantResult),
                     reinterpret_cast<void*>(&NrMeleeSampleParticipant),&NrMeleeSamplePresent)==MH_OK&&
       MH_CreateHook(reinterpret_cast<void*>(base+AnimatedStart),reinterpret_cast<void*>(&StartAnimated),
                     reinterpret_cast<void**>(&nativeAnimated))==MH_OK&&
       MH_CreateCallHook(reinterpret_cast<void*>(base+OwnerCall),reinterpret_cast<void*>(nativeUpdate),
                         reinterpret_cast<void*>(&Update))==MH_OK&&
       MH_CreateCallHook(reinterpret_cast<void*>(base+ActiveCall),stock,reinterpret_cast<void*>(&Select<false>))==MH_OK&&
       MH_CreateCallHook(reinterpret_cast<void*>(base+ResetCall),stock,reinterpret_cast<void*>(&Select<true>))==MH_OK&&
       std::all_of(directCalls.begin(),directCalls.end(),[&](const DirectCall& site){
           return MH_CreateCallHook(reinterpret_cast<void*>(base+site.rva),stock,reinterpret_cast<void*>(site.entry))==MH_OK;
       }))return true;
    remoteUpdates.Close();return false;
}
inline std::string Stats(){
    std::ostringstream out;
    out<<"{\"remoteSetSkipped\":"<<setSkipped<<",\"remoteResetSkipped\":"<<resetSkipped
       <<",\"stockSet\":"<<stockSet<<",\"stockReset\":"<<stockReset
       <<",\"partnerCameraRequestsSkipped\":"<<partnerCameraRequestsSkipped<<",\"failedRunPartnerSetsSkipped\":"<<failedRunPartnerSetsSkipped
       <<",\"animatedPartnerStartsSkipped\":"<<animatedSkipped<<",\"seatOnlyCameraUpdates\":"<<seatOnlyUpdates<<",\"lastSeatOnlyTick\":"<<lastSeatOnlyAt<<",\"directMeleeSelections\":[";
    for(std::size_t i=0;i<directCalls.size();++i){
        if(i)out<<',';
        out<<"{\"siteRva\":"<<directCalls[i].rva<<",\"skipped\":"<<directSkipped[i]<<",\"lastTick\":"<<lastDirectAt[i]<<"}";
    }
    out<<"],\"meleeCameraDecisions\":"<<melee_camera_events::journal.Json()<<'}';
    return out.str();
}
}
