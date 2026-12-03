#pragma once
#include "src/freeze_client.hpp"
#include "tests_r185_one_start_rule.hpp"
namespace r206_tests {
namespace fx=standalone::freeze;
namespace pd=standalone::player_dodge;
using fx::Op;
inline __declspec(noinline) void WaitForClose(){Sleep(INFINITE);}
inline __declspec(noinline) std::uintptr_t __fastcall Inaccessible(void* p,bool,bool){
    return *static_cast<volatile std::uintptr_t*>(p);
}
inline void AcceptedFault(){
    auto* page=VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_NOACCESS);
    Check(page!=nullptr,"owned unreadable fixture page");
    std::uint64_t value=17;
    Check(!standalone::r15_context::ReadTaskSymbol(&Inaccessible,page,value)&&!value,"wrapped selector retained its refusal");
    VirtualFree(page,0,MEM_RELEASE);
}
inline void Run(){
    auto state=std::make_unique<fx::Shared>();
    auto* previous=fx::shared.exchange(state.get());
    EXCEPTION_RECORD ex{};ex.ExceptionCode=EXCEPTION_ACCESS_VIOLATION;EXCEPTION_POINTERS info{&ex,nullptr};
    Check(fx::Filter(1,EXCEPTION_CONTINUE_SEARCH,&info)==EXCEPTION_CONTINUE_SEARCH&&!state->exceptions.next,
          "searching SEH dispositions do not enter the absorbed ring");
    AcceptedFault();
    Check(state->exceptions.next==1&&state->exceptions.slots[0].values[3]==EXCEPTION_ACCESS_VIOLATION,
          "real selector AV was caught exactly once");
    state->encounter=9;
    {fx::Span cb(Op::Callback,{},100,0);}
    {fx::Span cb(Op::Callback,{},100,71);fx::Span service(Op::Service);}
    Check(state->events.next==6&&state->events.slots[0].values[3]!=state->events.slots[2].values[3]&&
          state->events.slots[0].values[6]==state->events.slots[2].values[6],"same frame produces independent callback IDs");
    fx::shared.store(previous);
    std::puts("PASS r206 signed native call brackets and persistent caught exception evidence");
}
inline int Fixture(const std::string& requested,const std::filesystem::path& out){
    wchar_t exe[32768]{};GetModuleFileNameW(nullptr,exe,32768);
    const auto helper=std::filesystem::path(exe).parent_path()/fx::HelperName;
    if(fx::Start(out,helper))return 81;
    AcceptedFault();
    const auto worker=[](fx::Role role){fx::Thread(role);Sleep(INFINITE);};
    std::thread(worker,fx::Role::Network).detach();std::thread(worker,fx::Role::Status).detach();
    std::thread([]{fx::RenderJob();Sleep(INFINITE);}).detach();
    const auto now=GetTickCount64();
    fx::Encounter(12884901889ULL,now);fx::Frame(now);fx::ObservedPause(requested=="paused"?1:0);
    if(requested=="progress"){
        for(;;){fx::Frame(GetTickCount64());Sleep(30);}
    }
    {fx::Span first(Op::Callback,{},21539,0);}
    if(requested=="between"||requested=="paused"){WaitForClose();return 82;}
    fx::Span callback(Op::Callback,{},21539,42);
    fx::Span service(Op::Service);
    one_start_rule_tests::Playback p;
    auto& m=p.request.move;
    std::ifstream input(out/"ticket.txt");
    if(!(input>>m.spawner>>m.ordinal>>m.episode>>m.phase.index>>m.serial>>m.hostId>>m.name))return 84;
    m.guestId=m.hostId;p.returned.name=m.name;p.head.move=m;
    const auto sample=[&](const pd::Action& expected){
        if(requested=="reach")pd::WithStageReach([]{WaitForClose();return true;});
        if(requested==(expected.instance?"post-submit-readback":"controller-readback"))WaitForClose();
        pd::StageSample s{};s.rolesVerified=true;s.reads=p.reads;s.playing=s.player=p.playing;
        s.decision=standalone::signed_stage::Decide(p.reads,p.proof);return s;
    };
    const auto submit=[&](pd::Action){
        if(requested=="native-submit")WaitForClose();
        p.playing=p.returned;p.request.acceptedAt=p.now;p.proof={true,true,false,true,true};
        p.reads.copy={p.returned.name,20,30,true};return pd::vr::Submission{p.returned,false};
    };
    pd::PlaySignedStage(p.play,p.head,p.request,sample,submit,[&]{return p.now;},[](const auto&){});
    return 83;
}
}
