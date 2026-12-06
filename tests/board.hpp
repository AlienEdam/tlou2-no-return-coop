#pragma once
#include "../src/guest_failed_scores.hpp"
#include <cstdio>
#include <stdexcept>

namespace r259_board_tests {
using namespace standalone::failed_board;
using namespace standalone::failed_board::guest_scores;

inline void Require(bool value,const char* message){if(!value)throw std::runtime_error(message);}

inline void LocalFailure(Id token){
    Lifetime board;
    SignalJournal events;
    events.Record(board.Active(),Notice::Next,100);
    Require(!events.Read(token).nextAt,"a live encounter cannot arm score input");

    // Direct stock failure requires no down/bleed-out notification from the peer.
    board.Fail(token);
    events.Record(board.Active(),Notice::Next,200);
    events.Record(token,Notice::AnimationStart,205);events.Record(token,Notice::AnimationDone,210);
    Watch page;page.NewAttempt(board.Active());
    auto seen=events.Read(token);
    Require(seen.nextAt==200&&seen.animationDone,"first local VM frame discarded a stock score callback");

    Content selected{};selected.ready=true;selected.page=50;selected.pageSlot=51;selected.pageGeneration=8;
    selected.tabs=52;selected.active=selected.runTab=53;selected.index=6;
    Require(page.Step(300,selected,seen.nextAt)==Repair::None&&page.Step(1500,selected,seen.nextAt)==Repair::ResumeRunTab,
            "the locally selected run tab did not regain its stock focus on Next");
    page.Submitted(1500,Repair::ResumeRunTab,seen.nextAt);
    Require(page.Step(5000,selected,seen.nextAt)==Repair::None,"one Next was consumed twice");
    selected.pageRun=selected.postRun=true;
    Require(Choose(selected,true)==Repair::None,"a healthy page must keep control");

    events.Record(token,Notice::InfoStart,700);events.Record(token,Notice::InfoDone,720);
    Require(events.Read(token).infoDone,"Info completion was lost on the local board");
    board.Finish(token);board.Fail(token);events.Record(board.Active(),Notice::Next,1800);
    Require(!board.Active(),"a completed failed board was reopened");
    board.Fail(token+1);events.Record(board.Active(),Notice::AnimationDone,2000);
    events.Record(token,Notice::Next,2100);
    Require(!events.Read(token+1).animationDone&&!events.Read(token+1).infoDone&&!events.Read(token+1).nextAt,
            "an old input or score acknowledgement reached the replacement result");
    page.NewAttempt(token+1);
    selected.continueTimerMissing=true;
    selected.ready=false;
    Require(page.Step(5000,selected,0)==Repair::None,"a live score animation lost its guard");
    selected.ready=true;
    Require(page.Step(6000,selected,0)==Repair::None&&page.Step(9499,selected,0)==Repair::None,
            "the stock Continue delay was cut short");
    ++selected.pageGeneration;
    Require(page.Step(9500,selected,0)==Repair::None&&page.Step(12999,selected,0)==Repair::None,
            "a replacement results widget inherited the expired timer");
    Require(page.Step(13000,selected,0)==Repair::RestoreContinue,"settled failed results never rearmed the genuine Continue input");
    page.Submitted(13000,Repair::RestoreContinue,0);
    selected.continueTimerMissing=false;
    Require(page.Step(19000,selected,0)==Repair::None,"restoring the timer simulated a Next press");
    selected.missingInfoAck=true;selected.continueTimerMissing=true;
    Require(Choose(selected,true)==Repair::RestoreInfo,"Info must finish before input recovery");
}

inline void Run(){
    LocalFailure(1);LocalFailure(2);
    std::puts("PASS r259 local failed results restore mapped Next and score focus after immediate host or guest death");
}
}
