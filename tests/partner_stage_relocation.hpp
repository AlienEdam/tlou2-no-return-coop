// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "signed_predecessor.hpp"

namespace partner_stage_relocation_tests {
namespace pd=standalone::player_dodge;
namespace rule=standalone::signed_stage;
using pd::Id;

// Use the recorded gap and order. The live roster and controller answers are
// supplied by the fixture, never inferred from the address delta.
struct Case {
    r195_tests::Observer o{};
    pd::Waiting next{};
    pd::Replay replay{};
    unsigned proofs{};
    Id now{161344640};
    bool live{true};
    Case(){
        o.scope=18;
        o.pair.enemy={3,1,1,8410816843716098218ULL,6407837715382699568ULL,32};
        o.pair.peer=o.pair.defender.id=o.pair.enemy.id;
        o.pair.attacker.handle.generation=259495;
        o.pair.defender.handle.generation=408944;
        pd::Waiting opening{o.Opening(100,nr_runner::Sid("meatshield-knee-grab-forward-intro")),161344015};
        Check(o.Step(opening,161344109,r195_tests::Observation::Playing)==pd::Result::AlreadyPlaying,
              "controller confirms the signed opening");
        next={r195_tests::Next(opening.move,nr_runner::Sid("meatshield-knee-grab-forward")),161344625};
        o.pair.attackerBody-=2176;
        replay.scope=o.scope;replay.unified=true;replay.move=next.move;replay.pair=o.pair;
        replay.link.run=3;replay.link.encounter=1;replay.receivedAt=next.arrival;
    }
    bool Prepare(){
        return pd::PrepareSignedStage(o.played,next,replay,o.received,{},[&](const pd::Replay& r,Id arrival){
            ++proofs;
            return live&&r.pair==o.pair&&arrival==161344625&&rule::InWindow(arrival,now);
        });
    }
};
inline void Run(){
    for(bool moved:{false,true})for(unsigned delay:{15u,500u}){
        Case c;
        if(!moved)c.replay.pair=c.o.pair=c.o.played.pair;
        c.now=c.next.arrival+delay;
        const auto previous=c.o.played.accepted;
        Check(c.Prepare()&&c.proofs==unsigned(moved)&&c.o.played.pair==c.o.pair&&c.o.received.pair==c.o.pair&&
              c.next.binding.pair==c.o.pair&&c.o.received.move.serial==101&&c.next.trace.receivedPredecessorSerial==100&&
              c.o.played.accepted==previous&&c.o.played.lastSignedPlayback==100&&c.next.arrival==161344625,
              "one verified guest edge refreshes addresses without inventing a native start");
        Check(c.Prepare()&&c.proofs==unsigned(moved),"stationary retry keeps its clock and binding");
        Check(c.o.Step(c.next,c.now,r195_tests::Observation::Playing)==pd::Result::AlreadyPlaying&&
              c.o.played.lastSignedPlayback==101&&!c.o.calls,"readback alone confirms the successor");
        auto end=c.next.move;end.ended=true;++end.serial;
        Check(pd::EndSignedInfected(c.o.played,c.o.scope,end,c.o.pair,[]{return false;})&&c.o.played.terminal.serial==102,
              "signed END closes the new binding");
    }
    Case protectedFight;
    Check(protectedFight.Prepare()&&
          protectedFight.o.Step(protectedFight.next,protectedFight.now,r195_tests::Observation::Physical)==pd::Result::Occupied&&
          !protectedFight.o.calls&&protectedFight.o.played.lastSignedPlayback==100,
          "the other player's physical action still wins after revalidation");
    Case movedAgain;
    Check(movedAgain.Prepare(),"first edge accepted");
    ++movedAgain.replay.pair.attackerBody;movedAgain.o.pair=movedAgain.replay.pair;
    Check(!movedAgain.Prepare()&&movedAgain.proofs==1,"a bound retry cannot transfer again");
    const auto refuse=[](auto change){
        Case c;change(c);
        const auto before=c.o.played.pair;
        const auto receipt=c.o.received;
        Check(!c.Prepare()&&c.o.played.pair==before&&c.o.received.pair==receipt.pair&&
              c.o.received.move==receipt.move&&c.o.received.scope==receipt.scope&&c.o.received.arrival==receipt.arrival&&
              !c.next.binding.scope&&!c.o.calls,"failed relocation leaves both original records untouched");
    };
    refuse([](auto& c){c.live=false;});
    refuse([](auto& c){c.now=c.next.arrival+501;});
    refuse([](auto& c){c.replay.link.host=true;});
    refuse([](auto& c){c.replay.humanTarget=true;});
    refuse([](auto& c){c.replay.unified=false;});
    refuse([](auto& c){++c.replay.pair.attacker.id;});
    refuse([](auto& c){++c.replay.pair.attacker.handle.slot;});
    refuse([](auto& c){++c.replay.pair.attacker.handle.generation;});
    refuse([](auto& c){++c.replay.pair.defender.handle.generation;});
    refuse([](auto& c){++c.replay.pair.enemy.occurrence;});
    refuse([](auto& c){++c.replay.pair.peer;});
    refuse([](auto& c){++c.replay.pair.defenderBody;c.o.pair=c.replay.pair;});
    refuse([](auto& c){c.replay.move.phase.previous=0;});
    refuse([](auto& c){++c.replay.move.phase.index;});
    refuse([](auto& c){--c.replay.move.serial;});
    refuse([](auto& c){c.o.played.closed=true;});
    refuse([](auto& c){c.o.played.terminal.ended=true;});
    refuse([](auto& c){c.o.played.lastSignedPlayback=0;});
    refuse([](auto& c){c.o.received.move.serial=99;});
    refuse([](auto& c){c.next.trace.placement.issued=true;});
    refuse([](auto& c){c.next.trace.placement.verified=true;});
    refuse([](auto& c){c.next.nativeStartIssued=true;});
    refuse([](auto& c){c.next.submitted.returned.instance=1;});
    refuse([](auto& c){c.next.returnedDodge.action.instance=1;});
    refuse([](auto& c){c.replay.move.name=nr_runner::Sid("meatshield-abby-pistol-whip-finisher");});
    std::puts("PASS r744 confirmed guest melee successor follows only a verified partner relocation");
}
}