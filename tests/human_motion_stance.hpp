#pragma once
#include "../src/human_motion_stance.hpp"

namespace human_motion_tests {
using host_timing_tests::Check;
inline void Controls(){
    using namespace standalone::human_motion;
    standalone::enemy_motion::HumanSample state{};
    state.navKnown=true;
    Check(standalone::human_motion::GroundTravel({0,0,0},{0.14f,0,0},100)&&
         !standalone::human_motion::GroundTravel({0,0,0},{0,0,0},100)&&
         !standalone::human_motion::GroundTravel({0,0,0},{0.1f,0.5f,0},100),"ground travel excludes idle and vertical traversal");
    for(auto name:{Sid("BehaviorMoveTo"),Sid("BehaviorShootMoving")}){
        state.behavior=name;
        Check(Classify(state,name,false,false)==Stance::Free,"ordinary signed navigation");
        Check(Classify(state,name,true,false)==Stance::Protected&&Classify(state,name,false,true)==Stance::Protected,"action or discharge");
        state.flags=standalone::enemy_motion::Cover;
        Check(Classify(state,name,false,false)==Stance::Cover,"cover during moving behavior");
        state.flags=standalone::enemy_motion::Incomplete;
        Check(Classify(state,name,false,false)==Stance::Protected,"incomplete state");
        state.flags=0;
    }
    Check(Classify(state,Sid("BehaviorMoveTo"),false,false)==Stance::Protected,"changed behavior");
    for(auto name:{Sid("BehaviorCover"),Sid("BehaviorMelee"),Sid("BehaviorVault"),Sid("BehaviorOpen"),std::uint64_t{0}}){
        state.behavior=name;
        Check(Classify(state,name,false,false)==Stance::Protected,"protected or unknown behavior");
    }
    state.behavior=0;
    Check(Classify(state,0,false,false,true)==Stance::Free&&Classify(state,0,false,false,false)==Stance::Protected&&
          Classify(state,0,true,false,true)==Stance::Protected,"silent AI requires a current following lease and a free controller");
    nr_enemy::Packet p{nr_enemy::Kind::HumanMotion,true,1,2,3,4,5},decoded{};
    auto& s=p.sample;s.sequence=9;s.spawner=10;s.look=11;s.sourceId=12;s.targetId=13;s.sourceGeneration=14;s.poseReady=true;
    s.humanStance=Stance::Cover;
    Check(nr_enemy::Decode(nr_enemy::Encode(p),decoded)&&decoded.sample.humanStance==Stance::Cover,"signed cover survives the bound wire");
    p.kind=nr_enemy::Kind::BoundMotion;
    Check(nr_enemy::Decode(nr_enemy::Encode(p),decoded)&&decoded.sample.humanStance==Stance::Unknown,"legacy observation grants no human authority");
    p.kind=nr_enemy::Kind::HumanMotion;s.humanStance=static_cast<Stance>(255);
    Check(!nr_enemy::Decode(nr_enemy::Encode(p),decoded),"malformed human stance");
    std::puts("PASS r380 human movement classes and negotiated bound stance");
}
}
