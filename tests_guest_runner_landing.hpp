#pragma once
#include "tests_runner_contacts.hpp"

namespace guest_runner_landing_tests {
using namespace r93_contact_tests;
constexpr Id Up=0xbcb3723ffe2af5a5ULL,UpStrike=0x5771dde51b8a3c62ULL,UpFollow=0x2fb0340edaf024f1ULL;
constexpr Id HostFlinch=0x9214a7b25ba05f8eULL,GuestFlinch=0xff227be817fa2385ULL;

struct Landing {
    r89_idle_runner::Fight fight;
    Id scope;
    ml::Move opening,strike,contact;
    Action nativeStrike,nativeFollow;
    Landing(Id host,Id guest,Id windup,Id hit,Id follow,Id reaction):
        fight(host,guest,windup),scope(fight.guest.scope),opening(fight.sent){
        strike=fight.Next(hit,200);
        contact=strike;contact.phase={windup,hit,2};contact.name=follow;contact.runnerReaction=reaction;
        Advertise(fight.guest,fight.host,contact,5);
        contact=Deliver(fight.host,fight.guest,contact,false);
        nativeStrike={22,hit,{41,1,5},9};nativeFollow={23,follow,{41,2,5},10};
    }
    void ReceiveStrike(){
        Check(fight.chain.Receive(scope,fight.pair,strike,fight.live)==vr::PhaseArrival::LetChain,"leave the host strike with the guest's ongoing windup");
    }
    void StartStrike(){
        Check(fight.chain.Observe(scope,opening.episode,fight.pair,fight.live,nativeStrike.lineage,nativeStrike),"guest naturally starts the same strike");
        fight.chain.Confirm([](const auto&,const auto&){});
        fight.chain.UpdateMirror(scope,fight.mirror);
        Check(fight.mirror.stage==1&&fight.mirror.action==nativeStrike,"only the observed strike advances the guest mirror");
    }
    ml::Move NativeContact(Id reaction){
        Action player{24,reaction,nativeFollow.lineage,12};
        vr::RunnerContact witness;
        Check(!witness.Observe(scope,fight.pair,nativeStrike,player.lineage,player,1000)&&
              witness.Observe(scope,fight.pair,nativeStrike,nativeFollow.lineage,nativeFollow,1000),"local contact requires both children of the guest's actual strike");
        ml::Move observed{};
        Check(fight.chain.ObserveContact(scope,fight.pair,nativeStrike,witness.follow,witness.reaction.name,&observed)&&
              observed.episode==opening.episode&&observed.phase==contact.phase&&observed.runnerReaction==reaction,
              "the guest records the actual standing reaction and follow-through for this enemy");
        return observed;
    }
    bool Leave(const Action& live){return fight.chain.LeaveContactToRunner(scope,fight.pair,fight.mirror,contact,live,1100);}
    void Confirm(){
        unsigned n{};
        fight.chain.Confirm([&](const auto& m,const auto& a){
            Check(ml::SameSignedMove(m,contact)&&a==nativeFollow,"confirm the runner follow without assigning a host flinch to the guest");++n;
        });
        fight.chain.UpdateMirror(scope,fight.mirror);
        Check(n==1&&fight.mirror.stage==2&&fight.mirror.action==nativeFollow,"positive native evidence advances the signed stage once");
        Check(Leave({}),"a repeated contact keeps the existing stage");
        fight.chain.Confirm([](const auto&,const auto&){throw std::runtime_error("duplicate native confirmation");});
    }
};
inline void Run(){
    // School: P2 still displayed the signed windup when P1 sent both hit branches.
    for(bool firstWasQueued:{true,false}){
        Landing school(114132,137992,Up,UpStrike,UpFollow,HostFlinch);
        if(firstWasQueued)school.ReceiveStrike();
        Check(school.Leave(school.fight.live),"School guest assigns the early contact to its own runner");
        auto& f=school.fight;
        Check(f.mirror.stage==0&&f.chain.local.size()==1&&f.chain.remote.size()==3&&
              f.chain.PendingFirstStrike(school.scope,f.mirror,1150),"early signed contact preserves the pending native strike");
        school.StartStrike();
        const auto seen=school.NativeContact(GuestFlinch);
        Check(seen.runnerReaction!=school.contact.runnerReaction,"School host and guest selected different actual flinches");
        school.Confirm();
        auto next=school.contact;next.name=r89_idle_runner::UpEnter;next.runnerReaction=0;
        next.phase={Up,UpFollow,3};next.serial++;
        Check(f.chain.TrackHostPhase(school.scope,f.pair,next,f.mirror,1200)&&
              f.chain.Receive(school.scope,f.pair,next,school.nativeFollow)==vr::PhaseArrival::LetChain,
              "next signed combo follows the guest's native landing without restarting the previous strike");
    }
    // Overlook: the local strike is already playing. Test both packet orders.
    for(bool localFirst:{false,true}){
        Landing overlook(324265,397649,0x68e865becaa27f24ULL,0x48726a7cd24c41cbULL,0xab0dbe977b723c5cULL,0xa419336ce991c1caULL);
        overlook.ReceiveStrike();overlook.StartStrike();
        if(localFirst)overlook.NativeContact(overlook.contact.runnerReaction);
        Check(overlook.Leave(localFirst?Action{}:overlook.nativeStrike),"the active or previously witnessed guest contact stays with its native runner");
        if(!localFirst)overlook.NativeContact(overlook.contact.runnerReaction);
        overlook.Confirm();
    }
    Landing control(114132,137992,Up,UpStrike,UpFollow,HostFlinch);
    control.ReceiveStrike();control.StartStrike();
    auto& f=control.fight;
    const auto eligible=[&](const vr::Pair& pair,const ml::Move& m,const vr::HostRoot& mirror,const Action& live,Id scope){
        auto copy=f.chain;return copy.LeaveContactToRunner(scope,pair,mirror,m,live,1100);
    };
    auto other=f.pair;++other.peer;auto closed=f.mirror;closed.closed=true;auto stale=control.contact;stale.serial=control.strike.serial;
    auto wrong=control.nativeStrike;++wrong.generation;auto later=control.contact;later.phase.index++;
    Check(!control.Leave({})&&!eligible(f.pair,control.contact,f.mirror,wrong,control.scope)&&
          !eligible(other,control.contact,f.mirror,control.nativeStrike,control.scope)&&
          !eligible(f.pair,control.contact,closed,control.nativeStrike,control.scope)&&
          !eligible(f.pair,stale,f.mirror,control.nativeStrike,control.scope)&&
          !eligible(f.pair,later,f.mirror,control.nativeStrike,control.scope)&&
          !eligible(f.pair,control.contact,f.mirror,control.nativeStrike,control.scope+1),"idle, reused actions, unrelated actors, wrong scope and signed phase do not claim a local landing");
    // Same direct playback as r105: a positively idle receiver is still able to display both signed children.
    Check(vr::CanStartRunnerContact({},control.nativeStrike,false,false)&&
          !vr::CanStartRunnerContact(control.nativeStrike,control.nativeStrike,false,false)&&
          vr::CanStartRunnerContact(control.nativeStrike,control.nativeStrike,false,true)&&
          vr::CanStartRunnerContact(control.nativeStrike,control.nativeStrike,true,false)&&
          !vr::CanStartRunnerContact(wrong,control.nativeStrike,true,true),
          "check the live runner again at playback if the guest became active after the first idle read");
    {
        auto mirror=f.mirror;
        vr::RunnerContact witness;vr::ContactPlayback alreadyPlayed;
        const Action player{24,HostFlinch,control.nativeFollow.lineage,12};
        witness.Observe(control.scope,f.pair,control.nativeStrike,player.lineage,player,1000);
        witness.Observe(control.scope,f.pair,control.nativeStrike,control.nativeFollow.lineage,control.nativeFollow,1000);
        unsigned starts{};
        Check(alreadyPlayed.Step(control.scope,f.pair,control.contact,mirror,witness,1050,
                  [&](Id,const auto&,const auto&){++starts;return vr::ContactStart{};})&&starts==0,
              "the guest can acknowledge both already-seen native children without starting another action");
    }
    vr::ContactPlayback playback;unsigned calls{};
    auto direct=[&](Id name,const auto&,const auto&){++calls;return vr::ContactStart{{60+calls,name,{94,calls,7},3},true,true};};
    Check(!playback.Step(control.scope,f.pair,control.contact,f.mirror,{},1100,direct)&&calls==1&&playback.reaction.name==HostFlinch&&
          playback.Step(control.scope,f.pair,control.contact,f.mirror,{},1116,direct)&&calls==2,"idle route plays the requested flinch and follow once each");
    Landing miss(114132,137992,Up,UpStrike,UpFollow,HostFlinch);
    miss.ReceiveStrike();miss.StartStrike();Check(miss.Leave(miss.nativeStrike),"guest runner owns its possible collision");
    auto end=miss.contact;end.ended=true;++end.serial;
    miss.fight.chain.TakeEnd(miss.scope,miss.fight.pair,end,miss.fight.mirror);
    Check(!miss.fight.chain.scope&&miss.fight.mirror.stage==1,"when the guest never lands, a signed ending cannot confirm a local hit");
    std::cout<<"PASS r106 School and Overlook guest-native runner contacts, differing flinches, idle and missed-hit controls\n";
}
}
