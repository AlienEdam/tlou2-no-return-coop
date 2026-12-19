#pragma once
#include "../src/grab_choice.hpp"

namespace grab_choice_tests {
using namespace standalone;
using namespace standalone::grab_choice;
inline void Run(){
    const auto check=[](bool pass){if(!pass)throw std::runtime_error("physical grab journal");};
    Offer empty{7,10,1000,17};
    empty.pass.early=stun_finder::EarlyExit::TargetLookup;
    auto next=empty;next.frame++;next.tick+=16;
    check(empty.Same(next)&&Journal::Recent(empty,7,11,1016,17));
    check(!Journal::Recent(empty,7,12,1016,17)&&!Journal::Recent(empty,8,10,1000,17)&&
          !Journal::Recent(empty,7,10,1000,18)&&!Journal::Recent(empty,7,10,1101,17));
    next.candidate={{1,11,0},9464};next.hadHandle=true;next.options=0x10;
    check(!next.Same(empty)&&!next.labels);
    const auto finder=next;
    next.labels=true;next.shown={{2,33,0},9060};next.labelId=stunned_runner_prompt::GrabLabel;
    check(!next.Same(finder)&&next.label!=next.labelId);
    auto yes=next;yes.label=yes.labelId;
    check(!yes.Same(next));next=yes;next.shown.handle.generation++;
    check(!yes.Same(next));
    next=yes;next.pass.range.reached=true;next.pass.range.limit=2.f;next.pass.range.observed=2.f;
    check(!yes.Same(next));yes=next;next.pass.range.observed=1.f;check(yes.Same(next));
    next.pass.range.observed=2.1f;check(!yes.Same(next));
    std::cout<<"PASS r662 physical finder empty, changed target, generation, range, stale and Grab label independent of strike\n";
    for(bool host:{false,true}){
        auto ledger=std::make_unique<clicker_reaction::Ledger>();
        const hits::Scope scope{111,222,1,3};
        const hits::Target target{888,2,9060,9464};
        clicker_reaction::Key k{scope,target,1,!host};
        clicker_reaction::Sample s{};s.body=8;
        ledger->Wound(k,host,12,33,8,s,1,1000,true,true);
        check(!ledger->LastShot(scope,1000,host));
        ledger->Settled(k,true,0,true);
        const auto r=ledger->LastShot(scope,1016,host);
        check(r&&r->key==k&&r->local.generation==33&&r->at==1000);
        check(!ledger->LastShot({111,222,1,4},1016,host)&&!ledger->LastShot(scope,1016,!host));
        k.hostOrigin=host;
        ledger->Wound(k,host,12,33,8,s,1,1040,true,true);
        const auto newer=ledger->LastShot(scope,1060,host);
        check(newer&&newer->key==k&&!newer->Receiver());
        Entry e{7,1100,10,scope,host,true};
        const Actor a{{12,33,0},host?target.hostId:target.guestId};
        const auto move=encounter_start::Sid("meatshield-knee-grab-left-intro");
        Journal::Follow(e,1100,move,a,{});
        shield_trace::Held held{};held.state=shield_trace::Yes;held.id=a.id;held.victim.generation=33;
        Journal::Follow(e,2584,0,{},held);Journal::Follow(e,2600,17,{},held);
        check(e.move==move&&e.moveTarget==a.id&&e.firstHold==2584&&e.heldId==a.id);
        Entry expired{7,1100};Journal::Follow(expired,3601,move,a,held);check(!expired.move&&!expired.firstHold);
    }
    std::cout<<"PASS r662 both seats, numbered shot, room, unsigned physical intro, first hold and timeout\n";
}
}
