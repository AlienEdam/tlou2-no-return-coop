#pragma once
#include "../src/live_status_sample.hpp"
#include "../src/status_writer.hpp"
#include <future>

namespace status_request_tests {
inline void Run(){
    using namespace standalone;
    using namespace std::chrono_literals;
    using status_writer::Micros;
    using Sample=LiveStatusSample;
    const auto ini=std::filesystem::temp_directory_path()/("nr-status-"+std::to_string(GetCurrentProcessId())+".ini");
    {std::ofstream out(ini);out<<"[NoReturnStandalone]\n";}
    LiveStatusSchedule normal(LiveStatusSchedule::ReadOption(ini.c_str()));
    Check(normal.Due(true,false)&&!normal.Due(false,false),"periodic reports default on");
    Check(WritePrivateProfileStringW(L"NoReturnStandalone",L"StatusReport",L"0",ini.c_str())!=0,"write off override");
    LiveStatusSchedule quietMode(LiveStatusSchedule::ReadOption(ini.c_str()));
    Check(!quietMode.Due(true,false)&&quietMode.NeedsFinal(),"quiet mode skips periodic builds and retains clean exit");
    Check(quietMode.Due(true,true),"quiet mode retains pair-end report");
    quietMode.Published(true);
    Check(!quietMode.NeedsFinal(),"a completed pair-end request covers this exit");
    quietMode.Paired();
    Check(quietMode.NeedsFinal(),"a new pairing needs its own final report");
    std::filesystem::remove(ini);
    FrameCost costs;
    entry_wait::Controller entry;
    std::promise<void> entered,release;
    auto gate=release.get_future();
    std::vector<unsigned> seen;
    std::atomic<bool> timedOut{};
    unsigned flushed{},failures{};
    const auto heavy=[]{
        // Identical artificial diagnostic latency for the synchronous and asynchronous cases.
        Sleep(150);
    };
    const auto start=Micros();
    heavy();
    const auto synchronous=Micros()-start;
    std::uint64_t background{};
    status_writer::Requests<Sample> requests;
    Check(requests.Start([&](const Sample& sample){
        seen.push_back(sample.sequence);
        if(sample.sequence==1){
            entered.set_value();
            if(gate.wait_for(5s)!=std::future_status::ready){timedOut=true;return;}
            const auto begin=Micros();heavy();background=Micros()-begin;
        }
        Check(sample.join.localLook==sample.sequence,"published snapshot remained stable");
    },[&]{++flushed;},[&]{++failures;}),"start offline status writer");
    std::uint64_t peak{};
    auto post=[&](unsigned sequence){
        const auto begin=Micros();
        auto& sample=requests.Next();
        {std::lock_guard guard(native_join::shared.mutex);
         sample.join=native_join::network.CaptureStatusLocked();}
        sample.CaptureWorker(GetTickCount64(),encounter_join::Role::Host,true,sequence,true,costs,entry,false);
        sample.join.localLook=sequence;
        const bool replaced=requests.Publish();
        peak=(std::max)(peak,Micros()-begin);
        return replaced;
    };
    Check(!post(1),"first request accepted");
    Check(entered.get_future().wait_for(5s)==std::future_status::ready,"writer acquired first sample");
    Check(!post(2),"queue one while writer is busy");
    for(unsigned i=3;i<=1001;++i)Check(post(i),"coalesce to latest pending sample");
    release.set_value();
    requests.Stop();
    Check(!timedOut&&!failures&&flushed&&seen==std::vector<unsigned>{1,1001},"shutdown drains final pending request once");
    Check(peak<synchronous,"handoff returns before synthetic formatting completes");
    std::cout<<"status timing us: synchronous="<<synchronous<<" background="<<background
             <<" requestPeak="<<peak<<" requests=1001 snapshotBytes="<<sizeof(Sample)<<'\n';
    status_writer::Requests<Sample> quiet;
    unsigned builds{},maintenance{};
    Check(quiet.Start([&](const Sample&){++builds;},[&]{++maintenance;},[&]{++failures;}),"start quiet writer");
    quiet.Stop();
    Check(builds==0&&maintenance==1&&!failures,"idle shutdown flushes independent files without a report");
    std::puts("PASS status handoff releases transport, coalesces busy requests and drains on shutdown");
}
}
