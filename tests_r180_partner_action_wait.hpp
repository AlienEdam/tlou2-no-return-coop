#pragma once
#include "tests_r169_signed_flinch.hpp"
namespace r180_tests {
using namespace provisional_flinch_tests;
inline void Exercise(bool host,unsigned phase){
    Fixture f;NativeLease route(f,host);
    const auto enemy=Address(f.enemy);
    const Id id=8419395286976064213ULL;
    pd::Pair pair{{route.link.run,route.link.encounter,4,8410816843716098218ULL,id,2},id,
                  f.proof.player,{f.enemyHandle,id},f.actor,enemy};
    pd::Action current{40,16423767541805348119ULL,{},78660};
    std::array<pd::mem::Handle,4> roles{pair.attacker.handle};
    Reading read{current.name,pair.attacker.id,0,true};
    Require(pd::SolePartnerAttacker(pair,read,current,roles),"75.0 actor-only partner is a blocker");
    roles[2]=pair.defender.handle;
    Require(!pd::SolePartnerAttacker(pair,read,current,roles),"another native participant declines the actor-only proof");
    vr::Pair reversed{pair.enemy,pair.peer,pair.defender,pair.attacker,enemy,f.actor};
    vr::CopiedContact contact{52,reversed,{}, {}, {71,2250216648153331687ULL,{},63}};
    Require(pd::SignedContactOnPartner(contact,52,pair,contact.follow),"37.2 partner holds the exact signed branch from the reversed pair");
    auto reused=contact.follow;++reused.generation;
    Require(!pd::SignedContactOnPartner(contact,52,pair,reused)&&!pd::SignedContactOnPartner(contact,53,pair,contact.follow),
            "reused contact allocation and another encounter cannot claim the partner");
    auto move=Opening(0);move.witnessedPair=true;move.episode=75;move.serial=75;
    move.spawner=pair.enemy.spawner;move.hostId=move.guestId=id;move.ordinal=2;move.name=5450999780754023009ULL;
    pd::Mirror mirror{52,move.episode};mirror.pair=pair;
    if(phase){
        mirror.last=move;--mirror.last.serial;
        move.phase={move.name,move.name,1};move.name=6718723743053772015ULL;
    }
    pd::Replay request{route.link,52,move,pair};request.receivedAt=100;request.afterPartnerWait=true;
    pd::FlinchRoot root{};vr::StageChecks checks{};const char* why=nullptr;
    pd::Occupancy occupancy=pd::Occupancy::AwaitRelease;
    unsigned calls=0;Id now=125;bool confirmed=false;
    auto pump=[&]{return mirror.PlayerMelee(52,now,move,pair,[]{return std::optional(pd::Action{});},
        [&]{return occupancy;},[](const auto&){return false;},
        [&](const pd::Action&){++calls;request.acceptedAt=now;return vr::Submission{{92,move.name,{},13},false};},
        [&]{return now;},nullptr,nullptr,&why,false,nullptr,[&](auto& start,bool){
            return pd::PlayStalledStage(mirror,request,root,why,checks,[]{return static_cast<const char*>(nullptr);},
                                        start,[&](const auto&){return confirmed;},[&]{return now;});
        },true);};
    Require(pump()==pd::Result::Wait&&!calls,"live partner action is never cut");
    occupancy=pd::Occupancy::Ready;now=399;
    Require(pump()==pd::Result::Wait&&calls==1,"release submits once and waits for native readback");
    confirmed=true;now=598;
    Require(pump()==(phase?pd::Result::FreshPhase:pd::Result::Started)&&calls==1&&mirror.accepted.name==move.name,
            "guarded opening or successor confirmed inside the original deadline");
    if(!phase)Require(mirror.endRoot==mirror.accepted,"opening remains available to its normal signed END");
    auto older=mirror;older.accepted.generation=0;auto next=move;next.phase={};next.name=5450999780754023009ULL;++next.episode;++next.serial;
    Require(std::string_view(pd::PriorOpeningFailure(older,52,next,pair))=="prior native allocation or generation missing",
            "first missing proof recorded before an END can run");
}
inline void Run(){
    for(bool host:{false,true})for(unsigned phase:{0u,1u})Exercise(host,phase);
    std::puts("PASS r180 verified partner actions release before a current signed root and prior END proofs are recorded");
}
}
