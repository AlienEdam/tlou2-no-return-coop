#pragma once
#include "bystander_order.hpp"

// r223 (GOAL 68): a timed infected target that disagrees with its own host sample by more than
// 4 m is refused. r223 (GOAL 70): our own copy return re-arms; a pair hand-back keeps priority.
namespace r223_tests {
inline constexpr char SourceMarker[]="PASS r223 a timed infected target far from its own host sample is refused";
inline constexpr char RearmMarker[]="PASS r223 the copy return re-arms on a new native edge while a pair hand-back keeps priority";
inline void Source(){
    namespace er=standalone::enemy_roots;
    const std::array<float,4> drawClock{-441.42572f,12.2951765f,-155.31456f,1.f};
    const std::array<float,3> hostSample{-401.9086f,14.9852371f,-159.280869f};
    Check(!er::AgreesWithSource(drawClock,hostSample),"r223 the r220 clicker draw clock disagrees with its host sample");
    const std::array<float,4> nearby{-402.6f,14.98f,-159.1f,1.f};
    Check(er::AgreesWithSource(nearby,hostSample),"r223 an ordinary timed target near its sample is kept");
    const std::array<float,4> running{-398.2f,14.98f,-159.3f,1.f};
    Check(er::AgreesWithSource(running,hostSample),"r223 a runner a few metres ahead on the clock is kept");
    const std::array<float,4> bad{std::numeric_limits<float>::quiet_NaN(),0.f,0.f,1.f};
    Check(!er::AgreesWithSource(bad,hostSample),"r223 a non-finite target is refused");
    std::cout<<SourceMarker<<'\n';
}
inline void Rearm(){
    namespace by=standalone::bystander;
    by::Handbacks hands;
    constexpr std::uintptr_t copy=0x7000;
    constexpr std::uint64_t ownReturn=~std::uint64_t{0}; // bystander::native::NativeRootReturn
    by::ReturnLocator own{};own.scope=3;own.action=ownReturn;own.body=copy;own.destination=by::Destination::PlayerStream;
    own.glide.from={{1,2,3,1},{0,0,0,1}};
    hands.Arm(own,1000.);
    Check(hands.Holds(by::Destination::PlayerStream,copy)&&!hands.HoldsOther(by::Destination::PlayerStream,copy,ownReturn),
          "r223 our own copy return does not block a re-arm");
    by::ReturnLocator pair=own;pair.action=0xabc;
    hands.Arm(pair,1010.);
    Check(hands.HoldsOther(by::Destination::PlayerStream,copy,ownReturn),"r223 a pair hand-back keeps priority");
    hands.Cancel(copy);
    Check(!hands.HoldsOther(by::Destination::PlayerStream,copy,ownReturn),"r223 nothing is held after cancel");
    std::cout<<RearmMarker<<'\n';
}
inline void Run(){Source();Rearm();}
}
