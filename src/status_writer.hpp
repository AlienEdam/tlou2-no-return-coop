#pragma once
// r218 (GOAL 65): the session worker also sends and receives the player movement and
// infected streams. Since r210 its once-per-second status grew past 5 MB, and building
// and saving it there stopped every stream for 260-390 ms each second. The receiver's
// buffer (at most 200 ms plus 60 ms of prediction) ran dry, so the remote player held
// and then caught up: the reported stutter and turning in place.
// The run-long histories are now formatted on this thread, and every status write
// happens here. The worker builds only the live part and hands the text over.
#include <winsock2.h>
#include <windows.h>
#include "status_frame_service.hpp"
#include "enemy_motion_file.hpp"
#include "player_traversal_file.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
namespace standalone::status_writer {
enum Kind:unsigned{PhaseEvidence,WholeActions,StageReceipts,PlayerDraws,EnemyMotion,PartnerBlends,KindCount};
using Format=std::string(*)();
struct Stats{
    std::atomic<std::uint64_t> buildUs{},buildPeakUs{},formatUs{},formatPeakUs{},writeUs{},writePeakUs{},
        writes{},failedWrites{},superseded{},inlineFormats{},refreshes{};
};
inline Stats stats;
inline std::array<std::atomic<Format>,KindCount> formats{};
inline std::mutex lock;
inline std::array<std::shared_ptr<const std::string>,KindCount> cached{};
inline std::filesystem::path pendingPath;
inline std::string pendingText;
inline bool pending{};
inline std::atomic<bool> running{};
inline HANDLE wake{};
inline std::uint64_t Micros(){
    static const auto frequency=[]{LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return f.QuadPart;}();
    LARGE_INTEGER now{};QueryPerformanceCounter(&now);
    return frequency?static_cast<std::uint64_t>(now.QuadPart*1000000/frequency):0;
}
inline void Note(std::atomic<std::uint64_t>& last,std::atomic<std::uint64_t>& peak,std::uint64_t us){
    last.store(us,std::memory_order_relaxed);
    auto p=peak.load(std::memory_order_relaxed);
    while(us>p&&!peak.compare_exchange_weak(p,us,std::memory_order_relaxed)){}
}
inline bool Write(const std::filesystem::path& path,const std::string& text){
    auto temp=path;temp+=L".tmp";
    {std::ofstream out(temp,std::ios::binary|std::ios::trunc);out<<text<<'\n';out.close();if(!out)return false;}
    return MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING)!=FALSE;
}
inline void Refresh(){
    for(unsigned i=0;i<KindCount;++i){
        const auto format=formats[i].load(std::memory_order_acquire);
        if(!format)continue;
        const auto begin=Micros();
        auto text=std::make_shared<const std::string>(format());
        Note(stats.formatUs,stats.formatPeakUs,Micros()-begin);
        std::lock_guard g(lock);cached[i]=std::move(text);
    }
    stats.refreshes.fetch_add(1,std::memory_order_relaxed);
}
inline DWORD WINAPI Run(void*){
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    std::filesystem::path motionFolder;
    for(;;){
        WaitForSingleObject(wake,1000);
        std::filesystem::path path;std::string text;bool have{};
        {std::lock_guard g(lock);if(pending){path=std::move(pendingPath);text=std::move(pendingText);pending=false;have=true;}}
        if(have)motionFolder=path.parent_path();
        if(!motionFolder.empty()){
            enemy_motion::Flush(motionFolder);
            player_traversal::Flush(motionFolder);
        }
        if(have){
            const auto begin=Micros();
            const bool written=Write(path,text);
            Note(stats.writeUs,stats.writePeakUs,Micros()-begin);
            (written?stats.writes:stats.failedWrites).fetch_add(1,std::memory_order_relaxed);
        }
        Refresh();
    }
}
inline void Start(){
    static std::once_flag once;
    std::call_once(once,[]{
        wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!wake)return;
        if(const auto thread=CreateThread(nullptr,0,&Run,nullptr,0,nullptr)){CloseHandle(thread);running=true;}
    });
}
// Latest text wins. Without the thread the caller writes, as before r218.
inline void Post(const std::filesystem::path& path,std::string text){
    Start();
    if(!running.load()){
        const auto begin=Micros();
        (Write(path,text)?stats.writes:stats.failedWrites).fetch_add(1,std::memory_order_relaxed);
        Note(stats.writeUs,stats.writePeakUs,Micros()-begin);
        return;
    }
    {std::lock_guard g(lock);if(pending)stats.superseded.fetch_add(1,std::memory_order_relaxed);
     pendingPath=path;pendingText=std::move(text);pending=true;}
    SetEvent(wake);
}
// The status builder's copy of a retained history: the newest text formatted on this
// thread (at most about a second old), or one inline format before the first pass.
inline std::string History(Kind which,Format format){
    formats[which].store(format,std::memory_order_release);
    std::shared_ptr<const std::string> text;
    if(running.load()){std::lock_guard g(lock);text=cached[which];}
    if(text)return *text;
    stats.inlineFormats.fetch_add(1,std::memory_order_relaxed);
    return format();
}
inline void NoteBuild(std::uint64_t us){Note(stats.buildUs,stats.buildPeakUs,us);}
inline std::string Json(){
    const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load(std::memory_order_relaxed));};
    return std::string("{\"thread\":")+(running.load()?"true":"false")+",\"workerBuildUs\":"+n(stats.buildUs)+
        ",\"workerBuildPeakUs\":"+n(stats.buildPeakUs)+",\"historyFormatUs\":"+n(stats.formatUs)+
        ",\"historyFormatPeakUs\":"+n(stats.formatPeakUs)+",\"writeUs\":"+n(stats.writeUs)+",\"writePeakUs\":"+n(stats.writePeakUs)+
        ",\"writes\":"+n(stats.writes)+",\"failedWrites\":"+n(stats.failedWrites)+",\"superseded\":"+n(stats.superseded)+
        ",\"inlineFormats\":"+n(stats.inlineFormats)+",\"refreshes\":"+n(stats.refreshes)+"}";
}
}
