#pragma once
#include "melee_start.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>

namespace standalone::clicker_pose {
using Id=std::uint64_t;
enum class Role : unsigned { GrabbedPlayer, Finisher };
struct Sample {
    float phase{-1.f},seconds{};
    bool Valid()const{return phase>=0.f&&phase<=1.f&&seconds>.2f&&seconds<30.f;}
};
// Phase progresses from the last measured layer until the authored clip ends.
// Duplicate network frames must retain their original observation time.
inline float PhaseAt(Sample sample,Id observed,Id now){
    if(!sample.Valid()||!observed||now<observed)return -1.f;
    const float phase=sample.phase+static_cast<float>(now-observed)/(1000.f*sample.seconds);
    return phase<=1.f?phase:-1.f;
}
enum class CopyMove { SamePair, Ordinary, Other };
inline bool FinisherActive(bool signedEnded,bool physicalConflict,bool copyClosed,CopyMove move,
                           bool previouslyBound,bool exactDead, bool layerInTime){
    if(signedEnded||physicalConflict||move==CopyMove::Other)return false;
    return !copyClosed||(previouslyBound&&exactDead&&layerInTime);
}
struct Demand {
    Role role{};
    Id clip{}, since{};
    float phase{-1.f}, seconds{};
    Id scope{},action{},stage{};
    bool measured{},sharedStandingLayer{};
};
// Both runner controls and the clicker played this exact pair of roles.
// A measured local player layer can use the existing runner draw dispatcher.
inline bool SharedStandingLayer(Id playerMove,Id enemyMove,unsigned victim,unsigned activeRoles,float localPlayerPhase){
    return victim==0&&(activeRoles&1)&&playerMove==enemyMove&&
        (playerMove==r97_melee::StandingFrontEntry||playerMove==r97_melee::StandingStruggle||
         playerMove==r97_melee::EllieStandingEscape)&&localPlayerPhase>=0.f&&localPlayerPhase<1.f;
}
inline bool SameStage(const Demand& a,const Demand& b){
    return a.scope&&a.action&&a.stage&&a.scope==b.scope&&a.action==b.action&&a.stage==b.stage&&
           a.clip==b.clip&&a.role==b.role&&a.sharedStandingLayer==b.sharedStandingLayer;
}
struct ResolvedClip {
    std::uintptr_t animation{};
    std::uint16_t frameCount{};
};
struct ClipFrame {
    float index{};
    std::uint16_t count{};
};
inline std::array<std::uint32_t,10> RoleProgram(std::uint32_t skeleton,ResolvedClip clip,float normalizedPhase){
    const float frame=normalizedPhase*static_cast<float>(clip.frameCount-1);
    return {0x00020003,1,0x00060007,skeleton,static_cast<std::uint32_t>(clip.animation),
            static_cast<std::uint32_t>(static_cast<std::uint64_t>(clip.animation)>>32),0,
            std::bit_cast<std::uint32_t>(frame),0x00020004,0};
}
template<class Resolve,class StillCurrent,class Publish>
std::uintptr_t DrawRole(const Demand& d,std::uint32_t skeleton,Resolve resolve,StillCurrent current,Publish publish,bool& missing){
    if(!d.scope||!d.action||!d.stage||!d.clip||!skeleton||!Sample{d.phase,d.seconds}.Valid()||
       (d.role==Role::Finisher&&!d.measured))return 0;
    const ResolvedClip asset=resolve(skeleton,d.clip);
    if(!asset.animation||asset.frameCount<2){missing=true;return 0;}
    auto words=RoleProgram(skeleton,asset,d.phase);
    return current(d)?publish(words,ClipFrame{std::bit_cast<float>(words[7]),asset.frameCount}):0;
}
template<class Track,class Facial>
bool UsableRecovery(std::span<const Track> tracks,Facial facial){
    return std::any_of(tracks.begin(),tracks.end(),[&](const Track& t){
        return t.sid&&t.anim&&std::isfinite(t.blend)&&t.blend>0.f&&!facial(t.sid);
    });
}
// Only a newly accepted owner list can replace the copy's native presentation.
// The commit time belongs to that list's bank, and both clocks are local.
inline bool Fresh(const Demand& demand,Id now,Id accepted){
    return demand.clip&&accepted&&accepted>=demand.since&&accepted<=now&&now-accepted<=150;
}
// The decoder supplies only resolved tracks and their contribution to output
// pose slot zero. An unrelated clip in a dead blend cannot authorize a frame.
template<class Track,class ResolveFrame>
bool ContributesRoleFrame(const Demand& demand,std::span<const Track> tracks,ResolveFrame resolve,ClipFrame* matched){
    return demand.clip&&std::any_of(tracks.begin(),tracks.end(),[&](const Track& t){
        if(!t.anim||!std::isfinite(t.blend)||t.blend<=0.f||
           !std::isfinite(t.phase)||t.phase<0.f)return false;
        const ClipFrame frame=resolve(t);
        if((frame.count < 2) || (frame.index > static_cast<float>(frame.count-1)))return false;
        const float normalized=frame.index/static_cast<float>(frame.count-1);
        if(demand.role!=Role::Finisher||demand.measured){
            if(!Sample{demand.phase,demand.seconds}.Valid()||std::abs(normalized-demand.phase)*demand.seconds>.20f)return false;
        }
        if(matched)*matched=frame;
        return true;
    });
}
template<class Track,class Frames>
bool Contributes(const Demand& demand,std::span<const Track> tracks,Frames frames,ClipFrame* matched=nullptr){
    return ContributesRoleFrame(demand,tracks,[&](const Track& track){
        return track.sid==demand.clip?ClipFrame{track.phase,static_cast<std::uint16_t>(frames(track.anim))}:ClipFrame{};
    },matched);
}
}
