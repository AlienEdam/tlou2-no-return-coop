// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>
#include <cstdint>

namespace standalone::backpack_job {
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
struct Ticket {unsigned seat{};Id row{};};
inline std::atomic<Ptr> controls[2]{};
inline std::atomic<Id> active[2]{};
using After=void(*)(Ticket,Ptr,Ptr,Ptr,Ptr);
inline std::atomic<After> after{};

// A controller match is a cheap filter only. The observer checks the actual
// prop, generation, rig and interval after the builder has returned.
inline Ticket Begin(Ptr control){
    if(!control)return {};
    const bool local=controls[0].load(std::memory_order_relaxed)==control;
    const bool peer=controls[1].load(std::memory_order_relaxed)==control;
    if(local==peer)return {};
    const unsigned seat=peer?1:0;
    return {seat,active[seat].load(std::memory_order_acquire)};
}
template<class Build> inline Ptr Observe(Ptr ac,Ptr ctx,Ptr list,Build build){
    const auto ticket=Begin(ac);
    const auto result=build();
    if(ticket.row)if(const auto record=after.load(std::memory_order_acquire))record(ticket,ac,ctx,list,result);
    return result;
}
}
