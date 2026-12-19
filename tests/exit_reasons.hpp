// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/exit_watch.hpp"
#include "../tools/exit_evidence.hpp"

extern "C" decltype(&ExitProcess) __imp_ExitProcess;
extern "C" decltype(&TerminateProcess) __imp_TerminateProcess;
namespace exit_tests {
using namespace standalone;
namespace ev=standalone::exit_receipt;
namespace obs=standalone::exit_observations;
inline void Handled(){
    __try { *reinterpret_cast<volatile unsigned*>(std::uintptr_t{0x1234})=7; }
    __except(EXCEPTION_EXECUTE_HANDLER){}
}
inline void Check(){
    obs::State state{};
    EXCEPTION_RECORD e{};
    e.ExceptionCode=EXCEPTION_ACCESS_VIOLATION;e.NumberParameters=2;
    for(unsigned i=1;i<=8;++i){
        e.ExceptionAddress=reinterpret_cast<void*>(std::uintptr_t{0x1000}+i);
        e.ExceptionInformation[1]=i;
        state.Fault(e);
    }
    e.ExceptionInformation[0]=8;
    state.Fault(e);
    for(int i=0;i<20;++i)state.Fault(e);
    struct Module {std::wstring path;ev::Word base,size;};
    ev::Receipt r{};
    std::array<Module,1> modules{Module{L"C:\\fixture.dll",0x1000,32}};
    ev::Finish(r,state,modules,GetTickCount64());
    crash_report_tests::Require(r.faults[0].access==8&&r.faults[0].offset==8&&r.faults[1].access==0&&
        r.faults[1].offset==8&&r.faults[5].offset==4,"distinct sites and access kind after rotation");
    state.faults[0].order=obs::Busy;
    r={};ev::Finish(r,state,modules,GetTickCount64());
    crash_report_tests::Require(!r.faults[5].order,"torn observation omitted");
    std::puts("PASS r624 distinct exception rotation and interrupted publication");
}
inline int Child(std::string_view kind){
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    const auto dir=std::filesystem::current_path();
    const auto dll=LoadLibraryW((dir/L"exit-caller.dll").c_str());
    if(!dll)return 80;
    if(!reports::StartCapture(freeze::Birth(GetCurrentProcess()),std::string(64,'a'),std::string(64,'b'),false))return 81;
    if(freeze::Start(dir,dir/freeze::HelperName))return 82;
    if(!status_quit::Arm(reinterpret_cast<void**>(&__imp_ExitProcess),
                         reinterpret_cast<void**>(&__imp_TerminateProcess),true))return 83;
    status_quit::ready=true;
    status_quit::Watch watch;
    const auto window=CreateWindowW(L"STATIC",L"fixture",WS_POPUP,0,0,8,8,nullptr,nullptr,nullptr,nullptr);
    if(!window)return 84;
    watch.Window(window,GetCurrentThreadId());
    watch.Refresh(GetTickCount64());
    auto& local=*obs::live.load();
    local.scene=(7u<<8)|4;local.down=2;local.gameTick=GetTickCount64();
    freeze::Frame(GetTickCount64());
    Sleep(800);
    if(kind=="close"||kind=="quit"){
        Handled();Handled();
        if(kind=="close")SendMessageW(window,WM_CLOSE,0,0);
        else {PostQuitMessage(1);MSG msg{};GetMessageW(&msg,nullptr,0,0);}
        ExitProcess(1);
    }
    if(kind=="unhandled")return *reinterpret_cast<volatile int*>(std::uintptr_t{0x1234});
    if(kind=="external"){
        std::puts("ready");std::fflush(stdout);
        Sleep(20000);return 85;
    }
    if(kind=="module"||kind=="orderly"){
        using End=int (*)(BOOL);
        const auto address=GetProcAddress(dll,"EndFixture");
        End end{};std::memcpy(&end,&address,sizeof(end));
        return end?end(kind=="orderly"):86;
    }
    if(kind=="direct")TerminateProcess(GetCurrentProcess(),1);
    return 87;
}
}
