#pragma once
#include "hunted_preparation.hpp"
#include <bit>

namespace standalone::hunted_prep {
// Only the game thread drives the VM. Publish integers to its self fields and
// fractional seconds to the HUD from the same accepted snapshot.
struct ScriptClock {
    Times previous{};
    double last{};
    bool started{};
    unsigned hunt{},allowance{};
    std::array<Id,7> fields{};
    unsigned Frame(Channel& ch,bool begin,unsigned seconds,unsigned budget,float game,int inventory,Id now){
        if(begin)*this={};
        const double clock=double(game)*1000.;
        if(!std::isfinite(clock)||clock<0||(!begin&&(!started||clock<last))||
           (begin&&(seconds>Limit/1000||budget>Limit/1000))){ch.End();return 0;}
        const unsigned delta=begin?0u:unsigned((std::min)(double(Limit),std::floor(clock)-std::floor(last)));
        last=clock;
        auto view=ch.Frame(begin,begin?seconds*1000:0,begin?budget*1000:0,delta,inventory,now);
        if(!view.controlled){started=false;return 0;}
        const auto& t=view.times;
        const auto whole=[](unsigned ms){return (ms+999)/1000;};
        const unsigned remaining=whole(t.hunt),extra=whole(t.allowance);
        const bool hud=view.sync||previous.held!=t.held||(begin&&t.held);
        const bool changed=begin||hud||t.done||hunt!=remaining||allowance!=extra;
        started=!t.done;previous=t;hunt=remaining;allowance=extra;
        if(!changed)return 3;
        // Retail decrements before waiting, then exits at -1 after one final wait.
        fields={t.done?Id(UINT32_MAX):Id(remaining-1),extra,Id(t.held),1,Id(hud),
            view.sync&&!t.done?std::bit_cast<std::uint32_t>(float(t.hunt)/1000.f):0,
            std::bit_cast<std::uint32_t>(float(t.allowance)/1000.f)};
        return t.done?2:1;
    }
};
} // namespace standalone::hunted_prep
