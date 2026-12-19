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
    struct Module {std::wstring path;ev::Word base,size,timestamp{};};
    ev::Receipt r{};
    std::array<Module,1> modules{Module{L"C:\\fixture.dll",0x1000,32}};
    ev::Finish(r,state,modules,GetTickCount64(),0);
    crash_report_tests::Require(r.faults[0].access==8&&r.faults[0].offset==8&&r.faults[1].access==0&&
        r.faults[1].offset==8&&r.faults[5].offset==4,"distinct sites and access kind after rotation");
    state.faults[0].order=obs::Busy;
    r={};ev::Finish(r,state,modules,GetTickCount64(),0);
    crash_report_tests::Require(!r.faults[5].order,"torn observation omitted");
    using crash_report_tests::Require;
    auto reused=modules;
    reused[0].path=L"replacement.dll";
    Require(ev::Changed(modules,reused)&&!ev::Changed(modules,modules),"replacement at same base");
    reused=modules;reused[0].timestamp=72;
    Require(ev::Changed(modules,reused),"same name and size but new timestamp");
    for(bool reverse:{false,true})for(bool equal:{false,true})for(bool failed:{false,true}){
        obs::State race{};
        std::atomic<unsigned> turn{};
        auto writer=[&](unsigned id){
            const bool first=(id==unsigned(reverse));
            if(!first)while(!turn.load())std::this_thread::yield();
            const auto ticket=race.Call(obs::Terminate,equal?1:id+1,reinterpret_cast<void*>(std::uintptr_t{0x1004}+id));
            if(first){
                turn=1;
                while(turn.load()!=2)std::this_thread::yield();
            }else turn=2;
            if(failed&&!id)race.Returned(ticket);
        };
        std::thread a(writer,0u),b(writer,1u);a.join();b.join();
        r={};ev::Finish(r,race,reused,GetTickCount64(),1);
        r.finished=GetTickCount64();
        Require(r.attemptCount==2&&r.orderUnknown&&!ev::OutsidePossible(r)&&r.calls[0].thread!=r.calls[1].thread,
                "overlapping threads cannot select a winner");
        for(unsigned id=0;id<2;++id){
            const auto& call=r.calls[id^unsigned(reverse)];
            Require(call.pc==0x1004+id&&call.code==(equal?1:id+1)&&call.returned==unsigned(failed&&!id)&&
                    call.base==0x1000&&call.size==32&&call.timestamp==72,"both attempts retained in reservation order");
        }
    }
    obs::State denied{};
    const auto first=denied.Call(obs::Terminate,47,nullptr);
    const auto second=denied.Call(obs::Terminate,48,nullptr);
    denied.Returned(second);denied.Returned(first);
    r={};ev::Finish(r,denied,modules,10,0);
    Require(!ev::OutsidePossible(r),"helper unfinished");
    r.finished=11;
    Require(r.orderUnknown&&ev::OutsidePossible(r),"both overlapping attempts failed");
    r.eligible=1;Require(!ev::OutsidePossible(r),"recognized crash");
    r.eligible=0;r.unhandledCode=1;Require(!ev::OutsidePossible(r),"unhandled fault");
    r.unhandledCode=0;r.calls[0].order=0;Require(!ev::OutsidePossible(r),"missing return row");
    for(unsigned i=2;i<obs::Attempts;++i)denied.Returned(denied.Call(obs::Terminate,47,nullptr));
    denied.Call(obs::Terminate,47,nullptr);
    r={};ev::Finish(r,denied,modules,12,0);r.finished=13;
    Require(!ev::OutsidePossible(r),"overflow hides an attempt");
    std::puts("PASS r624 returned calls allow outside stop only with complete evidence and no recognized crash");
    obs::State interrupted{};
    interrupted.timeline.fetch_add(1);
    interrupted.Call(obs::Exit,1,nullptr);
    r={};ev::Finish(r,interrupted,modules,1,0);
    r.finished=1;
    Require(r.orderUnknown&&!ev::OutsidePossible(r)&&r.attemptCount==2&&!r.calls[0].order&&r.calls[1].method==obs::Exit,
            "interrupted claim remains visible beside another thread");
    for(unsigned i=0;i<obs::Attempts;++i)interrupted.Call(obs::Exit,2,nullptr);
    r={};ev::Finish(r,interrupted,modules,1,0);
    Require(r.attemptCount==obs::Attempts+2&&r.calls[1].code==1&&r.orderUnknown,"overflow preserves earlier evidence");
    std::puts("PASS r624 both thread orders equal and unequal codes failed returns incomplete claims overflow and image reuse");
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
    status_quit::Watch watch;
    const auto window=CreateWindowW(L"STATIC",L"fixture",WS_POPUP,0,0,8,8,nullptr,nullptr,nullptr,nullptr);
    if(!window)return 84;
    watch.Window(window,GetCurrentThreadId());
    const auto replacement=CreateWindowW(L"STATIC",L"second",WS_POPUP,0,0,8,8,nullptr,nullptr,nullptr,nullptr);
    if(!replacement)return 88;
    DestroyWindow(window);
    watch.Refresh(GetTickCount64(),replacement);
    if(status_quit::watched.load()!=replacement)return 89;
    auto& local=*obs::live.load();
    auto publish=[](unsigned sequence){
        std::lock_guard lock(native_join::shared.mutex);
        native_join::shared.PublishFrameScene(native_join::Scene::Encounter,native_join::Hub::Unknown,
                                               sequence,GetTickCount64());
    };
    if(kind!="unpublished")publish(7);
    local.Down(true,GetTickCount64());
    if(kind=="stalled"||kind=="resumed"||kind=="unpublished"){
        const auto start=GetTickCount64();
        do {
            const auto scene=native_join::network.LocalScene();
            if(scene!=(kind=="unpublished"?native_join::Scene::Menu:native_join::Scene::Encounter))return 94;
            Sleep(20);
        }while(GetTickCount64()-start<=2100);
        if(kind=="resumed")publish(8);
    }
    freeze::Frame(GetTickCount64());
    Sleep(800);
    if(kind=="close"||kind=="quit"){
        Handled();Handled();
        if(kind=="close")SendMessageW(replacement,WM_CLOSE,0,0);
        else {PostQuitMessage(1);MSG msg{};GetMessageW(&msg,nullptr,0,0);}
        ExitProcess(1);
    }
    if(kind=="unhandled")return *reinterpret_cast<volatile int*>(std::uintptr_t{0x1234});
    if(kind=="stalled"||kind=="resumed"||kind=="unpublished")ExitProcess(1);
    if(kind=="failed"||kind=="denied"){
        HANDLE denied=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,GetCurrentProcessId());
        if(!denied||TerminateProcess(denied,47)||GetLastError()!=ERROR_ACCESS_DENIED)return 92;
        CloseHandle(denied);
    }
    if(kind=="external"||kind=="cancelled"||kind=="denied"){
        if(kind=="cancelled")SendMessageW(replacement,WM_CLOSE,0,0);
        std::puts("ready");std::fflush(stdout);
        Sleep(20000);return 85;
    }
    if(kind=="module"||kind=="orderly"){
        using End=int (*)(BOOL);
        const auto address=GetProcAddress(dll,"EndFixture");
        End end{};std::memcpy(&end,&address,sizeof(end));
        return end?end(kind=="orderly"):86;
    }
    if(kind=="failed"||kind=="real"){
        HANDLE self=OpenProcess(PROCESS_TERMINATE,FALSE,GetCurrentProcessId());
        if(!self)return 93;
        TerminateProcess(self,1);
    }
    if(kind=="direct")TerminateProcess(GetCurrentProcess(),1);
    return 87;
}
}
