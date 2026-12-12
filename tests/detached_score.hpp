#pragma once
#include "failed_results_return.hpp"

namespace detached_score_tests {
using namespace failed_results_tests;
using failed_results_tests::Check;

struct Surface : MenuFixture {
    int pending{};
    bool Pending(Id,int& n){n=pending;return readable;}
};
struct LocalExit {
    Id token{};
    bool ready{true},missing{true},quitOk{true};
    unsigned calls{};
    bool TaskReady()const{return ready;}
    bool Detached(Id intent)const{return intent==token&&missing;}
    bool Quit(){++calls;return quitOk;}
};

inline void Run(){
    constexpr Id background=14588459698629383795ull,scores=11848029217151156755ull,cross=17004011091803891288ull;
    Check(fb::WeaponCross==cross,"weapon cross symbol differs from captured stack child");
    Check(fb::PassiveScoreSibling(cross,background,scores,background,false)&&
          fb::PassiveScoreSibling(cross,scores,scores,background,false),"background weapon HUD blocked score sampling");
    Check(!fb::PassiveScoreSibling(cross,cross,scores,background,false)&&
          !fb::PassiveScoreSibling(cross,scores,scores,background,true)&&
          !fb::PassiveScoreSibling(99,scores,scores,background,false),"foreign input admitted as passive HUD");

    // Guest and host local ticks: first background, score, last score, first
    // missing stack and final missing sample. Each remained in show-score.
    struct Timeline {Id token,bg,score,lastScore,missing,last;};
    for(auto row:{Timeline{2,845123281,845124093,845135062,845135265,845154015},
                  Timeline{1,241922406,241923218,241934187,241934390,241948625}}){
        fb::DetachedScoreInput input;
        fb::GuestMenuReturn service;
        LocalExit local{row.token};
        auto press=[&](Id at,bool down){
            return input.Press(true,down,[&]{return at>=row.missing;})?service.DetachedNext(row.token,at,at+1,local):ReturnAction::Wait;
        };
        input.Sample(fb::ScoreSurface::Missing);
        Check(!input.Watching(),"missing stack before statistics armed Next");
        input.Sample(fb::ScoreSurface::Other);
        Check(press(row.bg,false)==ReturnAction::Wait,"background armed exit");
        input.Sample(fb::ScoreSurface::Scores);
        Check(press(row.score,false)==ReturnAction::Wait&&press(row.lastScore,true)==ReturnAction::Wait,"stole stock Next");
        input.Sample(fb::ScoreSurface::Missing);
        Check(input.Watching()&&press(row.missing,true)==ReturnAction::Wait,"carried press triggered exit");
        input.Sample(fb::ScoreSurface::Missing);
        Check(press(row.last,false)==ReturnAction::Wait,"idle time triggered exit");
        local.missing=false;
        Check(press(row.last+1,true)==ReturnAction::Wait,"restored stack lost ownership");
        local.missing=true;press(row.last+2,false);
        local.quitOk=false;
        Check(press(row.last+3,true)==ReturnAction::CallRefused,"native refusal lost");
        local.quitOk=true;
        Check(press(row.last+4,true)==ReturnAction::Wait,"repeat from held key");
        press(row.last+600000,false);
        Check(press(row.last+600001,true)==ReturnAction::MappedNext&&local.calls==2,"late Next did not leave");
        press(row.last+600002,false);
        Check(press(row.last+600003,true)==ReturnAction::Wait&&local.calls==2,"duplicate menu request");
    }
    fb::DetachedScoreInput betweenSamples;
    betweenSamples.Sample(fb::ScoreSurface::Scores);
    betweenSamples.Press(true,false,[]{return false;});
    Check(betweenSamples.Press(true,true,[]{return true;}),"press during stack loss before next VM sample was missed");
    Surface nav;
    Check(fb::EmptyInputStacks(nav,1,2),"empty input stacks blocked exit");
    nav.pending=1;Check(!fb::EmptyInputStacks(nav,1,2),"pending page dismissed");
    nav.pending=0;nav.Open(8);Check(!fb::EmptyInputStacks(nav,0,2),"active menu dismissed");
    nav.Close();nav.readable=false;Check(!fb::EmptyInputStacks(nav,1,1),"unreadable stack accepted");

    for(bool guest:{false,true}){
        Flow flow;
        if(guest)Join(flow,1);
        else {flow.AcceptHost(true,true,1);flow.Observe(Scene::Hub,true,true);}
        const auto ticket=flow.Attempt();
        Check(fb::FailedAttempt(flow,ticket),"joined seat lost its local Next");
        flow.RemoteLeave();
        Check(fb::FailedAttempt(flow,ticket),"peer departure lost local Next");
        flow.NewRun();Check(!fb::FailedAttempt(flow,ticket),"old failed board claimed a new attempt");
    }
    LocalExit local{2};
    fb::GuestMenuReturn service;
    Check(service.DetachedNext(2,100,301,local)==ReturnAction::Wait&&
          service.DetachedNext(1,300,301,local)==ReturnAction::Wait&&!local.calls,"stale or foreign Next accepted");
    std::puts("PASS r411 both recorded failed score stacks retain a fresh local Next after the HUD disappears");
}
}
