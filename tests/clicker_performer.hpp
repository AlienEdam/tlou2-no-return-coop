#pragma once
#include "clicker_grab_roots.hpp"
#include "../src/clicker_performer_pose.hpp"
#include "../src/third_party/twelve_weeks_anim/anim-effect-weights.hpp"

namespace r235_tests {
using namespace standalone;
using namespace bystander;

inline bool Draw(const clicker_pose::Demand& demand,Id playerClip,Id enemyClip,float weight,float phase){
    // The local decoder has already resolved both tracks in this program.
    // Reverse propagation across the blend identifies which reaches output slot zero.
    const auto playerAsset=reinterpret_cast<uintptr_t>(&playerClip);
    const auto enemyAsset=reinterpret_cast<uintptr_t>(&enemyClip);
    constexpr uint16_t fixtureFrames=121;
    const float frame=phase*(fixtureFrames-1);
    std::array<uint32_t,20> words{MakeCmd(OP_HEADER,2),2,MakeCmd(OP_CLIP,6),1,0,0,0,0,
        MakeCmd(OP_CLIP,6),1,0,0,1,0,MakeCmd(OP_BLEND,6),0,1,0,1,0};
    std::memcpy(&words[4],&playerAsset,8);std::memcpy(&words[7],&frame,4);
    std::memcpy(&words[10],&enemyAsset,8);std::memcpy(&words[13],&frame,4);
    std::memcpy(&words[19],&weight,4);
    PoseEffectWeights program;
    program.ClipAt(2,playerClip,false,false);program.ClipAt(8,enemyClip,false,false);
    TrackedAnim tracks[kMaxTrackedAnims];
    const int count=program.Collect(words.data(),static_cast<int>(words.size()),0,tracks);
    return clicker_pose::Contributes(demand,std::span<const TrackedAnim>{tracks,static_cast<size_t>(count)},
        [](uintptr_t){return fixtureFrames;});
}
inline void Run(){
    // Actual r234 player and infected clip IDs from grab 555 stage 778 and the
    // occupied head-stab stage 152. The old trace did not save animation programs.
    constexpr Id struggle=17464107025737942935ull,grabber=16367496244365267466ull;
    constexpr Id stab=14140677971889023829ull,deadClicker=15237286554238442876ull;
    const clicker_pose::Demand grabbed{clicker_pose::Role::GrabbedPlayer,struggle,0,.449676394f,2.f};
    const clicker_pose::Demand finisher{clicker_pose::Role::Finisher,stab,135290984};
    for(bool host:{false,true}){
        auto f=r232_tests::Example();f.move.action=555;f.move.stage=f.sequence=778;
        f.move.victim=0;f.move.clips={struggle,grabber};
        auto row=r232_tests::Exchange(f,host);
        Roots out{};
        Check(MeasuredGrabEntrance(row.frame,true,true,out)&&out==Roots{*f.grabbedPlayer,f.infected},"fresh measured grab survives a missing align track on either observer");
        Check(!MeasuredGrabEntrance(row.frame,false,true,out)&&!MeasuredGrabEntrance(row.frame,true,false,out),"stale and other-species samples cannot substitute an entrance");
        row.frame.released=true;
        Check(!MeasuredGrabEntrance(row.frame,true,true,out),"a release cannot seed another grab");
    }
    Check(Draw(grabbed,struggle,grabber,.25f,.45f)&&!Draw(grabbed,struggle,grabber,1.f,.45f)&&
          !Draw(grabbed,struggle,grabber,0.f,.84f),"only the contributing player clip at the observed struggle phase may draw");
    Check(clicker_pose::Fresh(finisher,135292900,135292890)&&!clicker_pose::Fresh(finisher,135291002,135290980)&&
          !clicker_pose::Fresh(finisher,135292900,135292700),"after-death replay needs a fresh bank from the same stage");
    Check(Draw(finisher,stab,deadClicker,0.f,.86f)&&!Draw(finisher,struggle,deadClicker,0.f,.86f)&&
          !Draw(finisher,stab,deadClicker,1.f,.86f),"finisher recovery needs the contributor from Ellie's own pose");
    const std::array<TrackedAnim,1> missing{{{stab,0,.5f,1.f}}};
    Check(!clicker_pose::Contributes(finisher,std::span<const TrackedAnim>{missing},[](uintptr_t){return 0;}),
          "an unavailable local clip retains the native renderer");
    std::cout<<"PASS r235 clicker grab entrance and contributing owner poses through shove and finisher recovery\n";
}
}
