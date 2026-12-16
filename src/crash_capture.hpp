// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <new>
#include <string>
#include <string_view>

namespace standalone::reports {
// A page-file mapping keeps the old freeze journal ABI and the private PC out
// of the public archive. The helper retains its view across parent termination.
struct Capture {
    std::atomic<unsigned> ready{};
    std::array<char,65> gameHash{},pluginHash{};
    std::atomic<unsigned> role{},sequence{};
    std::atomic<bool> runLive{};
    std::atomic_flag writing{};
    std::atomic<DWORD> exception{},thread{};
    std::atomic<std::uint64_t> pc{};
};
inline std::atomic<Capture*> capture{};
inline HANDLE mappingLifetime{};
inline std::wstring MappingName(DWORD pid,std::uint64_t birth){
    return L"Local\\NoReturnReport."+std::to_wstring(pid)+L"."+std::to_wstring(birth);
}
inline bool CrashExit(DWORD code){
    return (code&0xc0000000u)==0xc0000000u || code==EXCEPTION_BREAKPOINT ||
           code==EXCEPTION_SINGLE_STEP || code==0x40000015u;
}
// First chance is just a hint. A handled fault followed by a normal exit is
// never a crash. No file operations, waits, stack walks or exception ownership.
inline LONG CALLBACK Observe(EXCEPTION_POINTERS* info) noexcept {
    auto* s=capture.load(std::memory_order_acquire);
    if(!s||!info||!info->ExceptionRecord)return EXCEPTION_CONTINUE_SEARCH;
    const auto& e=*info->ExceptionRecord;
    if(CrashExit(e.ExceptionCode)&&!s->writing.test_and_set(std::memory_order_acquire)){
        s->exception.store(0);
        s->pc.store(reinterpret_cast<std::uintptr_t>(e.ExceptionAddress));
        s->thread.store(GetCurrentThreadId());
        s->exception.store(e.ExceptionCode);
        s->writing.clear(std::memory_order_release);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
inline void StartCapture(std::uint64_t birth,std::string_view game,std::string_view plugin){
    if(!birth||game.size()!=64||plugin.size()!=64)return;
    const auto name=MappingName(GetCurrentProcessId(),birth);
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Capture),name.c_str());
    if(!mapping)return;
    if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(mapping);return;}
    auto* view=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Capture));
    if(!view){CloseHandle(mapping);return;}
    // A mapped view alone does not preserve the name for the helper.
    mappingLifetime=mapping;
    auto* state=::new(view) Capture{};
    game.copy(state->gameHash.data(),64);
    plugin.copy(state->pluginHash.data(),64);
    capture.store(state,std::memory_order_release);
    AddVectoredExceptionHandler(0,&Observe);
    state->ready.store(1,std::memory_order_release);
}
inline void Status(bool host,bool live,unsigned sequence){
    if(auto* s=capture.load(std::memory_order_acquire)){
        s->role.store(host?1u:2u);
        s->runLive.store(live);
        s->sequence.store(sequence);
    }
}
}
