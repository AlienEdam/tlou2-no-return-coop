#pragma once
#include <windows.h>
#include <atomic>
#include <thread>
#include "exit_receipt.hpp"

namespace standalone::status_quit {
// The network worker owns the journals. Notify it while Windows still allows
// other threads to run. The event belongs to the process once the import is armed.
inline HANDLE drained{};
inline bool observeOnly{};
inline DWORD workerId{};
inline decltype(&ExitProcess) originalExit{};
inline decltype(&TerminateProcess) originalTerminate{};
inline std::atomic<bool> requested{};
inline void Drain(){
    requested.store(true,std::memory_order_release);
    if(GetCurrentThreadId()!=workerId)
        WaitForSingleObject(drained,10000);
}
inline void WINAPI BeforeExit(UINT code){
    exit_receipt::Quit(code);
    if(!observeOnly)Drain();
    originalExit(code);
}
inline BOOL WINAPI BeforeTerminate(HANDLE target,UINT code){
    // The retail CRT can end its own process directly. Preserve immediate
    // failure exits and termination of other processes.
    if(code==0&&target==GetCurrentProcess()){
        const DWORD error=GetLastError();
        exit_receipt::Quit(code);
        if(!observeOnly)Drain();
        SetLastError(error);
    }
    return originalTerminate(target,code);
}
inline bool ReplaceImport(void** slot,void* expected,void* replacement){
    if(*slot!=expected)return false;
    DWORD protection{};
    if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&protection))return false;
    const auto previous=InterlockedCompareExchangePointer(slot,replacement,expected);
    DWORD unused{};
    VirtualProtect(slot,sizeof(void*),protection,&unused);
    return previous==expected;
}
inline bool Arm(void** exitImport,void** terminateImport,bool passive=false){
    observeOnly=passive;
    drained=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(!drained)return false;
    originalExit=&ExitProcess;
    originalTerminate=&TerminateProcess;
    workerId=GetCurrentThreadId();
    const bool orderly=ReplaceImport(exitImport,reinterpret_cast<void*>(originalExit),reinterpret_cast<void*>(&BeforeExit));
    const bool direct=ReplaceImport(terminateImport,reinterpret_cast<void*>(originalTerminate),reinterpret_cast<void*>(&BeforeTerminate));
    if(!orderly&&!direct){CloseHandle(drained);drained=nullptr;}
    if(auto* r=exit_receipt::current.load())r->armed=unsigned(orderly)|unsigned(direct)*2;
    return orderly&&direct;
}
struct Completion {
    ~Completion(){if(drained)SetEvent(drained);}
};
// Destruction signals the completed journal before joining any network worker.
struct Workers {
    std::jthread lobby,resolver,gateway;
    Completion complete;
    bool Stopping(bool windowEnded)const{return requested.load(std::memory_order_acquire)||windowEnded;}
};
}
