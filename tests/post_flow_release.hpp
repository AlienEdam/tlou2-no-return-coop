#pragma once
#include "glides.hpp"
#include "../src/run_end_hud.hpp"

namespace won_return_tests {
namespace re=standalone::failed_board::retirement::run_end;
namespace eo=standalone::encounter_outcome;
using native_join::Flow;
using native_join::Scene;
using Id=std::uint64_t;
struct Timeline {
    Id score,hub,gone;
    unsigned oldLocal,local,partner;
    Id failed{},statistics{},done{};
};
// Local times and generations from the guest win, earlier host win and
// failed Theater control. The two winning destructor calls were not recorded.
inline constexpr Timeline cases[]{
    {262744734,262751625,262751687,938088,1033243,944763},
    {238621906,238628812,238628859,1288913,1547970,1295080},
    {595976390,595989593,596003281,964817,1308495,969501,595980031,595990625,596007203}
};
inline Flow Joined(bool guest,bool setup){
    Flow f;
    if(guest){
        Check(f.EnterAddress(true).promptAddress,"return guest address");
        const auto t=f.Attempt();
        Check(setup?f.JoinMenu(t):f.AddressConfirmed(t,1).probe,"return guest entry");
        Check(f.Available(t,true,true).select,"return guest selection");
        if(setup)Check(f.WaitForHost()&&f.StartTogether(2),"return joint guest start");
        else {Check(f.CharacterConfirmed(2).connect,"return legacy guest start");f.Connected(t,3);}
        Check(f.Rules(t,true,true,4).continueRun&&f.StartRun(),"return guest load");
    }else if(setup)Check(f.HostMenu()&&f.OpenSetup()&&f.StartTogether(1),"return joint host start");
    else Check(f.AcceptHost(true,true,1),"return legacy host start");
    f.Observe(Scene::Hub,true,true);
    Check(f.ActorAllowed()&&f.Client()==guest&&re::ResultsTicket(f)==f.Attempt(),"return not joined");
    f.Observe(Scene::Encounter,true,true);
    return f;
}
inline void Replay(){
    using E=eo::Event;
    for(const auto& t:cases)for(bool guest:{false,true})for(bool setup:{false,true})
    for(bool rules:{false,true})for(unsigned loss=0;loss<4;++loss){
        auto f=Joined(guest,setup);
        const auto ticket=f.Attempt();
        auto j=std::make_unique<eo::Journal>();
        eo::Sample s{t.score-1000,6};
        s.player.handle=8;s.player.generation=t.oldLocal;
        s.partner.handle=16;s.partner.generation=t.partner;
        j->Begin(ticket,6,1200772721907508516ULL,s,guest);
        const auto token=j->Active();
        eo::ReturnKey key{token,ticket,6};
        const re::ReturnKey none{};
        const native_join::native::Handle copy{16,t.partner},local{24,t.local};
        auto query=[&](bool first,bool retiring,Id start){
            return re::FirstRelease(first,retiring,re::ResultsTicket(f),start,key,copy,local,*j);
        };
        s.tick=t.score;j->Note(token,E::Score,s);
        Check(query(true,false,6)==none,"score alone armed partner removal");
        standalone::failed_board::Lifetime failed;
        if(t.failed){s.tick=t.failed;j->Note(token,E::RunFailed,s);failed.Fail(token);}
        f.Observe(Scene::Hub,loss==0,loss==0);
        if(loss==2)f.Tick(t.hub,true);
        if(loss==3)f.RemoteLeave(false,true);
        s.tick=t.hub;s.player.handle=local.slot;s.player.generation=local.generation;
        j->Note(token,E::Hideout,s);
        if(!f.Paired())j->Suspend();
        const auto carried=standalone::CarriedIntoHub(true,true,6);
        const bool release=!failed.Active()&&standalone::PlanPartner(true,f.ActorAllowed(),ticket==f.Attempt(),
            carried,false,rules&&!loss,true)==standalone::PartnerAction::Release;
        Check(release==!t.failed&&query(true,false,6)==(t.failed?none:key),"first-frame return or failure hold changed");
        Check(query(false,false,6)==none&&query(true,true,6)==none&&query(true,false,7)==none,
            "late, duplicate or other start armed removal");
        Check(!re::FirstRelease(true,false,ticket+1,6,key,copy,local,*j).token&&
              !re::FirstRelease(true,false,ticket,6,key,{copy.slot,t.partner+1},local,*j).token&&
              !re::FirstRelease(true,false,ticket,6,key,copy,{8,t.oldLocal},*j).token,
              "wrong attempt, partner or old local armed removal");
        if(t.failed){
            Check(t.hub<t.statistics&&t.statistics<t.gone&&t.gone<t.done&&failed.Active()==token,"failed Theater hold");
            s.tick=t.statistics;j->Note(token,E::Statistics,s);
            s.tick=t.done;j->Note(token,E::PostFlow,s);failed.Finish(token);
            Check(!failed.Active()&&query(true,false,6)==none,"completed failure rearmed");
        }else{
            Check(t.gone-t.hub==47||t.gone-t.hub==62,"winning partner lifetime changed");
            if(f.Paired()){f.Tick(t.gone,true);j->Suspend();}
            Check(query(true,false,0)==key,"quiet peer lost the same local attempt");
        }
        f.NewRun();
        Check(query(true,false,6)==none,"new run kept old results");
    }
    std::puts("PASS r775 96 Theater returns preserve first-frame removal and failed hold across seats, rules, peer loss and both join modes");
}
}

// r221 (GOAL 66): the partner is released after retail post-flow, never during the score
// screen, with the first hideout frame as a fallback for a carried encounter partner.
namespace r221_tests {
inline constexpr char Marker[]="PASS r221 the encounter partner is released after post-flow or on the first hideout frame, never during the scores";
inline void Run(){
    won_return_tests::Replay();
    using standalone::PartnerAction;
    constexpr std::uint32_t start=57;
    Check(standalone::CarriedIntoHub(true,true,start),"r221 an encounter partner that reached the hideout is carried");
    Check(!standalone::CarriedIntoHub(true,true,0),"r221 a partner spawned in the hideout stays");
    Check(!standalone::CarriedIntoHub(false,true,start)&&!standalone::CarriedIntoHub(true,false,start),
          "r221 in the encounter, or without a partner, nothing is carried");
    const bool carried=standalone::CarriedIntoHub(true,true,start);
    Check(standalone::PlanPartner(true,true,true,carried,false,true,true)==PartnerAction::Release,
          "r221 the carried partner is released before it can be rebound");
    Check(standalone::PlanPartner(true,true,true,false,false,true,true)==PartnerAction::Present,
          "r221 during the score screen the partner is kept");
    std::cout<<Marker<<'\n';
}
}
