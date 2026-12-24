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
inline HANDLE reported{},drained{};
inline bool observeOnly{},quietReport{};
inline const std::atomic<bool>* waitGateway{};
inline bool Hosted(){return waitGateway&&waitGateway->load();}
inline DWORD workerId{};
inline decltype(&ExitProcess) originalExit{};
inline decltype(&TerminateProcess) originalTerminate{};
inline decltype(&CompareObjectHandles) sameObject{};
inline std::atomic<bool> requested{};
inline void Drain(){
    requested.store(true,std::memory_order_release);
    if(GetCurrentThreadId()==workerId)return;
    // Only quiet mode depends on a single terminal report. In periodic
    // mode the one drain wait covers formatting and both recorders together.
    if(Hosted()){
        static const auto deadline=GetTickCount64()+2000;
        const auto now=GetTickCount64();
        if(now<deadline)WaitForSingleObject(drained,static_cast<DWORD>(deadline-now));
        return;
    }
    if(quietReport&&WaitForSingleObject(reported,10000)!=WAIT_OBJECT_0)return;
    WaitForSingleObject(drained,500);
}
inline void RecordExit(UINT code,void* caller){
    if(auto* state=exit_observations::live.load())
        state->Call(exit_observations::Exit,code,caller);
}
inline void WINAPI BeforeExit(UINT code){
    const auto saved=GetLastError();
    RecordExit(code,_ReturnAddress());
    exit_receipt::Quit(code);
    if(!observeOnly||Hosted())Drain();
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
    // The retail CRT can end its own process directly. Preserve immediate
    // failure exits and termination of other processes.
    if(code==0&&pseudo){
        exit_receipt::Quit(code);
        if(!observeOnly||Hosted())Drain();
    }
    SetLastError(saved);
    const BOOL ok=originalTerminate(target,code);
    if(!ok&&ticket)state->Returned(ticket);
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
inline bool Arm(void** exitImport,void** terminateImport,bool periodic=false,
                bool alignment=false,bool shield=false){
    quietReport=!periodic;
    observeOnly=periodic&&!alignment&&!shield;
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
    workerId=GetCurrentThreadId();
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
// A blocking router call can outlive the exit wait. Signal completion before the
// jthread joins in that case. The worker stays owned and cannot start another cleanup call.
struct Workers {
    static constexpr DWORD GatewayGraceMs=1250;
    std::atomic<std::uint64_t> gatewayDeadline{};
    std::jthread lobby,resolver,gateway;
    Completion complete;
    void StopGateway(){
        if(!gatewayDeadline.load())gatewayDeadline.store(GetTickCount64()+GatewayGraceMs);
        gateway.request_stop();
    }
    ~Workers(){
        if(!Hosted()||!gateway.joinable())return;
        StopGateway();
        const auto end=gatewayDeadline.load(),now=GetTickCount64();
        if(now<end)WaitForSingleObject(gateway.native_handle(),static_cast<DWORD>(end-now));
    }
    bool Stopping(bool windowEnded)const{return requested.load(std::memory_order_acquire)||windowEnded;}
};
}
