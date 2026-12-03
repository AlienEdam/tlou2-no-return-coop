#pragma once
#include "tests_r161_signed_finisher.hpp"
namespace r181_tests {
inline void Run(){
    using namespace signed_finisher_tests;
    Fixture f;NativeLease route(f,true);
    contact_frame_tests::SetInfected(f);
    const pd::Pair pair{{route.link.run,route.link.encounter,4,8410816843716098218ULL,enemyId,0},
                        enemyId+3000,f.proof.player,f.proof.enemy,f.actor,Address(f.enemy)};
    constexpr Id wrong=11839083596165792270ULL;
    SelectedAction storage;
    storage.Set(f,pair,wrong,1,51,false);
    Put(Address(storage.definition)+0x10,nr_runner::Sid("melee-player-finisher-with-intro"));
    vr::OpeningAction chosen{};chosen.definition=Address(storage.definition);chosen.actors[0]=f.replica.handle;chosen.actors[1]=f.enemyHandle;
    melee::Move wanted{};wanted.name=signedIntro;wanted.serial=5;wanted.episode=3;wanted.witnessedPair=true;
    const auto block=[&](bool pending=true){return pd::CompetingIntroDescriptor(&chosen,wanted,pair,[&]{return pending;});};
    Require(!melee::PlayerMeleeName(wrong)&&block(),"uncatalogued stock intro for the exact signed live pair is blocked");
    Require(!block(false),"expired or consumed stage releases native selection");
    wanted.name=wrong;Require(!block(),"owner's selected intro is permitted");wanted.name=signedIntro;
    chosen.actors[1]=f.physical.handle;Require(!block(),"physical player's fight keeps its intro");
    chosen.actors[1]=f.enemyHandle;chosen.actors[0]=f.physical.handle;Require(!block(),"physical player keeps every native choice");
    melee::Messages ownerStream(melee::Stream::PlayerDodges),observerStream(melee::Stream::PlayerDodges);
    auto observer=route.link;observer.host=true;auto sender=observer;sender.host=false;
    const Id now=sender.at,scope=f.scope;
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto mac=sign(bytes);return std::equal(tag.begin(),tag.end(),mac.begin(),mac.end());};
    const auto receive=[&](auto bytes){return observerStream.Receive(bytes,observer,scope,now,verify);};
    auto pending=wanted;pending.serial=pending.episode=0;pending.spawner=pair.enemy.spawner;pending.hostId=pair.enemy.id;pending.guestId=pair.peer;
    Require(ownerStream.Publish(scope,now,pending)!=0,"owner may publish its witnessed chest intro");
    ownerStream.Send(sender,scope,now,sign,receive);melee::Move consumed{};
    Require(observerStream.Take(scope,now,consumed)&&observerStream.PendingPlayerStage(scope,now)==consumed&&
            !observerStream.PendingPlayerStage(scope,now+501),"taken but unplayed stage remains pending only inside its original deadline");
    observerStream.FinishPlayerStage(scope,consumed.serial+1);
    Require(observerStream.PendingPlayerStage(scope,now)==consumed,"unrelated completion cannot clear newer pending work");
    observerStream.FinishPlayerStage(scope,consumed.serial);
    Require(!observerStream.PendingPlayerStage(scope,now),"resolved stage immediately releases local stock selection");
    std::puts("PASS r181 competing stock player-only finisher intro waits for the signed live pair");
}
}
