#pragma once
#include "tests_r63_runner_taunts.hpp"
#include "tests_r88_runner_duration.hpp"

namespace runner_windup_selection_tests {
namespace vr=standalone::victim_roots;
using vr::Action;
using vr::Id;

inline Action observation{};
inline std::uintptr_t expectedRunner{};
inline unsigned reads{};
inline bool ReadOpening(const standalone::guest_combat::Actor& actor,std::uintptr_t body,Action& out){
    ++reads;
    Check(body==expectedRunner&&actor.Matches(body),"sample the mapped runner at the stock selection boundary");
    out=observation;
    return true;
}

inline void Swing(bool host,Id hostId,Id guestId,Id opening,Id strike,unsigned elapsed){
    using r88_swing_tests::Deliver;
    r88_swing_tests::Endpoint sender{host,11,100000},observer{!host,17,8000};
    for(const auto& adv:observer.Send())sender.Receive(adv);
    auto view=r42_root_tests::View(host);
    view.key={6,4,2,standalone::runner_swing::Spawner,host?hostId:guestId,0};
    view.peerId=host?guestId:hostId;
    NavigationActor old{2,34},moved{2,34},player{1,12},otherPlayer{3,13};
    auto pair=r63_taunts::Actors(view,old,player);
    const auto current=r63_taunts::Actors(view,moved,player);
    auto move=standalone::r97_melee::ActionOf(view,sender.Link(),opening,true,false);
    move=Deliver(sender,observer,move,false);
    const Action recorded{1001,opening,{},7},live{1001,opening,{72,4,8},7},accepted{1002,strike,{72,5,8},9};
    vr::Move next{};
    Check(!vr::AdvanceOwner(move,recorded,accepted.lineage,accepted,next),
          "the original rule cannot send the strike from a stored unassigned sequence");
    constexpr unsigned slot=0;
    const auto saved=vr::sources[slot];
    vr::sources[slot]={sender.scope,sender.now,move,pair,recorded,sender.Link(),sender.now};
    expectedRunner=current.attackerBody;observation=live;reads=0;
    const auto sample=[&](const vr::Pair& target,Id scope){
        return vr::ReadSelectingWindup(slot,scope,target,strike,accepted.lineage,ReadOpening);
    };
    Check(!sample(current,sender.scope).episode&&!reads,"a second live runner cannot claim the recorded opening");
    old.slot[1]=0;
    const auto witness=sample(current,sender.scope);
    Check(witness.episode==move.episode&&reads==1&&witness.Advance(move,recorded,accepted.lineage,accepted,next),
          "read the original windup on its relocated runner and send the selected and accepted next step");
    auto wrong=move;++wrong.episode;
    Check(!witness.Advance(wrong,recorded,accepted.lineage,accepted,next),"a later opening cannot inherit the witness");
    wrong=move;wrong.ended=true;
    Check(!witness.Advance(wrong,recorded,accepted.lineage,accepted,next),"an ended opening stays ended");
    auto changed=recorded;++changed.instance;
    Check(!witness.Advance(move,changed,accepted.lineage,accepted,next),"same move on a different action is insufficient");
    changed=recorded;++changed.generation;
    Check(!witness.Advance(move,changed,accepted.lineage,accepted,next),"reused action allocation refused");
    changed=recorded;changed.generation=0;
    Check(!witness.Advance(move,changed,accepted.lineage,accepted,next),"missing allocation generation is ambiguous");
    changed=recorded;changed.lineage={83,4,8};
    Check(!witness.Advance(move,changed,accepted.lineage,accepted,next),"a known different sequence stays separate");
    changed=accepted;++changed.lineage.context;
    Check(!witness.Advance(move,recorded,accepted.lineage,changed,next),"the returned stock action must match the selection");
    observation={};Check(!sample(current,sender.scope).episode,"a runner already idle supplies no windup");
    observation=live;++observation.lineage.step;
    Check(!sample(current,sender.scope).episode,"the selected step must immediately follow the live opening");
    const auto count=reads;
    Check(!sample(current,sender.scope+1).episode&&reads==count,"a new encounter cannot claim this strike");
    auto retargeted=r63_taunts::Actors(view,moved,otherPlayer);
    Check(!sample(retargeted,sender.scope).episode&&reads==count,"another player cannot inherit the attack");
    sender.now+=elapsed;observer.now+=elapsed;
    const auto delivered=Deliver(sender,observer,next,false);
    Check(delivered.episode==move.episode&&delivered.phase.index==1&&delivered.phase.previous==opening&&delivered.name==strike,
          "the observer receives one strike for the original enemy and episode, including duplicate transport delivery");
    Check(!witness.Advance(delivered,recorded,accepted.lineage,accepted,next),"a signed strike cannot replay its opening");
    vr::sources[slot]=saved;
}
inline void Run(){
    // Jackson's physical host and Office 2F's physical guest. Wall times are local to each victim.
    Swing(true,58917,54767,0x47e83685417cb440ULL,0x69544574eecbac3fULL,454);
    Swing(false,249585,299672,0x68e865becaa27f24ULL,0x48726a7cd24c41cbULL,453);
    r88_swing_tests::Endpoint host{true,11,100000},guest{false,17,8000};
    for(const auto& adv:guest.Send())host.Receive(adv);
    auto stop=r88_swing_tests::OpeningMove();stop.hostId=58933;stop.name=0x09fb8fc5557ba51bULL;
    stop=r88_swing_tests::Deliver(host,guest,stop,false);
    stop.ended=true;stop.playedMs=140;host.now+=140;guest.now+=140;
    const auto ended=r88_swing_tests::Deliver(host,guest,stop,false);
    Check(ended.ended&&ended.episode==stop.episode&&ended.playedMs==140&&!ended.phase.index,
          "the other Jackson runner ended at its windup after relocating without a strike");
    std::cout<<"PASS r107 runner windup at direct strike selection on both physical roles, relocation, true windup end and stale selection controls\n";
}
}
