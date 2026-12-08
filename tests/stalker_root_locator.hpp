#pragma once
#include "runner_chase.hpp"
#include "../src/stalker_root_locator.hpp"

namespace stalker_root_tests {
using namespace guest_chase_tests;
namespace root=standalone::stalker_root;
inline constexpr xyz LanDraw{260.312653f,13.7607899f,-76.0688553f};
inline constexpr xyz PcStock{242.541931f,13.7607908f,-96.9906464f};

inline void Run(){
    ArchivedArchetypes();
    RunnerScene scene;
    const auto spawner=standalone::stalker_swings::Spawner;
    const auto view=PairRunner(GetTickCount64(),spawner);
    Put(scene.body+0xc0,runnerId);
    Put(Address(scene.f.enemyRow)+0x40,runnerId);
    scene.track.key=view.key;
    scene.track.binding.id=runnerId;
    scene.track.peerId=view.peerId;
    scene.track.rosterSlot=view.slot;
    scene.track.boundAt=GetTickCount64()-1000;
    scene.track.firstMotionSequence=2;
    scene.map=ea::Mapping(scene.track.binding,view.key,scene.scope,view.peerId);
    std::array<ea::Map,ea::Slots> maps{};
    maps[0]=scene.map;ea::MapActors(maps,1,false);
    Require(r52_native::Initialize(),"offline stock health predicate");
    const auto support=r52_native::Body(false,scene.scope,spawner,runnerId,view.peerId,0);
    std::uintptr_t table{},component{};
    Require(mem::Read(support.actor,table)&&mem::Read(support.actor+0x610,component)&&component,"live stock actor and health");
    ea::game=table-standalone::enemy_death::retail::Classes.front();
    Put(scene.body,table);Put(scene.body+0x610,component);r52_native::Health(true);
    standalone::tw_player_root_commit::Parent parent{};parent.pose.v[7]=1.f;Put(scene.body+0x100,parent);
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
    Id serial=1;
    en::channel.Reset();en::channel.LinkState(link);
    const auto send=[&](nr_enemy::Packet packet){
        nr_enemy::Packet verified{};
        Require(signer.Read(signer.Sign(packet),verified)&&en::channel.Receive(verified,GetTickCount64()),"signed host input");
    };
    nr_enemy::Packet offer{nr_enemy::Kind::Offer,true,hostBoot,guestBoot,serial,link.run,link.encounter};
    offer.capabilities=nr_enemy::CapAuthority;send(offer);
    const auto samples=[&](xyz wire,unsigned age=0){
        link.at=GetTickCount64();en::channel.LinkState(link);scene.track.observed=link.at;
        for(unsigned i=0;i<2;++i){
            nr_enemy::Sample s{};s.sequence=++serial;s.spawner=spawner;s.occurrence=view.key.occurrence;
            s.capturedUs=static_cast<std::uint32_t>(serial*16000);s.age=age;s.poseReady=true;
            s.pose.position=wire;s.pose.rotation={0,0,0,1};s.look=scene.map.look;
            send({nr_enemy::Kind::Observation,true,hostBoot,guestBoot,serial,link.run,link.encounter,s});
            scene.track.prior=scene.track.current;
            scene.track.current=*en::channel.IncomingFor(spawner,view.key.occurrence);
        }
        en::tracks[0]=scene.track;
    };
    const Id caller=mem::game+standalone::retail::motion_writer::RootLocalPoseReturn;
    const auto submit=[&](const xyz& before,const xyz& proposal,Id site){
        auto input=BodyAt(proposal);
        input.rotation={0,.70710678f,0,.70710678f};
        scene.npc.Evaluated(BodyAt(before));
        unsigned calls{};
        SetLastError(23);
        const auto result=root::Submit(scene.body,site,&input,[&](Id actor,const void* value){
            Require(GetLastError()==23&&actor==scene.body,"local pose setter receives stock caller state");
            const auto* pose=static_cast<const Pose*>(value);
            Require(pose->rotation==input.rotation&&pose->position[3]==input.position[3],"stock orientation and fourth lane");
            Actor::Write(reinterpret_cast<void*>(actor),pose);++calls;SetLastError(35);return Id{79};
        });
        Require(calls==1&&result==79&&GetLastError()==35,"one stock result and outgoing last error");
        scene.npc.Evaluated(scene.npc.Position());
        standalone::tw_movement::Locator drawn{};
        Require(standalone::animation::TraceSkeleton(scene.body,drawn),"evaluated destination readback");
        return drawn.position;
    };
    auto& counts=standalone::enemy_motion::journal.stalkerRoot;
    scene.render.frame=15230;samples(LanDraw);
    const auto away=counts.replacedAwayOver1m.load();
    Require(submit(LanDraw,PcStock,caller+1)==PcStock,"another stock caller reproduces the archived guest landing");
    Require(submit(LanDraw,PcStock,caller)==LanDraw&&counts.replacedAwayOver1m==away+1,
            "PC1 frame 15230 stays on the independently measured LAN draw");
    const auto stock=[&]{scene.render.frame+=2;Require(submit(LanDraw,PcStock,caller)==PcStock,"retail owns this translation");};
    performer=en::ClickerPerformer::Unknown;stock();performer=en::ClickerPerformer::Committed;stock();
    performer=en::ClickerPerformer::Free;action=NavigationAction::Swing;stock();action=NavigationAction::Chase;
    attached=true;stock();attached=false;retireOnRead=freeReads+2;stock();retireOnRead=0;
    ea::host=true;stock();ea::host=false;native_join::practiceProfile=true;stock();native_join::practiceProfile=false;
    Put(scene.body+0x108,Id{1});stock();Put(scene.body+0x108,Id{});
    Put(scene.body+0x94,scene.map.generation+1);stock();Put(scene.body+0x94,scene.map.generation);
    r52_native::Health(false);stock();r52_native::Health(true);
    samples(LanDraw,151);stock();samples(LanDraw);
    en::tracks[0].current.occurrence++;stock();en::tracks[0]=scene.track;
    const auto mapped=counts.mapped.load();
    maps[0].spawner=standalone::runner_swing::Spawner;ea::MapActors(maps,1,false);stock();
    Require(counts.mapped==mapped,"a runner never enters the stalker guard");
    maps[0]=scene.map;ea::MapActors(maps,1,false);
    // PC1 frame 13588 starts away from LAN. A second setter in the same frame gets one budget.
    constexpr xyz previous{244.608459f,13.4730072f,-96.1369858f},stockStep{242.562027f,13.1617002f,-96.9823456f};
    constexpr xyz wire{253.300049f,13.7607899f,-92.5465622f},lan{253.300049f,13.7607899f,-92.5465622f};
    scene.render.frame+=2;samples(wire);
    const auto first=submit(previous,stockStep,caller);
    Require(standalone::enemy_motion::Distance(first,previous)<=1.f &&
            standalone::enemy_motion::Distance(first,lan)<standalone::enemy_motion::Distance(previous,lan) &&
            submit(first,stockStep,caller)==first,"one displayed step closes toward the independent LAN rig");
    if(const auto* file=std::getenv("NR_STALKER_ROOT_CASES")){
        std::ifstream input(file);
        std::ofstream output(enemy_motion_tests::FixtureFolder()/"stalker-root-draws.tsv");
        unsigned frame{},n{};
        while(input>>frame){
            xyz prior{},stockPose{},received{},peer{};
            for(auto* p:{&prior,&stockPose,&received,&peer})
                for(auto& x:*p)Require(bool(input>>x),"complete archived setter endpoints");
            samples(received);scene.render.frame+=2;
            const auto drawn=submit(prior,stockPose,caller);
            const auto distance=standalone::enemy_motion::Distance;
            Require(distance(prior,drawn)<=1.f&&distance(peer,drawn)<distance(peer,stockPose),
                    "evaluated guest step stays below one metre and reduces the archived LAN error");
            output<<std::setprecision(9)<<frame<<'\t'<<drawn[0]<<'\t'<<drawn[1]<<'\t'<<drawn[2]<<'\n';++n;
        }
        Require(input.eof()&&n&&output.good(),"archived stalker readbacks saved");
    }
    en::readClickerPerformer=oldPerformer;en::readNavigationAction=oldAction;en::readPhysicalAction=oldPhysical;
    native_join::practiceProfile=practice;native_join::shared.actorAllowed=allowed;ea::nativeCommands=commands;
    en::book.Link(0,false);en::channel.Reset();r52_native::Close();
    std::cout<<"PASS r330 guest stalker stays on the LAN draw through the archived 27.450 m stock root write\n";
}
}
