#pragma once
#include "r15_audio_gait.hpp"
#include "../method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/contact_audio.hpp"
#include <array>
#include <cmath>
#include <limits>

namespace standalone::r15_audio::ground_mix {
enum class Emitter : std::uint8_t {None,Surface,Additive};
inline constexpr float unset=std::numeric_limits<float>::max();
struct Mix {
    Emitter emitter{};
    std::uint8_t flags{},scaledSurface{};
    float amount{},gain{},pitch{},scale{},weight{},water{};
    bool operator==(const Mix&)const=default;
};
inline bool Foot(std::uint64_t joint){
    using nr_contact_audio::Cue;
    return joint==Cue("l_ball")||joint==Cue("r_ball")||joint==Cue("l_toe")||joint==Cue("r_toe")||
           joint==Cue("l_heel")||joint==Cue("r_heel");
}
inline bool Eligible(std::uint64_t cue,std::uint64_t joint,unsigned mode){
    return mode==3&&Foot(joint)&&gait_cues::Cue(cue);
}
inline bool Valid(const Mix& m){
    if((m.emitter!=Emitter::Surface&&m.emitter!=Emitter::Additive)||(m.flags&~0x14u)||m.scaledSurface>1||
       (m.emitter==Emitter::Surface&&m.scaledSurface))return false;
    for(const float v:{m.amount,m.gain,m.pitch,m.scale,m.weight,m.water})if(!std::isfinite(v))return false;
    // The stock code skips its gain computation for the exact FLT_MAX sentinel.
    // Preserve finite authored inputs whose original single-precision result is representable.
    return m.gain==unset||std::isfinite(((1.f-m.weight)+m.weight*m.scale)*m.gain);
}
} // namespace standalone::r15_audio::ground_mix
