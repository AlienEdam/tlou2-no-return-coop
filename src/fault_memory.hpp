// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <array>
#include <atomic>
#include <cstdint>

// Two r815 crashes hit a damaged object, and the crash file left its memory
// out. Windows does keep this module's data. So the first look at a fault in
// the game copies the memory around each register into plain static storage.
// Nothing is written to disk or sent anywhere from here.
namespace standalone::fault_memory {
inline constexpr std::size_t Around=0x400,Registers=15,Faults=4;
struct Window {
    std::uint64_t value{},from{},bytes{};
    std::array<unsigned char,2*Around> data{};
};
struct Fault {
    std::uint64_t tick{},pc{},address{};
    std::uint32_t thread{},code{};
    // Order: rax rcx rdx rbx rbp rsi rdi r8 r9 r10 r11 r12 r13 r14 r15.
    std::array<Window,Registers> windows{};
};
struct Store {
    // Found by these words when a crash file is read.
    std::array<std::uint64_t,2> mark{0x4d454d5f544c5541ULL,0x3731385f52554f59ULL};
    std::atomic<std::uint32_t> count{};
    std::atomic<std::uintptr_t> image{},size{};
    std::atomic_flag busy{};
    std::array<Fault,Faults> faults{};
};
inline Store store;
inline void Arm(std::uintptr_t image,std::uintptr_t size){store.size.store(size);store.image.store(image);}
// Copy whole pages at most, so one missing page costs only its own part.
template<class Read> void Copy(Window& w,std::uint64_t value,Read read){
    w={};w.value=value;
    if(value<0x10000+Around||value>0x00007fffffff0000ULL-Around)return;
    w.from=value-Around;
    for(std::uint64_t at=w.from,end=value+Around;at<end;){
        const auto page=(at&~0xfffULL)+0x1000,next=page<end?page:end;
        if(read(at,w.data.data()+(at-w.from),static_cast<std::size_t>(next-at)))w.bytes+=next-at;
        at=next;
    }
}
inline bool ReadSelf(std::uint64_t at,void* out,std::size_t n){
    SIZE_T got{};
    return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),out,n,&got)&&got==n;
}
// The newest faults stay. A handled fault can use a place, never the last one.
inline void Observe(const EXCEPTION_POINTERS* info) noexcept {
    if(!info||!info->ExceptionRecord||!info->ContextRecord)return;
    const auto& e=*info->ExceptionRecord;const auto& c=*info->ContextRecord;
    const auto image=store.image.load();
    if(e.ExceptionCode!=EXCEPTION_ACCESS_VIOLATION||!image||c.Rip<image||c.Rip-image>=store.size.load())return;
    if(store.busy.test_and_set(std::memory_order_acquire))return;
    const auto error=GetLastError();
    auto& f=store.faults[store.count.load()%Faults];
    f.tick=GetTickCount64();f.pc=c.Rip-image;f.thread=GetCurrentThreadId();f.code=e.ExceptionCode;
    f.address=e.NumberParameters>1?e.ExceptionInformation[1]:0;
    const std::uint64_t values[Registers]{c.Rax,c.Rcx,c.Rdx,c.Rbx,c.Rbp,c.Rsi,c.Rdi,c.R8,c.R9,c.R10,c.R11,c.R12,c.R13,c.R14,c.R15};
    for(std::size_t i=0;i<Registers;++i)Copy(f.windows[i],values[i],&ReadSelf);
    store.count.fetch_add(1);
    SetLastError(error);
    store.busy.clear(std::memory_order_release);
}
}
