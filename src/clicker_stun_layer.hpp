#pragma once
#include "lib/run-join/encounter-start/start_core.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

namespace standalone::clicker_reaction {
// The four directional standing stuns in the retail clicker animation set.
inline constexpr std::array stunClips{
    encounter_start::Sid("clkr-idle-stun-fw"), encounter_start::Sid("clkr-idle-stun-bw"),
    encounter_start::Sid("clkr-idle-stun-lt"), encounter_start::Sid("clkr-idle-stun-rt")
};
inline bool DirectionalStun(std::uint64_t symbol){
    return std::find(stunClips.begin(),stunClips.end(),symbol)!=stunClips.end();
}
inline bool AdditiveRecoil(std::uint64_t symbol){
    return symbol==encounter_start::Sid("inf-hr-add-left")||symbol==encounter_start::Sid("inf-hr-add-right");
}
// The owner supplies the wound controller's flags and a bounded remaining time.
struct NativeWindow {
    unsigned flags{},milliseconds{};
    static constexpr unsigned mask=0x181e00,limit=30000;
    bool Valid()const{return (flags&mask)&&milliseconds&&milliseconds<=limit;}
    NativeWindow Aged(std::uint64_t age)const{
        return Valid()&&age<milliseconds?NativeWindow{flags,milliseconds-static_cast<unsigned>(age)}:NativeWindow{};
    }
};
struct StunRead {
    // An absent phase means the query could not establish whether that layer was playing.
    std::array<std::optional<float>,stunClips.size()> phases{};
    bool occupied{};
};
struct StunSearch {
    enum class State {Off,Searching,Confirmed,Conflict,Expired};
    State state{};
    static constexpr unsigned windowMs=125;
    std::uint64_t symbol{},firstTick{},firstFrame{};
    float firstPhase{},confirmedPhase{};
    unsigned nativeStun{};NativeWindow window{};
    bool sawClear{};
    bool Searching()const{return state==State::Searching;}
    const char* Reason()const{
        switch(state){
        case State::Searching:return "awaiting wound layer";
        case State::Confirmed:return "confirmed progressing wound layer";
        case State::Conflict:return "overlap or pre-existing layer";
        case State::Expired:return "no verified wound layer before deadline";
        default:return "inactive";
        }
    }
    template<class Duration>
    bool Observe(std::uint64_t wound,std::uint64_t now,std::uint64_t frame,const StunRead& read,Duration duration){
        if(!Searching())return false;
        if(now<wound||now-wound>windowMs){state=State::Expired;return false;}
        if(read.occupied){state=State::Conflict;return false;}
        if(!frame)return false;
        std::uint64_t current{};float phase{};
        for(unsigned i=0;i<stunClips.size();++i){
            const auto p=read.phases[i];
            if(!p||!std::isfinite(*p)||*p<0.f||*p>1.f)return false;
            if(*p==0.f||*p==1.f)continue;
            if(current){state=State::Conflict;return false;}
            current=stunClips[i];phase=*p;
        }
        if(!current){
            if(symbol)state=State::Conflict;
            else sawClear=true;
            return false;
        }
        if(!symbol){
            // Without a witnessed clear frame, the clip's playback age must put
            // its start at or after this measured wound. An older stun is unrelated.
            if(!sawClear){
                const float seconds=duration(current);
                if(!std::isfinite(seconds)||seconds<=0.f)return false;
                if(phase*seconds*1000.f>float(now-wound)){state=State::Conflict;return false;}
            }
            symbol=current;firstTick=now;firstFrame=frame;firstPhase=phase;return false;
        }
        if(current!=symbol||phase<firstPhase){state=State::Conflict;return false;}
        if(frame<=firstFrame||now<=firstTick||phase<=firstPhase)return false;
        confirmedPhase=phase;state=State::Confirmed;return true;
    }
};
}
