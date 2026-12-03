#pragma once
#include "tests_r123_guest_runner_position.hpp"

namespace runner_hit_position_tests {
using namespace guest_runner_position_tests;
namespace vr=standalone::victim_roots;
inline void Run(){
    RunnerScene runnerScene;
    Native game(runnerScene);
    constexpr Id now=1000;
    auto link=r42_root_tests::Link(false,now);
    r42_root_tests::Book roster;
    auto view=roster.v;
    view.key.spawner=standalone::runner_swing::Spawner;view.key.id=game.binding.id;
    const standalone::guest_combat::Actor runner{runnerScene.f.enemyHandle,game.binding.id};
    const vr::Pair attack{view.key,view.peerId,runnerScene.f.proof.player,runner,runnerScene.f.actor,runnerScene.body};
    nr_enemy::Sample sample{};
    sample.hostBoot=link.hostBoot;sample.joinBoot=link.joinBoot;sample.run=link.run;sample.encounter=link.encounter;
    sample.sequence=210;sample.spawner=view.key.spawner;sample.occurrence=view.key.occurrence;
    sample.look=game.binding.look;sample.poseReady=true;sample.received=now-19;sample.age=12;
    sample.pose.position={142.81f,65.83f,-66.02f};
    en::RecentRunnerCheck last{view.key,game.binding,runnerScene.scope,view.peerId,link.hostBoot,link.joinBoot,now-3,
                               {gp::Outcome::Protected,gp::Action::Engaged}};
    const auto read=[&](const vr::Pair& p){return en::MatchRunnerMotion(link,p,runnerScene.scope,now,view,sample,last);};
    const auto fromGuest=read(attack);
    Require(fromGuest&&fromGuest->checked&&fromGuest->age==31&&fromGuest->host==sample.pose.position&&
            fromGuest->checkAge==3&&fromGuest->last.outcome==gp::Outcome::Protected,
            "player hitting the runner sees the exact host observation and that runner's own movement decision");
    auto runnerAttacks=attack;
    std::swap(runnerAttacks.attacker,runnerAttacks.defender);std::swap(runnerAttacks.attackerBody,runnerAttacks.defenderBody);
    const auto fromRunner=read(runnerAttacks);
    Require(fromRunner&&fromRunner->checked&&fromRunner->host==fromGuest->host,"ordinary runner attack keeps its existing observation");

    for(unsigned seat:{0u,1u}){
        vr::SwingPositions bodies{};bodies.begin=bodies.end=now;bodies.seat=seat;
        bodies.enemy={142.87f,68.47f,-64.55f};bodies.player={143.f,68.47f,-65.f};bodies.hostRunner=fromGuest;
        const auto gap=standalone::enemy_roots::Distance(BodyAt(bodies.enemy),BodyAt(fromGuest->host));
        Require(std::abs(gap-3.0223f)<.001f,"Overlook's rounded coordinates give the recorded body to wire separation");
        standalone::r97_melee::Move move{};move.episode=1;move.serial=1;move.hostId=view.peerId;move.guestId=view.key.id;
        move.witnessedPair=true;move.spawner=view.key.spawner;move.ordinal=view.key.occurrence;
        move.name=nr_runner::Sid("infected-hr-back-center-c");
        vr::History history(true);history.Note(move,seat?"copy-transitioned":"owner-transitioned",link,0,nullptr,0,bodies);
        const auto text=history.Json();
        Require(text.find("\"guestRunnerAtPlayerMelee\"")!=std::string::npos&&text.find("\"meleeBodyPositions\"")!=std::string::npos&&
                text.find("\"ageMs\":31")!=std::string::npos&&text.find("\"guestAIResult\":\"native melee\"")!=std::string::npos,
                "guest owner and guest observer both retain the host position next to the measured native flinch");
    }
    auto different=attack;different.defender.id+=1;
    Require(!read(different),"unrelated target cannot supply the host sample");
    different=attack;different.attacker.id=game.binding.id;
    Require(!read(different),"an ambiguous role cannot supply an enemy");
    different=attack;++different.defender.handle.generation;
    Require(!read(different),"a reused actor allocation cannot supply the host sample");
    ++last.binding.generation;
    const auto withoutCheck=read(attack);
    Require(withoutCheck&&!withoutCheck->checked,"a fresh observation cannot inherit an older actor's movement decision");
    ++sample.occurrence;Require(!read(attack),"another spawn's frame omitted");--sample.occurrence;
    ++sample.hostBoot;Require(!read(attack),"earlier host session omitted");--sample.hostBoot;
    sample.received=now+1;Require(!read(attack),"a host observation received after the body read is ineligible");
    sample.received=now-139;Require(!read(attack),"a 151 ms old observation is omitted");
    sample.received=now-19;link.host=true;Require(!read(attack),"host does not report itself as a guest source");
    std::puts("PASS r127 runner host position at player melee on either guest seat, Overlook and stale binding controls");
}
}
