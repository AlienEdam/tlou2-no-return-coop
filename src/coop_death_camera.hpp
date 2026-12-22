// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "impact_trace.hpp"
#include "coop_death_scene.hpp"
#include "melee_camera_events.hpp"
#include "victim_camera.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <cstring>

namespace standalone::coop_death_camera {
using namespace coop_death;
namespace mem=native_join::native;
using Pin=tw_player_inputs::detail::Pin;
inline constexpr unsigned Build=0x1477750,BuildA=0x1b26d17,BuildB=0x1b26d51,Lens=0x1692820,LensCall=0x14777ed;
#include "coop_death_camera_pins.inl"
inline bool Verify(std::uintptr_t base){
    return base&&std::all_of(Pins.begin(),Pins.end(),[&](const auto& pin){return tw_player_inputs::detail::Matches(base,pin);});
}
using Builder=void(__fastcall*)(void*,const void*,float,float,float,float);
using LensFn=float(__fastcall*)(const void*);
inline Builder build{};
inline LensFn lens{};
inline thread_local float useFov{};
inline std::atomic<Id> captured{},applied{},lensApplied{};
inline bool MainDestination(std::uintptr_t destination,unsigned offset){
    const auto player=mem::Player(0);unsigned index{};
    if(!player||!mem::Read(player+0x5528,index)||index>1)return false;
    mem::Handle h{};
    if(!mem::Read(mem::game+melee_camera_events::CameraHandles+index*sizeof(h),h))return false;
    const auto manager=mem::Resolve(h);
    return manager&&destination==manager+offset;
}
inline float __fastcall Fov(const void* location){
    if(useFov>0){++lensApplied;return useFov;}
    return lens(location);
}
template<unsigned Offset> inline void __fastcall View(void* destination,const void* location,float p1,float p2,float p3,float p4){
    const auto mode=channel.Active();
    // Observe the completed primary projection, including ordinary solo play.
    // Never report a copied observer shot as this physical player's view.
    struct FinalView {
        void* output;
        unsigned mode;
        bool copied{};
        ~FinalView(){
            if(output&&camera_history::shown&&camera_history::On()){
                const auto saved=GetLastError();
                camera_history::shown(reinterpret_cast<Id>(output),mode,copied);
                SetLastError(saved);
            }
        }
    } finalView{Offset==0x130&&location?destination:nullptr,unsigned(mode)};
    struct AfterBuild {
        void* output;
        ~AfterBuild(){
            if(output&&impact::renderTap){
                const auto error=GetLastError();impact::renderTap(reinterpret_cast<Id>(output));SetLastError(error);
            }
            if(output&&victim_camera::rendered)victim_camera::rendered(reinterpret_cast<Id>(output));
        }
    } observe{Offset==0x130&&location&&mode!=Mode::Observer?destination:nullptr};
    if(mode==Mode::Idle||!destination||!location||!MainDestination(reinterpret_cast<std::uintptr_t>(destination),Offset)){
        build(destination,location,p1,p2,p3,p4);return;
    }
    const Id now=GetTickCount64();
    if(mode==Mode::Observer){
        if(auto shot=channel.Render({},now,Offset==0x130)){
            // Both inputs are fully allocated camera-manager stack locals. Keep all local viewport and focus fields.
            alignas(16) std::array<std::byte,128> copy;
            std::memcpy(copy.data(),location,copy.size());
            std::memcpy(copy.data(),shot->camera.position.data(),12);
            std::memcpy(copy.data()+16,shot->camera.rotation.data(),16);
            const auto old=useFov;useFov=shot->fov;
            build(destination,copy.data(),p1,p2,p3,p4);
            useFov=old;++applied;finalView.copied=true;return;
        }
    }
    build(destination,location,p1,p2,p3,p4);
    if(mode==Mode::Owner&&Offset==0x130){
        // This is the value used for the render projection, after the user's lens override and all stock blends.
        const auto d=reinterpret_cast<std::uintptr_t>(destination);Shot s;
        if(mem::Read(d,s.camera.position)&&mem::Read(d+0x10,s.camera.rotation)&&mem::Read(d+0x30,s.fov)&&s.Valid()){
            channel.Render(s,now,true);++captured;
        }
    }
}
inline bool Install(std::uintptr_t base){
    if(!Verify(base))return false;
    build=reinterpret_cast<Builder>(base+Build);lens=reinterpret_cast<LensFn>(base+Lens);
    return MH_CreateCallHook(reinterpret_cast<void*>(base+BuildA),reinterpret_cast<void*>(build),reinterpret_cast<void*>(&View<0x130>))==MH_OK&&
           MH_CreateCallHook(reinterpret_cast<void*>(base+BuildB),reinterpret_cast<void*>(build),reinterpret_cast<void*>(&View<0x550>))==MH_OK&&
           MH_CreateCallHook(reinterpret_cast<void*>(base+LensCall),reinterpret_cast<void*>(lens),reinterpret_cast<void*>(&Fov))==MH_OK;
}
}
