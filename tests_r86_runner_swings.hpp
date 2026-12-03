#pragma once
#include "tests_r85_standing_hold.hpp"
#include "src/guest_enemy_chain.hpp"

namespace r86_swing_tests {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
using vr::Id;

inline void Exercise(r21_enemy_evaluation_fixture::State& bodies){
    const auto runner=standalone::guest_combat::Identify(bodies.npc.address);
    const auto partner=standalone::guest_combat::Identify(bodies.partner.address);
    const vr::Pair pair{{5,1,2,standalone::enemy_segments::RunnerSpawner,runner.id,0},73,
                        runner,partner,bodies.npc.address,bodies.partner.address};
    const Id moves[][2]={
        {0xa660caf10af65bc3ULL,0x69544574eecbac3fULL},{0xc81ec7315a56e424ULL,0x5771dde51b8a3c62ULL},
        {0x7269f88a73286476ULL,0xb95b3c9ad7f94698ULL},{0x4f0fbf524eb5cc69ULL,0xdfa2ba6576015fd1ULL},
        {0x0ccc8fdff17e9f1fULL,0x48726a7cd24c41cbULL},{0x0677e62a24430d69ULL,0x48ebb3dfdceac2d1ULL},
        {vr::RunningSwingEntry,0xdfa2ba6576015fd1ULL},{0x47e83685417cb440ULL,0x69544574eecbac3fULL}};
    vr::History history{};
    for(const auto& names:moves){
        vr::HostRoot mirror{};unsigned starts{},ends{};
        const vr::Action windup{1024,names[0],{24,2,18}},strike{2048,names[1],{24,3,18}};
        auto current=windup;
        auto opening=ml::ActionOf(r42_root_tests::View(true),r42_root_tests::Link(true,1000),names[0],true,false);
        opening.episode=opening.serial=4;opening.spawner=pair.enemy.spawner;opening.ordinal=0;opening.hostId=runner.id;opening.guestId=73;
        auto submit=[&]{++starts;return vr::Submission{current,false};};
        auto read=[&]{return std::optional<vr::Action>{current};};
        auto cancel=[&](const vr::Action& a){Check(a.Matches(strike),"only this exact runner strike ends");++ends;return vr::EndResult::Ended;};
        mirror.Apply(6,opening,pair,submit,read,cancel);
        vr::Move next{};
        Check(vr::NextRunnerStrike(windup,strike)&&vr::AdvanceOwner(opening,windup,strike.lineage,strike,next),"a verified stock runner successor can be signed");
        next.serial=5;current=strike;
        auto checked=[&](const vr::Action& prior){Check(prior.Matches(windup),"the observer still owns the opening");return read();};
        auto other=next;++other.guestId;
        Check(!mirror.AgreeWithPlayingSwing(6,other,pair,checked),"another enemy cannot satisfy the strike");
        Check(!mirror.AgreeWithPlayingSwing(7,next,pair,checked),"old scopes cannot adopt a newer swing");
        ++current.lineage.id;
        Check(!mirror.AgreeWithPlayingSwing(6,next,pair,checked),"same name from another interaction is rejected");
        current=strike;
        Check(!mirror.AgreeWithPlayingSwing(6,next,pair,[](const auto&){return std::optional<vr::Action>{};}),"both body roles must be verified");
        Check(mirror.AgreeWithPlayingSwing(6,next,pair,checked),"adopt the exact local strike without restarting");
        Check(!mirror.AgreeWithPlayingSwing(6,next,pair,checked),"duplicate strikes are acknowledged only once");
        mirror.Apply(6,next,pair,submit,read,cancel);
        auto end=next;end.ended=true;++end.serial;
        mirror.Apply(6,end,pair,submit,read,cancel);mirror.Apply(6,end,pair,submit,read,cancel);
        Check(starts==1&&ends==1&&mirror.closed,"one opening and one final end preserve the complete swing");
        for(bool signedFirst:{false,true}){
            vr::GuestEnemyChain guest{};
            auto guestOpen=opening;guestOpen.hostId=pair.peer;guestOpen.guestId=runner.id;
            auto signedStrike=next;signedStrike.hostId=guestOpen.hostId;signedStrike.guestId=guestOpen.guestId;
            guest.Open(6,pair,guestOpen,windup);
            if(signedFirst){
                Check(guest.Receive(6,pair,signedStrike,windup)==vr::PhaseArrival::LetChain,"guest is still winding up when the host signs the strike");
            }else{
                Check(guest.Receive(6,pair,signedStrike,strike)==vr::PhaseArrival::Outside,"the normal guest path cannot confirm a strike that missed its callback");
            }
            unsigned confirmations{};
            auto confirm=[&](const vr::Move& received,const vr::Action& native){
                Check(received.name==names[1]&&native.Matches(strike),"guest counted the host's exact strike");
                ++confirmations;
            };
            auto wrong=signedStrike;++wrong.hostId;
            Check(!guest.AgreeWithPlayingSwing(6,pair,wrong,windup,strike,confirm),"a different host enemy cannot confirm the guest strike");
            wrong=signedStrike;wrong.ended=true;
            Check(!guest.AgreeWithPlayingSwing(6,pair,wrong,windup,strike,confirm),"a terminal report cannot manufacture the preceding strike");
            Check(guest.AgreeWithPlayingSwing(6,pair,signedStrike,windup,strike,confirm),"guest confirms an ongoing strike whether signed early or late");
            Check(!guest.AgreeWithPlayingSwing(6,pair,signedStrike,windup,strike,confirm)&&confirmations==1&&guest.agreed==1,
                  "a repeated poll or signed phase does not replay the swing");
            vr::HostRoot guestMirror{};current=windup;guestMirror.Apply(6,guestOpen,pair,submit,read,cancel);
            guest.UpdateMirror(6,guestMirror);
            Check(guestMirror.stage==1&&guestMirror.action.Matches(strike),"the guest keeps the native strike through the later end");
        }
        history.Note(next,"host-phase",r42_root_tests::Link(true,1000),0,"runner already playing this signed strike",next.name);
    }
    auto noise=r42_root_tests::Move(true,ml::StandingStruggle);
    for(unsigned i=0;i<90;++i)history.Note(noise,"grab",r42_root_tests::Link(true,1000));
    const auto ordinary=history.Json(vr::HistoryKind::Ordinary);
    Check(ordinary.find("host-phase")!=std::string::npos&&ordinary.find("\"event\":\"grab\"")==std::string::npos&&
          ordinary.find("\"tick\":")!=std::string::npos,"the swing history retains local time and survives standing grabs");
    std::cout<<"PASS r86 six idle runner swings and both recorded running entries, late local strike, duplicate, target and scope controls\n";
    std::cout<<"PASS r86 guest observer confirms a native strike before and after the host signs it, with one confirmation\n";
}
inline void Units(){r21_enemy_evaluation_fixture::NativeBoundary(&Exercise);}
}
