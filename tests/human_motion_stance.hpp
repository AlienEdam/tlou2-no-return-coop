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
    namespace en=standalone::enemies;
    namespace timing=standalone::host_timing;
    namespace motion=standalone::host_motion;
    const bool all=timing::humanAllStates.exchange(true),matched=en::matchedTiming.exchange(false);
    en::host_root::State hostState;
    hostState.body.human=true;
    motion::Source sample{{{2,0,1},{0,0,0,1}},1,100000,0,100000};
    Check(hostState.stream.Push(sample),"authenticated human root");
    hostState.timed.clock.Packet(sample);
    hostState.timed.clock.Clip(1,1,sample.captured);
    for(auto stance:{Stance::Cover,Stance::Protected,Stance::Free}){
        hostState.stance=stance;
        const auto pose=en::host_root::Select(hostState,++s.sequence,motion::Owner::Ordinary,true,110000,110000);
        Check(pose.Ready()&&pose.capture==sample.captured&&hostState.timedFrame,"host selection survives every stance");
    }
    for(auto owner:{motion::Owner::Signed,motion::Owner::Attached,motion::Owner::Physics,motion::Owner::Dead})
        Check(!en::host_root::Select(hostState,++s.sequence,owner,false,110000,110000).Ready(),"native stage or ragdoll retains ownership");
    const auto frame=++s.sequence;
    Check(!en::host_root::Select(hostState,frame,motion::Owner::Signed,false,110000,110000,false,"grab root").Ready()&&
          std::string_view(hostState.render.signedBy)=="grab root","signed gate names the render decision");
    en::host_root::Select(hostState,frame,motion::Owner::Attached,false,110000,110000);
    Check(!hostState.render.signedBy,"same-frame authority change clears the signed gate");
    nr_enemy::View dying{};
    dying.key={1,2,3,4,5,0};dying.paired=dying.alive=dying.peerKilled=true;dying.peerId=6;
    auto& body=hostState.body;body.key=dying.key;body.peer=6;body.handle=77;body.generation=8;
    Check(en::host_root::DeathHandoff(body,dying),"same-life signed host death retains the living receiver");
    auto endpoint=sample;endpoint.sequence++;endpoint.captured=120000;endpoint.received=120000;endpoint.pose.position[0]=3;
    Check(hostState.stream.Push(endpoint),"terminal host measurement");
    auto final=en::host_root::Select(hostState,80,motion::Owner::Ordinary,true,122000,122000,true);
    Check(final.Ready()&&final.pose==endpoint.pose&&!hostState.timedFrame,"final native handoff uses host endpoint over held living clip");
    Check(!en::host_root::Select(hostState,81,motion::Owner::Dead,false,122000,122000,true).Ready(),"no post-death transform");
    dying.peerId++;Check(!en::host_root::DeathHandoff(body,dying),"recycled host cannot settle the prior corpse");
    dying.peerId=6;dying.alive=false;Check(!en::host_root::DeathHandoff(body,dying),"settled receiver is retired");
    timing::humanAllStates=false;
    Check(!en::host_root::Matched(hostState.body)&&en::host_root::LegacyHuman(hostState.body),"switch off restores the previous selector");
    timing::humanAllStates=all;en::matchedTiming=matched;
    std::puts("PASS r391 human stances share the matched host selector and yield at native handoff");
    std::puts("PASS r380 human movement classes and negotiated bound stance");
}
}
