#pragma once
#include "r97_commands.hpp"
#include "local_observation_time.hpp"
#include <algorithm>

namespace standalone::pair_clock {
// Two PCs can unwrap the same 32-bit capture clock into different 64-bit epochs.
inline bool Follow(r97_roots::Clock& clock,r97_roots::Clock& previous,std::uint64_t shownUs,std::int64_t nowUs){
    if(!clock.first||clock.first>clock.last||nowUs<=0)return false;
    const auto target=nowUs+clock.offset;
    if(target>clock.last+250000)return false;
    const auto ordinary=std::clamp(target,clock.first,clock.last);
    const auto fromLast=static_cast<std::int32_t>(static_cast<std::uint32_t>(shownUs)-static_cast<std::uint32_t>(clock.last));
    const auto player=clock.last+fromLast;
    const bool inRange=shownUs&&player>=clock.first&&player<=clock.last&&
        player>=ordinary-150000&&player<=ordinary+150000;
    auto chosen=inRange?std::clamp(player,clock.first,clock.last):ordinary;
    if(previous.first&&previous.first<=previous.last){
        // A native draw can advance under the previous permission between worker updates.
        const auto priorDraw=std::clamp(nowUs+previous.offset,previous.first,previous.last);
        chosen=(std::max)(chosen,(std::min)(priorDraw,clock.last));
    }
    if(inRange)clock={chosen,chosen,chosen-nowUs};
    else clock.first=chosen;
    previous=clock;
    return inRange;
}
struct Presented {
    r97_commands::Phase phase{};
    std::uint64_t watch{},sourceUs{},at{};
    r97_roots::Pose actual{};bool measured{};
    bool Record(std::uint64_t expectedWatch,std::uintptr_t actor,std::uint32_t generation,std::uint64_t source,std::uint64_t now,
                const r97_roots::Pose* body=nullptr){
        if(!expectedWatch||watch!=expectedWatch||!phase.host||!phase.key.episode||!phase.player||actor!=phase.player.actor||generation!=phase.player.generation||
           !now||!source||now<at||source<sourceUs||(body&&!r97_commands::ValidRoot(*body)))return false;
        at=now;sourceUs=source;measured=body!=nullptr;if(body)actual=*body;return true;
    }
    std::uint64_t Read(const r97_commands::Phase& expected,std::uint64_t now)const{
        return phase==expected&&now&&at&&LocalObservationAge(now,at)<=100?sourceUs:0;
    }
};
}
