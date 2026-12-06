#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace nr_contact_audio {
constexpr std::uint64_t Cue(std::string_view name){
    std::uint64_t id=14695981039346656037ULL;
    for(char c:name)id=(id^static_cast<unsigned char>(c))*1099511628211ULL;
    return id;
}
inline constexpr auto Fist=Cue("sfx-unarmed-hit-gut"),Blade=Cue("sfx-switchblade-hit-gut");
inline constexpr std::array Cues{Fist,Blade,Cue("sfx-unarmed-hit-back"),Cue("sfx-unarmed-hit-face-skin"),Cue("sfx-unarmed-hit-face-skin-inf"),
    Cue("sfx-unarmed-hit-face-helmet"),Cue("sfx-unarmed-hit-knee-gut"),Cue("sfx-unarmed-hit-knee-face-skin"),
    Cue("sfx-unarmed-hit-knee-face-skin-inf"),Cue("sfx-unarmed-hit-kick-gut"),Cue("sfx-unarmed-hit-kick-head-skin"),
    Cue("sfx-unarmed-hit-kick-head-skin-inf"),Cue("sfx-unarmed-hit-gut-wet"),Cue("sfx-unarmed-hit-face-wet"),
    Cue("sfx-hit-2x4-hard"),Cue("sfx-hit-club-1h-hard"),Cue("sfx-hit-hammer-hard"),Cue("sfx-hit-hatchet-hard"),
    Cue("sfx-machete-hit-gut"),Cue("sfx-machete-hit-face-skin"),Cue("sfx-machete-hit-face-skin-inf"),Cue("sfx-hit-scythe-hard"),
    Cue("sfx-switchblade-hit-face-skin"),Cue("sfx-switchblade-hit-face-skin-inf"),Cue("sfx-switchblade-hit-gut-skin"),
    Cue("sfx-switchblade-hit-gut-skin-inf"),Cue("sfx-switchblade-hit-back"),Cue("sfx-switchblade-slash-gut")};
constexpr bool Known(std::uint64_t cue){for(auto value:Cues)if(cue==value)return true;return false;}
}
