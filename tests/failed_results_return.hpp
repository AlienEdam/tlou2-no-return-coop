#pragma once
#include "../src/failed_results_return.hpp"
#include "../src/failed_board_diagnostics.hpp"
#include "../src/encounter_outcome.hpp"
#include <stdexcept>
#include <memory>
#include <cstdio>

namespace failed_results_tests {
namespace fb=standalone::failed_board;
namespace eo=standalone::encounter_outcome;
using native_join::Flow;
using native_join::Scene;
using native_join::Stage;
using fb::Foreground;
using fb::ReturnAction;
using fb::Id;
using encounter_start::Sid;
inline void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
inline void Join(Flow& flow,Id now){
    Check(flow.EnterAddress(true).promptAddress,"JOIN RUN unavailable after return");
    const auto t=flow.Attempt();
    Check(flow.AddressConfirmed(t,now).probe&&flow.Available(t,true,true).select,"new address/selection refused");
    Check(flow.CharacterConfirmed(now+1).connect,"new connection refused");
    flow.Connected(t,now+2);
    Check(flow.Rules(t,true,true,now+3).continueRun&&flow.StartRun(),"new run failed to start");
    flow.Observe(Scene::Hub,true,true);
    Check(flow.State()==Stage::Joined,"guest did not enter new hideout");
}
struct MenuFixture {
    Id registered{},top{},focus{},destination{};
    unsigned pauseState{};  // Stock can keep this set on an empty post board.
    bool stackShown{true},visible{true},eligible{true},children{},readable{true};
    bool StackShown(Id,bool& out){out=stackShown;return readable;}
    Id Top(Id){return top;}
    bool Visible(Id,bool& out){out=visible;return readable;}
    bool Within(Id widget,Id page){return widget&&page&&(widget==page||widget==page+1);}
    bool Eligible(Id){return eligible;}
    bool Destination(Id,Id& out){out=destination;return readable;}
    bool HasVisibleChild(Id,bool&){return children;}
    void Open(Id page){registered=top=page;destination=page+1;}
    void Close(){top=0;}
    void Sample(fb::ResultInputs& state){
        Id page{};
        if(!fb::ShownPage(*this,1,page))state.readable=false;
        else if(fb::MenuInput(*this,page,focus,state.readable))state.menu=true;
    }
};
struct Run {
    Flow flow;
    std::unique_ptr<eo::Journal> journal=std::make_unique<eo::Journal>();
    fb::Lifetime failure;
    fb::GuestMenuReturn service;
    fb::PostFlowWatch postWatch;
    fb::ResultInputs ui{};
    MenuFixture menu;
    Id postState{Sid("show-score")},menuRace{};
    bool inFlow{true},postReadable{true},finishRace{};
    unsigned unknownSamples{},unknownTimeouts{};
    Scene scene{Scene::Encounter};
    bool present{true},fresh{true},modal{},back{},taskReady{true},quitOk{true},atMenu{},race{};
    unsigned calls{},reads{};
    Id now{10000},episode{};
    explicit Run(bool client=true){
        if(client)Join(flow,1);
        else {flow.AcceptHost(true,true,1);flow.Observe(Scene::Hub,true,true);}
        Begin();
    }
    void Begin(){
        eo::Sample event{};event.liveSequence=++episode;
        journal->Begin(flow.Attempt(),episode,31,event,flow.Client()&&flow.State()==Stage::Joined);
    }
    void Fail(){
        eo::Sample event{};event.liveSequence=episode;
        journal->Note(journal->Active(),eo::Event::RunFailed,event);
        failure.Fail(journal->GuestResult(eo::Event::RunFailed,journal->Active(),episode,failure.Active()));
    }
    void PostDone(){
        const auto owner=journal->GuestResult(eo::Event::PostFlow,journal->Active(),episode,failure.Active());
        failure.Finish(owner);
    }
    void Leave(bool lost=false){
        if(lost)flow.Tick(now,true);else flow.RemoteLeave();
        present=fresh=false;journal->Suspend();
    }
    void Healthy(){
        ui={};ui.scoreVisible=true;ui.post=Sid("show-score");ui.page=Sid("default");
        ui.allowContinue=true;ui.hasRunTab=true;
    }
    fb::ReturnSession Session(Id token){
        const auto t=journal->TicketOf(token,true);
        if(failure.Active()!=token)return {t,scene};
        return fb::SessionOf(flow,t,scene,present,fresh,modal);
    }
    bool TakeBack(Id){const bool pressed=back;back=false;return pressed;}
    bool MenuActive(){return atMenu;}
    bool TaskReady(){return taskReady;}
    fb::PostProgress Post(Id token){
        return postReadable?postWatch.Observe(token,postState,inFlow):fb::PostProgress::Unreadable;
    }
    Foreground Surface(Id,Id){
        ++reads;
        if(race&&reads%2==0)ui.dialog=true;
        if(menuRace&&reads%2==0)menu.Open(menuRace);
        if(finishRace&&reads%2==0)PostDone();
        auto sampled=ui;
        menu.Sample(sampled);
        return fb::ResultForeground(sampled);
    }
    void Count(Foreground f){if(f==Foreground::Unreadable)++unknownSamples;}
    bool Quit(){++calls;return quitOk;}
    ReturnAction Step(){
        const auto token=failure.Active();
        const auto a=service.Frame(token,now,*this);
        if(a==ReturnAction::UnreadableTimeout)++unknownTimeouts;
        if(a==ReturnAction::Retire||a==ReturnAction::MenuReached)failure.Finish(token);
        return a;
    }
    void Through(Id end){
        for(;now<=end;now+=fb::ReturnDeadline::SampleMs)Step();
    }
    void Wait(Id ms){Through(now+ms);}
    void ExpectReturn(){
        const auto start=now;
        Through(start+3999);Check(!calls,"quit before four seconds");
        Step();Check(calls==1,"missed stranded-board deadline");
        Wait(8000);Check(calls==1,"duplicate quit request");
    }
};
inline void RunCases(){
    // PID 51948: these four clocks come from the two independent receipt streams.
    Run pc;pc.now=658355000;pc.Fail();pc.Step();pc.now=658362250;pc.scene=Scene::Hub;pc.Step();
    pc.now=658363250;pc.Healthy();pc.Step();pc.now=658375562;pc.Leave();
    Check(pc.flow.Attempt()==2&&pc.journal->TicketOf(1)==1,"recorded disconnect lost attempt 1");
    // Both foregrounds fit the archived counts. Test both without assigning one to the capture.
    pc.Wait(12000);Check(pc.calls==0,"host departure took a usable page");
    pc.ui={};pc.ExpectReturn();
    pc.scene=Scene::Menu;pc.Step();Check(pc.failure.Active()!=0,"transitional Menu cleared the local failure");
    pc.atMenu=true;pc.now+=200;Check(pc.Step()==ReturnAction::MenuReached&&!pc.failure.Active(),"verified menu did not retire failure");
    Join(pc.flow,pc.now+1);pc.Begin();pc.present=pc.fresh=true;pc.scene=Scene::Hub;
    pc.Wait(8000);Check(pc.calls==1&&pc.journal->TicketOf(pc.episode)==pc.flow.Attempt(),"rejoin inherited the old quit");

    Run blank;blank.now=658355000;blank.Fail();blank.Step();blank.scene=Scene::Hub;
    blank.now=658362250;blank.Step();blank.now=658363250;blank.Healthy();blank.Step();
    blank.now=658375562;blank.Leave();blank.ui={};blank.ExpectReturn();

    Run early;early.Fail();early.Leave();early.Wait(8000);Check(!early.calls,"quit outside hideout");
    early.scene=Scene::Hub;early.ExpectReturn();
    Run late;late.Fail();late.scene=Scene::Hub;late.Healthy();late.Wait(6000);
    late.PostDone();late.ui={};late.Leave();late.Wait(60000);late.Fail();late.Wait(60000);
    Check(!late.calls&&!late.failure.Active(),"finished guest was ejected or rearmed by a duplicate failure");
    Run afterLoss;afterLoss.Leave(true);afterLoss.Fail();afterLoss.scene=Scene::Hub;afterLoss.ExpectReturn();

    for(bool info:{false,true}){
        Run overlay;overlay.Fail();overlay.scene=Scene::Hub;overlay.Leave();
        overlay.Wait(3000);overlay.ui.infoVisible=info;overlay.ui.tutorial=!info;
        overlay.Wait(12000);Check(!overlay.calls,"timed return interrupted Info or tutorial");
        overlay.Healthy();overlay.Wait(8000);Check(!overlay.calls,"usable scores lost after overlay dismissal");
        overlay.ui={};overlay.ExpectReturn();
    }
    Run dialog;dialog.Fail();dialog.scene=Scene::Hub;dialog.Leave();dialog.modal=true;
    dialog.Wait(8000);dialog.modal=false;dialog.ui.dialog=true;dialog.Wait(8000);
    Check(!dialog.calls,"open dialog lost input");dialog.ui={};dialog.ExpectReturn();

    Run host(false);host.Fail();host.scene=Scene::Hub;host.Leave();host.Wait(8000);
    Check(!host.calls,"guest leaving first dismissed host's board");
    Run voluntary;voluntary.Fail();voluntary.flow.Leave();voluntary.present=voluntary.fresh=false;voluntary.scene=Scene::Hub;
    voluntary.Wait(8000);Check(!voluntary.calls,"guest voluntary leave triggered a fallback");
    Run paired;paired.Fail();paired.scene=Scene::Hub;paired.Wait(9000);paired.PostDone();
    Check(!paired.calls,"normal paired finish requested a quit");
    Run success;success.scene=Scene::Hub;success.PostDone();success.Leave();success.Wait(8000);
    Check(!success.calls,"successful encounter requested a quit");
    Run reconnect;reconnect.Fail();reconnect.Leave();reconnect.scene=Scene::Hub;reconnect.Wait(3000);
    Join(reconnect.flow,reconnect.now);reconnect.Begin();reconnect.Wait(8000);
    Check(!reconnect.calls&&!reconnect.failure.Active(),"reconnect crossed a pending deadline");
    Run recovered;recovered.Fail();recovered.scene=Scene::Hub;recovered.Leave();recovered.Wait(3000);
    recovered.Healthy();recovered.Wait(12000);Check(!recovered.calls,"working page did not cancel the timer");
    Run retry;retry.Fail();retry.scene=Scene::Hub;retry.Leave();retry.taskReady=false;retry.Wait(8000);
    Check(!retry.calls,"unavailable stock task consumed the request");retry.taskReady=true;retry.quitOk=false;
    Check(retry.Step()==ReturnAction::CallRefused,"failed native call went unreported");retry.Wait(8000);
    Check(retry.calls==1,"ambiguous native call repeated");
    Run solo;solo.Fail();solo.Leave();solo.scene=Scene::Hub;solo.ExpectReturn();
    solo.scene=Scene::Menu;solo.atMenu=true;Check(solo.Step()==ReturnAction::MenuReached,"solo follow-up missed menu");
    solo.flow.NewRun();solo.scene=Scene::Hub;solo.atMenu=false;solo.Fail();solo.Wait(9000);
    Check(solo.calls==1&&!solo.failure.Active()&&!solo.flow.Client(),"new solo run reused a closed guest failure");
    Run handoff;handoff.Fail();handoff.scene=Scene::Hub;handoff.Leave();handoff.Wait(3800);
    handoff.reads=0;handoff.race=true;handoff.Step();Check(!handoff.calls,"dialog opening during dispatch was lost");
    Run manual;manual.Fail();manual.scene=Scene::Hub;manual.Leave();manual.back=true;manual.Step();manual.Wait(8000);
    Check(manual.calls==1,"mapped Back and timeout double-submitted");
    std::puts("PASS r360 failed guest board deadline, PC1 51948 order, overlays, disconnect, return and same-process rejoin");
}
inline void StockControls(){
    fb::ResultInputs r{};r.scoreVisible=true;r.post=Sid("show-score");r.page=Sid("default");
    Check(fb::ResultForeground(r)==Foreground::Scores,"stock Inspect handler lost without row focus");
    r.pageRun=true;r.allowContinue=true;r.postRun=true;
    Check(fb::ResultForeground(r)==Foreground::Scores,"stock result continuation lost");
    r.postRun=false;r.hasRunTab=true;Check(fb::ResultForeground(r)==Foreground::Scores,"Next lost run-tab handoff");
    r.hasRunTab=false;Check(fb::ResultForeground(r)==Foreground::Stranded,"no-op run tab counted as actionable");
    r.postRun=true;r.waitingInfo=true;Check(fb::ResultForeground(r)==Foreground::Stranded,"orphan Info flag protected empty board");
    r.tab=Sid("animating-post");r.tabAnimating=true;Check(fb::ResultForeground(r)==Foreground::Scores,"stock animation Skip lost");
    r.scoreVisible=false;Check(fb::ResultForeground(r)==Foreground::Stranded,"detached score counted as visible");
    r.otherResultVisible=true;Check(fb::ResultForeground(r)==Foreground::OtherResults,"post-score results interrupted");
    fb::ReaderDiagnostics log;fb::BoardObservation obs{};
    obs.encounter=4;obs.tick=2100;obs.post=91;obs.top=31;obs.pending=2;
    obs.readPost=obs.readTop=obs.readPending=true;log.Observe(obs);
    log.Reject("other focus owner");log.Reject("other focus owner");log.Reject("pages pending");
    std::ostringstream out;log.Write(out);const auto text=out.str();
    for(const auto field:{R"("other focus owner":2)",R"("lastRefusal":"pages pending")",R"("postState":91)",
                          R"("topPage":31)",R"("focusOwner":null)",R"("pendingPages":2)"})
        Check(text.find(field)!=std::string::npos,"reader lost a named refusal or last observed operand");
    // Reference digest from running the two original score scripts for every mask.
    std::uint64_t digest=0xcbf29ce484222325ULL;
    for(unsigned mask=0;mask<512;++mask){
        fb::ResultInputs actual{};actual.page=Sid("default");actual.post=Sid("show-score");
        auto bit=[mask](unsigned n){return (mask&(1u<<n))!=0;};
        actual.scoreVisible=bit(0);actual.allowContinue=bit(1);actual.waitingCard=bit(2);
        actual.waitingAnimation=bit(3);actual.waitingInfo=bit(4);actual.pageAnimating=bit(5);
        actual.pageRun=bit(6);actual.postRun=bit(7);actual.hasRunTab=bit(8);
        digest=(digest^static_cast<unsigned>(fb::ResultForeground(actual)==Foreground::Scores))*0x100000001b3ULL;
    }
    Check(digest==0xcee7a8cbfccfa2a2ULL,"results availability differs from the retail input handlers");
    std::puts("PASS r360 retail Next, Inspect, selected-row Skip, detached page and post-score foregrounds");
}
inline void ReviewCases(){
    constexpr auto pause=Sid("menu/page-pause"),rogue=Sid("menu/page-rogue"),
                   select=Sid("t2r-menu-character-select/t2r-character-select");
    for(const auto page:{pause,rogue,select,Sid("other navigable menu")}){
        for(bool alreadyOpen:{false,true}){
            Run r;r.Fail();r.scene=Scene::Hub;
            if(alreadyOpen)r.menu.Open(page);
            r.Leave();
            if(!alreadyOpen){r.Wait(3600);r.menu.Open(page);}
            r.Wait(16000);Check(!r.calls,"usable foreground menu was dismissed");
            r.menu.Close();r.ExpectReturn();
        }
        Run racing;racing.Fail();racing.Leave();racing.scene=Scene::Hub;racing.Wait(3800);
        racing.reads=0;racing.menuRace=page;racing.Step();racing.Wait(5000);
        Check(!racing.calls,"menu opened during final read was dismissed");
    }
    for(unsigned caseId=0;caseId<5;++caseId){
        Run r;r.Fail();r.Leave();r.scene=Scene::Hub;r.menu.Open(pause);
        r.menu.pauseState=1;
        if(caseId==0)r.menu.Close();                         // registered only
        if(caseId==1)r.menu.stackShown=false;                // hidden stack
        if(caseId==2)r.menu.visible=false;                   // hidden page
        if(caseId==3)r.menu.destination=r.menu.top;          // empty page
        if(caseId==4)r.menu.eligible=false;                  // disabled control
        r.ExpectReturn();
        Check(r.menu.pauseState==1&&r.calls==1,"paused blank board was protected");
    }
    Run nav;nav.Fail();nav.Leave();nav.scene=Scene::Hub;nav.menu.Open(rogue);
    nav.menu.destination=0;nav.menu.focus=rogue+1;nav.Wait(12000);
    Check(!nav.calls,"current focus inside an interactive page lost");
    nav.menu.focus=0;nav.menu.destination=rogue;nav.menu.children=true;nav.Wait(12000);
    Check(!nav.calls,"page-owned input on visible content lost");
    nav.menu.children=false;nav.ExpectReturn();

    Run idle;idle.Fail();idle.scene=Scene::Hub;idle.Step();idle.inFlow=false;
    idle.postState=Sid("wait-for-encounter-event");idle.Leave();idle.Wait(120000);idle.Fail();idle.Wait(6000);
    Check(!idle.calls&&!idle.failure.Active(),"witnessed stock completion did not retire the return");
    Run before;before.Fail();before.inFlow=false;before.postState=Sid("wait-for-encounter-event");
    before.Leave();before.scene=Scene::Hub;before.Wait(12000);
    Check(!before.calls&&before.failure.Active()&&before.unknownTimeouts==1,"unwitnessed idle was treated as a blank board");
    before.inFlow=true;before.postState=Sid("run-failed");before.now+=1000;before.ExpectReturn();
    Run journal;journal.Fail();eo::Sample saved{};saved.liveSequence=journal.episode;
    journal.journal->Note(journal.journal->Active(),eo::Event::PostFlow,saved);
    journal.Leave();journal.scene=Scene::Hub;journal.Wait(60000);
    Check(!journal.calls&&!journal.failure.Active(),"journal completion did not retire before departure");
    Run detached;detached.Fail();detached.Leave();detached.scene=Scene::Hub;detached.Wait(3200);
    Check(!detached.journal->GuestResult(eo::Event::PostFlow,0,detached.episode+1,detached.failure.Active()),
          "another encounter's completion retired this failure");
    const auto token=detached.failure.Active();
    Check(detached.journal->GuestResult(eo::Event::PostFlow,0,0,token)==token,"lost held completion on disconnect");
    detached.Wait(60000);Check(!detached.calls&&!detached.failure.Active(),"late completion crossed a pending deadline");
    Run dispatch;dispatch.Fail();dispatch.Leave();dispatch.scene=Scene::Hub;dispatch.Wait(3800);
    dispatch.reads=0;dispatch.finishRace=true;dispatch.Step();dispatch.Wait(9000);
    Check(!dispatch.calls,"completed flow crossed the last ownership check");

    for(bool missingPost:{false,true}){
        Run unknown;unknown.Fail();unknown.Leave();unknown.scene=Scene::Hub;unknown.Wait(3200);
        unknown.postReadable=!missingPost;unknown.menu.readable=missingPost;
        unknown.Wait(20000);
        Check(!unknown.calls&&unknown.unknownTimeouts==1,"uncertain state triggered a quit or retried without a bound");
        Check(unknown.unknownSamples>=6&&unknown.unknownSamples<32,"unreadable samples absent or unbounded");
        unknown.postReadable=unknown.menu.readable=true;unknown.now+=1000;
        unknown.ExpectReturn();
    }
    Run menuBack;menuBack.Fail();menuBack.scene=Scene::Hub;menuBack.Leave();menuBack.menu.Open(pause);
    menuBack.back=true;menuBack.Step();menuBack.Wait(8000);Check(!menuBack.calls,"mapped Back dismissed a real menu");
    menuBack.menu.Close();menuBack.back=true;Check(menuBack.Step()==ReturnAction::MappedBack,"stuck board lost mapped Back");
    std::puts("PASS r360 only unfinished guest boards return after verified blank input across menus, unreadable frames and completion races");
}
}
