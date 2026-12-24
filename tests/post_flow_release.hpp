#pragma once
#include "glides.hpp"
#include "../src/run_end_hud.hpp"

#include <future>
#include <thread>
namespace standalone::encounter_outcome {
struct ScoreFixture {
    static void Pause(Journal& j,std::promise<void>& copied,std::future<void>& resume,std::atomic<bool>& timedOut){
        std::lock_guard guard(j.mutex_);
        j.DrainScores();
        const auto copy=j.records_;
        Check(copy[(j.count_-1)%copy.size()].ticket!=0,"missing paused status attempt");
        copied.set_value();
        timedOut=resume.wait_for(std::chrono::seconds(5))!=std::future_status::ready;
    }
};
}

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
// Observed score, first local cleanup, hub, removal and close. The raw
// inter-level scene and second destructor are varied, not archive facts.
struct SavedReturn {Timeline timeline;Id ticket,entered,cleanup,close,points;};
inline constexpr SavedReturn play[]{
    {{351249937,351258937,351259000,1332834,1440475,1337758},1,351159078,351252000,351281937,1515},
    {{88408859,88418296,88418343,936434,1038068,941017},3,88317203,88410921,88430343,1560}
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
inline void SavedReturns(){
    using E=eo::Event;
    using H=native_join::native::Handle;
    enum Path : unsigned { Carried, Lost, ChangedTicket, ChangedSequence, WrongCopy, WrongLocal, SameLocal, LostRead, Failed,
        Banner, Abandoned, Finished, Complete, Replaced, RealMenu, OtherMarker, MissingFirst, Retiring, NoScore,
        WrongStart, ChangedBack, DuplicateScore, Objective, LostSequence, MissingActive, Count };
    const auto oldClosed=re::closedThrough.load();
    const auto oldStatistics=re::firstStatistics.load();
    for(const auto& row:play)for(unsigned mode=0;mode<Count;++mode){
        const auto& t=row.timeline;
        const auto ticket=row.ticket;
        auto j=std::make_unique<eo::Journal>();
        eo::Sample s{row.entered,6};
        s.player.handle=8;s.player.generation=t.oldLocal;
        s.partner.handle=16;s.partner.generation=t.partner;
        for(Id n=1;n<=6;++n)j->Begin(ticket,n,1200772721907508516ULL,s,ticket==1);
        const auto token=j->Active();
        Check(token==6&&t.score<row.cleanup&&row.cleanup<t.hub&&t.hub<t.gone&&t.gone<row.close,"play6 chronology");
        re::closedThrough=0;
        s.tick=t.score;s.argument=row.points;
        if(mode!=NoScore)re::Score(*j,j->ActiveKey(),s);
        else re::Event(E::Score,token,ticket,6);
        re::SceneChanged(Scene::Menu,ticket,6,token,Scene::Encounter,false);
        Check(re::scored==token,"unconfirmed script sample ended score");
        re::SceneChanged(Scene::Menu,ticket,6,token,mode==RealMenu?Scene::Menu:Scene::Loading);
        if(mode==ChangedBack)re::SceneChanged(Scene::Loading,ticket+1,6,token);
        if(mode==DuplicateScore){
            re::Event(E::Abandoned,token);
            re::Event(E::Score,token,ticket,6);
        }
        if(mode!=Carried)re::scored=mode==OtherMarker?token+1:0;
        const H copy{16,t.partner},local{24,t.local};
        if(mode!=SameLocal){s.player.handle=local.slot;s.player.generation=local.generation;}
        if(mode==LostRead)s.player.generation=0;
        s.tick=t.hub;j->Note(token,E::Hideout,s);
        if(mode==Replaced)j->Begin(ticket,7,123,s);
        for(auto [path,event]:{std::pair{Failed,E::RunFailed},{Banner,E::FailedBanner},{Abandoned,E::Abandoned},
                               {Finished,E::PostFlow},{Complete,E::Complete},{Objective,E::ObjectiveFailed}})
            if(mode==path)j->Note(token,event,s);
        if(mode==MissingActive)j->Suspend();
        re::FirstHub(t.hub,ticket,6,token,copy,local);
        re::SceneChanged(Scene::Hub,ticket,6,token);
        const auto key=re::Release(mode!=MissingFirst,mode==Retiring,ticket+(mode==ChangedTicket),
            mode==LostSequence?0:6+(mode==ChangedSequence),{mode==MissingActive?0:token,ticket,6u+(mode==WrongStart)},
            mode==WrongCopy?H{16,t.partner+1}:copy,mode==WrongLocal?H{24,t.local+1}:mode==SameLocal?H{8,t.oldLocal}:local,*j);
        const bool accepted=mode==Carried||mode==Lost||mode==MissingActive;
        Check((key.token==token)==accepted,"play6 release identity or refusal");
        if(!accepted&&re::tracked){
            const auto first=re::firstRefusal.load();
            re::Refuse(token,"later refusal");
            Check(first&&*first&&re::firstRefusal==first&&re::observing==token,"missing independent refusal or page watch");
            re::Post(t.hub,{token,18,19,20,1,1,1});
            re::Event(E::Statistics,token);
            Check(re::firstStatistics==token,"unarmed Statistics missing");
        }
        re::End();
    }
    re::closedThrough=oldClosed;re::firstStatistics=oldStatistics;
    std::puts("PASS r810 play6 PC1 and PC3 scored returns, 50 release cases including replacement, confirmed menu, failure and post completion");
}
inline void PausedScore(){
    const auto oldClosed=re::closedThrough.load();
    for(const auto& row:play)for(bool replace:{false,true}){
        auto j=std::make_unique<eo::Journal>();
        const auto& t=row.timeline;
        eo::Sample sample{row.entered,6};
        sample.player.handle=8;sample.player.generation=t.oldLocal;
        sample.partner.handle=16;sample.partner.generation=t.partner;
        for(Id seq=1;seq<=6;++seq)j->Begin(row.ticket,seq,123,sample,row.ticket==1);
        re::closedThrough=0;
        std::promise<void> copied,resume;
        auto wait=resume.get_future();
        std::atomic<bool> timedOut{};
        std::jthread worker([&]{eo::ScoreFixture::Pause(*j,copied,wait,timedOut);});
        copied.get_future().wait();
        const auto key=j->ActiveKey();
        sample.tick=t.score;sample.argument=row.points;
        re::Score(*j,key,sample);
        const bool returned=re::tracked==6&&re::attempt==row.ticket&&re::start==6&&re::scoreAt==t.score;
        sample.tick=t.hub;sample.player.handle=24;sample.player.generation=t.local;
        resume.set_value();worker.join();
        Check(!timedOut&&returned&&key==eo::ReturnKey{6,row.ticket,6},"score waited on paused status copy");
        const auto wrong=eo::ReturnKey{6,row.ticket+1,6};
        Check(!j->SubmitScore(wrong,sample)&&!j->SubmitScore({6,row.ticket,7},sample),"borrowed ticket or sequence");
        if(replace){
            j->Begin(row.ticket+1,6,123,sample);
            Check(!j->SubmitScore(key,sample)&&!j->ScoredReturn(key,16,t.partner,24,t.local),"reused old score");
            Check(j->ActiveKey()==eo::ReturnKey{7,row.ticket+1,6}&&j->OpenForBirths(6,123,row.ticket+1),
                "replacement inherited pending score");
        }else{
            j->Note(key.token,eo::Event::Hideout,sample);
            j->Suspend();
            Check(j->ScoredReturn(key,16,t.partner,24,t.local)&&!j->ScoredReturn(wrong,16,t.partner,24,t.local),
                "deferred score lost original seat sample or ticket");
        }
        const auto status=j->Json();
        Check(status.find("\"encounter score\":{\"count\":1,\"first\":{\"tick\":"+std::to_string(t.score))!=std::string::npos&&
            status.find("\"argument\":"+std::to_string(row.points))!=std::string::npos&&status==j->Json(),
            "deferred score changed on status retry");
        re::End();
    }
    re::closedThrough=oldClosed;
    std::puts("PASS r810 paused status copy, both play6 scores and seats captured before resume, no stale ticket on replacement");
}
inline void Replay(){
    PausedScore();
    SavedReturns();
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
