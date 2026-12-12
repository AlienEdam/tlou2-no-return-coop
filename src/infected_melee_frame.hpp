// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <cstddef>
#include "lib/enemy/types.hpp"

namespace standalone::infected_melee_frame {
// Stock stores the world position and yaw it used to align this melee action.
// The optional wire field contains these four values only.
struct Frame {
    std::array<float,3> position{};
    float yaw{};
    bool operator==(const Frame&)const=default;
};
struct WindupFrames {
    Frame first{},second{};
    bool operator==(const WindupFrames&)const=default;
};
struct ContactFrames {
    nr_enemy::Pose primary{},secondary{};
    bool operator==(const ContactFrames&)const=default;
};
std::optional<nr_enemy::Pose> ReadWorldInput(std::uintptr_t locator);
std::optional<ContactFrames> ReadContactInputs(std::uintptr_t descriptor);
struct ReachSample {
    float horizontal{-1}, rise{-1}, primaryToInfected{-1}, secondaryToInfected{-1};
    bool carried{}, eligible{};
    float partnerDistance{-1}, physicalDistance{-1};
};
using WorldBodyReader=std::optional<nr_enemy::Pose>(*)(std::uintptr_t);
bool PrepareContactReach(std::uintptr_t partner,std::uintptr_t infected,std::uintptr_t physical,
                         const ContactFrames* owner,std::optional<ContactFrames>& prepared,ReachSample* sample=nullptr,
                         WorldBodyReader parentedBody=nullptr,const nr_enemy::Pose* proposedPartner=nullptr);
std::optional<ContactFrames> ReadHumanContactFrames(std::uintptr_t descriptor,std::uintptr_t player,std::uintptr_t human,
                                                  bool attackerOnly=false);
bool ContactFramesEligible(const ContactFrames& frames,const nr_enemy::Pose& attacker,const nr_enemy::Pose& victim);
bool ContactActorsInReach(std::uintptr_t player,std::uintptr_t infected);
bool ContactInputsMatchActors(const ContactFrames& frames,std::uintptr_t player,std::uintptr_t infected);
std::optional<ContactFrames> ReadContactFrames(std::uintptr_t descriptor,std::uintptr_t player,std::uintptr_t infected);
bool PlaceContactFrames(std::span<std::byte> descriptor,const ContactFrames& frames,std::uintptr_t partner,
                        std::uintptr_t infected,std::uintptr_t physical);
inline bool KnifeWindup(std::uint64_t name){
    return name==0x4ba5d46b82935d48ULL||name==0x4ba5d56b82935efbULL; // switchblade-light-attack-2 and -3
}
// The retail melee descriptor has two independently authored BoundFrames.
// Never transfer a parent handle, pointer, or native descriptor between PCs.
std::optional<WindupFrames> ReadWindup(std::uintptr_t descriptor,std::uintptr_t player,std::uintptr_t infected);
bool SetWindupOnCopy(std::uintptr_t copy,const WindupFrames& frames,std::uintptr_t partner,
                     std::uintptr_t infected,std::uintptr_t physical);
inline bool Valid(const Frame& f){
    return std::isfinite(f.yaw)&&std::abs(f.yaw)<=3.141593f&&
        std::all_of(f.position.begin(),f.position.end(),[](float x){return std::isfinite(x)&&std::abs(x)<100000.f;});
}
std::optional<Frame> Measured(std::uintptr_t instance,std::uintptr_t player,std::uintptr_t infected);
enum class Prepared { Unchanged, Applied, Retry };
struct Original {
    std::array<float,3> position{};
    std::array<float,4> rotation{};
};
Prepared Prepare(std::uintptr_t locator,std::uintptr_t partner,std::uintptr_t infected,std::uintptr_t physical,
                 const Frame& source,Original& original);
void Release(std::uintptr_t locator,const Frame& source,const Original& original);
template<class Bound,class Start>
bool StartCopy(std::uintptr_t locator,std::uintptr_t partner,std::uintptr_t infected,std::uintptr_t physical,
               const std::optional<Frame>& source,bool& used,Bound bound,Start start){
    used=false;
    if(!bound())return false;
    Original original{};
    if(source){
        const auto state=Prepare(locator,partner,infected,physical,*source,original);
        if(state==Prepared::Retry)return false;
        used=state==Prepared::Applied;
    }
    start();
    if(used)Release(locator,*source,original);
    return true;
}
}
