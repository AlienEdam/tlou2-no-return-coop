// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_profile.hpp"
#include "standalone_version.hpp"
#include <array>
#include <string>

namespace standalone::recording {
// Public recording switches only. The alternate attack route is gameplay.
inline constexpr std::array Keys{
    L"TraceBench",
    L"TraceBite",
    L"TraceCameraHistory",
    L"TraceClickerStrikeChoice",
    L"TraceCombatDecisions",
    L"TraceCombatHistory",
    L"TraceCombatObservation",
    L"TraceContinuousFire",
    L"TraceCoopInteraction",
    L"TraceEnemyMotion",
    L"TraceEngagedDecisions",
    L"TraceFitVm",
    L"TraceFlinchDecisions",
    L"TraceFreeze",
    L"TraceHideoutPositions",
    L"TraceHitReceipts",
    L"TraceHumanContinuity",
    L"TraceHumanMelee",
    L"TraceHumanShield",
    L"TraceHumanStance",
    L"TraceHumanState",
    L"TraceHuntedCap",
    L"TraceImpactFeedback",
    L"TraceInfectedBinding",
    L"TraceInfectedContinuity",
    L"TraceJoinTransport",
    L"TraceKnee",
    L"TraceLegGroundInputs",
    L"TraceLimbLoss",
    L"TraceMelee",
    L"TracePairedKills",
    L"TracePartnerBlendInputs",
    L"TracePartnerInputs",
    L"TracePartnerVelocity",
    L"TracePhysicalInventory",
    L"TracePlayerMovement",
    L"TracePuppetBinding",
    L"TraceRescueAlignment",
    L"TraceRescueEvidence",
    L"TraceRescueSearch",
    L"TraceRescueSpeech",
    L"TraceRunner",
    L"TraceShortJoin",
    L"TraceSpawnPlacement",
    L"TraceStatisticsSection",
    L"TraceStatus",
    L"TraceVictimCamera",
    L"TraceWaveGate",
    L"TraceWoundDecisions",
};
struct Options {
    std::array<bool,Keys.size()> values{};
    bool any{};
    void Load(const wchar_t* ini){
        any=false;
        for(size_t i=0;i<Keys.size();++i){
            values[i]=GetPrivateProfileIntW(coop_profile::Section(ini),Keys[i],0,ini)==1;
            any|=values[i];
        }
    }
    bool operator()(std::wstring_view key)const{
        for(size_t i=0;i<Keys.size();++i)if(key==Keys[i])return values[i];
        return false;
    }
    bool Freeze()const{return (*this)(L"TraceFreeze")||(*this)(L"TraceFitVm")||(*this)(L"TracePartnerVelocity");}
    bool Motion()const{
        return (*this)(L"TraceEnemyMotion")||(*this)(L"TraceHumanContinuity")||(*this)(L"TraceInfectedContinuity")||
            (*this)(L"TraceHumanMelee")||(*this)(L"TraceHumanStance")||(*this)(L"TraceHumanState");
    }
    // Paired kills leave through the same file, without the enemy movement.
    bool MotionFile()const{return Motion()||(*this)(L"TracePairedKills");}
};
// Set before worker threads and callbacks are enabled.
inline Options options;
inline std::filesystem::path Directory(const std::filesystem::path& root){
    const auto folder=root/L"NoReturnCoop"/L"logs";
    std::error_code error;
    std::filesystem::create_directories(folder,error);
    // A failed write must never fall back to the working directory.
    return folder;
}
inline std::string Compact(bool live,bool host,std::uint64_t sequence){
    return std::string("{\"build\":\"" NR_STANDALONE_BUILD "\",\"state\":\"running\",\"recording\":false,\"role\":\"")+
        (host?"host":"guest")+"\",\"runLive\":"+(live?"true":"false")+",\"encounterSequence\":"+std::to_string(sequence)+"}";
}
}
