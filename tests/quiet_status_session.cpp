#define NoReturnJoinPairing QuietFixturePairing
#include <winsock2.h>
#include "lib/run-join/encounter-join/join_net.hpp"
#include "live_status_sample.hpp"
#include "status_writer.hpp"
#include "status_quit.hpp"
#include <future>
namespace standalone { extern std::string snapshotPrefix; }

extern "C" __declspec(dllexport) bool QuietSession(const wchar_t* directory,void** exitImport,void** terminateImport,bool pairEnd,bool stall){
    using namespace standalone;
    std::promise<bool> ready;
    auto started=ready.get_future();
    std::thread([folder=std::filesystem::path(directory),exitImport,terminateImport,pairEnd,stall,ready=std::move(ready)]() mutable {
        FILETIME created{},exited{},kernel{},user{};
        if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)){ready.set_value(false);return;}
        const snapshots::Owner id{GetCurrentProcessId(),(std::uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime};
        const auto canonical=snapshots::Rotate(folder,"NoReturnCoop.status",id);
        const auto named=snapshots::Named(folder,"NoReturnCoop.status",id);
        snapshotPrefix=snapshots::Prefix(id);
        LiveStatusSchedule schedule(LiveStatusSchedule::ReadOption((folder/L"offline.ini").c_str()));
        status_writer::Requests<LiveStatusSample> writer;
        unsigned builds{};
        std::atomic<bool> entered{};
        if(!writer.Start([&](const LiveStatusSample& sample){
            // The immediate-exit controls deliberately outlive the test timeout.
            if(stall){entered=true;Sleep(30000);}
            while(!status_quit::requested.load())Sleep(1);
            if(!status_writer::SaveTerminal(named,canonical,BuildLiveStatus(sample)))throw std::runtime_error("status write");
            ++builds;
        },[]{},[]{})||!status_quit::Arm(exitImport,terminateImport)){ready.set_value(false);return;}
        status_quit::Completion complete;
        auto publish=[&]{
            auto& s=writer.Next();
            {std::lock_guard lock(native_join::shared.mutex);s.join=native_join::network.CaptureStatusLocked();}
            FrameCost cost;entry_wait::Controller entry;
            s.CaptureWorker(GetTickCount64(),pairEnd?encounter_join::Role::Host:encounter_join::Role::Join,true,42,true,cost,entry,false);
            writer.Publish();
        };
        schedule.Paired();
        if(schedule.Due(true,false)) {ready.set_value(false);return;}
        if(pairEnd&&schedule.Due(true,true)){publish();schedule.Published(true);}
        if(stall){
            while(!entered)Sleep(1);
            ready.set_value(true);
            while(!status_quit::requested.load())Sleep(1);
        }else{
            // Simulate the window thread ending while the process is still
            // running. Wait for a verified checkpoint before testing relaunch.
            status_quit::Request();
        }
        if(schedule.NeedsFinal())publish();
        writer.Stop();
        std::ofstream(folder/L"completed.txt")<<builds;
        if(!stall)ready.set_value(builds==1);
    }).detach();
    return started.get();
}
