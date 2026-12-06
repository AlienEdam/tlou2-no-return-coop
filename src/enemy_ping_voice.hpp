#pragma once
#include "lib/method6/action-follow/look_catalog.hpp"
#include "lib/method6/enemy/runner_combat.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace standalone::ping_voice {
using Id=std::uint64_t;
using nr_runner::Sid;
inline constexpr auto Spotted=Sid("vox-event-player-spotted-grp-cpr");
inline constexpr auto Warn=Sid("vox-event-friendly-warn-player-pr");
// The existing VOX submitter copies this 0x58-byte request into its queue.
// A zero stream asks for the event's usual variation; a stream selects one take.
struct Request {
    Id event{},stream{};
    std::array<std::uint8_t,0x40> context{};
    std::int32_t priority{-1};
    std::uint8_t flags{},mode{},reserved[2]{};
};
static_assert(sizeof(Request)==0x58&&offsetof(Request,stream)==8&&
              offsetof(Request,priority)==0x50&&offsetof(Request,mode)==0x55);
// The stock queue holds 96 commands. A mark may wait until there is space,
// while the exact look and the same encounter are still available.
inline constexpr std::uintptr_t MarkQueueCountRva=0x3d21730;
inline bool MarkQueueAvailable(std::int32_t count){return count>=0&&count<96;}

// The stock return reports whether the optional request output was filled.
// An exact stream with the default -1 field queues normally and returns false.
// Record entry before calling retail so an exception after enqueue cannot replay it.
template<class Call> bool SubmitRequest(const Request& request,volatile bool& submittedMark,Call&& call){
    submittedMark=request.stream!=0;
    const bool stockResult=call();
    return submittedMark||stockResult;
}
struct Voice {
    std::string_view character;
    Id event;
    std::array<Id,2> takes;
};
// Each stream belongs to this event in that character's No Return voice table.
// Both warnings in every row can be spoken about a human or an infected enemy.
inline constexpr std::array Voices={
    Voice{"ellie",Spotted,{Sid("ell-gen-plyr-spotted-grp-cpr-001"),Sid("ell-gen-plyr-spotted-grp-cpr-005")}},
    Voice{"abby",Spotted,{Sid("abb-gen-plyr-spotted-grp-pr-004"),Sid("abb-gen-plyr-spotted-grp-pr-006")}},
    Voice{"bill",Spotted,{Sid("bll-gen-plyr-spotted-grp-cpr-001"),Sid("bll-gen-plyr-spotted-grp-cpr-002")}},
    Voice{"marlene",Spotted,{Sid("marl-gen-plyr-spotted-grp-cpr-001"),Sid("marl-gen-plyr-spotted-grp-cpr-002")}},
    Voice{"dina",Warn,{Sid("din-gen-warn-plyr-cpr-001"),Sid("din-gen-warn-plyr-cpr-003")}},
    Voice{"jesse",Warn,{Sid("jes-gen-warn-plyr-cpr-001"),Sid("jes-gen-warn-plyr-cpr-003")}},
    Voice{"tommy",Warn,{Sid("tom-gen-warn-plyr-cpr-002"),Sid("tom-gen-warn-plyr-cpr-003")}},
    Voice{"joel",Warn,{Sid("joe-gen-warn-plyr-cpr-001"),Sid("joe-gen-warn-plyr-cpr-003")}},
    Voice{"lev",Warn,{Sid("lev-gen-warn-plyr-cpr-001"),Sid("lev-gen-warn-plyr-cpr-006")}},
    Voice{"yara",Warn,{Sid("yar-gen-warn-plyr-cpr-001"),Sid("yar-gen-warn-plyr-cpr-004")}},
    Voice{"manny",Warn,{Sid("man-gen-warn-plyr-cpr-002"),Sid("man-gen-warn-plyr-cpr-003")}},
    Voice{"mel",Warn,{Sid("mel-gen-warn-plyr-cpr-001"),Sid("mel-gen-warn-plyr-cpr-003")}}
};
inline const Voice* ForLook(Id look){
    const auto* outfit=nr::FindLook(look);
    if(!outfit)return nullptr;
    const std::string_view name=outfit->name;
    const auto character=name.substr(0,name.find('-'));
    for(const auto& voice:Voices)if(character==voice.character)return &voice;
    return nullptr;
}
inline Id Select(Id look,Id serial){
    const auto* voice=ForLook(look);
    return voice?voice->takes[serial%voice->takes.size()]:0;
}
inline Id EventFor(Id look,Id take){
    const auto* voice=ForLook(look);
    return voice&&(voice->takes[0]==take||voice->takes[1]==take)?voice->event:0;
}
inline bool Allowed(Id take){
    for(const auto& voice:Voices)if(voice.takes[0]==take||voice.takes[1]==take)return true;
    return false;
}
}
