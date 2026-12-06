#pragma once
#include "../src/guest_failed_scores.hpp"
#include <cstdio>
#include <stdexcept>
namespace r255_guest_failed_board_tests {
inline void Run(){
    using namespace standalone::failed_board::guest_scores;
    auto check=[](bool value){if(!value)throw std::runtime_error("r255 guest failed score content");};
    Content page{};page.page=1;page.pageSlot=2;page.pageGeneration=3;page.tabs=4;
    page.active=5;page.runTab=7;page.index=0;page.ready=true;page.settledEncounter=true;
    auto c=page;
    check(c.SameRunTab(7)&&!c.SameRunTab(5)&&!c.SameRunTab(0));
    Watch watch;check(watch.Step(500,c,450)==Repair::None); // no guest failure token
    watch.NewAttempt(1);
    check(Choose(c,false)==Repair::None);
    c.noFocus=true;c.row=8;check(Choose(c,false)==Repair::FocusRow);
    check(watch.Step(1000,c,0)==Repair::None&&watch.Step(2199,c,0)==Repair::None);
    check(watch.Step(2200,c,0)==Repair::FocusRow);
    c=page;c.hidden=44;check(Choose(c,false)==Repair::Reveal);
    c.ready=false;check(Choose(c,true)==Repair::None);
    c=page;c.noFocus=true;check(Choose(c,false)==Repair::None&&Choose(c,true)==Repair::ReplayPage);
    c.settledEncounter=false;check(Choose(c,true)==Repair::ShowRunTab);
    c=page;c.runTab=0;check(Choose(c,true)==Repair::ReplayPage&&!static_cast<int>(Choose(c,false)));
    c=page;c.index=6;c.active=c.runTab;
    for(bool pageRun:{false,true})for(bool postRun:{false,true}){
        c.pageRun=pageRun;c.postRun=postRun;
        check(Choose(c,false)==Repair::None);
        check(Choose(c,true)==(pageRun&&postRun?Repair::None:Repair::ResumeRunTab));
    }
    c=page;c.missingAnimationAck=true;check(Choose(c,false)==Repair::RestoreAnimation);
    c=page;c.missingInfoAck=true;check(Choose(c,false)==Repair::RestoreInfo);
    c=page;c.active=0;c.index=-1;
    watch.NewAttempt(2);check(watch.Step(5000,c,4500)==Repair::None);
    check(watch.Step(6200,c,4500)==Repair::ReplayPage);watch.Submitted(6200,Repair::ReplayPage,4500);
    check(watch.Step(9100,c,9000)==Repair::None&&watch.Step(10300,c,9000)==Repair::None);
    watch.NewAttempt(3);check(watch.Step(12000,c,11900)==Repair::None);
    ++c.pageGeneration;check(watch.Step(13100,c,11900)==Repair::None);
    watch.Interrupt();check(watch.Step(15000,c,11900)==Repair::None);
    check(watch.Step(19500,c,11900)==Repair::None); // expired intent
    c=page;c.index=6;c.active=c.runTab;watch.NewAttempt(4);
    check(watch.Step(21000,c,20999)==Repair::None&&watch.Step(22200,c,20999)==Repair::ResumeRunTab);
    watch.Rejected(22200,20999);
    check(watch.Step(22300,c,20999)==Repair::None&&watch.Step(24800,c,20999)==Repair::ReplayPage);
    std::puts("PASS r255 guest restores actionable stock score content behind Next and Info");
}
}
