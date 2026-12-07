#pragma once
#include "infected_root_life.hpp"

namespace infected_navigation_tests {
using namespace guest_runner_position_tests;
using Pose=en::RootPose;
using NavigationAction=standalone::runner_guest_position::Action;
using xyz=std::array<float,3>;
inline constexpr std::array<xyz,4> hostPositions{{
    {397.206604f,1.753921f,237.141998f},{397.043701f,1.756163f,238.007828f},
    {396.889343f,1.757910f,238.817780f},{396.896240f,1.758392f,239.118927f}}};
inline constexpr std::array<xyz,4> guestPositions{{
    {397.925690f,1.751652f,233.417618f},{397.618835f,1.753129f,235.022766f},
    {397.554504f,1.754155f,235.548233f},{397.532013f,1.754287f,235.843399f}}};
inline constexpr std::array<unsigned,4> times{0,312,625,937};
inline bool Close(const Pose& left,const Pose& right){return en::RootMatches(left,right);}

inline void Movement(){
    standalone::infected_navigation::Playback movement;
    const auto origin=At(0),target=At(2);
    movement.Recovered(origin,1000,0xfffffe00);
    Require(movement.Accepts(0x10)&&!movement.Accepts(0xfffffdff),"host source ordering across clock wrap");
    const auto first=movement.Advance(target,1016,1);
    const auto second=movement.Advance(target,1031,2);
    Require(std::fabs(first.position[0]-.35f)<.0001f&&second.position[0]>first.position[0]&&
            second.position[0]-first.position[0]<=.3501f,"per-step residual and bounded short correction");
    Require(Close(movement.Advance(At(8),1047,3),At(8)),"four metre discontinuity resets the residual");
    Require(Close(movement.Advance(At(8.8f),1547,4),At(8.8f)),"five hundred milliseconds expires prior motion");
    const auto native=At(2.5f);
    movement={};movement.Released(native,2000);
    Require(Close(movement.Advance(At(3),2000,10),native),"first step after melee keeps the body's native position");
    Require(Close(movement.Advance(At(3),2150,11),At(2.75f)),"halfway through native handback");
    Require(Close(movement.Advance(At(3),2300,12),At(3)),"host position restored at three hundred milliseconds");
}

// The retail caller's seven arguments and return pointer stay intact. Only its
// NPC navigation leaf is a fixture. Signed motion, mapping and liveness use
// the same paths as the installed module.
inline const void* stockLocator{};
inline const void* stockState{};
inline const void* stockJob{};
inline std::uintptr_t stockActor{};
inline Pose stockRoot{},*differentReturn{};
inline unsigned originalCalls{};
inline Pose* __fastcall Stock(Pose* out,std::uintptr_t actor,const void* locator,const void* state,
                              const void* job,Pose* secondary,std::uint8_t flags){
    Require(actor==stockActor&&locator==stockLocator&&state==stockState&&job==stockJob&&flags==5,"seven stock inputs forwarded");
    ++originalCalls;
    *out=stockRoot;
    if(secondary)*secondary=stockRoot;
    return differentReturn?differentReturn:out;
}
inline NavigationAction actionState{};
inline unsigned actionReads{};
inline bool engageDuring{},dieDuring{};
inline NavigationAction ReadFixtureAction(std::uintptr_t,Id,std::uint32_t){
    if(dieDuring&&++actionReads==2)r52_native::Health(false);
    if(engageDuring&&++actionReads==2)return NavigationAction::Engaged;
    return actionState;
}

inline void Run(){
    Movement();
    RunnerScene navigationScene;
    navigationScene.NpcAction({});navigationScene.f.Rows(false);
    const auto inspect=[&]{return draw::NavigationAction(navigationScene.body,navigationScene.track.binding.id,navigationScene.track.binding.generation);};
    Require(inspect()==NavigationAction::Chase,"independent native navigation");
    for(unsigned seat:{0u,1u}){
        navigationScene.Performer(seat);navigationScene.f.Rows(true);navigationScene.NpcAction(navigationScene.PlayerAction());
        Require(inspect()==NavigationAction::Engaged,"both seats' native player actions protect the infected");
        navigationScene.NpcAction({});navigationScene.f.Rows(true,false);
        const auto checkClicker=[&]{return draw::NavigationForSpawner(navigationScene.body,navigationScene.track.binding.id,
            navigationScene.track.binding.generation,standalone::infected_navigation::ClickerSpawner);};
        const auto target=Address(navigationScene.f.action)+0x1118;
        const auto handle=navigationScene.f.enemyHandle;
        Put(target,handle);
        Require(checkClicker()==(seat==0?NavigationAction::Engaged:NavigationAction::Chase),
                "local lead-in protects its target and the host solo lead-in follows the host clicker");
        navigationScene.f.Rows(true);navigationScene.NpcAction(navigationScene.PlayerAction());
        Require(checkClicker()==NavigationAction::Engaged,"physical pairing on either seat protects both bodies");
        navigationScene.f.Rows(true,false);navigationScene.NpcAction({});
        auto replaced=handle;++replaced.generation;Put(target,replaced);
        Require(checkClicker()==NavigationAction::Chase,"another lifetime in the same slot does not select the clicker");
        Put(target,mem::Handle{});
    }
    navigationScene.NpcAction({});navigationScene.f.Rows(false);navigationScene.Performer(0);actionState=inspect();
    Require(actionState==NavigationAction::Chase,"released player no longer owns the infected");
    namespace life=standalone::enemy_death;
    Require(r52_native::Initialize(),"archived game required for the local health predicate");
    const auto support=r52_native::Body(false,navigationScene.scope,standalone::stalker_swings::Spawner,navigationScene.track.binding.id,navigationScene.track.peerId,0);
    std::uintptr_t table{},hp{};
    Require(mem::Read(support.actor,table)&&mem::Read(support.actor+0x610,hp)&&hp,"stock local life component");
    ea::game=table-life::retail::Classes.front();Put(navigationScene.body,table);Put(navigationScene.body+0x610,hp);
    r52_native::Health(true);
    en::readNavigationAction=[](std::uintptr_t actor,Id id,std::uint32_t generation,Id){
        return ReadFixtureAction(actor,id,generation);
    };en::readPhysicalAction=nullptr;
    // The locator fixture now uses the mapped life image. Its separate controller
    // image already exercised both seats above. Supply that verified free state.
    const auto oldPerformer=en::readClickerPerformer.exchange(+[](const ea::Map&,unsigned){return en::ClickerPerformer::Free;});
    en::originalNavigationStep=Stock;
    native_join::practiceProfile=false;native_join::shared.actorAllowed=true;ea::nativeCommands=true;
    nr_enemy::Signer auth{encounter_join::Digest{7,12,91}};
    nr_enemy::Link link{182001,182003,42,1,GetTickCount64(),true,false,true};
    en::channel.Reset();en::channel.LinkState(link);
    const auto send=[&](nr_enemy::Packet packet){
        nr_enemy::Packet decoded{};
        const auto bytes=auth.Sign(packet);
        Require(auth.Read(bytes,decoded)&&en::channel.Receive(decoded,GetTickCount64()),"authenticated host packet");
    };
    nr_enemy::Packet offer{nr_enemy::Kind::Offer,true,link.hostBoot,link.joinBoot,1,link.run,link.encounter};
    offer.capabilities=nr_enemy::CapAuthority;send(offer);
    Id sequence=1;
    std::optional<Pose> previousDraw;
    const auto bind=[&](Id spawner){
        previousDraw.reset();
        navigationScene.track.key={link.run,link.encounter,1,spawner,navigationScene.track.binding.id,0};
        ++navigationScene.track.ownership;
        navigationScene.track.current.look=navigationScene.track.binding.look;
        navigationScene.track.boundAt=GetTickCount64()-1000;navigationScene.track.firstMotionSequence=sequence+1;
        navigationScene.map=ea::Mapping(navigationScene.track.binding,navigationScene.track.key,navigationScene.scope,navigationScene.track.peerId);
        std::array<ea::Map,ea::Slots> maps{};maps[0]=navigationScene.map;ea::MapActors(maps,1,false);
        Require(ea::GuestControls(navigationScene.map,navigationScene.track.binding),"ordinary guest lease covers this exact actor");
    };
    const auto pose=[&](xyz target,unsigned age=0){
        const auto now=GetTickCount64();link.at=now;en::channel.LinkState(link);
        navigationScene.track.observed=now;en::tracks[0]=navigationScene.track;
        nr_enemy::Sample sample{};sample.sequence=++sequence;sample.spawner=navigationScene.track.key.spawner;
        sample.look=navigationScene.track.binding.look;sample.age=age;sample.poseReady=true;sample.pose.position=target;
        sample.pose.rotation={0.f,.70710678f,0.f,.70710678f};sample.capturedUs=static_cast<std::uint32_t>(sequence*16000);
        send({nr_enemy::Kind::Observation,true,link.hostBoot,link.joinBoot,sequence,link.run,link.encounter,sample});
    };
    Pose primary{},secondary{};
    stockActor=navigationScene.body;stockLocator=&navigationScene.track;stockState=&navigationScene.map;stockJob=&link;
    const auto nav=[&](Pose* extra){
        ++navigationScene.render.frame;
        Put(navigationScene.body+0x1ba9,std::uint8_t{0x21});
        const auto before=originalCalls;
        const auto returned=en::InfectedNavigationStep(&primary,stockActor,stockLocator,stockState,stockJob,extra,5);
        Require(originalCalls==before+1&&returned==(differentReturn?differentReturn:&primary),"stock called once, original return preserved");
        std::uint8_t valid{};Require(mem::Read(navigationScene.body+0x1ba9,valid),"validity flag readback");return valid;
    };
    const auto passes=[&](xyz where,Pose* extra){
        auto expected=BodyAt(where);expected.rotation={0.f,.70710678f,0.f,.70710678f};
        // This archive retained the stock proposal and host endpoint only. For
        // steady playback seed a settled rig and evaluate each accepted output.
        navigationScene.npc.Evaluated(previousDraw.value_or(expected));
        Require(nav(extra)==0x31&&Close(primary,expected)&&(!extra||Close(*extra,expected)),"game receives the chosen position and orientation");
        previousDraw=primary;
    };
    const auto yields=[&]{
        Require(nav(&secondary)==0x21&&Close(primary,stockRoot)&&Close(secondary,stockRoot),"native step retains both outputs and its validity flag");
    };
    unsigned endpoints{},frames{};
    // The same native writer with its evaluated rig still on the guest body.
    bind(71);stockRoot=BodyAt(guestPositions.front());pose(hostPositions.front());
    navigationScene.npc.Evaluated(stockRoot);
    const auto hostRoot=BodyAt(hostPositions.front());
    Require(nav(&secondary)==0x31&&Close(primary,secondary)&&
            standalone::enemy_roots::Distance(stockRoot,primary)<=1.f&&
            standalone::enemy_roots::Distance(primary,hostRoot)<standalone::enemy_roots::Distance(stockRoot,hostRoot),
            "displaced evaluated navigation rig advances both outputs within one budget");
    for(const auto spawner:{standalone::stalker_swings::Spawner,standalone::runner_swing::Spawner}){
        bind(spawner);
        for(unsigned i=0;i<hostPositions.size();++i){
            // The endpoints and timing are measured. Stock locator proposals use the
            // captured guest body positions. Intermediate motion is linear test input.
            if(i){
                for(auto t=times[i-1]+16;t<times[i];t+=16){
                    const auto ratio=float(t-times[i-1])/float(times[i]-times[i-1]);
                    xyz host{},guest{};
                    for(unsigned axis=0;axis<3;++axis){
                        host[axis]=std::lerp(hostPositions[i-1][axis],hostPositions[i][axis],ratio);
                        guest[axis]=std::lerp(guestPositions[i-1][axis],guestPositions[i][axis],ratio);
                    }
                    stockRoot=BodyAt(guest);pose(host);passes(host,&secondary);++frames;
                }
            }
            stockRoot=BodyAt(guestPositions[i]);pose(hostPositions[i]);passes(hostPositions[i],&secondary);++endpoints;
        }
    }
    passes(hostPositions.back(),nullptr);passes(hostPositions.back(),&primary);
    ea::host=true;yields();ea::host=false;
    native_join::practiceProfile=true;yields();native_join::practiceProfile=false;
    native_join::shared.actorAllowed=false;yields();native_join::shared.actorAllowed=true;
    differentReturn=&secondary;yields();differentReturn=nullptr;
    r52_native::Health(false);yields();r52_native::Health(true);
    Put(navigationScene.body+0x610,std::uintptr_t{});yields();Put(navigationScene.body+0x610,hp);
    pose(hostPositions.back(),160);yields();pose(hostPositions.back());
    auto& current=en::tracks[0];++current.binding.generation;yields();--current.binding.generation;
    actionState=NavigationAction::Unreadable;yields();actionState=NavigationAction::Chase;
    dieDuring=true;actionReads=0;yields();Require(actionReads==2,"death between the action check and final commit");dieDuring=false;r52_native::Health(true);
    engageDuring=true;actionReads=0;yields();Require(actionReads==2,"native action acquired at commit");engageDuring=false;
    actionState=NavigationAction::Engaged;yields();actionState=NavigationAction::Chase;
    const auto& row=en::navigationRecords[navigationScene.track.rosterSlot];
    Require(row.key==navigationScene.track.key&&row.hostId==navigationScene.track.peerId&&row.largest.gap>3.7f&&
            row.count>=hostPositions.size()&&row.meleeEntries==1&&row.beforeMelee.at&&row.meleeEntry.at&&
            en::navigationUnreadableActions.load()==1,"report ties stock and chosen results to the same scoped actor");
    bind(standalone::infected_navigation::ClickerSpawner);
    // Ordinary clicker navigation can close a four-centimetre gap before a finisher.
    const xyz guestHit{15.f,2.f,-20.f},lastHost{15.04f,2.f,-20.f};
    stockRoot=BodyAt(guestHit);pose(lastHost);passes(lastHost,&secondary);
    // The Shipyard pair was already in a finisher at these observations. A
    // position packet received during the action must leave both outputs native.
    const xyz guestFinish{397.564819f,1.750723f,241.401093f},hostFinish{393.709961f,1.760241f,241.287292f};
    stockRoot=BodyAt(guestFinish);pose(hostFinish);
    actionState=NavigationAction::Swing;yields();
    actionState=NavigationAction::Engaged;yields();
    actionState=NavigationAction::Unreadable;yields();
    actionState=NavigationAction::Chase;engageDuring=true;actionReads=0;yields();
    Require(actionReads==2,"clicker acquires a player between navigation read and commit");engageDuring=false;
    pose(hostFinish,200);yields();
    pose(hostFinish);r52_native::Health(false);yields();r52_native::Health(true);
    bind(71);pose(lastHost);passes(lastHost,&secondary);
    Put(navigationScene.body,ea::game+0x2b9c020);yields(); // A human on the same recipe keeps stock navigation.
    Put(navigationScene.body,table);
    const auto previousBase=en::base;
    en::base=ea::game;
    const auto previousPhysical=en::readPhysicalAction.exchange(+[](const ea::Map&){return en::SharedAction{};});
    for(const auto spawner:{standalone::runner_swing::Spawner,standalone::stalker_swings::Spawner}){
        bind(spawner);
        standalone::ordinary_binding::Gate gate;
        gate.Open(81);
        auto& track=navigationScene.track;
        track.admission={&gate,81};
        const xyz destination{20,2,5};
        stockRoot=BodyAt({1,2,5});
        navigationScene.npc.Evaluated(stockRoot);
        enemy_fixture::InfectedActor::Write(navigationScene.npc.body.data(),&stockRoot);
        const auto publish=[&](xyz position){
            pose(position);
            const auto currentSample=en::channel.IncomingFor(spawner,track.key.occurrence);
            Require(currentSample.has_value(),"signed ordinary sample available on this binding");
            track.prior=track.current;
            track.current=*currentSample;
            en::tracks[0]=track;
        };
        publish({19.95f,2,5});publish(destination);
        ++navigationScene.render.frame;
        const auto relocations=en::hostRelocations.load();
        const auto recoveries=en::ordinaryGapRecoveries.load();
        const auto draw=[&]{return en::PresentRoot(navigationScene.map,nullptr,GetTickCount64());};
        Require(draw()&&en::hostRelocations==relocations+1&&en::ordinaryGapRecoveries==recoveries+1,
                "the first verified large disagreement starts one recovery in the native writer");
        const auto first=navigationScene.npc.Position();
        Require(first.position[0]>stockRoot.position[0]&&first.position[0]-stockRoot.position[0]<1.f,"first native movement is bounded");
        navigationScene.npc.Evaluated(first);
        const auto& h=en::rootHistory[track.rosterSlot];
        const auto began=h.navigation.at;
        Sleep(20);
        publish({20.1f,2,5});
        Require(nav(&secondary)==0x31&&Close(primary,secondary)&&primary.position[0]>first.position[0]+.01f&&
                primary.position[0]-first.position[0]<1.f,"both navigation outputs spend their budget toward the fresh moving endpoint");
        Require(draw()&&Close(primary,navigationScene.npc.Position())&&h.navigation.at==began&&
                en::hostRelocations==relocations+1&&en::ordinaryGapRecoveries==recoveries+1,
                "frame writer shares the navigation step without restarting either interpolation");
        track.admission={};
    }
    en::readPhysicalAction=previousPhysical;
    en::base=previousBase;
    std::puts("PASS r310 runner and stalker native navigation advances before the frame writer without a second relocation");
    en::readClickerPerformer=oldPerformer;
    std::cout<<"PASS r152 clicker host navigation, both player lead-ins, solo attack, paired finisher, stale data and death\n";
    r52_native::Close();
    std::printf("PASS r140 infected navigation outputs: %u recorded endpoint replays, %u intermediate frames, both output locators, stock melee, life and scope controls\n",endpoints,frames);
}
}
