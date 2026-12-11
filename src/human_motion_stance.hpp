#pragma once
#include "enemy_motion_journal.hpp"
#include "lib/run-join/encounter-start/start_core.hpp"

namespace standalone::human_motion {
using Stance=nr_enemy::HumanStance;
using encounter_start::Sid;
inline bool GroundTravel(const std::array<float,3>& a,const std::array<float,3>& b,std::uint64_t dt){
    if(!dt||dt>250)return false;
    const auto horizontal=std::hypot(a[0]-b[0],a[2]-b[2]);
    return horizontal>0.0001f*dt&&horizontal<0.012f*dt&&std::abs(a[1]-b[1])<=0.04f+0.6f*horizontal;
}
inline Stance Classify(const enemy_motion::HumanSample& s,std::uint64_t liveBehavior,bool action,bool shooting,bool leasedFollower=false){
    if(s.flags&enemy_motion::Cover)return Stance::Cover;
    if(action||shooting||s.melee||!s.navKnown||s.behavior!=liveBehavior||
       (s.flags&(enemy_motion::Incomplete|enemy_motion::Melee|enemy_motion::Stun)))return Stance::Protected;
    // These stock behaviors select ordinary navigation or moving firearm aim.
    // Cover entry, open, melee, turn-to-face and unknown behaviors retain stock.
    const bool navigating=liveBehavior==Sid("BehaviorMoveTo")||liveBehavior==Sid("BehaviorShootMoving");
    // The guest's stock script lease clears the selected AI behavior. Require a
    // measured active script lease before accepting this on the receiving seat.
    return navigating||(leasedFollower&&!liveBehavior)?Stance::Free:Stance::Protected;
}
}
