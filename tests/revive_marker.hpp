#pragma once
#include "../src/coop_revive_marker.hpp"
#include "revive_transport.hpp"
#include <cmath>
#include <cstdio>

namespace r251_revive_marker_tests {
namespace rv=standalone::coop_revive;
using standalone::coop_revive_play::MarkerFor;
using standalone::coop_revive_play::RingMode;
using r249_revive_transport_tests::Check;

inline bool Shows(const rv::View& view,unsigned seat,unsigned seconds){
    const auto marker=MarkerFor(view,true);
    return marker.mode==RingMode::Bleeding&&marker.seat==seat&&view.markerRemainingMs&&
        (view.markerRemainingMs+999)/1000==seconds&&
        std::abs(marker.fraction-float(view.markerRemainingMs)/rv::EpisodeWindow(marker.episode))<.00001f;
}
template<class Sign> void Run(const Sign& sign){
    using r249_revive_transport_tests::Pair;
    for(const bool hostDown:{true,false}){
        Pair<Sign> pair(sign);
        pair.host.metres=pair.guest.metres=18.f;pair.Ready();
        auto& patient=hostDown?pair.host:pair.guest;
        auto& helper=hostDown?pair.guest:pair.host;
        const auto own=[&]{return patient.See(pair.at);};
        const auto peer=[&]{return helper.See(pair.at);};
        Check(!MarkerFor(own(),true),"no countdown for a healthy pair");
        pair.Knock(patient);
        auto full=own();
        Check(Shows(full,0,30)&&MarkerFor(full,true).fraction==1.f,"full first marker");
        full.markerRemainingMs=30001;
        Check(!MarkerFor(full,true),"oversize marker accepted");
        pair.Step(25);
        Check(Shows(own(),0,30)&&Shows(peer(),1,30),"both actors show the first second out of rescue range");
        Check(!MarkerFor(peer(),false),"an unbound partner cannot receive the ring");
        const auto first=MarkerFor(peer(),true);const auto early=patient.last;
        pair.Run(1100);
        Check(Shows(own(),0,29)&&Shows(peer(),1,29),"both display the next second at 18m");
        Check(pair.Read(helper,early)&&Shows(peer(),1,29)&&MarkerFor(peer(),true).fraction<first.fraction,"old signed data cannot rewind the ring");
        auto broken=patient.last;broken.back()^=1;
        Check(!pair.Read(helper,broken),"an altered countdown packet cannot update the partner");
        patient.metres=helper.metres=1.5f;pair.Step(25);
        Check(Shows(peer(),1,29),"approaching alone retains the red countdown");
        helper.held=true;pair.Run(450);
        const auto held=own().markerRemainingMs;
        Check(held&&own().beingHelped,"accepted rescue pauses the bleed time");
        for(unsigned i=0;i<40;++i){
            pair.Step(25);
            Check(own().markerRemainingMs==held&&peer().markerRemainingMs==held,"both clocks pause at the same point");
            Check(MarkerFor(own(),true).mode==RingMode::Helping&&MarkerFor(peer(),true).mode==RingMode::Helping,"both roles display the rescue phase");
        }
        Check(MarkerFor(peer(),true).fraction>.14f&&MarkerFor(own(),true).fraction>.14f,"both give rescue progress while the countdown is paused");
        helper.held=false;pair.Run(1300);
        Check(own().markerRemainingMs+1000<held&&peer().markerRemainingMs+1000<held&&!peer().helping,"cancelling resumes the patient timer");
        const auto beforeOutage=patient.last;
        if(hostDown)pair.hg=false;else pair.gh=false;
        pair.Run(1250);
        Check(!MarkerFor(peer(),true)&&MarkerFor(own(),false),"stale remote state clears while the physical patient keeps its clock");
        Check(pair.Read(helper,beforeOutage)&&!MarkerFor(peer(),true),"a duplicate stale packet cannot redisplay a ring");
        pair.hg=pair.gh=true;pair.Run(550);
        Check(peer().markerRemainingMs&&peer().markerRemainingMs<=held-2000,"a fresh owner sample restores the true clock");
        for(unsigned nextWindow:{20000u,10000u}){
            helper.held=true;pair.Run(5750);const auto ready=own();
            Check(ready.restorePending&&!ready.markerRemainingMs&&MarkerFor(ready,true).fraction==1.f,"the completed hold fills the ring through native restoration");
            Check(patient.channel.ConfirmRestore(patient.Time(pair.at),ready.localEpisode,ready.binding),"the physical patient restores");
            helper.held=false;pair.Run(250);
            Check(!MarkerFor(own(),true)&&!MarkerFor(peer(),true),"both rings disappear after a rescue");
            pair.Read(helper,early);Check(!MarkerFor(peer(),true),"the earlier episode stays retired");
            pair.Knock(patient);Check(own().markerRemainingMs==nextWindow,"new down uses its own window");
            pair.Step(25);const auto second=(nextWindow+999u)/1000u;
            Check(Shows(own(),0,second)&&Shows(peer(),1,second)&&MarkerFor(peer(),true).fraction>.99f,"shorter episodes begin full on both views");
        }
        pair.Run(rv::BleedWindow(2)-26);
        Check(own().markerRemainingMs==1&&Shows(own(),0,1),"the last millisecond remains visible");
        pair.Run(325);
        Check(!MarkerFor(own(),true)&&!MarkerFor(peer(),true),"exhaustion hides both rings");
        pair.host.channel.CloseEncounter(7,3);pair.guest.channel.CloseEncounter(7,3);
        Check(!MarkerFor(own(),true)&&!MarkerFor(peer(),true),"closing the encounter removes both rings");
        std::printf("R251_REVIVE_MARKER patient=%s outside=30,29 next=20,10 final=1 heldMs=%u samples=40 restored=2\n",hostDown?"host":"guest",held);
    }
    std::puts("PASS r251 both downed player countdowns follow the patient through distance, rescue, packet loss and expiry");
}
}
