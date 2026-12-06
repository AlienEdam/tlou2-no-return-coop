#pragma once
#include "weapon_anim_job.hpp"
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>

// r218 (GOAL 65): status histories are formatted and written off the stream worker.
// r218 (GOAL 60): a confirmed kill on the infected holding a player releases that player
// at once; a player's own finisher on the infected still waits.
namespace r218_tests {
inline constexpr char StatusMarker[]="PASS r218 status histories format and write on their own thread, the stream worker only copies";
inline constexpr char RescueMarker[]="PASS r218 a lethal rescue releases the held player by role, a player's own finisher still waits";
inline std::atomic<int> formats{};
inline std::string Format(){++formats;return "{\"history\":"+std::to_string(formats.load())+"}";}
inline bool WaitFor(const std::function<bool()>& done){
    for(int i=0;i<300;++i){if(done())return true;Sleep(10);}
    return done();
}
inline void Status(){
    namespace sw=standalone::status_writer;
    const auto folder=std::filesystem::temp_directory_path()/("nr-r218-status-"+std::to_string(GetCurrentProcessId()));
    std::filesystem::create_directories(folder);
    const auto path=folder/L"status.json";
    const auto writes=sw::stats.writes.load();
    sw::Post(path,"{\"build\":\"r218-test\"}");
    Check(sw::running.load(),"r218 the status writer thread runs");
    Check(WaitFor([&]{return sw::stats.writes.load()>writes&&std::filesystem::exists(path);}),"r218 the posted status is written by the writer thread");
    std::ifstream in(path,std::ios::binary);std::string written((std::istreambuf_iterator<char>(in)),{});in.close();
    Check(written=="{\"build\":\"r218-test\"}\n","r218 the written status is the posted text");

    const auto inlineBefore=sw::stats.inlineFormats.load();
    const auto first=sw::History(sw::PhaseEvidence,&Format);
    Check(first.find("history")!=std::string::npos,"r218 the first history call returns valid text");
    const auto refreshes=sw::stats.refreshes.load();
    Check(WaitFor([&]{return sw::stats.refreshes.load()>refreshes+1;}),"r218 the writer thread refreshes the registered history");
    const auto formatted=formats.load();
    const auto cached=sw::History(sw::PhaseEvidence,&Format);
    Check(formats.load()==formatted&&cached.find("history")!=std::string::npos&&sw::stats.inlineFormats.load()<=inlineBefore+1,
          "r218 the worker copies the cached history without formatting it");
    sw::formats[sw::PhaseEvidence].store(nullptr);
    const auto settle=sw::stats.refreshes.load();
    WaitFor([&]{return sw::stats.refreshes.load()>settle+1;});
    {std::lock_guard g(sw::lock);sw::cached[sw::PhaseEvidence]=nullptr;}
    std::error_code ignored;std::filesystem::remove_all(folder,ignored);
    std::cout<<StatusMarker<<'\n';
}
inline void Rescue(){
    namespace ej=encounter_join;
    const ej::NativeMeleeAction grab{0x51000,0x8f5f473974727195ULL,7};
    const ej::NativeDeathDelays::Subject who{6736,4213,9,1};
    std::array<int,2> asked{};
    // The infected holds physical P2 (seat 0): released on the first observation.
    {
        ej::NativeDeathObservation seen{grab,1,false};asked={};
        Check(ej::MarkHeldVictim(seen,[&](unsigned seat){++asked[seat];return seat==0;})&&seen.rescueStruggle&&asked[0]==1&&asked[1]==0,
              "r218 a seat held as the defender marks a rescue");
        ej::NativeDeathDelays delays;
        Check(!delays.Observe(who,seen,1000).wait&&!delays.Holding(who.id),"r218 the held player's rescue does not wait");
    }
    // A player's own finisher on the infected: the seat is the attacker, so the hold stays.
    {
        ej::NativeDeathObservation seen{grab,1,false};
        Check(!ej::MarkHeldVictim(seen,[](unsigned){return false;})&&!seen.rescueStruggle,"r218 a player's own finisher is no rescue");
        ej::NativeDeathDelays delays;
        Check(delays.Observe(who,seen,1000).wait&&delays.Holding(who.id),"r218 a player's own finisher still delays the death");
    }
    // Only seats that share the action are asked; no shared seat, no question.
    {
        ej::NativeDeathObservation seen{grab,2,false};asked={};
        Check(ej::MarkHeldVictim(seen,[&](unsigned seat){++asked[seat];return true;})&&asked[0]==0&&asked[1]==1,"r218 only the sharing seat is checked");
        ej::NativeDeathObservation alone{grab,0,false};asked={};
        Check(!ej::MarkHeldVictim(alone,[&](unsigned seat){++asked[seat];return true;})&&asked==std::array<int,2>{},"r218 an unshared action asks no seat");
        ej::NativeDeathObservation exact{grab,1,true};asked={};
        Check(!ej::MarkHeldVictim(exact,[&](unsigned seat){++asked[seat];return true;})&&exact.rescueStruggle&&asked==std::array<int,2>{},
              "r218 the existing exact rescue stays a rescue");
    }
    std::cout<<RescueMarker<<'\n';
}
inline void Run(){Status();Rescue();}
}
