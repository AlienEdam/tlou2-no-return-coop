// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "result_trace.hpp"
#include <windows.h>
#include <atomic>
#include <cstdint>

namespace standalone::exit_observations {
using Word=std::uint64_t;
using Atomic=std::atomic<Word>;
static_assert(Atomic::is_always_lock_free);
inline constexpr unsigned Capacity=6,Attempts=8;
inline constexpr Word Busy=Word{1}<<63;
enum Method : Word { Exit=1, Terminate=2 };

// Page-file mapping only. Each writer makes a single claim. An interrupted
// publication stays marked busy and is ignored by the post-exit reader.
struct Slot {
    Atomic order{},code{},thread{},tick{},pc{},access{},address{};
};
struct State {
    Atomic serial{};
    Slot faults[Capacity];
    struct Attempt {
        Atomic method{},pc{},thread{},code{},tick{},overlap{},published{};
    } calls[Attempts];
    // One atomic timeline. Low 32 bits reserve rows, high bits mark failed
    // returns. Reservation itself survives even if the writer stops there.
    Atomic timeline{};
    Atomic message{},windowHooks{},scene{},down{},sceneTick{};
    void Scene(Word value,Word now) noexcept {
        // Serialized frame publisher. Reject a half-written sample at exit.
        sceneTick=0;scene=value;sceneTick=now;
    }
    void Down(bool value,Word now) noexcept {down=(now<<2)|(value?2:1);}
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
        const Word prior=timeline.fetch_add(1);
        const Word index=prior&UINT32_MAX;
        if(index>=Attempts)return 0;
        auto& slot=calls[index];
        slot.overlap=(prior>>32)!=((Word{1}<<index)-1);
        slot.method=method;slot.pc=reinterpret_cast<Word>(caller);
        slot.thread=GetCurrentThreadId();slot.code=code;slot.tick=GetTickCount64();
        slot.published.store(1,std::memory_order_release);
        return index+1;
    }
    void Returned(Word ticket) noexcept {timeline.fetch_or(Word{1}<<(31+ticket));}
};
// Retiring the upload/exception observer must not disarm the quit observers.
// StartCapture pins both this image and the single view until process exit.
inline std::atomic<State*> live{};
inline void Message(UINT id) noexcept {
    if(id==WM_CLOSE||id==WM_QUIT||id==SC_CLOSE){
        if(auto* state=live.load())state->message=(GetTickCount64()<<16)|id;
        result_trace::Exit("window message",{id});
    }
}
}
