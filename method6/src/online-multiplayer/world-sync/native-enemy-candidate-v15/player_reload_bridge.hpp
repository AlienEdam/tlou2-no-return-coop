#pragma once
#include <Windows.h>
#include <atomic>
#include <cstdint>

namespace nr_player_reload_bridge {
using StateFn=void(__fastcall*)(std::uintptr_t,std::uint64_t,int);
using JobFn=void(__fastcall*)(unsigned,std::uintptr_t,std::uintptr_t,std::uintptr_t,std::uint32_t);
inline std::atomic<std::uintptr_t> ownerAc{},copyAc{};
inline std::atomic<JobFn> job{};
inline std::uintptr_t AnimControl(std::uintptr_t actor){
    if(actor<0x10000)return 0;
    __try{return *reinterpret_cast<const std::uintptr_t*>(actor+0x1b8);}
    __except(NR_FREEZE_FILTER(31, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
// Called by the existing game-thread player poll. Animation workers only read the published dispatch.
inline void Update(std::uintptr_t owner,std::uintptr_t copy,std::uint64_t weapon,bool active){
    static StateFn state{};
    if(!state){
        const auto module=GetModuleHandleW(L"NoReturnOnline.asi");if(!module)return;
        const auto stateAddress=GetProcAddress(module,"NoReturnPlayerReloadState");
        const auto jobAddress=GetProcAddress(module,"NoReturnPlayerReloadJob");
        if(!stateAddress||!jobAddress)return;
        state=reinterpret_cast<StateFn>(reinterpret_cast<void*>(stateAddress));
        job.store(reinterpret_cast<JobFn>(reinterpret_cast<void*>(jobAddress)),std::memory_order_release);
    }
    ownerAc.store(active?AnimControl(owner):0,std::memory_order_release);
    copyAc.store(copy!=owner?AnimControl(copy):0,std::memory_order_release);
    state(owner,weapon,active?1:0);
}
inline int Seat(std::uintptr_t ac){
    if(ac&&ac==ownerAc.load(std::memory_order_acquire))return 1;
    return ac&&ac==copyAc.load(std::memory_order_acquire)?0:-1;
}
}
