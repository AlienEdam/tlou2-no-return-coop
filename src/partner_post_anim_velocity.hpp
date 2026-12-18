// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_input_trace.hpp"
#include "partner_controller.hpp"
#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <windows.h>

namespace standalone::post_anim_velocity {
using Controller = std::uintptr_t;
using Vector = std::array<float, 4>;
using Stock = void (__fastcall*)(Controller, const Vector*);
inline Stock adjust{}, assign{};
inline bool (*ownsPartnerController)(Controller){};
inline thread_local partner_input::Context verifiedContext{};
struct Proof {
    partner_collision::native::Owner owner{};
    std::uint64_t lease{},session{};
    bool operator==(const Proof&)const=default;
};
inline thread_local Proof proof{};
inline void JumpClear(const partner_input::Context& trace,unsigned caller){
    if(caller!=0xde7ab0||!trace.life.actor)return;
    constexpr Vector cleared{};
    partner_input::Observe(trace,partner_input::Stage::CollisionStore,cleared.data(),4,0xde7ab9,trace.life.controller+0x5c0);
}
inline std::atomic<std::uint64_t> stopped{},unproven{};

// Direct calls in the supported image. An unknown return address is still
// guarded and has its own overflow bucket. No controller identity is cached.
inline constexpr unsigned sites[]{
    0xa99208,0xa993ae,0xa99563,0xa99944,0xa99cda,0xa9a0f8,0xa9a2a2,
    0xa9ab5d,0xa9ad56,0xa9b14b,0xa9b740,0xa9bbad,0xa9c341,0xa9cda4,
    0xa9d082,0xa9d34c,0xaa7631,0xb35e2a,0xb35efb,0xb36613,0xb3aa60,
    0xb5dc49,0xb5dc7c,0xba859c,0xbd5d50,0xbf33c6,0xbf7e63,0xc08b4b,
    0xc624b4,0xc6255b,0xc6c037,0xc6c5b1,0xc6c77b,0xce16d6,0xcf1dc2,
    0xcf83cf,0xde3860,0xde39df,0xde7ab0,0xdfbef9,0xe98d58,0xe992c3,
    0xeb5784,0xeb60cf,0xeb619a,0xeb6733,
};
struct Stop {
    std::uint64_t frame{},tick{},life{},generation{},sequence{};
    unsigned caller{},thread{};
    std::array<unsigned,4> bits{};
};
struct Counts {
    std::atomic<std::uint64_t> samples{},stops{},lost{};
    std::atomic_flag busy{};
    Stop last{};
};
inline Counts counts[std::size(sites)+1];
inline Counts& For(unsigned caller){
    auto p=std::lower_bound(std::begin(sites),std::end(sites),caller);
    return counts[p!=std::end(sites)&&*p==caller?size_t(p-sites):std::size(sites)];
}
inline void StopStatus(std::ostream& out){
    out<<",\"postAnimInvalidDeltaStops\":"<<stopped.load()
       <<",\"postAnimInvalidDeltaUnprovenSeat\":"<<unproven.load();
}
inline void CallerStatus(std::ostream& out){
    out<<",\"conversions\":[";
    bool comma=false;
    for(size_t i=0;i<std::size(counts);++i){
        auto& entry=counts[i];
        const auto total=entry.samples.load(),bad=entry.stops.load();
        if(!total&&!bad)continue;
        if(comma)out<<',';
        comma=true;
        out<<"{\"callerRva\":"<<(i<std::size(sites)?sites[i]:0)
           <<",\"traced\":"<<total<<",\"stops\":"<<bad<<",\"missed\":"<<entry.lost.load();
        if(bad&&!entry.busy.test_and_set(std::memory_order_acquire)){
            const auto last=entry.last;
            entry.busy.clear(std::memory_order_release);
            if(last.tick)out<<",\"last\":{\"frame\":"<<last.frame<<",\"tick\":"<<last.tick
                <<",\"callerRva\":"<<last.caller<<",\"thread\":"<<last.thread<<",\"life\":"<<last.life
                <<",\"generation\":"<<last.generation<<",\"sequence\":"<<last.sequence
                <<",\"bits\":["<<last.bits[0]<<','<<last.bits[1]<<','<<last.bits[2]<<','<<last.bits[3]<<"]}";
        }
        out<<'}';
    }
    out<<']';
}
template<class ReadSeat>
inline bool RejectWithSeat(Controller controller,const Vector* delta,unsigned caller,ReadSeat readSeat){
    const auto incoming=GetLastError();
    const auto trace=partner_input::Controller(controller);
    if(trace.life.actor)++For(caller).samples;
    if(delta&&motion_warning::Bad(delta->data(),3)){
        partner_input::Deferred defer;
        const Vector raw=*delta;
        partner_input::Observe(trace,partner_input::Stage::CollisionRead,&raw,4,caller,reinterpret_cast<Controller>(delta));
        // This is the controller's own adjustment entry. The physical
        // controller (including an alias) is the only player exemption.
        // A bad adjustment is always stopped otherwise; the zero reset is
        // written only when the seat proves a separate controller.
        using partner_collision::native::Relation;
        const auto relation=partner_collision::native::Classify(controller,readSeat);
        if(controller&&relation!=Relation::Physical){
            if(relation==Relation::Unknown){
                ++unproven;
                SetLastError(incoming);
                return true;
            }
            const Stop record{partner_input::frameNumber.load(),GetTickCount64(),trace.epoch,
                trace.life.generation,trace.seq,caller,GetCurrentThreadId(),
                std::bit_cast<std::array<unsigned,4>>(raw)};
            alignas(16) static constexpr Vector zero{};
            SetLastError(incoming);
            assign(controller,&zero);
            const auto outgoing=GetLastError();
            ++stopped;
            auto& entry=For(caller);++entry.stops;
            if(!entry.busy.test_and_set(std::memory_order_acquire)){
                entry.last=record;entry.busy.clear(std::memory_order_release);
            }else ++entry.lost;
            partner_input::Observe(trace,partner_input::Stage::Guard,&raw,4,caller,reinterpret_cast<Controller>(delta));
            JumpClear(trace,caller);
            SetLastError(outgoing);
            return true;
        }
    }else if(trace.life.actor){
        partner_input::Native(trace,partner_input::Stage::CollisionRead,delta,4,caller);
    }
    SetLastError(incoming);
    return false;
}
inline bool Reject(Controller controller,const Vector* delta,unsigned caller){
    return RejectWithSeat(controller,delta,caller,native_join::native::Seat);
}
// The native stub preserves every original argument on the pass-through arm.
inline void Update(Controller controller,const Vector* delta,unsigned caller=0xa9ab5d){
    if(!Reject(controller,delta,caller)){
        adjust(controller,delta);
        JumpClear(partner_input::Controller(controller),caller);
    }
}
}
