#pragma once
#include <array>
#include <cstdint>

namespace standalone::r97_melee {
constexpr bool StandingTell(std::uint64_t name){return name==0xc9d58241e8868cbfULL||name==0x2c2148bb41be6b7eULL;}
bool VictimAttack(std::uint64_t name);
inline constexpr std::uint64_t StandingFrontEntry=0x9d0b2edb8be2bb43ULL,StandingStruggle=0x5338de5a78a316a6ULL;
inline constexpr std::uint64_t EllieStandingEscape=0x77d513f986eac2b4ULL,AbbyStandingEscape=0xbbf1ea22d682d7d1ULL;
constexpr bool CanContinueStandingStage(std::uint64_t name){
    return name==StandingStruggle||name==EllieStandingEscape||name==AbbyStandingEscape;
}
// These standing contacts can be observed on the grabbed player's physical rig.
// The runner's opening swing alone supplies no evidence of a catch.
constexpr bool StandingGrab(std::uint64_t name){
    switch(name){
        case 0x4bbc569803db42f7ULL: // back enter
        case StandingFrontEntry:
        case 0x6f5d7d52d1556fa4ULL: // runner front intro
        case StandingStruggle:
        case EllieStandingEscape:
        case AbbyStandingEscape:
            return true;
        default:return false;
    }
}
constexpr bool StandingVictimRoles(std::uint64_t playerMove,std::uint64_t infectedMove,unsigned victim){
    return victim==0&&playerMove==infectedMove&&StandingGrab(playerMove);
}
// Retail runner taunt variants A through H. They can target a player from outside striking distance.
inline constexpr std::array<std::uint64_t,8> RunnerTaunts{
    0x7a52940c258cb92bULL,0x7a52950c258cbadeULL,0x7a52960c258cbc91ULL,0x7a52970c258cbe44ULL,
    0x7a52980c258cbff7ULL,0x7a52990c258cc1aaULL,0x7a529a0c258cc35dULL,0x7a528b0c258ca9e0ULL
};
constexpr bool RunnerTaunt(std::uint64_t name){
    for(auto taunt:RunnerTaunts)if(taunt==name)return true;
    return false;
}
inline constexpr std::uint64_t FrenzyAnnounce=0x16194f5673ad94d8ULL,FrenzyPhantom=0xccd9808dab45ffa8ULL;
constexpr bool ClickerFrenzy(std::uint64_t name){return name==FrenzyAnnounce||name==FrenzyPhantom;}
inline bool VictimRootMove(std::uint64_t name){return RunnerTaunt(name)||ClickerFrenzy(name)||VictimAttack(name)||StandingGrab(name);}
enum class Playback {Invalid,HostPlayer,GuestPlayer,HostNpc,LocalDefender,PartnerDefender};
constexpr bool CanCopyStandingGrab(Playback path,bool confirmed,std::uint64_t name){
    return confirmed&&path==Playback::PartnerDefender&&StandingGrab(name);
}
constexpr Playback PlaybackFor(bool receiverHost,bool npc,bool targetPartner){
    if(!npc)return targetPartner?Playback::Invalid:(receiverHost?Playback::GuestPlayer:Playback::HostPlayer);
    if(receiverHost)return Playback::Invalid;
    return targetPartner?Playback::LocalDefender:Playback::HostNpc;
}
constexpr bool NativeActors(Playback path,bool attackStage,std::uintptr_t attacker,std::uintptr_t defender,
                            std::uintptr_t local,std::uintptr_t partner){
    return attackStage&&local&&partner&&local!=partner&&
        ((path==Playback::LocalDefender&&defender==local)||(path==Playback::PartnerDefender&&defender==partner))&&attacker&&
        attacker!=local&&attacker!=partner;
}
// These directed actions have two participants. Use the enemy's own local frame.
constexpr bool StartFromAttackerFrame(std::uint64_t name,Playback path){
    return path==Playback::PartnerDefender&&(RunnerTaunt(name)||ClickerFrenzy(name));
}
struct NpcAuthority {
    const void* data{};
    Playback (*current)(const void*){};
    const std::uint64_t** searchArgs{};
    bool confirmedStandingGrab{};
    bool confirmedRunnerContact{};
    bool confirmedStalkerTell{};
    bool confirmedHumanAttack{};
};
enum class StartResult {Unavailable,Refused,Submitted};
template<class Align,class Start>
StartResult CommitNpcFrame(std::uintptr_t frame,bool keepFrame,Align align,Start start){
    if(!frame||(!keepFrame&&!align(frame)))return StartResult::Unavailable;
    return start(frame);
}
template<class Call> StartResult InvokeStockIfOwned(Playback path,bool stage,std::uintptr_t attacker,std::uintptr_t defender,
                                                    std::uintptr_t local,std::uintptr_t partner,Call call){
    if(!NativeActors(path,stage,attacker,defender,local,partner))return StartResult::Unavailable;
    return call()?StartResult::Submitted:StartResult::Refused;
}
StartResult StartNpcAgainstDefender(std::uintptr_t game,void* context,std::uint64_t attacker,std::uintptr_t attackerActor,std::uint32_t attackerGeneration,
                                std::uint64_t defender,std::uintptr_t defenderActor,std::uint32_t defenderGeneration,
                                std::uint64_t name,std::uint64_t alignment,const std::array<float,3>& localPosition,
                                NpcAuthority authority,bool& relative);
}
