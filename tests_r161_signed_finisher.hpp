#pragma once
#include "tests_r134_playing_finisher.hpp"
#include "tests_r133_contact_frames.hpp"

namespace signed_finisher_tests {
using namespace playing_finisher_tests;
constexpr Id signedIntro=nr_runner::Sid("switchblade-chest-finisher");
constexpr Id signedFinish=nr_runner::Sid("switchblade-chest-finisher-sync");
constexpr Id foreignIntro=nr_runner::Sid("switchblade-inf-head-stab-stun-finisher");
constexpr Id flinch=nr_runner::Sid("infected-hr-left-horizontal-d");

inline void Check(bool ownerHost){
    Fixture f;NativeLease route(f,!ownerHost);
    contact_frame_tests::SetInfected(f);
    const auto enemy=Address(f.enemy);
    const Id peer=enemyId+3000;
    const pd::Pair pair{{route.link.run,route.link.encounter,4,8410816843716098218ULL,enemyId,0},
                         peer,f.proof.player,f.proof.enemy,f.actor,enemy};
    SelectedAction foreignStorage,introStorage,finishStorage;
    const auto foreign=foreignStorage.Set(f,pair,foreignIntro,1,51,false);
    const auto intro=introStorage.Set(f,pair,signedIntro,2,52,false);
    const auto finish=finishStorage.Set(f,pair,signedFinish,3,53,true);
    const auto kind=nr_runner::Sid("melee-player-finisher-with-intro");
    Put(Address(foreignStorage.definition)+0x10,kind);Put(Address(introStorage.definition)+0x10,kind);
    Put(Address(finishStorage.definition)+0x10,Id{0x48ffce15e363641bULL});

    vr::OpeningAction selected{};
    selected.definition=Address(foreignStorage.definition);selected.actors[0]=f.replica.handle;selected.actors[1]=f.enemyHandle;
    const auto allowed=[&]{return pd::DeferInfectedFinisher(&selected,pair,[]{return true;});};
    Require(allowed(),"paired replica continuation defers the unrequested r159 intro");
    selected.actors[1]={};
    Require(allowed(),"the verified parent names the target of a player-only intro");
    selected.actors[0]=f.physical.handle;
    Require(!allowed(),"the local physical player keeps its own finisher choice");
    selected.actors[0]=f.replica.handle;selected.actors[1]=f.physical.handle;
    Require(!allowed(),"a different target does not qualify for the replica continuation guard");
    selected.actors[1]=f.enemyHandle;
    Require(!pd::DeferInfectedFinisher(&selected,pair,[]{return false;}),"an unbound pair cannot authorize a continuation change");
    selected.definition=Address(finishStorage.definition);
    Require(allowed(),"an unsigned continuation cannot start the final stage either");

    melee::Move incoming{};incoming.name=flinch;incoming.phase.index=7;
    Require(!pd::CompetingFinisher(foreign,incoming),"the signed defender-only flinch remains eligible");
    incoming.name=signedIntro;
    Require(pd::CompetingFinisher(foreign,incoming),"a different live intro blocks a second finisher");
    incoming.name=signedFinish;incoming.phase.previous=intro.name;
    Require(!pd::CompetingFinisher(intro,incoming)&&pd::CompetingFinisher(foreign,incoming),
            "the signed final can continue its own intro and cannot follow the different stock intro");
    Require(!pd::CompetingFinisher(finish,incoming),"matching live finals use existing readback");
}

inline void Run(){
    for(bool host:{false,true})Check(host);
    std::puts("PASS r161 signed infected finishers and duplicate prevention on both observer roles");
}
}
