#pragma once
#include "enemy_motion_writers.hpp"
#include "runner_chase.hpp"
#include "../src/stalker_root_locator.hpp"

namespace stalker_root_tests {
using namespace guest_chase_tests;
namespace root=standalone::stalker_root;
inline constexpr xyz LanDraw{260.312653f,13.7607899f,-76.0688553f};
inline constexpr xyz PcStock{242.541931f,13.7607908f,-96.9906464f};
struct ReplayClock : enemy_motion_tests::ReplayRead {
    inline static Id tick{};
    static Id Uptime(){return tick;}
};

inline void Run(){
    ArchivedArchetypes();
    RunnerScene stalkerScene;
    const auto spawner=standalone::stalker_swings::Spawner;
    const auto view=PairRunner(GetTickCount64(),spawner);
    Put(stalkerScene.body+0xc0,runnerId);
    Put(Address(stalkerScene.f.enemyRow)+0x40,runnerId);
    stalkerScene.track.key=view.key;
    stalkerScene.track.binding.id=runnerId;
    stalkerScene.track.peerId=view.peerId;
    stalkerScene.track.rosterSlot=view.slot;
    stalkerScene.track.boundAt=GetTickCount64()-1000;
    stalkerScene.track.firstMotionSequence=2;
    stalkerScene.map=ea::Mapping(stalkerScene.track.binding,view.key,stalkerScene.scope,view.peerId);
    std::array<ea::Map,ea::Slots> maps{};
    maps[0]=stalkerScene.map;ea::MapActors(maps,1,false);
    Require(r52_native::Initialize(),"offline stock health predicate");
    const auto support=r52_native::Body(false,stalkerScene.scope,spawner,runnerId,view.peerId,0);
    std::uintptr_t table{},component{};
    Require(mem::Read(support.actor,table)&&mem::Read(support.actor+0x610,component)&&component,"live stock actor and health");
    ea::game=table-standalone::enemy_death::retail::Classes.front();
    Put(stalkerScene.body,table);Put(stalkerScene.body+0x610,component);r52_native::Health(true);
    standalone::tw_player_root_commit::Parent parent{};parent.pose.v[7]=1.f;Put(stalkerScene.body+0x100,parent);
    const auto commands=ea::nativeCommands.exchange(true),practice=native_join::practiceProfile.exchange(false);
    const auto allowed=native_join::shared.actorAllowed.exchange(true);
    static NavigationAction action;
    static en::ClickerPerformer performer;
    static bool attached;
    static unsigned freeReads,retireOnRead;
    action=NavigationAction::Chase;performer=en::ClickerPerformer::Free;attached=false;freeReads=retireOnRead=0;
    const auto oldAction=en::readNavigationAction.exchange(+[](std::uintptr_t,Id,std::uint32_t,Id){return action;});
    const auto oldPhysical=en::readPhysicalAction.exchange(+[](const ea::Map&){return en::SharedAction{attached,0};});
    const auto oldPerformer=en::readClickerPerformer.exchange(+[](const ea::Map&,unsigned){
        return ++freeReads==retireOnRead?en::ClickerPerformer::Committed:performer;
    });
    nr_enemy::Signer signer{encounter_join::Digest{19,8,11}};
    nr_enemy::Link link{hostBoot,guestBoot,view.key.run,view.key.encounter,GetTickCount64(),true,false,true};
    using Read=ReplayClock;
    Read::tick=link.at;
    Id serial=1;
    en::channel.Reset();en::channel.LinkState(link);
    const auto send=[&](nr_enemy::Packet packet){
        nr_enemy::Packet verified{};
        Require(signer.Read(signer.Sign(packet),verified)&&en::channel.Receive(verified,Read::tick),"signed host input");
    };
    nr_enemy::Packet offer{nr_enemy::Kind::Offer,true,hostBoot,guestBoot,serial,link.run,link.encounter};
    offer.capabilities=nr_enemy::CapAuthority;send(offer);
    const auto samples=[&](xyz wire,unsigned age=0){
        link.at=Read::tick;en::channel.LinkState(link);stalkerScene.track.observed=link.at;
        for(unsigned i=0;i<2;++i){
            nr_enemy::Sample s{};s.sequence=++serial;s.spawner=spawner;s.occurrence=view.key.occurrence;
            s.capturedUs=static_cast<std::uint32_t>(serial*16000);s.age=age;s.poseReady=true;
            s.pose.position=wire;s.pose.rotation={0,0,0,1};s.look=stalkerScene.map.look;
            send({nr_enemy::Kind::Observation,true,hostBoot,guestBoot,serial,link.run,link.encounter,s});
            stalkerScene.track.prior=stalkerScene.track.current;
            stalkerScene.track.current=*en::channel.IncomingFor(spawner,view.key.occurrence);
        }
        en::tracks[0]=stalkerScene.track;
    };
    const Id caller=mem::game+standalone::retail::motion_writer::RootLocalPoseReturn;
    namespace motion=standalone::enemy_motion;
    const motion::Room room{hostBoot,guestBoot,link.run,link.encounter};
    const auto instance=Address(stalkerScene.npc.instance),model=stalkerScene.body+0x200;
    Put(stalkerScene.body+0x1b0,model);
    const motion::Actor watched{room,spawner,view.peerId,runnerId,view.key.occurrence,stalkerScene.map.generation,
        2,false,stalkerScene.body,stalkerScene.map.handle,instance,model};
    auto& journal=motion::journal;
    journal.SetRoom(room);
    journal.Observe({watched,15229,1000000,LanDraw,{},16,true,true,LanDraw,LanDraw});
    Read::us=1016000;
    const auto submit=[&](const xyz& before,const xyz& proposal,Id site){
        auto input=BodyAt(proposal);
        input.rotation={0,.70710678f,0,.70710678f};
        const auto prior=BodyAt(before);
        stalkerScene.npc.Evaluated(prior);
        Actor::Write(stalkerScene.npc.body.data(),&prior);
        Read::frame=stalkerScene.render.frame;
        unsigned calls{};
        SetLastError(23);
        const auto result=root::Submit<Read>(stalkerScene.body,site,&input,[&](Id actor,const void* value){
            Require(GetLastError()==23&&actor==stalkerScene.body,"local pose setter receives stock caller state");
            const auto* pose=static_cast<const Pose*>(value);
            Require(pose->rotation==input.rotation&&pose->position[3]==input.position[3],"stock orientation and fourth lane");
            Actor::Write(reinterpret_cast<void*>(actor),pose);++calls;SetLastError(35);return Id{79};
        });
        Require(calls==1&&result==79&&GetLastError()==35,"one stock result and outgoing last error");
        const auto body=stalkerScene.npc.Position();
        const auto matrix=standalone::player_math::MatrixFrom({body.position,body.rotation});
        standalone::motion_writes::AroundMatrix<Read>(instance+0x40,reinterpret_cast<Id>(&matrix),true,
            mem::game+standalone::retail::motion_writer::ActorMatrixReturn,
            [&](Id dest,Id source,bool){std::memcpy(reinterpret_cast<void*>(dest),reinterpret_cast<const void*>(source),sizeof matrix);});
        standalone::tw_movement::Locator drawn{};
        Require(standalone::animation::TraceSkeleton(stalkerScene.body,drawn),"evaluated destination readback");
        return drawn.position;
    };
    auto& counts=standalone::enemy_motion::journal.stalkerRoot;
    stalkerScene.render.frame=15230;samples(LanDraw);
    const auto away=counts.replacedAwayOver1m.load();
    Require(submit(LanDraw,PcStock,caller+1)==PcStock,"another stock caller reproduces the archived guest landing");
    const auto bodyBefore=counts.bodyOver1m.load(),matrixBefore=counts.matrixOver1m.load();
    performer=en::ClickerPerformer::Committed;
    Require(submit(LanDraw,PcStock,caller)==PcStock&&counts.bodyOver1m==bodyBefore+1&&counts.matrixOver1m==matrixBefore+1,
            "both measured retail writers count the large engine-owned control");
    performer=en::ClickerPerformer::Free;
    const auto bodyRead=counts.bodyReads.load(),matrixRead=counts.matrixReads.load();
    const auto corrected=submit(LanDraw,PcStock,caller);
    if(corrected!=LanDraw){counts.Write(std::cerr);std::cerr<<"\n";}
    Require(corrected==LanDraw&&counts.replacedAwayOver1m==away+1&&
            counts.bodyReads==bodyRead+1&&counts.matrixReads==matrixRead+1&&
            counts.bodyOver1m==bodyBefore+1&&counts.matrixOver1m==matrixBefore+1,
            "PC1 frame 15230 stays on the independently measured LAN draw");
    const auto stock=[&]{stalkerScene.render.frame+=2;Require(submit(LanDraw,PcStock,caller)==PcStock,"retail owns this translation");};
    performer=en::ClickerPerformer::Unknown;stock();performer=en::ClickerPerformer::Committed;stock();
    performer=en::ClickerPerformer::Free;action=NavigationAction::Swing;stock();action=NavigationAction::Chase;
    attached=true;stock();attached=false;retireOnRead=freeReads+2;stock();retireOnRead=0;
    ea::host=true;stock();ea::host=false;native_join::practiceProfile=true;stock();native_join::practiceProfile=false;
    Put(stalkerScene.body+0x108,Id{1});stock();Put(stalkerScene.body+0x108,Id{});
    Put(stalkerScene.body+0x94,stalkerScene.map.generation+1);stock();Put(stalkerScene.body+0x94,stalkerScene.map.generation);
    r52_native::Health(false);stock();r52_native::Health(true);
    samples(LanDraw,151);stock();samples(LanDraw);
    en::tracks[0].current.occurrence++;stock();en::tracks[0]=stalkerScene.track;
    const auto mapped=counts.mapped.load();
    maps[0].spawner=standalone::runner_swing::Spawner;ea::MapActors(maps,1,false);stock();
    Require(counts.mapped==mapped,"a runner never enters the stalker guard");
    maps[0]=stalkerScene.map;ea::MapActors(maps,1,false);
    // PC1 frame 13588 starts away from LAN. A second setter in the same frame gets one budget.
    constexpr xyz previous{244.608459f,13.4730072f,-96.1369858f},stockStep{242.562027f,13.1617002f,-96.9823456f};
    constexpr xyz wire{253.300049f,13.7607899f,-92.5465622f},lan{253.300049f,13.7607899f,-92.5465622f};
    stalkerScene.render.frame+=2;samples(wire);
    const auto first=submit(previous,stockStep,caller);
    Require(motion::Distance(first,previous)<.001f && submit(first,stockStep,caller)==first,
            "the Twelve Weeks entrance starts exactly at the displayed rig with one budget per frame");
    float largestDrawStep{};
    const auto advance=[&](xyz drawn,const xyz& proposal,const xyz& received){
        largestDrawStep=0;
        for(unsigned i=0;i<100 && motion::Distance(drawn,received)>.001f;++i){
            Read::tick+=16;++stalkerScene.render.frame;samples(received);
            const auto next=submit(drawn,proposal,caller);
            largestDrawStep=(std::max)(largestDrawStep,motion::Distance(drawn,next));
            Require(motion::Distance(drawn,next)<=1.f && motion::Distance(next,received)<=motion::Distance(drawn,received)+.001f,
                    "successive evaluated roots converge within the shared frame limit");
            drawn=next;
        }
        return drawn;
    };
    Require(motion::Distance(advance(first,stockStep,wire),lan)<.001f,"buffered placement converges to LAN after taking over");
    const auto file=enemy_motion_tests::FixtureFolder(L"NR_STALKER_ROOT_CASES");
    if(!file.empty()){
        std::ifstream input(file);
        std::ofstream output(enemy_motion_tests::FixtureFolder()/"stalker-root-draws.tsv");
        unsigned frame{},n{};
        while(input>>frame){
            xyz prior{},stockPose{},received{},peer{};
            for(auto* p:{&prior,&stockPose,&received,&peer})
                for(auto& x:*p)Require(bool(input>>x),"complete archived setter endpoints");
            samples(received);stalkerScene.render.frame+=2;
            const auto drawn=submit(prior,stockPose,caller);
            const auto distance=standalone::enemy_motion::Distance;
            Require(distance(prior,drawn)<=1.f&&distance(peer,drawn)<distance(peer,stockPose),
                    "evaluated guest step stays below one metre and reduces the archived LAN error");
            const auto startedAt=Read::tick;
            const auto settled=advance(drawn,stockPose,received);
            Require(distance(settled,peer)<=.30f,"continued host samples converge within 0.30 m of the separate LAN draw");
            output<<std::setprecision(9)<<frame<<'\t'<<drawn[0]<<'\t'<<drawn[1]<<'\t'<<drawn[2]
                  <<'\t'<<settled[0]<<'\t'<<settled[1]<<'\t'<<settled[2]
                  <<'\t'<<largestDrawStep<<'\t'<<Read::tick-startedAt<<'\n';++n;
        }
        Require(input.eof()&&n&&output.good(),"archived stalker readbacks saved");
    }
    journal.SetRoom({});
    journal.Drain([](const auto&){return true;});
    en::readClickerPerformer=oldPerformer;en::readNavigationAction=oldAction;en::readPhysicalAction=oldPhysical;
    native_join::practiceProfile=practice;native_join::shared.actorAllowed=allowed;ea::nativeCommands=commands;
    en::book.Link(0,false);en::channel.Reset();r52_native::Close();
    std::cout<<"PASS r330 guest stalker stays on the LAN draw through the archived 27.450 m stock root write\n";
}
}
