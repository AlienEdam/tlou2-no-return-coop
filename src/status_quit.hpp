#pragma once
#include "worker_deadline.hpp"
#include <windows.h>
#include <atomic>
#include <thread>
#include <intrin.h>
#include <cstring>
#include "exit_receipt.hpp"

namespace standalone::status_quit {
// The network worker owns the journals. Notify it while Windows still allows
// other threads to run. The event belongs to the process once the import is armed.
inline HANDLE reported{},drained{};
inline const std::atomic<bool>* waitGateway{};
inline bool Hosted(){return waitGateway&&waitGateway->load();}
inline decltype(&ExitProcess) originalExit{};
inline decltype(&TerminateProcess) originalTerminate{};
inline decltype(&CompareObjectHandles) sameObject{};
inline std::atomic<bool> requested{};
// Notify the worker. Never wait for formatting, storage or gateway cleanup
// in a window callback, process exit import or under the loader lock.
inline void Request(){
    result_trace::Begin(GetTickCount64());
    requested.store(true,std::memory_order_release);
}
inline void RecordExit(UINT code,void* caller){
    if(auto* state=exit_observations::live.load())
        state->Call(exit_observations::Exit,code,caller);
}
inline void WINAPI BeforeExit(UINT code){
    const auto saved=GetLastError();
    RecordExit(code,_ReturnAddress());
    exit_receipt::Quit(code);
    Request();
    result_trace::Exit("forward ExitProcess",{code});
    SetLastError(saved);
    originalExit(code);
}
inline BOOL WINAPI BeforeTerminate(HANDLE target,UINT code){
    const DWORD saved=GetLastError();
    const bool pseudo=target==GetCurrentProcess();
    auto* state=exit_observations::live.load();
    exit_observations::Word ticket{};
    if(state&&(pseudo||(target&&(sameObject?sameObject(target,GetCurrentProcess()):GetProcessId(target)==GetCurrentProcessId()))))
        ticket=state->Call(exit_observations::Terminate,code,_ReturnAddress());
    // A pseudo-handle is unambiguously our own full-access process.
    // A real handle can be query-only. A denied call must leave play live.
    if(pseudo){
        Request();
        if(!code)exit_receipt::Quit(code);
    }
    if(pseudo||ticket)result_trace::Exit("forward TerminateProcess",{code,pseudo,ticket});
    SetLastError(saved);
    const BOOL ok=originalTerminate(target,code);
    if(!ok&&ticket){
        const auto error=GetLastError();
        state->Returned(ticket);
        result_trace::Exit("termination returned",{ticket,error});
        SetLastError(error);
    }
    return ok;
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
inline bool Arm(void** exitImport,void** terminateImport,bool=false,bool=false,bool=false){
    drained=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    reported=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(!drained||!reported){
        if(drained)CloseHandle(drained);
        if(reported)CloseHandle(reported);
        drained=reported=nullptr;return false;
    }
    const auto compare=GetProcAddress(GetModuleHandleW(L"kernelbase.dll"),"CompareObjectHandles");
    std::memcpy(&sameObject,&compare,sizeof(compare));
    originalExit=&ExitProcess;
    originalTerminate=&TerminateProcess;
    const bool orderly=ReplaceImport(exitImport,reinterpret_cast<void*>(originalExit),reinterpret_cast<void*>(&BeforeExit));
    const bool direct=ReplaceImport(terminateImport,reinterpret_cast<void*>(originalTerminate),reinterpret_cast<void*>(&BeforeTerminate));
    if(!orderly&&!direct){CloseHandle(drained);CloseHandle(reported);drained=reported=nullptr;}
    if(auto* r=exit_receipt::current.load())r->armed=unsigned(orderly)|unsigned(direct)*2;
    return orderly&&direct;
}
struct Completion {
    static void Reported(){if(reported)SetEvent(reported);}
    ~Completion(){Reported();if(drained)SetEvent(drained);}
};
// A blocking router call can outlive the exit budget. It keeps its own state,
// so the exit goes on and any unfinished cleanup is left to the lease.
struct Workers {
    std::jthread lobby,resolver,gateway;
    Completion complete;
    ~Workers(){
        if(Hosted()||result_trace::Closing())result_trace::Finish(gateway,"gateway");
        if(result_trace::Closing()){
            result_trace::Finish(lobby,"lobby");
            result_trace::Finish(resolver,"resolver");
            result_trace::Exit("network worker finished");
        }
    }
    bool Stopping(bool windowEnded)const{return requested.load(std::memory_order_acquire)||windowEnded;}
};
}
