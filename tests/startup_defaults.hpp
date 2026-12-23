// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/combat_options.hpp"
#include "../src/enemies.hpp"
#include "../src/encounter_scaling.hpp"

namespace startup_defaults_tests {
namespace fs=std::filesystem;
namespace en=standalone::enemies;
namespace fp=standalone::finisher_presentation;
namespace opts=standalone::playback_options;
namespace timing=standalone::host_timing;
namespace scaling=standalone::encounter_scaling;

// Run in a separate process because startup installs process-wide callbacks.
inline void Read(const fs::path& folder){
    const auto ini=coop_profile::ReadPath(folder);
    standalone::ReadCombatOptions(ini);
    en::ReadRootLocatorOption(ini.c_str());
}
inline void Defaults(const fs::path& folder){
    Read(folder);
    Check(en::requestHostMotion&&standalone::infected_matcher::enabled&&en::matchedTiming&&timing::readClock.load(),
          "startup selects hybrid host roots with matched timing");
    Check(standalone::human_clip::stockMode&&timing::humanAllStates&&en::humanFreeMotion,
          "startup enables stock lookup and both human motion options");
    Check(fp::stageFirst&&fp::ownsDeath&&!fp::noEmptyPose&&!standalone::partner_clips::resolve,
          "startup enables both finisher options independently of partner options");
    Check(opts::rescueHostDecides&&opts::rescueApproachAssist&&opts::grabKillRelay,
          "startup enables both rescue paths and grab kill relay");
    Check(standalone::hit_candidates::settings==7u,"startup enables all three hit effects");
    std::ifstream encounters(folder/L"NoReturnCoopEncounters.ini",std::ios::binary);
    Check(scaling::Parse(encounters)==scaling::Settings{2,2,2,2,2.f,2},"all six encounter settings start at two");
}
inline void Run(const fs::path& shipped){
    const auto dir=fs::temp_directory_path()/("startup-defaults-"+std::to_string(GetCurrentProcessId()));
    Check(fs::create_directory(dir),"create empty startup directory");
    Defaults(dir);
    Check(fs::is_regular_file(shipped/coop_profile::Current)&&fs::is_regular_file(shipped/L"NoReturnCoopEncounters.ini"),
          "both shipped profiles must exist");
    Defaults(shipped);
    const auto ini=dir/coop_profile::Current;
    const auto set=[&](const wchar_t* key,const wchar_t* value){
        Check(WritePrivateProfileStringW(L"NoReturnCoop",key,value,ini.c_str())!=0,"write startup override");
    };
    // Leave matched timing active so it cannot mask a broken HumanFreeMotion override.
    set(L"HumanHostMotion",L"0");
    Read(dir);
    Check(!timing::humanAllStates&&en::humanFreeMotion&&timing::humanEnabled,"free motion alone remains enabled");
    set(L"HumanFreeMotion",L"0");
    set(L"FinisherStageFirst",L"0");
    set(L"RescueHostDecides",L"0");
    Read(dir);
    Check(!en::humanFreeMotion&&!timing::humanEnabled&&en::matchedTiming,"free motion can be disabled independently");
    Check(!fp::stageFirst&&fp::ownsDeath&&!opts::rescueHostDecides&&opts::rescueApproachAssist&&opts::grabKillRelay,
          "stage and host decision overrides leave death, approach and relay enabled");
    set(L"FinisherStageFirst",L"1");
    set(L"FinisherOwnsDeath",L"0");
    set(L"RescueHostDecides",L"1");
    set(L"RescueApproachAssist",L"0");
    set(L"GrabKillRelay",L"0");
    set(L"EnemyCopyMotion",L"host");
    set(L"HostMotionTiming",L"newest");
    set(L"HumanClipLookup",L"strict");
    Read(dir);
    Check(fp::stageFirst&&!fp::ownsDeath&&opts::rescueHostDecides&&!opts::rescueApproachAssist&&!opts::grabKillRelay,
          "death, approach and relay overrides leave stage and host decisions enabled");
    Check(en::requestHostMotion&&!standalone::infected_matcher::enabled&&!en::matchedTiming&&
          !timing::readClock.load()&&!standalone::human_clip::stockMode,"explicit host, newest and strict override startup");
    constexpr std::array effects{L"HitSprayParticle",L"HitSkinRibbon",L"HitDripSpawner"};
    for(unsigned i=0;i<effects.size();++i){
        set(effects[i],L"0");
        Read(dir);
        Check(standalone::hit_candidates::settings==(7u^(1u<<i)),"each hit override clears only its own bit");
        set(effects[i],nullptr);
    }
    Check(fs::remove(ini)&&fs::remove(dir),"remove temporary startup profile");
    std::puts("PASS startup defaults agree for absent and shipped profiles and respect individual overrides");
}
}
