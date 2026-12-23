#pragma once
#include "enemy_motion_writers.hpp"
#include "runner_chase.hpp"
#include "../src/infected_root_locator.hpp"

#include "infected_root_replay.hpp"
#include "enemy_puppet.hpp"

namespace stalker_root_tests {
using namespace guest_chase_tests;
namespace root=standalone::infected_root;
inline constexpr xyz LanDraw{260.312653f,13.7607899f,-76.0688553f};
inline constexpr xyz PcStock{242.541931f,13.7607908f,-96.9906464f};
struct ReplayClock : enemy_motion_tests::ReplayRead {
    inline static Id tick{};
    static Id Uptime(){return tick;}
};

inline void Run(unsigned kind=2){
    ArchivedArchetypes();
    RunnerScene stalkerScene;
    const std::array<Id,6> recipe{0,standalone::runner_swing::Spawner,standalone::stalker_swings::Spawner,
        standalone::infected_navigation::ClickerSpawner,94004,94005};
    const std::array<Id,6> archetype{0,encounter_start::Sid("infected-runner"),encounter_start::Sid("infected-stalker"),
        encounter_start::Sid("infected-clicker"),encounter_start::Sid("infected-shambler"),encounter_start::Sid("infected-bloater")};
    Require(kind>0&&kind<recipe.size(),"registered infected kind");
    using Kind=standalone::infected_archetype::Kind;
    const auto config=std::filesystem::temp_directory_path()/(L"r330-root-"+std::to_wstring(GetCurrentProcessId())+L".ini");
    {std::ofstream empty(config);empty<<"[NoReturnCoop]\n";}
    WritePrivateProfileStringW(L"NoReturnCoop",L"HumanHostMotion",L"0",config.c_str());
    en::ReadRootLocatorOption(config.c_str());
    Require(standalone::infected_matcher::enabled&&en::requestHostMotion&&en::copyMotion==standalone::ordinary_locator::CopyMotion::Host,"missing mode selects hybrid with host roots");
    Require(en::matchedTiming&&standalone::host_timing::readClock.load()&&en::MotionStatus().find("\"hostMotionTiming\":\"matched\"")!=std::string::npos,"missing timing selects matched with a clock even without all-state human motion");
    for(const auto value:{L"",L"unknown",L"newest"}){
        WritePrivateProfileStringW(L"NoReturnCoop",L"HostMotionTiming",value,config.c_str());
        en::ReadRootLocatorOption(config.c_str());
        Require(!en::matchedTiming&&!standalone::host_timing::readClock.load(),"invalid or explicit newest timing stays on base");
    }
    Require(WritePrivateProfileStringW(L"NoReturnCoop",L"EnemyCopyMotion",L"",config.c_str())!=0,"explicit empty mode");
    en::ReadRootLocatorOption(config.c_str());Require(standalone::infected_matcher::enabled&&en::requestHostMotion&&
        en::copyMotion==standalone::ordinary_locator::CopyMotion::Host,"empty mode selects hybrid with host roots");
    Require(WritePrivateProfileStringW(L"NoReturnCoop",L"EnemyCopyMotion",L"unknown",config.c_str())!=0,"unknown mode");
    en::ReadRootLocatorOption(config.c_str());
    Require(en::requestHostMotion&&!standalone::infected_matcher::enabled&&
            en::MotionStatus().find("\"unknownEnemyCopyMotion\":\"unknown\"")!=std::string::npos,
            "unknown nonempty mode selects plain host and records the input");
    Require(WritePrivateProfileStringW(L"NoReturnCoop",L"EnemyCopyMotion",L"local",config.c_str())!=0,"explicit archived local mode");
    en::ReadRootLocatorOption(config.c_str());Require(!en::requestHostMotion,"local overrides the default");
    WritePrivateProfileStringW(L"NoReturnCoop",L"HostMotionTiming",L"matched",config.c_str());
    for(const auto value:{L"puppet",L"local"}){
        WritePrivateProfileStringW(L"NoReturnCoop",L"EnemyCopyMotion",value,config.c_str());
        en::ReadRootLocatorOption(config.c_str());
        Require(!standalone::host_timing::readClock.load()&&!standalone::host_timing::drawStamp.load()&&
                !standalone::host_timing::storeStamp.load(),"local and puppet have no host timing callbacks");
    }
    WritePrivateProfileStringW(L"NoReturnCoop",L"HostMotionTiming",L"newest",config.c_str());
    en::ReadRootLocatorOption(config.c_str());
    const auto enabled=[&]{return en::RootLocatorEnabled(static_cast<Kind>(kind));};
    Require(enabled()==(kind==2),"only registered stalkers start enabled");
    const auto option=[&](const wchar_t* value){
        Require(WritePrivateProfileStringW(L"NoReturnCoop",L"ExperimentalInfectedRoot",value,config.c_str())!=0,
                "write isolated fixture INI");
        en::ReadRootLocatorOption(config.c_str());
    };
    for(const auto value:{L"0",L"invalid",L"10"}){
        option(value);Require(enabled()==(kind==2),"only the explicit opt-in enables another archetype");
    }
    const auto spawner=recipe[kind];
    const Id registryScope=70000+kind;
    standalone::infected_archetype::registry.Begin(registryScope);
    standalone::infected_archetype::registry.Observe(registryScope,spawner,archetype[kind]);
    if(kind==1){
        namespace loc=standalone::ordinary_locator;
        using Source=loc::RootSource;
        Require(loc::SelectRootSource(true,false,true,false)==Source::Stock&&
                loc::SelectRootSource(true,false,false,true)==Source::HostPair&&
                loc::SelectRootSource(true,true,true,false)==Source::HostPresentation&&
                loc::SelectRootSource(true,true,true,true)==Source::HostPresentation&&
                loc::SelectRootSource(true,true,false,false)==Source::FrameTimeline&&
                loc::SelectRootSource(false,true,true,true)==Source::FrameTimeline,
                "a single host destination belongs only to its ordinary frame writer");
        using Reason=standalone::enemy_motion::RootAuthority;
        const auto inspect=[&]{return standalone::infected_melee_draw::OrdinaryRootController(stalkerScene.body,
            stalkerScene.track.binding.id,stalkerScene.track.binding.generation);};
        stalkerScene.f.Rows(false);stalkerScene.NpcAction({});
        Require(inspect().reason==Reason::AI,"a native AI solver can change tactic without acquiring an action");
        const Id independent=encounter_start::Sid("fixture-independent-locomotion");
        stalkerScene.f.SetAction(independent,rootLineage);stalkerScene.NpcAction(stalkerScene.PlayerAction());
        Put(Address(stalkerScene.f.action)+0x1108,std::array<mem::Handle,2>{});
        const auto navigation=standalone::infected_melee_draw::SetterNavigation(stalkerScene.body,
            stalkerScene.track.binding.id,stalkerScene.track.binding.generation);
        Require(std::string_view(navigation.action)=="Swing"&&navigation.move==independent,
                "native setter reads the independent navigation move definition");
        Require(inspect()==standalone::enemy_motion::RootAction{Reason::Solo,independent},"read the actual unpaired controller move");
        Put(Address(stalkerScene.f.action)+0x1108,std::array<mem::Handle,2>{stalkerScene.f.enemyHandle,stalkerScene.f.physical.handle});
        Require(inspect().reason==Reason::Participant,"a named second role keeps stock control");
        Put(Address(stalkerScene.f.action)+0x1108,std::array<mem::Handle,2>{});
        stalkerScene.f.SetAction(standalone::runner_swing::RunningSwingEntry,rootLineage);
        Require(inspect().reason==Reason::Combat,"actual solo attack preserves native translation");
        stalkerScene.NpcAction({});
    }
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
    using Reason=standalone::enemy_motion::RootAuthority;
    static standalone::enemy_motion::RootAction rootAction;
    rootAction={Reason::AI};
    const auto oldNav=en::readSetterNavigation.exchange(+[](std::uintptr_t,Id,std::uint32_t){
        return standalone::enemy_motion::Navigation{"Swing",903};
    });
    const auto oldRoot=en::readRootController.exchange(+[](std::uintptr_t,Id,std::uint32_t){return rootAction;});
    static en::ClickerPerformer performer;
    static bool attached;
    static unsigned freeReads,retireOnRead;
    performer=en::ClickerPerformer::Free;attached=false;freeReads=retireOnRead=0;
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
        kind,false,stalkerScene.body,stalkerScene.map.handle,instance,model};
    auto& journal=motion::journal;
    journal.SetRoom(room);
    journal.Observe({watched,15229,1000000,LanDraw,{},16,true,true,LanDraw,LanDraw});
    if(kind==1){
        namespace hr=en::host_root;namespace hm=standalone::host_motion;
        const auto& map=stalkerScene.map;
        Require(WritePrivateProfileStringW(L"NoReturnCoop",L"EnemyCopyMotion",L"host",config.c_str())!=0,"set host motion fixture INI");
        en::ReadRootLocatorOption(config.c_str());
        Require(en::copyMotion==standalone::ordinary_locator::CopyMotion::Host&&en::requestHostMotion&&!standalone::infected_matcher::enabled,"explicit host disables the matcher");
        const auto oldWorld=en::worldActive.exchange(true);
        const auto oldController=hr::controller.exchange(+[](std::uintptr_t,Id,std::uint32_t){return rootAction;});
        const hr::Body bound{view.key,map.scope,link.hostBoot,link.joinBoot,view.peerId,map.handle,map.generation,view.slot};
        nr_enemy::Binding identityOnly{};const auto lookAt=map.actor+0x180;
        Put(lookAt,Id{});Require(nr_enemy::RootBinding(map.actor,identityOnly)&&identityOnly.id==map.id&&!identityOnly.look,
            "the spatial binding survives an absent look and animation metadata");Put(lookAt,map.look);
        hr::Publish(view.slot,bound,ea::Micros()-500000);
        hr::Body found{};ea::Map resolved{};Require(hr::ForActor(map.actor,found,resolved)&&found==bound&&resolved==map,"roster resolves without animation admission");
        const auto authenticated=[&](xyz pos){
            nr_enemy::Sample s{};s.sequence=++serial;s.spawner=spawner;s.occurrence=view.key.occurrence;
            s.sourceId=view.peerId;s.targetId=view.key.id;s.sourceGeneration=207;s.sourceSkeleton=92;
            s.look=0;s.capturedUs=static_cast<std::uint32_t>(serial*16000);s.poseReady=true;
            s.pose.position=pos;s.pose.rotation={0,.70710678f,0,.70710678f};
            nr_enemy::Packet p{nr_enemy::Kind::BoundMotion,true,hostBoot,guestBoot,serial,link.run,link.encounter,s},decoded{};
            Require(signer.Read(signer.Sign(p),decoded)&&en::channel.Receive(decoded,GetTickCount64()),"scoped host payload authenticated");
            hr::Receive(decoded.sample,map.scope,ea::Micros());return decoded;
        };
        Require(!en::channel.HasBoundMotion(GetTickCount64(),hm::FreshUs/1000)&&en::MotionStatus().find("no fresh bound motion")!=std::string::npos,"ordinary offers leave the guest on the named local fallback");
        stalkerScene.render.frame=15220;const auto firstBound=authenticated(LanDraw);
        Require(en::channel.HasBoundMotion(GetTickCount64(),hm::FreshUs/1000),"authenticated bound sample enables ordinary guest host motion");
        native_join::practiceProfile=true;
        Require(!hr::Enabled()&&en::MotionStatus().find("practice mode")!=std::string::npos,"practice uses local simulation");
        native_join::practiceProfile=false;
        auto remote=std::make_unique<nr_enemy::Channel>();
        auto authority=link;authority.host=true;remote->LinkState(authority);
        nr_enemy::Packet interest{nr_enemy::Kind::RootInterest,false,hostBoot,guestBoot,1,link.run,link.encounter},request{};
        Require(signer.Read(signer.Sign(interest),request)&&remote->Receive(request,Read::tick)&&remote->WantsBoundMotion(Read::tick),"host configured local still serves a requesting guest");
        auto peer=std::make_unique<nr_enemy::Channel>();peer->LinkState(link);
        Require(peer->Receive(firstBound,Read::tick)&&peer->HasBoundMotion(Read::tick,hm::FreshUs/1000),"peer supplies a bound sample");
        auto humanPacket=firstBound;
        humanPacket.kind=nr_enemy::Kind::HumanMotion;
        humanPacket.sample.look=map.look;humanPacket.sample.humanStance=nr_enemy::HumanStance::Cover;
        ++humanPacket.serial;++humanPacket.sample.sequence;
        Require(peer->Receive(humanPacket,Read::tick)&&!peer->Receive(humanPacket,Read::tick)&&
                !peer->HasBoundMotion(Read::tick+151,150)&&peer->acceptedBoundMotion==2&&peer->acceptedHumanMotion==1,
                "accepted human motion remains visible after expiry and duplicates add no history");
        auto reconnect=link;reconnect.connected=false;peer->LinkState(reconnect);peer->LinkState(link);
        Require(!peer->HasBoundMotion(Read::tick,hm::FreshUs/1000),"reconnect clears peer evidence");
        Require(peer->acceptedBoundMotion==2&&peer->acceptedHumanMotion==1,
                "expired scope keeps the process count of accepted bound packets");
        auto nextRoom=link;++nextRoom.encounter;peer->LinkState(nextRoom);
        Require(!peer->Receive(firstBound,Read::tick)&&!peer->HasBoundMotion(Read::tick,hm::FreshUs/1000),"new encounter rejects the old bound sample");
        std::puts("PASS r357 explicit host motion with scoped capability and local fallback");
        hr::AnimationRefusal(map.scope,spawner,view.key.occurrence,map.id,map.generation,92,37);
        const auto submitHost=[&](hm::Site site,xyz expected){
            return hr::Drive(bound,map,site,GetTickCount64(),[&](const Pose& selected,const auto& current){
                Require(standalone::ordinary_transition::Position(selected.position)==expected&&selected.rotation[1]>.70f,"same host position and rotation");
                if(site==hm::Site::Navigation){
                    Pose first{},second{};en::CommitNavigation(&first,&second,map.actor,selected);
                    Require(first.position==second.position&&first.rotation==second.rotation,"both full navigation outputs");
                }
                return current();
            });
        };
        const auto stockInput=BodyAt(PcStock);
        Pose bodyOutput{};unsigned forwards{};
        const auto stockResult=root::Submit<Read>(map.actor,caller,&stockInput,[&](Id,const void* value){
            ++forwards;bodyOutput=*static_cast<const Pose*>(value);return Id{19};
        });
        Require(stockResult==19&&forwards==1&&standalone::ordinary_transition::Position(bodyOutput.position)==LanDraw&&bodyOutput.rotation[1]>.70f,"stock body setter receives the verified host pose once");
        const auto savedStep=en::originalNavigationStep;en::originalNavigationStep=Stock;stockRoot=stockInput;
        stockActor=map.actor;stockLocator=&stalkerScene.track;stockState=&stalkerScene.map;stockJob=&link;
        Pose mainNav{},otherNav{};const auto beforeSolver=originalCalls;
        const auto* returned=en::InfectedNavigationStep(&mainNav,stockActor,stockLocator,stockState,stockJob,&otherNav,5);
        en::originalNavigationStep=savedStep;
        Require(returned==&mainNav&&originalCalls==beforeSolver+1&&mainNav.position==bodyOutput.position&&otherNav.position==mainNav.position&&
            mainNav.rotation==bodyOutput.rotation&&otherNav.rotation==mainNav.rotation,"stock navigation computes both outputs and host motion commits the selected root");
        Require(submitHost(hm::Site::Presenter,LanDraw),"final presentation uses the same selection");
        rootAction={Reason::Participant,44};
        Require(!submitHost(hm::Site::Setter,LanDraw),"native paired owner overrides a cached pose");
        authenticated(PcStock);rootAction={Reason::AI};++stalkerScene.render.frame;
        Require(submitHost(hm::Site::Presenter,PcStock),"newest buffered host sample on handback");
        WritePrivateProfileStringW(L"NoReturnCoop",L"HostMotionTiming",L"matched",config.c_str());
        en::ReadRootLocatorOption(config.c_str());
        Require(en::matchedTiming&&en::MotionStatus().find("\"hostMotionTiming\":\"matched\"")!=std::string::npos,"matched host timing status");
        const auto strict=en::readRootController.exchange(+[](std::uintptr_t,Id,std::uint32_t){return rootAction;});
        ++stalkerScene.render.frame;const auto received=authenticated(PcStock);
        const auto clip=standalone::host_timing::storeStamp.load();const auto clock=standalone::host_timing::readClock.load();
        Require(clip&&clock,"matched enables both consumers");
        clip(map.scope,spawner,view.key.occurrence,map.id,view.peerId,map.generation,31,3,received.sample.capturedUs);
        bool projected{};
        const auto sharedCapture=clock(map.actor,map.id,map.generation,projected);
        Require(sharedCapture&&static_cast<unsigned>(sharedCapture)==hr::slots[view.slot].render.choice.capture,"animation-first uses this render's host root time");
        Require(!clock(map.actor,map.id,map.generation+1,projected),"recycled binding cannot read old clock");
        Require(hr::Drive(bound,map,hm::Site::Matrix,GetTickCount64(),[](const auto&,const auto& current){return current();}),"body writer consumes the animation-first choice");
        Require(clock(map.actor,map.id,map.generation,projected)==sharedCapture,"all writers use one render clock");
        rootAction={Reason::Participant,44};Require(!clock(map.actor,map.id,map.generation,projected),"paired acquisition immediately revokes the shared timing");
        rootAction={Reason::Solo,77};Require(!clock(map.actor,map.id,map.generation,projected),"solo combat keeps existing timing");
        rootAction={Reason::AI};en::readRootController=strict;
        WritePrivateProfileStringW(L"NoReturnCoop",L"HostMotionTiming",L"newest",config.c_str());
        en::ReadRootLocatorOption(config.c_str());
        auto moved=std::make_unique<std::array<std::uint8_t,0x280>>();
        std::memcpy(moved->data(),reinterpret_cast<void*>(map.actor),moved->size());
        const auto relocated=reinterpret_cast<Id>(moved->data());
        Put(map.handle+8,relocated);
        Require(hr::Resolve(bound)&&hr::Resolve(bound)->actor==relocated&&!hr::Drive(bound,map,hm::Site::Setter,GetTickCount64(),[](const auto&,const auto&){return true;}),"moved address rejects the old native destination");
        Put(relocated+0x94,map.generation+1);Require(!hr::Resolve(bound),"recycled generation is refused");
        Put(map.handle+8,map.actor);
        const auto savedScope=en::scopeVersion.fetch_add(1);Require(!hr::Resolve(bound),"new room invalidates the actor");
        en::scopeVersion.store(savedScope);
        hr::Birth(view,ea::Micros());++stalkerScene.render.frame;
        Require(!submitHost(hm::Site::Presenter,PcStock),"signed birth invalidates the old stream");
        hr::Publish(view.slot,{},ea::Micros());hr::controller=oldController;en::worldActive=oldWorld;
        Require(WritePrivateProfileStringW(L"NoReturnCoop",L"EnemyCopyMotion",L"local",config.c_str())!=0,"select explicit local for archived control");
        en::ReadRootLocatorOption(config.c_str());
        std::puts("PASS r347 matched roster drives three ordinary writers through animation refusal");
    }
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
            Require((en::PuppetKind(static_cast<Kind>(kind))||pose->rotation==input.rotation)&&pose->position[3]==input.position[3],
                    "only puppet may drive orientation and both modes retain the fourth lane");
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
    auto& counts=standalone::enemy_motion::journal.infectedRoots[kind];
    stalkerScene.render.frame=15230;samples(LanDraw);
    if(kind!=2){
        Require(submit(LanDraw,PcStock,caller)==PcStock&&!counts.replaced,
                "default native setter retains the stock landing even with a fresh host pair and free ownership");
        en::RootHistory base{};base.displayActor=stalkerScene.map;
        auto nearTarget=BodyAt(LanDraw);nearTarget.position[0]+=.9f;
        const auto expected=nearTarget.position;const char* origin{};
        stalkerScene.npc.Evaluated(BodyAt(LanDraw));
        Require(en::OrdinaryPlacement(base,base.display,stalkerScene.map,stalkerScene.render.frame,Read::tick,
                    nearTarget,false,true,origin)&&nearTarget.position==expected,"default ordinary writer retains its sub-metre placement");
        if(kind==1)infected_root_replay::Run(stalkerScene);
    }
    option(L"1");
    Require(enabled()&&!en::RootLocatorEnabled(Kind::Unknown)&&!en::RootLocatorEnabled(Kind::Ambiguous),
            "the opt-in requires a registered unambiguous archetype");
    if(kind==2)option(L"0");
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
    const auto frameTotal=[&]{return counts.replacedFramesByOwner[0].load();};
    const auto firstFrame=frameTotal();
    Require(firstFrame==1 && submit(LanDraw,PcStock,caller)==LanDraw && frameTotal()==firstFrame,
            "two actual substitutions of one archetype in the same render count once");
    Require(submit(LanDraw,LanDraw,caller)==LanDraw && frameTotal()==firstFrame,"matching stock adds no frame");
    const auto stock=[&]{stalkerScene.render.frame+=2;Require(submit(LanDraw,PcStock,caller)==PcStock,"retail owns this translation");};
    auto& held=en::rootHistory[view.slot].lock;
    AcquireSRWLockExclusive(&held);stock();ReleaseSRWLockExclusive(&held);
    performer=en::ClickerPerformer::Unknown;stock();performer=en::ClickerPerformer::Committed;stock();
    performer=en::ClickerPerformer::Free;
    for(auto reason:{Reason::Participant,Reason::Combat,Reason::Unreadable}){rootAction={reason,901};stock();}
    Require(frameTotal()==firstFrame && !counts.replacedFramesByOwner[1] && !counts.replacedFramesByOwner[2],
            "committed and unknown stock passes never count as replacements");
    rootAction={Reason::Solo,902};stalkerScene.render.frame+=2;
    Require(submit(LanDraw,PcStock,caller)==LanDraw,"independent active controller follows the host from the displayed rig");
    Require(frameTotal()==firstFrame+1,"a solo replacement in the next render counts as Free");
    motion::InfectedRootCounts scoped{};
    const auto current=[]{return true;};
    Require(scoped.CountReplacement(1,7,{Reason::AI},current)&&scoped.CountReplacement(1,7,{Reason::Solo},current)&&
            scoped.CountReplacement(2,7,{Reason::AI},current)&&!scoped.CountReplacement(2,8,{Reason::AI},[]{return false;})&&
            scoped.replacedFramesByOwner[0]==2,"same-frame actor or reason changes deduplicate, a new scope gets its own frame");
    rootAction={Reason::AI};
    attached=true;stock();attached=false;retireOnRead=freeReads+2;stock();retireOnRead=0;
    ea::host=true;stock();ea::host=false;native_join::practiceProfile=true;stock();native_join::practiceProfile=false;
    Put(stalkerScene.body+0x108,Id{1});stock();Put(stalkerScene.body+0x108,Id{});
    Put(stalkerScene.body+0x94,stalkerScene.map.generation+1);stock();Put(stalkerScene.body+0x94,stalkerScene.map.generation);
    r52_native::Health(false);stock();r52_native::Health(true);
    samples(LanDraw,151);stock();samples(LanDraw);
    en::tracks[0].current.occurrence++;stock();en::tracks[0]=stalkerScene.track;
    const auto mapped=counts.mapped.load();
    maps[0].spawner=649029;ea::MapActors(maps,1,false);stock();
    Require(counts.mapped==mapped,"an unregistered recipe never enters the infected guard");
    maps[0]=stalkerScene.map;ea::MapActors(maps,1,false);
    // PC1 frame 13588 starts away from LAN. A second setter in the same frame gets one budget.
    constexpr xyz previous{244.608459f,13.4730072f,-96.1369858f},stockStep{242.562027f,13.1617002f,-96.9823456f};
    constexpr xyz wire{253.300049f,13.7607899f,-92.5465622f},lan{253.300049f,13.7607899f,-92.5465622f};
    stalkerScene.render.frame+=2;samples(wire);
    const auto first=submit(previous,stockStep,caller);
    Require(motion::Distance(first,previous)<.001f && submit(first,stockStep,caller)==first,
            "the Twelve Weeks entrance starts exactly at the displayed rig with one budget per frame");
    float largestDrawStep{};
    std::ofstream distribution;
    unsigned distributionCase{};
    const auto advance=[&](xyz drawn,const xyz& proposal,const xyz& received){
        largestDrawStep=0;
        for(unsigned i=0;i<100 && motion::Distance(drawn,received)>.001f;++i){
            Read::tick+=16;++stalkerScene.render.frame;samples(received);
            const auto next=submit(drawn,proposal,caller);
            largestDrawStep=(std::max)(largestDrawStep,motion::Distance(drawn,next));
            if(distributionCase)distribution<<distributionCase<<' '<<i+1<<' '<<std::setprecision(9)<<motion::Distance(drawn,next)<<'\n';
            Require(motion::Distance(drawn,next)<=.5761f && motion::Distance(next,received)<=motion::Distance(drawn,received)+.001f,
                    "successive evaluated roots converge within the shared frame limit");
            drawn=next;
        }
        return drawn;
    };
    Require(motion::Distance(advance(first,stockStep,wire),lan)<.001f,"buffered placement converges to LAN after taking over");
    const auto file=enemy_motion_tests::FixtureFolder(L"NR_STALKER_ROOT_CASES");
    if(kind==2&&!file.empty()){
        std::ifstream input(file);
        distribution.open(enemy_motion_tests::FixtureFolder()/"stalker-root-step-distribution.tsv");
        std::ofstream legacy(enemy_motion_tests::FixtureFolder()/"stalker-root-prior-budget.tsv");
        const auto unknownBefore=counts.unknownAction.load(),localBefore=counts.localAction.load();
        const auto freeBefore=counts.ownerReads[static_cast<unsigned>(Reason::AI)].load();
        std::ofstream output(enemy_motion_tests::FixtureFolder()/"stalker-root-draws.tsv");
        unsigned frame{},n{};
        while(input>>frame){
            xyz prior{},stockPose{},received{},peer{};
            for(auto* p:{&prior,&stockPose,&received,&peer})
                for(auto& x:*p)Require(bool(input>>x),"complete archived setter endpoints");
            // Reconstruct the reviewed budget on the same captured inputs. Keep its
            // proximity-to-target switch visible beside the new rendered readbacks.
            standalone::ordinary_locator::RootBlend oldBlend{};
            standalone::enemy_roots::OrdinaryDisplay oldBudget{};
            auto oldPose=BodyAt(prior);
            const auto packetPose=BodyAt(received);
            for(unsigned i=0;i<=100;++i){
                const Id t=16*(Id{i}+1);
                const auto& blend=oldBlend.Target({oldPose.position,oldPose.rotation},{packetPose.position,packetPose.rotation},i+1,t);
                const Pose wanted{blend.position,blend.rotation};
                const auto result=oldBudget.Select(oldPose,wanted,i+1,t,false,false);
                Require(result.has_value(),"prior displayed budget control");
                legacy<<std::setprecision(9)<<frame<<' '<<i<<' '<<standalone::enemy_roots::Distance(oldPose,*result)
                      <<' '<<standalone::enemy_roots::Distance(oldPose,wanted)<<' '<<oldBudget.limitedFrame<<'\n';
                oldPose=*result;
                if(standalone::enemy_roots::Distance(oldPose,packetPose)<=.001f)break;
            }
            samples(received);stalkerScene.render.frame+=2;
            performer=en::ClickerPerformer::Unknown;
            Require(submit(prior,stockPose,caller)==stockPose,"unreadable owner preserves the archived body and rig");
            performer=en::ClickerPerformer::Committed;
            Require(submit(prior,stockPose,caller)==stockPose,"committed owner preserves the archived body and rig");
            performer=en::ClickerPerformer::Free;
            distributionCase=frame;
            const auto drawn=submit(prior,stockPose,caller);
            distribution<<frame<<" 0 "<<standalone::enemy_motion::Distance(prior,drawn)<<'\n';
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
        Require(input.eof()&&n&&output.good()&&distribution.good()&&legacy.good(),"archived stalker readbacks saved");
        Require(counts.unknownAction==unknownBefore+n&&counts.localAction==localBefore+n,
                "every archived refusal is separately counted and returned stock");
        std::cout<<"Archived stalker Owner reads free "<<counts.ownerReads[static_cast<unsigned>(Reason::AI)]-freeBefore
                 <<" unknown "<<counts.unknownAction-unknownBefore<<" committed "<<counts.localAction-localBefore<<"\n";
    }
    if(kind==1){
        // Run 4, PC1 frame 13041. LAN interpolation is independent of the received packet.
        constexpr xyz prior{-273.563995f,15.6033688f,-410.013275f},proposal{-273.654358f,15.6121168f,-410.090332f};
        constexpr xyz packet{-272.898682f,15.5318804f,-409.424255f},remote{-273.209763f,15.565114f,-409.656468f};
        samples(packet);stalkerScene.render.frame+=2;
        Require(submit(prior,proposal,caller+1)==proposal,"stock runner reaches the archived displaced rig");
        const auto readback=submit(prior,proposal,caller);
        Require(standalone::enemy_motion::Distance(readback,prior)<.001f&&
                standalone::enemy_motion::Distance(readback,remote)+.11f<standalone::enemy_motion::Distance(proposal,remote),
                "ordinary runner readback removes the independently measured departure");
        infected_root_replay::Run(stalkerScene);
    }
    using namespace standalone::enemy_puppet;
    const auto choose=[&](const wchar_t* value){
        Require(WritePrivateProfileStringW(L"NoReturnCoop",L"EnemyCopyMotion",value,config.c_str())!=0,"write copy motion option");
        en::ReadRootLocatorOption(config.c_str());
    };
    choose(L"unsupported");
    Require(en::requestHostMotion&&en::MotionStatus().find("unsupported")!=std::string::npos,"invalid setting records its value and selects host");
    option(L"0");choose(L"puppet");
    Require(en::PuppetKind(static_cast<Kind>(kind))&&!en::PuppetKind(Kind::Ambiguous),"puppet works independently of the legacy opt-in");
    enemy_puppet_tests::ClockControls();
    rootAction={Reason::AI};performer=en::ClickerPerformer::Free;
    Read::tick=GetTickCount64();stalkerScene.render.frame+=3;samples(wire);
    const auto start=submit(previous,stockStep,caller);
    Require(motion::Distance(start,previous)<.001f&&stalkerScene.npc.Position().rotation==BodyAt(previous).rotation,
            "first puppet setter takes the displayed transform");
    const auto oldStep=en::originalNavigationStep;en::originalNavigationStep=Stock;stockRoot=BodyAt(stockStep);
    stockActor=stalkerScene.body;stockLocator=&stalkerScene.track;stockState=&stalkerScene.map;stockJob=&link;
    Pose nav{},second{};
    const auto beforeNav=originalCalls;
    const auto returned=en::InfectedNavigationStep(&nav,stockActor,stockLocator,stockState,stockJob,&second,5);
    Require(returned==&nav&&originalCalls==beforeNav+1&&nav.position==second.position&&
            motion::Distance(standalone::ordinary_transition::Position(nav.position),start)<.001f,
            "the stock solver runs once and both navigation outputs reuse the setter's pose");
    en::originalNavigationStep=oldStep;
    ++stalkerScene.render.frame;Read::tick+=16;samples(wire);
    const auto step=submit(start,stockStep,caller);
    Require(motion::Distance(start,step)>.001f&&motion::Distance(start,step)<=.5761f,"puppet advances under the render budget");
    Pose presented{};
    const auto disposition=en::DrivePuppet(stalkerScene.map,static_cast<Kind>(kind),Site::Presenter,Read::tick,Read::Uptime,
        [&](const Pose& value,const auto& current){presented=value;return current();},nullptr);
    Require(disposition==Decision::Follow&&motion::Distance(standalone::ordinary_transition::Position(presented.position),step)<.001f,
            "the ordinary presenter cannot spend a second movement budget");
    ++stalkerScene.render.frame;Read::tick+=16;samples(wire,151);
    Require(submit(step,stockStep,caller)==step,"a stale host packet holds the displayed pose at the native setter");
    {
        auto& busy=en::rootHistory[stalkerScene.track.rosterSlot];
        AcquireSRWLockExclusive(&busy.lock);
        const en::ReleaseRoot release{&busy.lock};
        Require(submit(step,stockStep,caller)==step,"a busy root writer holds the rig instead of accepting the local navigation proposal");
    }
    ++stalkerScene.render.frame;Read::tick+=16;samples(wire);
    for(auto reason:{Reason::Signed,Reason::Participant,Reason::Combat,Reason::Unreadable}){
        rootAction={reason,911};Require(submit(step,stockStep,caller)==stockStep,"protected or unknown owners retain the native setter");
    }
    rootAction={Reason::Solo,standalone::r97_melee::InfectedReactionNames.front()};
    Require(submit(step,stockStep,caller)==stockStep,"a native hit reaction retains its root");
    rootAction={Reason::AI};
    enemy_puppet_tests::SignedStun(en::PuppetStunBinding(stalkerScene.map,stalkerScene.track),link,stalkerScene.scope,view.slot,Read::tick,
        [&]{Require(submit(step,stockStep,caller)==stockStep,"a live signed stun keeps the stock root");});
    r52_native::Health(false);
    Require(submit(step,stockStep,caller)==stockStep,"a dead body retains stock physics");
    r52_native::Health(true);
    {
        using namespace standalone::retail::motion_writer;
        alignas(16) std::array<std::uint8_t,0x90> composite{};
        Put(stalkerScene.body+RagdollComposite,Address(composite));
        Put(Address(composite)+CompositeMotion,PhysicsDriven);
        Require(submit(step,stockStep,caller)==stockStep,"a living physics-driven ragdoll keeps the stock root");
        Put(stalkerScene.body+RagdollComposite,Id{1});
        Require(submit(step,stockStep,caller)==stockStep,"an unreadable ragdoll composite keeps the stock root");
        Put(stalkerScene.body+RagdollComposite,Address(composite));
        Put(Address(composite)+CompositeMotion,std::uint32_t{});
        Require(submit(step,stockStep,caller)==step,"an animated composite resumes at the displayed location");
        const auto changed=en::DrivePuppet(stalkerScene.map,static_cast<Kind>(kind),Site::Presenter,Read::tick,Read::Uptime,
            [&](const Pose&,const auto& current){Put(Address(composite)+CompositeMotion,PhysicsDriven);return current();},nullptr);
        Require(changed==Decision::Changed,"physics taking the body at submission cancels puppet movement");
        Put(stalkerScene.body+RagdollComposite,Id{});
    }
    retireOnRead=freeReads+2;
    Require(submit(step,stockStep,caller)==stockStep,"an ownership change at submission yields to stock");
    retireOnRead=0;
    ++stalkerScene.render.frame;Read::tick+=16;samples(wire);
    enemy_puppet_tests::ReferencePriority(stalkerScene.map,static_cast<Kind>(kind),Read::tick,Read::Uptime,
        [&]{return submit(step,stockStep,caller)==stockStep;});
    std::cout<<"PASS r339 signed reference excludes puppet writes for "<<motion::Kind(kind)<<"\n";
    choose(L"local");std::filesystem::remove(config);
    std::cout<<"PASS r338 enemy puppet render budget and protected native setters for "<<motion::Kind(kind)<<"\n";
    journal.SetRoom({});
    const auto folder=enemy_motion_tests::FixtureFolder();
    std::ofstream log;
    if(!folder.empty())log.open(folder/(std::string("root-decisions-")+motion::Kind(kind)+".jsonl"));
    journal.Drain([&](const auto& batch){
        if(folder.empty())return true;
        log<<batch;
        return log.good();
    });
    if(!folder.empty()){
        std::ofstream totals(folder/(std::string("root-frames-")+motion::Kind(kind)+".json"));
        counts.Write(totals);
    }
    en::readSetterNavigation=oldNav;
    en::readClickerPerformer=oldPerformer;en::readRootController=oldRoot;en::readPhysicalAction=oldPhysical;
    native_join::practiceProfile=practice;native_join::shared.actorAllowed=allowed;ea::nativeCommands=commands;
    en::book.Link(0,false);en::channel.Reset();r52_native::Close();
    std::cout<<"PASS r330 shared root readbacks for "<<motion::Kind(kind)<<" with free, committed and unknown ownership\n";
    if(kind==2)std::cout<<"PASS r330 guest stalker stays on the LAN draw through the archived 27.450 m stock root write\n";
}
}
