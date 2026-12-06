// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive_tracks.hpp"

namespace standalone::revive_tracks {
// The busy revive channel sends every 75 ms. A repeated packet or VM update
// must not restart the presentation clock and postpone the next visible frame.
struct HoldClock {
    static constexpr unsigned MaxLeadMs=150;
    std::uint64_t at{};
    unsigned confirmed{},holdLimit{};
    float base{};
    bool active{};

    float Ceiling() const {
        return static_cast<float>((std::min)(holdLimit,confirmed+MaxLeadMs));
    }
    float Read(std::uint64_t now) const {
        if(!active || now<at)return base;
        return (std::min)(Ceiling(),base+static_cast<float>(now-at));
    }
    float Observe(unsigned progress,unsigned limit,std::uint64_t now) {
        progress=(std::min)(progress,limit);
        if(!active||at>now||limit!=holdLimit){
            active=true;at=now;confirmed=progress;holdLimit=limit;base=static_cast<float>(progress);
        }else if(progress>confirmed){
            // Preserve normal local continuity. Resynchronize after a larger
            // interruption only when the patient confirms the later time.
            base=(std::max)(Read(now),static_cast<float>(progress));
            at=now;confirmed=progress;
        }
        return Read(now);
    }
};

// A renderer may draw several frames from the same VM publication. Stay on
// its published clip, including Twelve Weeks' 90 ms hold at each authored seam.
inline float MaxPhase(const Plan& plan,const Catalogue& assets,const Sample& sample,
                      unsigned role,float hold,float ceiling){
    if(sample.stage==Finish)return 1.f;
    const float duration=plan.duration[sample.stage];
    const float position=sample.stage==Enter?hold:std::fmod((std::max)(0.f,hold-plan.duration[Enter]),duration);
    const float allowed=(std::min)((std::max)(0.f,duration-.09f),position+(std::max)(0.f,ceiling-hold));
    return std::clamp(allowed/Seconds(assets.clips[sample.id[role]]),sample.phase[role],1.f);
}
inline float Subframe(float phase,float limit,float seconds,std::uint64_t at,std::uint64_t now){
    if(!(limit>phase&&limit<=1.f&&seconds>0.f)||now<=at)return phase;
    return (std::min)(limit,phase+.001f*static_cast<float>(now-at)/seconds);
}
}
