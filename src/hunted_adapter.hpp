#pragma once
#include "hunted_preparation.hpp"
#include <bit>

namespace standalone::hunted_prep {
// Only the game thread drives the VM. Publish integers to its self fields and
// fractional seconds to the HUD from the same accepted snapshot.
struct ScriptClock {
    double last{};
    bool started{},guest{},sampled{};
    std::array<Id,5> fields{};
    unsigned Frame(Channel& ch,bool begin,unsigned seconds,unsigned budget,float game,int inventory,Id now){
        if(begin)*this={};
        const double clock=double(game)*1000.;
        const bool valid=std::isfinite(clock)&&clock>=0&&clock>=last;
        if((!begin&&!started)||(begin&&(seconds>Limit/1000||budget>Limit/1000)))return 0;
        // A guest never needs a local time sample. A bad host sample cannot
        // hand an active shared action back to the stock debit loop.
        const unsigned delta=!sampled||guest||!valid?0u:
            unsigned((std::min)(double(Limit),std::floor(clock)-std::floor(last)));
        if(valid){last=clock;sampled=true;}
        auto view=ch.Frame(begin,begin?seconds*1000:0,begin?budget*1000:0,delta,inventory,now);
        if(!view.controlled)return guest?3:0;
        guest=view.guest;
        const auto& t=view.times;
        started=!t.done;
        if(!view.publish)return 3;
        // Retail decrements before waiting, then exits at -1 after one final wait.
        fields={t.done?Id(UINT32_MAX):Id(Seconds(t.hunt)-1),Seconds(t.allowance),Id(t.held),
            std::bit_cast<std::uint32_t>(float(t.hunt)/1000.f),
            std::bit_cast<std::uint32_t>(float(t.allowance)/1000.f)};
        return t.done?2:1;
    }
};
} // namespace standalone::hunted_prep
