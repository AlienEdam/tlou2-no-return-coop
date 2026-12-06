#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include "transition_state.hpp"

// Method6 state receiver r1 (2026-11-17).
// Allowlisted VALUE fields of the native motion-match InputData filled by the
// original producer 0xc059a0 (called from RequestAnims 0x1f7f530 at 0x1f7f9ad,
// I = locomotion component + 0x950). Field map: ANIM/method6-semantic-research-
// 20261115/FINDINGS.txt section 2. Pointers/callbacks (+0x58..+0x70), query
// bound (+0x78), feature records, tags, mirror policy and set/context keys stay
// receiver-local. Set/context keys are carried for diagnosis only.
namespace nr::fullpose::motion {
inline constexpr std::uint32_t Tag=0x3153364d; // "M6S1"
inline constexpr std::size_t WireBytes=4+4+16+16+4+4+8+8+2+2;
inline constexpr std::size_t InputBytes=0x1e0;
inline constexpr std::size_t DesiredAt=0x00,FacingAt=0x20,FacingValidAt=0x30,SetAt=0x40,ContextAt=0x50,SpeedAt=0x1b0,CameraAt=0x1b8;
// r2: C+0x808 holds the producer's copy of +0x50 (c06116..c06123); InputData = C+0x950.
inline constexpr std::ptrdiff_t ContextCopyFromInput=0x808-0x950;
enum : std::uint32_t {Present=1,FacingValid=2};
// r2: last GetTickCount64 at which a replica frame was applied in state mode.
inline std::atomic<std::uint64_t> stateReplicaAtMs{};
// r3: owner NativeState flags from locomotion ObserveState(source=true), GetTickCount64 stamp.
// Mirrors locomotion::NonordinaryMotionState (64) and StaleMotionState (128).
inline constexpr std::uint32_t BurstNonordinary=64,BurstStale=128,BurstFlags=BurstNonordinary|BurstStale;
inline std::atomic<std::uint32_t> ownerNativeFlags{},ownerMotionInterfaceRva{};
inline std::atomic<std::uint64_t> ownerNativeAtMs{};
// This classification belongs to one observed actor lifetime. Capture may run on another thread.
struct GroundObservation {
    std::mutex lock;
    std::uintptr_t actor{};
    std::uint64_t entry{},generation{},at{};
    unsigned flags{};
    void Publish(std::uintptr_t address,std::uint64_t ownerEntry,std::uint64_t ownerGeneration,unsigned state,std::uint64_t tick){
        std::lock_guard guard(lock);
        actor=address;entry=ownerEntry;generation=ownerGeneration;flags=state;at=tick;
    }
    bool Ordinary(std::uintptr_t address,std::uint64_t ownerEntry,std::uint64_t ownerGeneration,std::uint64_t now,std::uint64_t maxAge){
        std::unique_lock guard(lock,std::try_to_lock);
        return guard.owns_lock()&&actor==address&&address&&entry==ownerEntry&&generation==ownerGeneration
            &&at&&now>=at&&now-at<=maxAge&&!locomotion::BlockingState(flags);
    }
};
inline GroundObservation groundObservation;
inline bool StateReplicaActive(std::uint64_t now){const auto at=stateReplicaAtMs.load(std::memory_order_relaxed);return at&&now>=at&&now-at<=250;}
struct State {
    std::uint32_t flags{};
    std::array<float,4> desired{},facing{};
    float speedScale{1},camera{};
    std::uint64_t motionSet{},context{};
    std::uint16_t ageMs{};
    bool operator==(const State&)const=default;
};
inline bool Finite(const std::array<float,4>& v,float limit){
    for(float x:v)if(!std::isfinite(x)||std::fabs(x)>limit)return false;
    return true;
}
inline bool Valid(const State& s){
    if(!(s.flags&Present))return s==State{};
    if(s.flags&~(Present|FacingValid))return false;
    return Finite(s.desired,64)&&Finite(s.facing,4)&&std::isfinite(s.speedScale)&&s.speedScale>=0&&s.speedScale<=8
        &&std::isfinite(s.camera)&&std::fabs(s.camera)<=1e6f;
}
// input: a filled InputData (at least InputBytes readable).
inline State FromInput(const std::uint8_t* input){
    State s{};s.flags=Present;
    std::memcpy(s.desired.data(),input+DesiredAt,16);std::memcpy(s.facing.data(),input+FacingAt,16);
    if(input[FacingValidAt])s.flags|=FacingValid;
    std::memcpy(&s.motionSet,input+SetAt,8);std::memcpy(&s.context,input+ContextAt,8);
    std::memcpy(&s.speedScale,input+SpeedAt,4);std::memcpy(&s.camera,input+CameraAt,4);
    return s;
}
// r2: motion-set (+0x40) and movement-setting (+0x50) keys follow the owner.
inline void KeysToInput(const State& s,std::uint8_t* input){std::memcpy(input+SetAt,&s.motionSet,8);std::memcpy(input+ContextAt,&s.context,8);}
// Writes only the allowlisted value fields into the receiver's own InputData.
inline void ToInput(const State& s,std::uint8_t* input){
    std::memcpy(input+DesiredAt,s.desired.data(),16);std::memcpy(input+FacingAt,s.facing.data(),16);
    input[FacingValidAt]=(s.flags&FacingValid)?1:0;
    std::memcpy(input+SpeedAt,&s.speedScale,4);std::memcpy(input+CameraAt,&s.camera,4);
}
}
