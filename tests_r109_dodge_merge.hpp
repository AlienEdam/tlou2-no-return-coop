#pragma once
#include "tests_r108_dodge_targets.hpp"

namespace r109_dodge_merge_tests {
using namespace contextual_dodge_motion_tests;
namespace vr=standalone::victim_roots;
inline void OneRole(bool guest,bool expire){
    Fixture f;NativeLease native(f,guest);
    constexpr Id opening=0x63f0325b7dbeb59bULL; // r108 signed episode 38
    constexpr Id reaction=0xd02b61ee2930108eULL;  // infected-hr-left-horizontal-d
    constexpr Id strike=0x66603d9b9e830584ULL;    // switchblade-dodge-back-attack-1-hit-inf
    r98_dodge_targets::StockAction stock{f,opening};stock.Select();
    auto& mirror=replay::mirror;mirror={};const auto now=GetTickCount64();
    const replay::Pair pair{{},enemyId,f.proof.player,f.proof.enemy,f.actor,Address(f.enemy)};
    const auto maintain=[&]{replay::MaintainObserver(native.link,now,[&](const auto& p){return p==pair;},
        [&](const auto& p){return stock.Read(p);},[](const auto&){return replay::Occupancy::Ready;},
        [](const auto&,const auto&){return false;},[](const auto&,const auto&){return false;});};
    SignedMoves(native.link,f.scope,!guest,[&](const auto& exchange,const auto&){
        auto first=Opening(0);first.name=opening;first.witnessedPair=true;first=exchange(first);
        unsigned starts=0,victimReads=0;bool available=true,recognized=false;
        const auto apply=[&](const melee::Move& move){
            return mirror.PlayerMelee(f.scope,now,move,pair,[&]{return stock.Read(pair);},
                [&]{return available?replay::Occupancy::Ready:replay::Occupancy::Unknown;},[](const auto&){return true;},
                [&](const auto&){++starts;return vr::Submission{f.proof.action,false};},[&]{return now;},&dodge::Clear,[&]{
                    ++victimReads;auto child=rootLineage;++child.step;
                    return recognized?replay::Action{Address(f.childAction),move.name,child,actionGeneration+1}:replay::Action{};
                });
        };
        Require(apply(first)==replay::Result::Started,"r109 starts the signed evasion");
        maintain();Put(Address(f.action)+0x1128,f.enemyHandle);Put(Address(f.action)+0x1118,mem::Handle{});
        maintain();const auto access=owner::Access(f.actor,now);
        Require(access.dodge.participants==dodge::Participants::IndependentSolo,"V5 detached target proof is live on r109");
        f.Place({{4,1,2},{0,0,0,1}},access,now);
        auto next=first;next.name=reaction;next.phase={opening,opening,1};next=exchange(next);
        auto foreign=pair;foreign.peer+=1;
        Require(!mirror.ExpireWitnessedPhase(f.scope,next,foreign)&&f.Selected(),"a foreign pair cannot expire the current solo root");
        if(expire){
            available=false;Require(apply(next)==replay::Result::Wait&&!f.Selected(),"valid pending flinch drops the player root before the native start");
            Require(mirror.ExpireWitnessedPhase(f.scope,next,pair),"the exact unplayed infected stage advances its signed sequence");
            Require(!mirror.ExpireWitnessedPhase(f.scope,next,pair)&&!mirror.signedEvasionAt,"duplicate expiration cannot reopen the evasion");
        }else{
            recognized=true;Require(apply(next)==replay::Result::VictimReacting&&starts==1&&victimReads==1,
                                    "an actual flinch on the selected victim consumes the stage without restarting the player");
            Require(!f.Selected()&&mirror.lastVictimReaction.name==reaction&&!mirror.signedEvasionAt,
                    "the accepted victim reaction owns the transition and retires the solo evasion");
        }
        available=true;maintain();Require(owner::Mode(f.actor,now)==owner::RootMode::Blocked,"expired or accepted flinch cannot reacquire the old dodge root");
        auto hit=next;hit.name=strike;hit.phase={opening,reaction,2};hit=exchange(hit);
        Require(mirror.IsNextWitnessed(hit),"the true knife contact remains eligible after the flinch");
        Require(!mirror.SoloEvasion(f.proof.action,now),"the late native dodge cannot own a registered strike");
    });
}
inline void Run(){
    for(bool guest:{false,true}){OneRole(guest,false);OneRole(guest,true);}
    std::puts("PASS r109 infected-hit and expired-stage handoffs revoke the V5 dodge on both observers");
}
}
