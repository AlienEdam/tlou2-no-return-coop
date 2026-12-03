#pragma once
#include "tests_r123_guest_runner_position.hpp"
#include "infected_position_recovery.hpp"

namespace infected_recovery_tests {
using namespace guest_runner_position_tests;
namespace rr=standalone::infected_recovery;
using Decision=rr::Decision;
inline constexpr std::array<float,3> OverlookLocal{142.87f,68.47f,-64.55f},OverlookHost{142.81f,65.83f,-66.02f};
inline void Run(){
    RunnerScene s;
    const auto b=s.track.binding;
    nr_enemy::View view{};view.key={1,1,1,standalone::runner_swing::Spawner,b.id,0};
    view.peerId=s.track.peerId;view.alive=view.peerAlive=view.paired=true;
    nr_enemy::Link link{81,82,1,1,1000,true,false,true};
    rr::Sweep sweep;
    Require(!sweep.Due(true,link,1,1000)&&!sweep.Due(true,link,1,1250)&&sweep.Due(true,link,1,1251),"250 ms sweep boundary");
    Require(!sweep.Due(false,link,1,1252)&&!sweep.Due(true,link,1,1253),"resume takes a new baseline");
    link.at=1600;Require(!sweep.Due(true,link,2,1600),"encounter change restarts the sweep");
    link.host=true;Require(!sweep.Due(true,link,2,1860),"host never runs the guest sweep");link.host=false;

    nr_enemy::Channel stream;nr_enemy::Signer auth{encounter_join::Digest{3,19,4}};
    rr::BindingHistory history{};
    Id now=2000,serial{},frame{};
    bool owned=false,interrupt=false,replacePacket=false;
    unsigned writes{},delay{};
    std::array<float,3> goal=OverlookHost;
    const auto place=[&](std::array<float,3> p){const auto pose=BodyAt(p);Actor::Write(s.npc.body.data(),&pose);};
    const auto sample=[&](unsigned age){
        nr_enemy::Sample packet{};packet.sequence=++serial;packet.spawner=view.key.spawner;packet.occurrence=view.key.occurrence;
        packet.look=b.look;packet.poseReady=true;packet.pose.position=goal;packet.age=age;packet.capturedUs=static_cast<std::uint32_t>(1000000+serial*50000);
        nr_enemy::Packet msg{nr_enemy::Kind::Observation,true,link.hostBoot,link.joinBoot,serial,link.run,link.encounter,packet},decoded{};
        auto wire=auth.Sign(msg);Require(auth.Read(wire,decoded)&&stream.Receive(decoded,now),"current signed host root reaches the channel");
        Require(!stream.Receive(decoded,now),"duplicate cannot renew sender age");
        wire.back()^=1;Require(!auth.Read(wire,decoded),"modified host root rejected");
    };
    const auto tick=[&](unsigned age,bool send=true){
        now+=50;link.at=now;stream.LinkState(link);
        history.Observe(view,b,link,s.scope,++frame,now,owned);
        if(send)sample(age);
        const auto motion=gp::Follow::ReadForPlacement(stream,view.key,[&]{return now;});
        unsigned reads{};
        const auto read=[&](gp::Pose& p){
            if(++reads==2&&interrupt){s.f.Rows(true);s.NpcAction(s.PlayerAction());}
            p=s.npc.Position();return draw::IndependentRunner(s.body,b.id,b.generation);
        };
        const auto latest=[&](const nr_enemy::Sample& expected){
            if(replacePacket)sample(0);
            const auto current=stream.IncomingFor(view.key.spawner,view.key.occurrence);
            return current&&current->sequence==expected.sequence;
        };
        const auto write=[&](const gp::Pose& dest,gp::Pose& observed){
            Actor::Write(s.npc.body.data(),&dest);observed=s.npc.Position();++writes;
            return en::RootMatches(observed,dest);
        };
        return rr::Check(history,motion,link,view.key,read,latest,write,[&]{return now+delay;});
    };
    s.f.Rows(false);s.NpcAction({});place(OverlookLocal);
    auto first=tick(31);Require(first.decision==Decision::NoSource,"root predating binding is rejected");
    auto corrected=tick(31);
    Require(corrected.decision==Decision::Recovered&&corrected.stage==gp::Action::Chase&&corrected.age==31&&writes==1&&
            en::RootMatches(corrected.after,BodyAt(OverlookHost)),"measured three-axis Overlook discrepancy closes on verified native body");
    Require(tick(31).decision==Decision::Near&&writes==1,"subsequent identical root stays put");
    goal={0,0,0};place({0,1.999f,0});
    Require(tick(0).decision==Decision::Near,"1.999 metre gap is in range");
    place({0,2,0});Require(tick(0).decision==Decision::Recovered,"2 metre gap is eligible");
    goal=OverlookHost;place(OverlookLocal);s.f.SetAction(standalone::runner_swing::RunnerSwings[2].strike,rootLineage);
    s.NpcAction(s.PlayerAction());
    auto strike=tick(0);Require(strike.decision==Decision::Recovered&&strike.stage==gp::Action::Swing,"ordinary independent swing can align");
    for(unsigned seat:{0u,1u}){
        s.Performer(seat);s.f.Rows(true);s.f.SetAction(finish,rootLineage);s.NpcAction(s.PlayerAction());place(OverlookLocal);
        Require(tick(0).decision==Decision::Protected&&en::RootMatches(s.npc.Position(),BodyAt(OverlookLocal)),"physical and partner finisher own the body");
        s.f.SetAction(standalone::runner_swing::RunnerSwings[2].strike,rootLineage);
        Require(tick(0).decision==Decision::Protected,"a live player participant protects even a recognized swing name");
        s.f.Rows(false);s.NpcAction({});
        Require(tick(0).decision==Decision::Recovered,"released native body can follow the host");
    }
    place(OverlookLocal);interrupt=true;
    Require(tick(0).decision==Decision::Changed,"move acquired between selection and commit");
    interrupt=false;s.f.Rows(false);s.NpcAction({});replacePacket=true;
    Require(tick(0).decision==Decision::Changed,"a newer signed sample wins before commit");replacePacket=false;
    delay=301;Require(tick(100).decision==Decision::Changed,"401 ms at write is expired");
    delay=300;Require(tick(100).decision==Decision::Recovered,"400 ms at write is eligible");delay=0;
    place(OverlookLocal);Require(tick(401).decision==Decision::NoSource,"old pose declined at read");
    owned=true;Require(tick(0,false).decision==Decision::NoSource,"source from before a lease transition cannot reposition the new binding");
    Require(tick(0).decision==Decision::Recovered,"fresh host root after lease acquisition");
    ++frame;place(OverlookLocal);Require(tick(0,false).decision==Decision::NoSource,"skipped script pass requires post-resume source");
    ++link.encounter;Require(tick(0,false).decision==Decision::NoSource,"new encounter rejects previous sample");

    view.key.spawner=standalone::stalker_swings::Spawner;view.key.encounter=link.encounter;
    s.f.Rows(false);s.NpcAction({});place(OverlookLocal);
    Require(tick(0).decision==Decision::Recovered,"stalker with no melee can recover a positional discrepancy");
    s.f.SetAction(standalone::stalker_swings::LeftAcross.strike,rootLineage);s.NpcAction(s.PlayerAction());place(OverlookLocal);
    Require(tick(0).decision==Decision::Protected,"active stalker melee keeps native placement");
    s.f.SetAction(standalone::runner_swing::RunnerSwings[2].strike,rootLineage);
    Require(tick(0).decision==Decision::Protected,"runner solo-swing exception cannot leak to a stalker");
    s.NpcAction({});view.key.spawner=911;
    Require(tick(0).decision==Decision::NoSource,"other enemy spawners stay outside the correction");

    standalone::enemy_roots::Follow render{};
    const auto restored=BodyAt(OverlookHost), displaced=BodyAt(OverlookLocal);
    render.Recovered(restored,2000,1005000);gp::Pose shown{};
    Require(!render.AcceptsSource(1004999,2016,true)&&render.Missing(displaced,2016,shown,true)&&en::RootMatches(shown,restored),
            "leased draw holds the verified correction across an older animation frame");
    auto moved=restored;moved.position[0]+=.10f;bool warped{};
    const auto next=render.Next(displaced,moved,{},2032,warped,true,1037000,true);
    Require(!warped&&en::RootMatches(next,moved),"fresh owner movement resumes from the recovered position");
    std::puts("PASS r138 stalker corrections between melee actions and protected attack names");
    std::puts("PASS r138 runner correction from signed host position, held actors and overdue frames");
}
}
