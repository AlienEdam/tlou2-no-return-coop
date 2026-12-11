#pragma once
#include "../src/partner_layer_packages.hpp"

namespace partner_layer_tests {
inline void Run(){
    namespace p=standalone::partner_packages;
    using F=standalone::player_draw::Fact;
    struct Backend {
        bool loaded{};unsigned wants{},queries{};
        int LoadedNamed(const char*){++queries;return loaded;}
        int WantNamed(const char*){++wants;return 1;}
    } backend;
    constexpr p::Id braid=0x1520e229e6fefa31ull;
    constexpr unsigned source=0x4f0cc758,rig=0xc2770ea0;
    auto exact=p::ExactPackage(braid,source);
    Check(exact.name&&std::string_view(exact.name)=="anim-abby-player-braid-collider"&&
        !p::ExactPackage(braid,source+1).name,"package source must match the clip");
    for(auto name:{"anim-abby-player-gestures","anim-abby-player-hands","anim-ellie-player-throw","anim-shared-player-rope"})
        Check(p::Allowed(name),"catalogued player family");
    for(auto name:{"anim-melee-abby-t2","anim-ellie-player-facial","hacked-player","level-player-room"})
        Check(!p::Allowed(name),"unrelated package refused");
    p::Monitor tracker;
    tracker.Bind(1,100,7);
    auto token=tracker.Token(100,7);
    tracker.LookupResult(token,braid,source,rig,false,10,p::ExactPackage);
    tracker.Held(token,11);tracker.Render(token,1,11,0,true);
    tracker.Poll(token,12,backend,false);
    Check(!backend.queries&&!backend.wants,"off leaves the stock backend alone");
    tracker.Poll(token,120,backend,true);
    tracker.Poll(token,240,backend,true);
    Check(backend.wants==1,"one stock want while pending");
    backend.loaded=true;tracker.Poll(token,340,backend,true);
    tracker.LookupResult(token,braid,source,rig,true,350,p::ExactPackage);
    p::Monitor::Targets target;
    Check(tracker.TargetsFor(token,target)&&target.Match(braid,source,rig)==1&&!target.Match(braid,source,rig+1),"resolved target matches both rigs");
    tracker.Held(token,360);tracker.Render(token,2,360,0,true);tracker.Render(token,3,361,1,false);tracker.Render(token,3,361,1,false);
    tracker.Detach();tracker.Render(token,4,370,1,false);
    auto state=tracker.Snapshot();auto bank=state.banks[0];
    Check(!tracker.Token(100,7)&&bank.requested==120&&bank.resident==340&&bank.held[0]==1&&bank.held[1]==1&&
        bank.empty[0]==1&&bank.empty[1]==1&&state.clips[0].firstResolved==350&&state.clips[0].draws==1,"teardown, distinct render and phase counts");
    tracker.Bind(2,200,8);auto next=tracker.Token(200,8);
    tracker.LookupResult(token,braid,source,rig,false,380,p::ExactPackage);
    Check(!tracker.Watching(next),"stale job cannot arm new run");
    tracker.LookupResult(next,braid,source,rig,false,390,p::ExactPackage);
    backend.loaded=false;tracker.Poll(next,400,backend,true);
    Check(backend.wants==1&&tracker.Snapshot().banks[0].retained,"bounded process retain survives partner teardown");
    Check(p::Blend(8,1,0.5f,false,{F::Yes,1},{F::Yes,2}).clips==3&&
        p::Blend(9,1,1.f,false,{F::Yes,1},{F::Yes,2}).clips==0&&
        p::Blend(8,1,0.f,false,{F::Yes,1},{F::Yes,2}).clips==1,"only proven output contributions");
    std::cout<<"PASS r399 partner body packages use exact bounded stock wants and trace completed draws\n";
}
}
