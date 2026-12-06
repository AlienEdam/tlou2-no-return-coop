#pragma once
#include "../src/player_hit_feedback_native.hpp"

namespace owner_contact_evidence_tests {
namespace vr=standalone::victim_roots;
namespace pf=standalone::player_feedback;
namespace swings=standalone::runner_swing;
using vr::Id;

inline void Run(){
    constexpr Id scope=11,now=164377156,target=8419394187464436002ULL;
    vr::Pair pair{};pair.enemy={1,1,3,swings::Spawner,target,0};pair.peer=target;
    pair.attacker.id=target;pair.defender.id=82;
    vr::Owner owner{};owner.scope=scope;owner.pair=pair;owner.move.spawner=swings::Spawner;
    owner.move.episode=65;owner.move.serial=9;owner.move.hostId=owner.move.guestId=target;
    const auto& branch=swings::RecordedContacts.front();
    Id root=swings::RunningSwingEntry;
    for(const auto& swing:swings::RunnerSwings)if(swing.strike==branch.strike)root=swing.running;
    owner.move.phase={root,root,1};owner.move.name=branch.strike;owner.move.npcAttacks=true;
    owner.started=now-700;owner.strikeBegan=now-250;owner.last=now-40;
    const vr::Action strike{100,branch.strike,{9,1,7},4};
    const vr::Lineage child{9,2,7};
    const vr::Action reaction{101,branch.reaction,child,8},follow{102,branch.followThrough,child,10};
    owner.action=strike;
    vr::RunnerContact witness{};
    const auto at=[&](const vr::Action* runner,const vr::Action* victim){
        return vr::ContactAtHit(scope,now,pair,&owner,&witness,runner,victim,true,nullptr);
    };
    const auto match=[](const char* a,const char* b){return a&&std::string_view(a)==b;};
    Check(match(vr::ContactAtHit(scope,now,pair,nullptr,nullptr,nullptr,nullptr,false,"unbound").gate,"runner contacts not negotiated"),
          "capability is the first absent prerequisite");
    auto missingOwner=owner;missingOwner.pair.defender.id++;
    Check(match(vr::ContactAtHit(scope,now,pair,&missingOwner,&witness,&strike,&reaction,true,nullptr).gate,"owner has no bound strike for this pair"),
          "a different victim cannot supply the bound strike");
    Check(match(at(&strike,&reaction).gate,"no native contact children recorded for this pair"),"a physical hit does not invent either native child");
    Check(!at(nullptr,nullptr).victimRead&&!at(nullptr,nullptr).runnerRead,"unreadable actions differ from known idle controllers");
    const char* reason{};
    Check(!witness.Observe(scope,pair,strike,child,reaction,now-125,&reason)&&match(reason,"runner follow-through missing"),
          "first committed leaf reports the exact missing sibling");
    auto partial=at(&strike,&reaction);
    Check(match(partial.gate,"runner follow-through missing")&&partial.runner==strike.name&&partial.victim==reaction.name&&
          partial.witnessAt==now-125&&partial.reactionAt==now-125&&!partial.followAt,"hit observation retains the bound strike, both live actions and sibling age");
    auto late=witness;
    Check(!late.Observe(scope,pair,strike,child,follow,now+1,&reason)&&match(reason,"victim reaction missing"),
          "126 ms separates the children under the original owner rule");
    Check(witness.Observe(scope,pair,strike,child,follow,now,&reason),"125 ms still joins the native children");
    standalone::r97_melee::Move before{},after{};
    Check(witness.Advance(scope,pair,owner.move,strike,before)&&match(at(&strike,&reaction).gate,"both children ready for publication")&&
          witness.Advance(scope,pair,owner.move,strike,after)&&before.phase==after.phase&&before.name==after.name&&
          before.runnerReaction==after.runnerReaction,"diagnostics preserve the exact eligible signed payload");
    pf::Journal hits;constexpr std::array<unsigned,6> hitIds{1,2,4,26,49,84};
    for(const auto hit:hitIds){
        pf::Record r{};r.hit=hit;r.kind=pf::Kind::Hit;r.owner=pf::Owner::Physical;r.began=r.finished=now;
        r.spawner=swings::Spawner;r.attackerHost=r.attackerGuest=target;r.hpBefore=95;r.hpAfter=90;r.ownerContact=partial;
        hits.Add(r);
    }
    const auto json=hits.Json();
    Check(json.find("\"runnerHitsTotal\":6")!=std::string::npos&&json.find("\"strikeAgeMs\":250")!=std::string::npos&&
          json.find("\"firstSiblingAgeMs\":125")!=std::string::npos&&json.find("\"lastPublicationAgeMs\":40")!=std::string::npos,
          "the existing physical-hit history carries each hit and its actual ages");
    pf::HitFrame h{};h.players.scope=scope;h.id=26;h.runnerPair=pair;h.contactAtHit=&partial;
    Check(pf::activeHit.Prepare(),"diagnostic fixture hit fiber");
    struct Probe {vr::OwnerContactDecision decision{};Id linked{},completed{},foreign{};};
    Probe probe{};auto& decision=probe.decision;decision.scope=scope;decision.pair=pair;
    pf::activeHit.Within(&h,[](void* raw){
        auto& record=*static_cast<Probe*>(raw);
        record.decision.gate="victim reaction missing";record.linked=pf::ContactSelectionInHit(record.decision);
        record.decision.gate="published";record.completed=pf::ContactSelectionInHit(record.decision);
        ++record.decision.pair.defender.id;record.foreign=pf::ContactSelectionInHit(record.decision);
    },&probe);
    Check(probe.linked==26&&probe.completed==26&&!probe.foreign&&match(partial.firstSelection,"victim reaction missing")&&
          match(partial.lastSelection,"published"),"nested decisions name the exact hit and preserve first and final outcomes");
    vr::OwnerContactDecisions decisions;decision.physicalHit=26;decisions.Add(decision);
    const auto trace=decisions.Json();
    Check(trace.find("\"physicalHit\":26")!=std::string::npos&&trace.find("\"gate\":\"published\"")!=std::string::npos,
          "independent selector rows disclose which hit actually contained a decision");
    std::puts("PASS r171 physical P2 runner hits record owner publication gates, native actions and ages");
}
}
