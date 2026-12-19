#pragma once
#include <windows.h>
#include <atomic>
#include <thread>
#include <intrin.h>
#include <cstring>
#include "exit_receipt.hpp"

namespace standalone::status_quit {
// The network worker owns the journals. Notify it while Windows still allows
// other threads to run. The event belongs to the process once the import is armed.
inline HANDLE drained{};
inline bool observeOnly{};
inline DWORD workerId{};
inline decltype(&ExitProcess) originalExit{};
inline decltype(&TerminateProcess) originalTerminate{};
inline decltype(&CompareObjectHandles) sameObject{};
inline std::atomic<bool> requested{};
inline void Drain(){
    requested.store(true,std::memory_order_release);
    if(GetCurrentThreadId()!=workerId)
        WaitForSingleObject(drained,10000);
}
inline void RecordExit(UINT code,void* caller){
    if(auto* state=exit_observations::live.load())
        state->Call(exit_observations::Exit,code,caller);
}
inline void WINAPI BeforeExit(UINT code){
    RecordExit(code,_ReturnAddress());
    exit_receipt::Quit(code);
    if(!observeOnly)Drain();
    originalExit(code);
}
inline BOOL ForwardTerminate(HANDLE target,UINT code,void* caller,bool retail){
    const DWORD saved=GetLastError();
    const bool pseudo=target==GetCurrentProcess();
    auto* state=exit_observations::live.load();
    exit_observations::Word ticket{};
    if(state&&(pseudo||(target&&(sameObject?sameObject(target,GetCurrentProcess()):GetProcessId(target)==GetCurrentProcessId()))))
        ticket=state->Call(exit_observations::Terminate,code,caller);
    // The retail CRT can end its own process directly. Preserve immediate
    // failure exits and termination of other processes.
    if(retail&&code==0&&pseudo){
        exit_receipt::Quit(code);
        if(!observeOnly)Drain();
    }
    SetLastError(saved);
    const BOOL ok=originalTerminate(target,code);
    if(!ok&&ticket)state->calls[1].order.compare_exchange_strong(ticket,0);
    return ok;
}
inline BOOL WINAPI BeforeTerminate(HANDLE target,UINT code){
    return ForwardTerminate(target,code,_ReturnAddress(),true);
}
// Additional modules always forward immediately, even on an orderly exit.
inline void WINAPI ObserveExit(UINT code){
    RecordExit(code,_ReturnAddress());
    originalExit(code);
}
inline BOOL WINAPI ObserveTerminate(HANDLE target,UINT code){
    return ForwardTerminate(target,code,_ReturnAddress(),false);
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
    const auto compare=GetProcAddress(GetModuleHandleW(L"kernelbase.dll"),"CompareObjectHandles");
    std::memcpy(&sameObject,&compare,sizeof(compare));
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
