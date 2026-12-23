// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_profile.hpp"
#include "hit_candidate.hpp"
#include "human_clip_retarget.hpp"
#include "playback_options.hpp"

namespace standalone {
inline void ReadCombatOptions(const std::filesystem::path& iniPath){
    const auto* section=coop_profile::Section(iniPath.c_str());
    hit_candidates::settings.store(
        (GetPrivateProfileIntW(section,L"HitSprayParticle",1,iniPath.c_str())==1?1u:0u)|
        (GetPrivateProfileIntW(section,L"HitSkinRibbon",1,iniPath.c_str())==1?2u:0u)|
        (GetPrivateProfileIntW(section,L"HitDripSpawner",1,iniPath.c_str())==1?4u:0u));
    human_clip::ReadLookupOption(iniPath.c_str());
    playback_options::grabKillRelay=GetPrivateProfileIntW(section,L"GrabKillRelay",1,iniPath.c_str())==1;
    playback_options::rescueApproachAssist=GetPrivateProfileIntW(section,L"RescueApproachAssist",1,iniPath.c_str())!=0;
    playback_options::rescueHostDecides=GetPrivateProfileIntW(section,L"RescueHostDecides",1,iniPath.c_str())==1;
}
}
