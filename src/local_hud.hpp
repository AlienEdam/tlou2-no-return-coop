#pragma once
#include "lib/join-run/native_memory.hpp"
#include <atomic>
#include <memory>

namespace standalone::hud {
using Handle=native_join::native::Handle;
inline std::atomic<std::shared_ptr<const Handle>> owner;
inline std::atomic<std::uint64_t> cleanupPreserved{},missingCameraRoots{};
inline std::atomic<std::uint64_t> missingWidgetRoots{};
inline void Track(Handle live) {
    const auto old=owner.load();
    if(live.slot){if(!old||*old!=live)owner.store(std::make_shared<const Handle>(live));}
    else if(old)owner.store({});
}
template<class Resolve,class SeatIndex>
bool KeepsRoot(Handle tracked,Handle seat,Resolve resolve,SeatIndex seatIndex) {
    if(!tracked.slot||!tracked.generation||seat!=tracked)return false;
    const auto actor=resolve(tracked);
    std::uint32_t index{};
    return actor&&seatIndex(actor,index)&&index==0;
}
using CameraQuery=unsigned char(__fastcall*)(void*);
using FirstChild=void*(__fastcall*)(void*);
inline FirstChild originalFirstChild{};
inline void* __fastcall FirstChildIfPresent(void* root) {
    if(root)return originalFirstChild(root);
    ++missingWidgetRoots;
    return nullptr;
}
inline CameraQuery originalQuery{};
inline void (__fastcall* originalCleanup)(){};
inline unsigned char __fastcall CameraQueryIfPresent(void* root) {
    if(root)return originalQuery(root);
    ++missingCameraRoots;return 0;
}
inline bool CleanupIfLocalPlayerGone(){
    const auto tracked=owner.load();
    if(tracked&&KeepsRoot(*tracked,native_join::native::Seat(0),native_join::native::Resolve,
        [](std::uintptr_t actor,std::uint32_t& i){return native_join::native::Read(actor+0x5528,i);})){
        ++cleanupPreserved;return true;
    }
    originalCleanup();return false;
}
}
