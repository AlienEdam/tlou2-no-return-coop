#pragma once
#include "../src/failed_board.hpp"
#include <cstdio>
#include <stdexcept>
namespace r254_failed_board_tests {
inline void Run(){
    using namespace standalone::failed_board;
    auto check=[](bool value){if(!value)throw std::runtime_error("r254 failed board");};
    for(unsigned seat:{1u,2u}){
        const Incarnation stack{200+seat,35u+seat};
        Lifetime local;local.Fail(seat);local.Fail(seat);check(local.Active()==seat);
        Recovery ui;
        Frame page{};page.backgroundTop=true;page.allowContinue=true;
        check(ui.Step(seat,stack,50,page)==Remedy::None);
        check(ui.Step(seat,stack,849,page)==Remedy::None);
        check(ui.Step(seat,stack,850,page)==Remedy::PushScores);
        check(ui.Step(seat,stack,851,page)==Remedy::None);
        page.transition=true;check(ui.Step(seat,stack,2000,page)==Remedy::None);
        page.transition=false;page.backgroundTop=false;page.pageOnStack=page.scoreTop=true;
        check(ui.Step(seat,stack,2100,page)==Remedy::None);
        check(ui.Step(seat,stack,2900,page)==Remedy::ShowScores);
        page.stackShown=true;check(ui.Step(seat,stack,3000,page)==Remedy::None);
        check(ui.Step(seat,stack,3800,page)==Remedy::FocusScores);
        page.ourFocus=true;
        for(unsigned i=0;i<20;++i)check(ui.Step(seat,stack,4000+1000*i,page)==Remedy::None);
        Frame card{};card.backgroundTop=card.waitingForCard=card.tutorialRequest=card.cardsSettled=true;
        card.tutorialShowing=true;check(Needed(card)==Remedy::None);
        card.tutorialShowing=false;card.foreignFocus=true;check(Needed(card)==Remedy::None);
        card.foreignFocus=false;check(ui.Step(seat,stack,25000,card)==Remedy::None);
        check(ui.Step(seat,stack,28499,card)==Remedy::None);
        check(ui.Step(seat,stack,28500,card)==Remedy::AskTutorial);
        card.cardsSettled=false;check(Needed(card)==Remedy::None);
        Frame outside{};outside.allowContinue=true;check(Needed(outside)==Remedy::None);
        outside.emptyTop=true;check(Needed(outside)==Remedy::PushBackground);
        outside.emptyTop=false;outside.pageOnStack=true;outside.backgroundTop=true;
        check(Needed(outside)==Remedy::PushScores);
        outside.backgroundTop=true;outside.paused=true;check(Needed(outside)==Remedy::None);
        outside.paused=false;outside.foreignFocus=true;check(Needed(outside)==Remedy::None);
        outside.foreignFocus=false;outside.transition=true;check(Needed(outside)==Remedy::None);
        outside.transition=false;outside.allowContinue=false;check(Needed(outside)==Remedy::None);
        check(ui.Step(seat,{stack.slot,stack.generation+1},30000,page)==Remedy::None);
        local.Finish(seat);local.Fail(seat);check(local.Active()==0);
        local.Fail(seat+10);local.Finish(seat);check(local.Active()==seat+10);
    }
    std::puts("PASS r254 both players recover the failed photo board through the stock results flow");
}
}
