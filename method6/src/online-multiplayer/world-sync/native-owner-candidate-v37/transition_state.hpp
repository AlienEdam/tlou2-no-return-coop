#pragma once

namespace nr::locomotion {
// Observed native conditions, never inferred completion from button release.
// Unknown interfaces stay opaque; their RVAs are evidence, not guessed names.
enum TransitionBits : unsigned {
    CrouchedState=1,ProneState=2,AimingState=4,BackpackRequestedState=8,BackpackActiveState=16,
    UnreadableState=32,NonordinaryMotionState=64,StaleMotionState=128,
    NativeDisplacementState=256,UnsupportedGeometryState=512,NativeForcedFacingState=1024,OffStartingFloorState=2048
};
// Crouch is an observed ordinary ground interface in the dev3 capture. Aim,
// prone, backpack and opaque motion remain native-owned transitions.
inline constexpr unsigned GroundPresentationStates=CrouchedState;
inline unsigned BlockingState(unsigned flags){return flags&~GroundPresentationStates;}
static_assert(NonordinaryMotionState==64&&StaleMotionState==128,"Method6 r3 burst bits mirror these flags");
struct NativeState {
    unsigned flags{},motionInterfaceRva{},motionStateRva{};
    int stance{-1},aim{-1};bool backpackRequested{},backpackActive{};
    std::uint64_t at{},motionAt{};
};
class TransitionFence {
    unsigned source_{},replica_{};
public:
    std::uint64_t epoch{},after{};
    bool Blocked()const{return source_||replica_;}
    void Reset(){source_=replica_=0;epoch=after=0;}
    bool Observe(unsigned source,unsigned replica,std::uint64_t now){
        if(source==source_&&replica==replica_)return false;
        source_=source;replica_=replica;after=now;++epoch;return true;
    }
};
}
