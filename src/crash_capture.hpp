// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "result_trace.hpp"
#include "fault_memory.hpp"
#include <windows.h>
#include "exit_observations.hpp"
#include "lib/join-run/network_activity.hpp"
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
    std::uint64_t birth{};
    std::atomic<bool> allowed{},observedAllowed{};
    std::atomic<ULONGLONG> observedAt{};
    std::array<char,65> gameHash{},pluginHash{};
    std::atomic<unsigned> role{},sequence{};
    std::atomic<bool> runLive{};
    std::atomic_flag writing{};
    std::atomic<DWORD> exception{},thread{};
    std::atomic<std::uint64_t> pc{};
    // Zero until verified. A timestamp leases the window only while both
    // menu and join service observations are fresh. Closure is final this launch.
    std::atomic<ULONGLONG> uploadWindow{};
    exit_observations::State localExit;
    result_trace::Book results;
    static constexpr ULONGLONG Closed=UINT64_MAX,FreshMs=250;
    void CloseWindow(){uploadWindow.store(Closed);}
    void PublishWindow(ULONGLONG menu,const native_join::NetworkActivity& activity,ULONGLONG now){
        auto previous=uploadWindow.load();
        if(previous==Closed)return;
        if(!activity.Idle()||menu==Closed||(previous&&now>previous&&now-previous>FreshMs)||
           (menu&&now>menu&&now-menu>FreshMs)){CloseWindow();return;}
        if(!menu)return;
        // A concurrent departure always wins, even if this observation
        // was sampled before the frame or menu worker stopped.
        uploadWindow.compare_exchange_strong(previous,menu<now?menu:now);
    }
    bool WindowOpen(ULONGLONG now)const{
        const auto beat=uploadWindow.load();
        return beat&&beat!=Closed&&now>=beat&&now-beat<=FreshMs;
    }
};
inline std::atomic<Capture*> capture{};
inline void CloseWindow(){
    if(auto* s=capture.load())s->CloseWindow();
}
inline HANDLE mappingLifetime{};
inline PVOID observer{};
inline bool PinReporter(){
    HMODULE module{};
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&mappingLifetime),&module)!=FALSE;
}
inline void Retire(){
    capture.store(nullptr);
    if(observer){RemoveVectoredExceptionHandler(observer);observer=nullptr;}
    // A concurrent first-chance callback may still own the view. Both the
    // module and its single mapping have process lifetime.
}
inline std::wstring MappingName(DWORD pid,std::uint64_t birth){
    return L"Local\\NoReturnReport."+std::to_wstring(pid)+L"."+std::to_wstring(birth);
}
inline bool CrashExit(DWORD code){
    switch(code){
    case EXCEPTION_ACCESS_VIOLATION:case EXCEPTION_BREAKPOINT:case EXCEPTION_SINGLE_STEP:
    case EXCEPTION_STACK_OVERFLOW:case EXCEPTION_ILLEGAL_INSTRUCTION:case EXCEPTION_IN_PAGE_ERROR:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:case EXCEPTION_FLT_DIVIDE_BY_ZERO:case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:case EXCEPTION_DATATYPE_MISALIGNMENT:
    case 0xc0000409u:case 0xc0000374u:case 0xc0000602u:case 0x40000015u:case 0xe06d7363u:return true;
    default:return false;
    }
}
// First chance is just a hint. A handled fault followed by a normal exit is
// never a crash. No file operations, waits, stack walks or exception ownership.
inline LONG CALLBACK Observe(EXCEPTION_POINTERS* info) noexcept {
    fault_memory::Observe(info);
    auto* s=capture.load(std::memory_order_acquire);
    if(!s||!info||!info->ExceptionRecord)return EXCEPTION_CONTINUE_SEARCH;
    const auto& e=*info->ExceptionRecord;
    s->localExit.Fault(e);
    if(CrashExit(e.ExceptionCode)&&!s->writing.test_and_set(std::memory_order_acquire)){
        s->exception.store(0);
        s->observedAt=GetTickCount64();
        s->observedAllowed=s->allowed.load();
        s->pc.store(reinterpret_cast<std::uintptr_t>(e.ExceptionAddress));
        s->thread.store(GetCurrentThreadId());
        s->exception.store(e.ExceptionCode);
        s->writing.clear(std::memory_order_release);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
inline bool StartCapture(std::uint64_t birth,std::string_view game,std::string_view plugin,
                         bool allowed,decltype(&AddVectoredExceptionHandler) install=&AddVectoredExceptionHandler){
    if(mappingLifetime||!PinReporter())return false;
    if(!birth||game.size()!=64||plugin.size()!=64)return false;
    const auto name=MappingName(GetCurrentProcessId(),birth);
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Capture),name.c_str());
    if(!mapping)return false;
    if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(mapping);return false;}
    auto* view=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Capture));
    if(!view){CloseHandle(mapping);return false;}
    // A mapped view alone does not preserve the name for the helper.
    mappingLifetime=mapping;
    auto* state=::new(view) Capture{};
    game.copy(state->gameHash.data(),64);
    plugin.copy(state->pluginHash.data(),64);
    state->birth=birth;
    state->allowed=allowed;
    observer=install(0,&Observe);
    if(!observer){
        UnmapViewOfFile(view);CloseHandle(mapping);mappingLifetime=nullptr;
        return false;
    }
    result_trace::current.store(&state->results);
    exit_observations::live.store(&state->localExit);
    capture.store(state,std::memory_order_release);
    state->ready.store(1,std::memory_order_release);
    return true;
}
inline void Status(bool host,bool live,unsigned sequence){
    if(auto* s=capture.load(std::memory_order_acquire)){
        s->role.store(host?1u:2u);
        s->runLive.store(live);
        s->sequence.store(sequence);
    }
}
}
