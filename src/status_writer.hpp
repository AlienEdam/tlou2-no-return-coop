#pragma once
#include "result_trace_file.hpp"
#include <winsock2.h>
#include <windows.h>
#include "status_requests.hpp"
#include "launch_snapshots.hpp"
#include "enemy_motion_file.hpp"
#include "infected_binding_file.hpp"
#include "wave_trace_file.hpp"
#include "player_traversal_file.hpp"
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
namespace standalone::status_writer {
enum Kind:unsigned{PhaseEvidence,WholeActions,StageReceipts,PlayerDraws,EnemyMotion,PartnerBlends,KindCount};
using Format=std::string(*)();
struct Stats{
    std::atomic<std::uint64_t> buildUs{},buildPeakUs{},formatUs{},formatPeakUs{},writeUs{},writePeakUs{},
        requestUs{},requestPeakUs{},failedBuilds{},writes{},failedWrites{},superseded{},inlineFormats{},refreshes{};
};
inline Stats stats;
inline std::atomic<bool> running{};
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
    if(result_trace::Expired())return false;
    auto temp=path;temp+=L".tmp";
    {std::ofstream out(temp,std::ios::binary|std::ios::trunc);out<<text<<'\n';out.close();if(!out)return false;}
    return MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING)!=FALSE;
}
inline bool SaveText(const std::filesystem::path& path,const std::string& text){
    const auto begin=Micros();
    const bool saved=Write(path,text);
    (saved?stats.writes:stats.failedWrites).fetch_add(1,std::memory_order_relaxed);
    Note(stats.writeUs,stats.writePeakUs,Micros()-begin);
    return saved;
}
inline bool SaveTerminal(const std::filesystem::path& named,const std::filesystem::path& canonical,const std::string& text){
    if(!SaveText(named,text))return false;
    if(!snapshots::PublishCanonical(named,canonical))++stats.failedWrites;
    return true;
}
// Write the process-owned snapshot independently of the public alias. A
// reader can prevent replacement of either directory entry on Windows.
struct Publication {
    std::uint64_t attempts{},namedWrites{},aliasWrites{},lastNamed{},lastAlias{};
    DWORD namedError{},aliasError{};
    std::filesystem::path recovery;
    std::uint64_t recoveryWrites{},lastRecovery{};
    bool Save(const std::filesystem::path& named,const std::filesystem::path& alias,const std::string& text,std::uint64_t tick){
        ++attempts;
        const bool saved=SaveText(named,text);
        namedError=saved?0:GetLastError();
        if(saved){++namedWrites;lastNamed=tick;}
        auto fallback=[&]{
            if(saved||recovery.empty()||!SaveText(recovery,text))return saved;
            ++recoveryWrites;lastRecovery=tick;return true;
        };
        if(named==alias)return fallback();
        const bool published=saved&&snapshots::PublishCanonical(named,alias);
        if(published||SaveText(alias,text)){
            ++aliasWrites;lastAlias=tick;aliasError=0;
            return true;
        }
        aliasError=GetLastError();
        return fallback();
    }
    void Describe(std::ostream& out)const{
        out<<"{\"attempts\":"<<attempts<<",\"namedWrites\":"<<namedWrites<<",\"aliasWrites\":"<<aliasWrites
           <<",\"lastNamed\":"<<lastNamed<<",\"lastAlias\":"<<lastAlias
           <<",\"recoveryWrites\":"<<recoveryWrites<<",\"lastRecovery\":"<<lastRecovery
           <<",\"namedError\":"<<namedError<<",\"aliasError\":"<<aliasError<<'}';
    }
};
inline std::string History(Kind,Format format){
    const auto begin=Micros();
    auto text=format();
    Note(stats.formatUs,stats.formatPeakUs,Micros()-begin);
    return text;
}
inline std::string Json(){
    const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load(std::memory_order_relaxed));};
    return std::string("{\"thread\":")+(running.load()?"true":"false")+",\"workerBuildUs\":"+n(stats.requestUs)+
        ",\"workerBuildPeakUs\":"+n(stats.requestPeakUs)+",\"backgroundBuildUs\":"+n(stats.buildUs)+
        ",\"backgroundBuildPeakUs\":"+n(stats.buildPeakUs)+",\"failedBuilds\":"+n(stats.failedBuilds)+",\"historyFormatUs\":"+n(stats.formatUs)+
        ",\"historyFormatPeakUs\":"+n(stats.formatPeakUs)+",\"writeUs\":"+n(stats.writeUs)+",\"writePeakUs\":"+n(stats.writePeakUs)+
        ",\"writes\":"+n(stats.writes)+",\"failedWrites\":"+n(stats.failedWrites)+",\"superseded\":"+n(stats.superseded)+
        ",\"inlineFormats\":"+n(stats.inlineFormats)+",\"refreshes\":"+n(stats.refreshes)+"}";
}
}
