// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>

namespace standalone::exit_observations {
using Word=std::uint64_t;
using Atomic=std::atomic<Word>;
static_assert(Atomic::is_always_lock_free);
inline constexpr unsigned Capacity=6;
inline constexpr Word Busy=Word{1}<<63;
enum Method : Word { Exit=1, Terminate=2 };

// Page-file mapping only. Each writer makes a single claim. An interrupted
// publication stays marked busy and is ignored by the post-exit reader.
struct Slot {
    Atomic order{},code{},thread{},tick{},pc{},access{},address{};
};
struct State {
    Atomic serial{};
    Slot faults[Capacity],calls[2];
    Atomic message{},windowHooks{},imports{},scan{},scene{},down{},gameTick{};
    void Fault(const EXCEPTION_RECORD& e) noexcept {
        const Word tid=GetCurrentThreadId(),ip=reinterpret_cast<Word>(e.ExceptionAddress);
        const bool av=e.ExceptionCode==EXCEPTION_ACCESS_VIOLATION&&e.NumberParameters>=2;
        const Word kind=av?e.ExceptionInformation[0]:UINT64_MAX;
        const Word target=av?e.ExceptionInformation[1]:0;
        const auto order=serial.fetch_add(1)+1;
        Slot* chosen=nullptr;
        Word oldest=Busy;
        for(auto& slot:faults){
            const Word n=slot.order.load();
            if(n&Busy)continue;
            if(n&&slot.pc==ip&&slot.code==e.ExceptionCode&&slot.thread==tid&&
               slot.access==kind&&slot.address==target){
                chosen=&slot;oldest=n;break;
            }
            if(n<oldest){chosen=&slot;oldest=n;}
        }
        if(!chosen||oldest>=order||!chosen->order.compare_exchange_strong(oldest,Busy|order))return;
        chosen->pc=ip;chosen->thread=tid;chosen->code=e.ExceptionCode;
        chosen->access=kind;chosen->address=target;chosen->tick=GetTickCount64();
        chosen->order.store(order,std::memory_order_release);
    }
    Word Call(Method method,UINT code,void* caller) noexcept {
        auto& slot=calls[method-1];
        const auto order=serial.fetch_add(1)+1;
        auto previous=slot.order.load();
        if(previous>=order||!slot.order.compare_exchange_strong(previous,Busy|order))return 0;
        slot.pc=reinterpret_cast<Word>(caller);slot.thread=GetCurrentThreadId();
        slot.code=code;slot.tick=GetTickCount64();
        slot.order.store(order,std::memory_order_release);
        return order;
    }
};
// Retiring the upload/exception observer must not disarm the quit observers.
// StartCapture pins both this image and the single view until process exit.
inline std::atomic<State*> live{};
inline void Message(UINT id) noexcept {
    if(id==WM_CLOSE||id==WM_QUIT||id==SC_CLOSE)
        if(auto* state=live.load())state->message=(GetTickCount64()<<16)|id;
}
}
