#pragma once
#include "tests_physical_infected_melee.hpp"
#include "tests_r42_victim_roots.hpp"

namespace guest_runner_position_tests {
using namespace physical_infected_melee_tests;
using RunnerScene=physical_infected_melee_tests::Scene;
namespace gp=standalone::runner_guest_position;
using Stage=gp::Action;
inline constexpr std::array<float,3> localOpening{400.579468f,1.752658f,233.371414f},hostOpening{400.873840f,1.741606f,237.106110f};
inline constexpr std::array<float,3> localStrike{402.823486f,1.742709f,235.013397f},hostStrike{402.786957f,1.741556f,236.171570f};
inline gp::Pose BodyAt(std::array<float,3> p){return gp::ToPose({p});}

struct Native : r42_root_tests::Game {
    RunnerScene& scene;nr_enemy::Channel stream;nr_enemy::Signer auth{encounter_join::Digest{4,15,93}};
    gp::Follow follow;gp::Step last{};
    Id frame{};unsigned calls{},writes{};bool interrupt{};
    explicit Native(RunnerScene& s):scene(s){binding=s.track.binding;}
    nr_enemy::Reading Read(Id id,const nr_enemy::Binding& expected={}){
        auto r=r42_root_tests::Game::Read(id,expected);
        if(r.valid){
            const auto pose=scene.npc.Position();
            r.pose={{pose.position[0],pose.position[1],pose.position[2]},pose.rotation};
        }
        return r;
    }
    void FollowGuestRunner(const nr_enemy::Link& link,const nr_enemy::View& view,Id now){
        Require(!controlled&&!protectedBody,"the position callback must run after ordinary AI restoration");
        ++calls;
        const auto probe=[&](gp::Pose& current){
            current=scene.npc.Position();
            return draw::IndependentRunner(scene.body,binding.id,binding.generation);
        };
        const auto commit=[&](const gp::Pose& before,const gp::Pose& desired,Stage stage){
            if(interrupt){scene.f.Rows(true);scene.NpcAction(scene.PlayerAction());}
            gp::Pose current{};
            if(probe(current)!=stage||!en::RootMatches(current,before))return false;
            ++writes;Actor::Write(scene.npc.body.data(),&desired);return en::RootMatches(scene.npc.Position(),desired);
        };
        last=follow.Apply(link,view,binding,scene.scope,frame,now,stream.IncomingFor(view.key.spawner,view.key.occurrence),probe,commit);
    }
};
inline void Run(){
    RunnerScene s;Native game(s);r42_root_tests::Book book;
    book.v.key.spawner=standalone::runner_swing::Spawner;book.v.key.id=game.binding.id;
    auto group=std::make_unique<nr_enemy::Group>();Id now=1000,serial{};auto goal=hostOpening;
    auto tick=[&](bool send=true,bool paused=false){
        now+=50;++game.frame;book.v.sampled=now;
        auto link=r42_root_tests::Link(false,now);game.stream.LinkState(link);
        if(send){
            nr_enemy::Sample sample{};
            sample.sequence=++serial;sample.spawner=book.v.key.spawner;sample.look=game.binding.look;
            sample.poseReady=true;sample.capturedUs=static_cast<std::uint32_t>(now*1000);sample.pose.position=goal;
            nr_enemy::Packet message{nr_enemy::Kind::Observation,true,link.hostBoot,link.joinBoot,serial,link.run,link.encounter,sample};
            nr_enemy::Packet checked{};auto wire=game.auth.Sign(message);
            Require(game.auth.Read(wire,checked)&&game.stream.Receive(checked,now),"signed host motion");
            wire.back()^=1u;Require(!game.auth.Read(wire,checked),"changed source packet");
        }
        group->Tick(link,book,game.stream,now,false,true,paused,true,game,true,true,true);
    };
    s.f.Rows(false);s.NpcAction({});
    const auto opening=BodyAt(localOpening);Actor::Write(s.npc.body.data(),&opening);
    tick();Require(group->ownedCount==1&&!game.calls,"ordinary leased path starts alone");
    game.interested=true;game.refuseRestore=true;tick();
    Require(group->ownedCount==1&&!game.calls,"failed AI restoration retains ownership");
    tick();Require(!group->ownedCount&&game.calls==1&&!game.writes,"newly restored AI takes one baseline");
    const auto measured=standalone::enemy_roots::Distance(s.npc.Position(),BodyAt(goal));
    float peak{};
    for(unsigned i=0;i<12;++i){
        const auto prev=s.npc.Position();tick();
        peak=(std::max)(peak,standalone::enemy_roots::Distance(prev,s.npc.Position()));
    }
    const auto remaining=standalone::enemy_roots::Distance(s.npc.Position(),BodyAt(goal));
    Require(measured>3.74f&&measured<3.75f&&remaining<.001f&&peak<=.651f&&game.writes&&
            game.last.action==Stage::Chase&&!group->ownedCount,"r121 opening closes with native AI in bounded steps");

    // Each endpoint is measured. The intermediate host packets are held constant in this replay.
    goal=hostStrike;const auto strike=BodyAt(localStrike);Actor::Write(s.npc.body.data(),&strike);
    s.f.SetAction(standalone::runner_swing::RunnerSwings[2].strike,rootLineage);s.NpcAction(s.PlayerAction());
    const auto strikeGap=standalone::enemy_roots::Distance(s.npc.Position(),BodyAt(goal));
    for(unsigned i=0;i<5;++i)tick();
    Require(game.last.action==Stage::Swing&&strikeGap>1.15f&&strikeGap<1.17f&&
            standalone::enemy_roots::Distance(s.npc.Position(),BodyAt(goal))<.001f,"independent runner strike closes the measured separation");

    const auto count=game.writes;
    goal[0]+=.8f;game.interrupt=true;tick();game.interrupt=false;
    Require(game.writes==count&&game.last.outcome==gp::Outcome::Refused,"two-character action acquired before write");
    for(unsigned seat:{0u,1u}){
        s.Performer(seat);s.f.Rows(true);tick();
        Require(game.last.outcome==gp::Outcome::Protected&&game.writes==count,"either player's actual paired action owns the runner");
    }
    s.Performer(0);s.f.Rows(false);s.f.SetAction(flinch,rootLineage);tick();
    Require(game.last.outcome==gp::Outcome::Protected&&game.writes==count,"defender-only flinch yields world placement");
    s.f.SetAction(finish,rootLineage);tick();
    Require(game.last.outcome==gp::Outcome::Protected&&game.writes==count,"native finisher owns placement");
    Put(Address(s.npcController)+0x18,mem::Handle{1,17});tick();
    Require(game.last.outcome==gp::Outcome::UnknownAction&&game.writes==count,"unreadable controller refuses placement");
    s.NpcAction({});tick();Require(game.writes==count,"handback takes a fresh native baseline");
    tick();Require(game.writes==count+1,"handback resumes following");
    const auto calls=game.calls;tick(true,true);Require(game.calls==calls,"paused group skips guest presenter");
    tick();Require(game.writes==count+1,"resume cannot accumulate pause time");
    now+=350;tick(false);Require(game.last.outcome==gp::Outcome::Waiting,"stale sample releases placement");
    game.interested=false;tick();Require(group->ownedCount==1,"lease reacquires after close-range target handoff");
    const auto v=book.v;auto link=r42_root_tests::Link(false,now);const auto sample=*game.stream.IncomingFor(v.key.spawner,0);
    auto wrong=sample;++wrong.occurrence;Require(!gp::Source(wrong,link,v.key,now),"interleaved runner cannot supply placement");
    wrong=sample;++wrong.joinBoot;Require(!gp::Source(wrong,link,v.key,now),"earlier guest cannot supply placement");
    link.host=true;Require(!gp::Source(sample,link,v.key,now),"host never follows guest NPC");
    std::printf("PASS r123 guest AI runner positions, r121 fixed-target replay %.4f to %.4f m, strike %.4f m, largest step %.4f m\n",
                measured,remaining,strikeGap,peak);
}
}
