#pragma once
#include "../src/coop_revive_marker.hpp"
#include "revive_transport.hpp"
#include <cstdio>

namespace r255_revive_ring_tests {
namespace rv=standalone::coop_revive;
using standalone::coop_revive_play::RingMode;
using standalone::coop_revive_play::MarkerFor;
using r249_revive_transport_tests::Check;
template<class Sign> void Run(const Sign& sign){
    for(const bool hostDown:{true,false}){
        r249_revive_transport_tests::Pair<Sign> pair(sign);pair.Ready();
        auto& patient=hostDown?pair.host:pair.guest;
        auto& helper=hostDown?pair.guest:pair.host;
        const auto own=[&]{return MarkerFor(patient.See(pair.at),true);};
        const auto peer=[&]{return MarkerFor(helper.See(pair.at),true);};
        pair.Knock(patient);
        // First sight of an injury can be delayed without changing the patient's denominator.
        if(hostDown)pair.hg=false;else pair.gh=false;
        pair.Run(500);pair.hg=pair.gh=true;pair.Run(225);
        Check(own().mode==RingMode::Bleeding&&peer().mode==RingMode::Bleeding&&own().episode==peer().episode&&
            own().seat==0&&peer().seat==1&&peer().fraction>.94f&&peer().fraction<.97f,"one delayed injury maps to each physical patient");
        helper.held=true;pair.Run(2500);
        Check(own().mode==RingMode::Helping&&peer().mode==RingMode::Helping&&own().fraction>.46f&&own().fraction<.51f&&
            peer().fraction>.45f&&peer().fraction<.51f,"patient-confirmed white half ring on both independent clocks");
        helper.held=false;pair.Run(250);
        Check(own().mode==RingMode::Bleeding&&peer().mode==RingMode::Bleeding&&own().fraction>.90f&&own().fraction<.96f,"cancel returns to previously paused red time");
        helper.held=true;pair.Run(800);
        Check(own().mode==RingMode::Helping&&peer().mode==RingMode::Helping&&own().fraction<.17f&&peer().fraction<.17f,"a new hold restarts from zero");
        pair.Run(4700);
        Check(own().fraction==1.f&&peer().fraction==1.f&&own().mode==RingMode::Helping&&peer().mode==RingMode::Helping,"full white ring remains on both through native restore");
        const auto view=patient.See(pair.at);
        Check(patient.channel.ConfirmRestore(patient.Time(pair.at),view.localEpisode,view.binding),"stock restoration succeeded");
        helper.held=false;pair.Run(150);Check(!own()&&!peer(),"standing returns both HUDs to normal");
        std::printf("R255_REVIVE_RING patient=%s bleedMs=%u holdMs=%u cancelled=1 resumed=1 restored=1\n",hostDown?"host":"guest",rv::InitialBleedMs,rv::HoldMs);
    }
    Check(rv::EpisodeWindow(42)==rv::InitialBleedMs,"older NDR1 injury IDs remain readable");
    static_assert(rv::TimedEpisode(rv::LastTimedSequence,2)<(rv::Id{1}<<53));
    std::puts("PASS r255 one patient ring drains in red and fills in white through rescue and cancellation on both views");
}
}
