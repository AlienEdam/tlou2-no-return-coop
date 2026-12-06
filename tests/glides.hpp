#pragma once
#include "partner_return.hpp"

// r220 (GOAL 62): a player copy leaving a native hold glides back from its displayed pose.
// r220 (GOAL 63): an ordinary infected never moves more than 1 m in one frame without a
// host relocation; it glides from the displayed rig instead (snap at 4 m or more).
namespace r220_tests {
inline constexpr char CopyMarker[]="PASS r220 a player copy leaving native root ownership arms one hand-back from its displayed pose";
inline constexpr char JumpMarker[]="PASS r220 an ordinary infected glides instead of jumping more than 1 m in one frame";
inline void Copy(){
    namespace by=standalone::bystander;
    by::NativeRootEdge edge;
    constexpr std::uintptr_t copy=0x7000,other=0x8000;
    Check(!edge.Take(copy),"r220 no edge before a hold");
    edge.Hold(copy);
    Check(edge.Take(copy)&&!edge.Take(copy),"r220 the first ordinary frame after a hold takes the edge once");
    edge.Hold(copy);
    Check(!edge.Take(other)&&!edge.Take(copy),"r220 a different copy clears the edge without a return");
    by::Handbacks hands;
    by::ReturnLocator slot{};slot.scope=3;slot.action=0xabc;slot.body=copy;slot.destination=by::Destination::PlayerStream;
    slot.glide.from={{1,2,3,1},{0,0,0,1}};
    Check(!hands.Holds(by::Destination::PlayerStream,copy),"r220 no hand-back before arming");
    hands.Arm(slot,1000.);
    Check(hands.Holds(by::Destination::PlayerStream,copy)&&!hands.Holds(by::Destination::RunnerAI,copy)&&
          !hands.Holds(by::Destination::PlayerStream,other),"r220 an armed copy hand-back is found by destination and body");
    hands.Cancel(copy);
    Check(!hands.Holds(by::Destination::PlayerStream,copy),"r220 a cancelled hand-back is gone");
    std::cout<<CopyMarker<<'\n';
}
inline void Jump(){
    namespace ol=standalone::ordinary_locator;
    const ol::Pose displayed{{0,0,0,1},{0,0,0,1}};
    const ol::Pose farTarget{{2.4f,0,0,1},{0,0,0,1}},nearTarget{{.5f,0,0,1},{0,0,0,1}},teleport{{5.f,0,0,1},{0,0,0,1}};
    ol::Pose out{};bool started{};
    ol::Return glide;
    Check(ol::GuardJump(glide,displayed,farTarget,false,1000.,out,&started)&&started&&ol::Metres(out,displayed)<.001f,
          "r220 a 2.4 m step starts at the displayed rig");
    Check(ol::GuardJump(glide,displayed,farTarget,false,1450.,out,&started)&&!started&&out.position[0]>.1f&&out.position[0]<2.3f,
          "r220 halfway through the glide the infected is between rig and target");
    Check(!ol::GuardJump(glide,displayed,farTarget,false,1900.,out,&started)&&ol::Metres(out,farTarget)<.001f&&!glide.armed,
          "r220 the glide ends on the target");
    ol::Return slowStep;
    Check(!ol::GuardJump(slowStep,displayed,nearTarget,false,1000.,out,&started)&&!started&&!slowStep.armed,"r220 ordinary motion below 1 m is untouched");
    ol::Return snap;
    Check(!ol::GuardJump(snap,displayed,teleport,false,1000.,out,&started)&&!started&&ol::Metres(out,teleport)<.001f,
          "r220 4 m or more still snaps, as Twelve Weeks does");
    ol::Return moved;
    Check(ol::GuardJump(moved,displayed,farTarget,false,1000.,out,&started)&&!ol::GuardJump(moved,displayed,farTarget,true,1016.,out,&started)&&!moved.armed,
          "r220 a host relocation ends the glide");
    std::cout<<JumpMarker<<'\n';
}
inline void Run(){Copy();Jump();}
}
