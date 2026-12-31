#define NR_HUMAN_MELEE_TIMING
#include <winsock2.h>
#include "encounter_scoreboard.hpp"
#include "encounter_score_section.hpp"
#include "../src/commands.hpp"
#include "camera_fault_sample.hpp"
#include "../src/enemy_motion_journal.hpp"
#include "ground_probe_origin.hpp"
#include "knowledge_slot.hpp"
#include "parry_fit_guard.hpp"
#include <iostream>
#include <limits>
#include <future>
#include "archetype_fixtures.hpp"
#include "../src/frame_cost.hpp"
#include "../src/lib/run-join/encounter-join/join_net.hpp"
#include "../src/lib/join-run/network.hpp"
#include "../src/lib/join-run/native_memory.hpp"
#include "../src/level_listener.hpp"
#include "../src/animation_native.hpp"
#include "../src/encounter_departure.hpp"
#include "../src/local_hud.hpp"
#include "../src/partner_navigation.hpp"
#include "../src/partner_wait.hpp"
#include "../src/body_read.hpp"

using namespace native_join;
namespace ej=encounter_join;
static void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
#include "paired_kill.hpp"
static void TestEnemyCommandTrace(){
    using namespace standalone::enemy_command_trace;
    const Stamp sent{1,2,3,4,55,6,standalone::enemy_command_trace::Stage::Sent,8000,42,7800,120};
    auto received=sent;received.stage=standalone::enemy_command_trace::Stage::Received;received.localUs=1500;
    Journal<2> bounded;
    bounded.Record(sent);bounded.Record(received);bounded.Record(sent);
    Batch batch;bounded.Take(batch);
    Check(batch.rows.size()==2&&batch.drops==1&&!bounded.Pending(),"trace overflow and drain");
    auto poll=sent;poll.stage=standalone::enemy_command_trace::Stage::Poll;poll.gate=Gate::NoPublication;
    poll.binding=77;poll.generation=12;poll.consumed=12;poll.observedJobs=31;poll.lastCaptureDecision=4;
    bounded.Record(poll);batch.Clear();bounded.Take(batch);
    Check(batch.rows.size()==1&&batch.rows[0].binding==77&&!batch.drops,"trace slot reuse");
    auto writer=std::make_unique<standalone::enemy_motion::Journal>();
    journal.Record(sent);journal.Record(received);
    std::string failed,saved,next;
    writer->Drain([&](const auto& data){failed=data;return false;});
    poll.slot=4;poll.previousBank=10;
    journal.Record(poll);
    auto retired=poll;retired.stage=standalone::enemy_command_trace::Stage::Retired;
    retired.retirement=Retirement::IdentityChanged;retired.changedFields=1024;
    journal.Record(retired);
    writer->Drain([&](const auto& data){saved=data;return true;});
    writer->Drain([&](const auto& data){next=data;return true;});
    Check(failed==saved&&saved.find("[1,2,3,4,55,6,0,8000,42,7800,120],[1,2,3,4,55,6,1,1500,42,7800,120]")!=std::string::npos,
          "independent clocks, stamp identity and durable retry");
    Check(next.find("77,12,12,5,31,4,4,10]")!=std::string::npos,"sender diagnostic survives pending write");
    Check(next.find("55,6,4,8000,42,7800,120,77,4,4,1024]")!=std::string::npos,
          "old binding records the slot and identity fields that changed");
    namespace cmd=standalone::r97_commands;
    cmd::Actor actor{};
    actor.key={501,55,6};actor.actor=0x12000;actor.id=11;actor.peerId=12;
    actor.look=13;actor.generation=2;actor.room={1,2,3,4,5};
    const auto submit=[&](std::span<const cmd::Actor> actors,std::uint64_t tick){
        cmd::SetActors(actors,true,501,tick);
        cmd::Refresh(501,tick,{},true);
    };
    submit(std::span(&actor,1),1000);
    actor.waitForPeer=true;
    submit(std::span(&actor,1),1010);
    submit({},1020);
    batch.Clear();journal.Take(batch);
    Check(batch.rows.size()==2 && batch.rows[0].stage==standalone::enemy_command_trace::Stage::Retired &&
          batch.rows[0].retirement==Retirement::IdentityChanged && batch.rows[0].changedFields==1024 &&
          batch.rows[1].retirement==Retirement::MissingActor && !batch.rows[1].changedFields &&
          batch.rows[0].binding!=batch.rows[1].binding,"host refresh names replacement and omission on old binding");
    std::cout<<"PASS animation command trace, overflow, retry and sender gates\n";
}
static Body Sample(float x){Body b;b.v={x,2,3,1,0,0,0,1};return b;}
static unsigned cleanupCalls{},hudQueries{};
static void* expectedHud{};
static void __fastcall CleanTestHud(){++cleanupCalls;}
static unsigned char __fastcall QueryTestHud(void* root){Check(root==expectedHud,"camera forwarded its HUD root");++hudQueries;return 73;}
static void* __fastcall FirstTestChild(void* root){Check(root==expectedHud,"widget forwarded its HUD root");return root;}
namespace nav=standalone::navigation;
struct NavigationActor {
    alignas(16) std::array<unsigned char,0x5540> object{};
    std::array<std::uintptr_t,2> slot{};
    native::Handle handle{};
    std::uintptr_t Address() const {return reinterpret_cast<std::uintptr_t>(object.data());}
    NavigationActor(unsigned index,unsigned generation) {
        slot[1]=Address();
        handle={reinterpret_cast<std::uintptr_t>(slot.data()),generation};
        std::memcpy(object.data()+0x80,&handle.slot,sizeof(handle.slot));
        std::memcpy(object.data()+0x94,&handle.generation,sizeof(handle.generation));
        std::memcpy(object.data()+0x5528,&index,sizeof(index));
    }
};
static std::uintptr_t CacheAt(const NavigationActor& actor,std::uintptr_t field) {
    std::uintptr_t value{};std::memcpy(&value,actor.object.data()+field,sizeof(value));return value;
}
static std::uintptr_t expectedNavigationActor{};
static unsigned nativeBuddyCalls{},nativePlayerCalls{};
static void __fastcall NativeBuddy(std::uintptr_t actor) {
    Check(actor==expectedNavigationActor&&GetLastError()==123,"buddy update forwarded its input");
    ++nativeBuddyCalls;SetLastError(456);
}
static void __fastcall NativePlayer(std::uintptr_t actor) {
    Check(actor==expectedNavigationActor&&GetLastError()==123,"player update forwarded its input");
    ++nativePlayerCalls;SetLastError(789);
}
static void ExpectNavigation(const NavigationActor& actor,bool skip,const char* reason) {
    const auto buddy=nativeBuddyCalls,player=nativePlayerCalls;
    const auto skippedBuddy=nav::buddySkipped.load(),skippedPlayer=nav::playerSkipped.load();
    expectedNavigationActor=actor.Address();
    SetLastError(123);nav::UpdateBuddy(actor.Address());
    Check(GetLastError()==(skip?123u:456u),reason);
    SetLastError(123);nav::UpdatePlayer(actor.Address());
    Check(GetLastError()==(skip?123u:789u),reason);
    Check(nativeBuddyCalls==buddy+!skip&&nativePlayerCalls==player+!skip&&
          nav::buddySkipped==skippedBuddy+skip&&nav::playerSkipped==skippedPlayer+skip,reason);
}
static void PartnerNavigation() {
    NavigationActor owner(0,101),partner(1,102),next(1,201),unrelated(1,303);
    std::array<native::Handle,2> seats{owner.handle,{}};
    const auto game=native::game;
    native::game=reinterpret_cast<std::uintptr_t>(seats.data())-0x41227b0;
    nav::originalBuddy=NativeBuddy;nav::originalPlayer=NativePlayer;
    const std::uintptr_t ownerBuddyCache=0x7000,ownerPlayerCache=0x7100;
    std::memcpy(owner.object.data()+nav::buddyCache,&ownerBuddyCache,sizeof(ownerBuddyCache));
    std::memcpy(owner.object.data()+nav::playerCache,&ownerPlayerCache,sizeof(ownerPlayerCache));
    ExpectNavigation(owner,false,"solo player retains both native updates");
    Check(CacheAt(owner,nav::buddyCache)==ownerBuddyCache&&CacheAt(owner,nav::playerCache)==ownerPlayerCache,
          "the primary player's native caches stay untouched");
    ExpectNavigation(unrelated,false,"seat index alone never owns another actor");
    nav::BeginConstruction(partner.Address());
    ExpectNavigation(partner,true,"owned constructor before seat publication");
    ExpectNavigation(owner,false,"primary update during replica construction");
    seats[1]=partner.handle;nav::ConfirmName(partner.Address());
    nav::EndConstruction(partner.Address(),partner.handle);
    ExpectNavigation(partner,true,"hideout replica cannot take either cache");
    {
        // R4 paired crash: encounter loading moved the partner. Its handle and
        // generation stayed, its address changed, and r4 let the native release run.
        NavigationActor moved(1,0);
        std::memcpy(moved.object.data(),partner.object.data(),moved.object.size());
        partner.slot[1]=moved.Address();
        const auto moves=nav::partnerMoves.load(),dropped=nav::cachesDropped.load();
        ExpectNavigation(moved,true,"moved partner keeps both native updates skipped");
        Check(nav::partnerMoves==moves+1,"partner move followed by handle");
        ExpectNavigation(moved,true,"moved partner stays skipped");
        Check(nav::partnerMoves==moves+1&&nav::cachesDropped==dropped,"one move counted, no cache to drop");
        const std::uintptr_t staleBuddy=0x5a6b60d8,stalePlayer=0x5a6b6100;
        std::memcpy(moved.object.data()+nav::buddyCache,&staleBuddy,sizeof(staleBuddy));
        std::memcpy(moved.object.data()+nav::playerCache,&stalePlayer,sizeof(stalePlayer));
        ExpectNavigation(moved,true,"stale partner caches never reach the native heap");
        Check(!CacheAt(moved,nav::buddyCache)&&!CacheAt(moved,nav::playerCache)&&nav::cachesDropped==dropped+2,
              "skipped partner drops both cache pointers before retail teardown");
        partner.slot[1]=partner.Address();
        ExpectNavigation(partner,true,"original address still identifies the same handle");
    }
    seats[1]={};partner.slot[1]=0;
    const unsigned detached=~0u;
    std::memcpy(partner.object.data()+0x5528,&detached,sizeof(detached));
    ExpectNavigation(partner,true,"worker finishing during level teardown");
    nav::BeginConstruction(next.Address());nav::ConfirmName(next.Address());
    seats[1]=next.handle;nav::EndConstruction(next.Address(),next.handle);
    ExpectNavigation(next,true,"replacement in the encounter");
    ExpectNavigation(partner,true,"previous generation finishing after the new spawn");
    const auto recycledGeneration=partner.handle.generation+1;
    std::memcpy(partner.object.data()+0x94,&recycledGeneration,sizeof(recycledGeneration));
    ExpectNavigation(partner,false,"a recycled address goes to the native updater");
    seats[0]=next.handle;
    ExpectNavigation(next,false,"the primary seat always has native navigation");
    seats[0]=owner.handle;
    nav::BeginConstruction(unrelated.Address());nav::EndConstruction(0,{});
    ExpectNavigation(unrelated,false,"failed unconfirmed spawn releases its construction identity");
    native::game=game;
}
static void HudAndPartnerTravel() {
    namespace hud=standalone::hud;
    using H=native::Handle;using A=standalone::PartnerAction;
    alignas(16) std::array<unsigned char,0x5540> actor{};
    alignas(16) std::array<std::uintptr_t,2> slot{0,reinterpret_cast<std::uintptr_t>(actor.data())};
    alignas(16) std::array<H,2> seats{};
    std::uint32_t gen=43;std::memcpy(actor.data()+0x94,&gen,4);
    const H local{reinterpret_cast<std::uintptr_t>(slot.data()),gen},partner{0x20000,7},recycled{0x20000,8};
    const auto game=native::game;
    native::game=reinterpret_cast<std::uintptr_t>(seats.data())-0x41227b0;
    hud::originalCleanup=CleanTestHud;hud::originalQuery=QueryTestHud;
    seats[0]=local;hud::Track(local);
    hud::CleanupIfLocalPlayerGone();
    Check(!cleanupCalls&&hud::cleanupPreserved==1,"replica teardown preserves a live primary HUD");
    ++seats[0].generation;hud::CleanupIfLocalPlayerGone();
    Check(cleanupCalls==1,"recycled primary follows native HUD teardown");
    seats[0]=local;actor[0x5528]=1;hud::CleanupIfLocalPlayerGone();
    Check(cleanupCalls==2,"foreign seat cannot hold the HUD");
    actor[0x5528]=0;actor[0x0c]=1;hud::CleanupIfLocalPlayerGone();
    Check(cleanupCalls==3,"retired primary follows native HUD teardown");
    actor[0x0c]=0;hud::Track({});hud::CleanupIfLocalPlayerGone();
    Check(cleanupCalls==4,"ordinary solo teardown forwarded");
    expectedHud=actor.data();
    Check(!hud::CameraQueryIfPresent(nullptr)&&!hudQueries&&hud::missingCameraRoots==1,"paired crash input produces the empty HUD response");
    Check(hud::CameraQueryIfPresent(expectedHud)==73&&hudQueries==1,"normal camera HUD query forwarded exactly once");
    hud::originalFirstChild=FirstTestChild;
    Check(!hud::FirstChildIfPresent(nullptr)&&hud::missingWidgetRoots==1&&hud::FirstChildIfPresent(expectedHud)==expectedHud,
          "widget enumeration handles a released HUD and forwards a live root");
    native::game=game;
    Check(standalone::PlanPartner(true,true,true,true,false,true,true)==A::Release,"r5 run end: hideout partner is removed before the level loader can keep it");
    Check(standalone::PlanPartner(true,true,true,true,true,true,true)==A::Release,"removal continues while the engine retires it");
    Check(standalone::PlanPartner(false,true,true,true,false,true,true)==A::Hold,"no partner spawn while either PC is traveling");
    Check(!standalone::ReadyToTravel(true,true)&&!standalone::ReadyToTravel(false,false)&&standalone::ReadyToTravel(true,false),
          "a PC is ready to travel only with quiet writers and no partner");
    Check(standalone::PlanPartner(true,true,true,false,false,false,true)==A::Hold,"no root writes or deletion on different maps");
    Check(standalone::PlanPartner(true,true,true,false,false,true,true)==A::Present,"same native partner resumes at agreed encounter");
    Check(standalone::PlanPartner(false,true,true,false,false,true,true)==A::Present,"engine-released partner can be created in matching encounter");
    Check(standalone::PlanPartner(true,false,true,false,false,false,true)==A::Release,"explicit disconnect releases owned partner");
    Check(standalone::PlanPartner(true,true,false,false,false,true,true)==A::Release,"new session never inherits an old replica");
    Check(standalone::IsRetainedPartner(local,partner,local,partner,1,298,298),"same seated generation resumes");
    Check(!standalone::IsRetainedPartner(local,partner,local,recycled,1,298,298)&&
          !standalone::IsRetainedPartner(local,partner,local,partner,1,298,11)&&
          !standalone::IsRetainedPartner(local,local,local,local,1,298,298),"recycled, changed look and local actors cannot be adopted");
}
namespace anim=standalone::animation;
static anim::Frame MakePose(std::uint64_t look,Place place,float bend){
    anim::Frame frame{{look,8877,123,57,82,159},place,{}};
    frame.body=Sample(0);frame.captured=100;frame.sourceGeneration=1;
    frame.skeletonRoot=standalone::player_math::MatrixFrom(anim::Transform(frame.body));
    frame.joints.resize(frame.rig.core);
    for(auto& joint:frame.joints){
        joint.local={1,1,1,0,0,0,0,1,0,0,0,1};
        joint.model={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    }
    frame.joints[7].local[4]=bend;
    frame.joints[7].local[7]=std::sqrt(1-bend*bend);
    frame.joints[7].model[12]=bend*2;
    return frame;
}
static void* __fastcall CountJoint(void* context,unsigned index){
    auto& calls=*static_cast<unsigned*>(context);
    if(index!=calls)return nullptr;
    ++calls;return context;
}
static void NativeBuffers(const anim::Frame& f) {
    const auto size=f.rig.total;
    std::vector<anim::Bone> locals(size);std::vector<anim::Matrix> models(size);
    std::array<std::uint64_t,3> modelMask{},worldMask{1,1,1};
    unsigned calls{};
    anim::Layout b;b.rig=f.rig;b.instance=reinterpret_cast<std::uintptr_t>(&calls)-0x40;
    b.locals=reinterpret_cast<std::uintptr_t>(locals.data());b.models=reinterpret_cast<std::uintptr_t>(models.data());
    b.modelMask=reinterpret_cast<std::uintptr_t>(modelMask.data());b.worldMask=reinterpret_cast<std::uintptr_t>(worldMask.data());
    Check(anim::WriteJoints(b,f.joints.data(),CountJoint)&&calls==82&&modelMask[0]==~0ULL&&
          modelMask[1]==((1ULL<<18)-1)&&!modelMask[2]&&worldMask==std::array<std::uint64_t,3>{},"replica buffers and world rebuild");
    calls=0;std::vector<anim::Joint> copied(f.rig.core);
    Check(anim::ReadJoints(b,copied.data(),CountJoint)&&calls==0,"capture already available core joints");
    for(unsigned i=0;i<f.rig.core;++i)Check(copied[i].local==f.joints[i].local&&copied[i].model==f.joints[i].model,"exact local and solved joints");
    Check(locals.back()==anim::Bone{}&&models.back()==anim::Matrix{},"secondary joint memory preserved");
}
static void AnimationUnits(Place here){
    const auto f=MakePose(55,here,.35f);NativeBuffers(f);
    join_flow::Bytes32 key{},foreign{};key[0]=23;foreign[0]=24;
    const auto bytes=anim::Encode(f);std::vector<anim::Bytes> packets;
    auto collect=[&](const auto& packet){packets.push_back(packet);return true;};
    Check(anim::SendFrame(bytes,11,false,key,collect)==8,"fragmented 82-joint sample");
    anim::Inbox inbox;anim::Frame out;
    const auto receive=[&](const auto& packet){return inbox.Receive(packet,true,key,101,out);};
    auto forged=packets.front();forged.back()^=1;
    Check(!receive(forged)&&!inbox.Receive(packets.front(),true,foreign,101,out)&&
          !inbox.Receive(packets.front(),false,key,101,out),"animation authenticator and role");
    for(size_t i=packets.size()-1;i>0;--i)Check(!receive(packets[i]),"partial frame withheld");
    Check(!receive(packets.back())&&receive(packets.front())&&out.rig==f.rig&&out.place==f.place,"complete reversed packet set");
    NativeBuffers(out);
    Check(!receive(packets.front()),"complete frame replay");
    packets.clear();anim::SendFrame(bytes,12,false,key,collect);
    Check(!receive(packets.front()),"incomplete newer frame");
    for(size_t i=1;i<packets.size();++i)Check(!inbox.Receive(packets[i],true,key,400,out),"expired fragments cannot complete");
    auto invalid=f;invalid.joints[7].local[7]=3;Check(anim::Encode(invalid).empty(),"invalid rotation refused");
}
static void EncounterBodyRead() {
    namespace br=standalone::body_read;
    // R7 encounter: a parented player reads back w near 2 from the retail getter.
    Body attached;attached.v={10,2,-3,2.f,0,0.7071068f,0,0.7071068f};
    Check(!ValidBody(attached),"r7 encounter body is rejected unfixed");
    Check(br::LaneNeedsFix(attached),"w lane out of range is detected");
    br::FixLane(attached);
    Check(br::Classify(attached)==br::FaultCount&&ValidBody(attached)&&attached.v[0]==10&&attached.v[2]==-3,
          "fixed w lane keeps the position and passes validation");
    Body hub=Sample(4);
    Check(!br::LaneNeedsFix(hub)&&ValidBody(hub),"hideout body unchanged");
    Body nan=hub;nan.v[1]=std::numeric_limits<float>::quiet_NaN();
    Check(br::Classify(nan)==br::NonFinite,"non-finite body still refused");
    Body distant=hub;distant.v[0]=200000;
    Check(br::Classify(distant)==br::Range,"out-of-world body still refused");
    Body bent=hub;bent.v[7]=0.5f;
    Check(br::Classify(bent)==br::Rotation,"bad rotation still refused");
    br::Counters c;
    c.Read();c.Lane(Body{{1,2,3,2,0,0,0,1}});c.Ok();c.Read();c.Fail(br::Rotation,&bent);
    const auto json=c.Json();
    Check(json.find("\"reads\":2")!=std::string::npos&&json.find("\"laneFixed\":1")!=std::string::npos&&
          json.find("\"rotation\":1")!=std::string::npos&&json.find("\"lastFault\":\"rotation\"")!=std::string::npos,
          "status reports why a local body read failed");
}
static void PartnerWaitDiagnostics() {
    namespace pw=standalone::partner_wait;
    pw::Inputs ok{true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,false};
    Check(!pw::Missing(ok),"all presence terms hold");
    auto peer=ok;peer.peerBody=false;
    Check(pw::Missing(peer)==pw::Bit(pw::PeerBodyNotReady),"peer body readiness is reported alone");
    auto noPlace=ok;noPlace.place=false;noPlace.body=false;
    Check(pw::Missing(noPlace)==pw::Bit(pw::NoPlace),"a missing local place is not also counted as a missing body");
    auto board=ok;board.boardEqual=false;board.rulesEqual=false;board.paused=true;
    Check(pw::Missing(board)==(pw::Bit(pw::BoardDiffers)|pw::Bit(pw::RulesDiffer)|pw::Bit(pw::Paused)),"every failing term is recorded");
    auto unknown=ok;unknown.hereBoard=false;unknown.boardEqual=false;
    Check(pw::Missing(unknown)==pw::Bit(pw::HereBoardUnknown),"an unknown board is not also a different board");
    pw::Counters c;
    c.Record(0,2,2);c.Record(pw::Missing(peer),2,2);c.Record(pw::Missing(board),2,1);
    const auto json=c.Json();
    Check(json.find("\"waitFrames\":2")!=std::string::npos&&json.find("\"presentFrames\":1")!=std::string::npos&&
          json.find("\"lastMissing\":\"boardDiffers|rulesDiffer|paused\"")!=std::string::npos&&
          json.find("\"peerBodyNotReady\":1")!=std::string::npos&&json.find("\"lastPeerScene\":1")!=std::string::npos,
          "status names the terms that held the spawn back");
}
#include "guest_hits.hpp"
#include "health_only.hpp"
#include "bullets.hpp"
#include "movement.hpp"
#include "partner_wait.hpp"
#include "enemies.hpp"
#include "infected_pose.hpp"
#include "equipment.hpp"
#include "paired_encounter.hpp"
#include "guest_capture.hpp"
#include "paired_melee.hpp"
#include "enemy_roots.hpp"
#include "melee.hpp"
#include "off_guard.hpp"
#include "enemy_evaluation.hpp"
#include "human_fire.hpp"
#include "human_cover.hpp"
#include "combat_coordinator.hpp"
#include "pair_alignment.hpp"
#include "enemy_candidates.hpp"
#include "enemy_clip_checks.hpp"
#include "enemy_appearance.hpp"
#include "enemy_events.hpp"
#include "melee_owner.hpp"
#include "defender_snapshot.hpp"
#include "partner_probe.hpp"
#include "runner_root.hpp"
#include "melee_camera.hpp"
#include "runner_motion.hpp"
#include "guest_dodge.hpp"
#include "attack_root_wire.hpp"
#include "victim.hpp"
#include "grab.hpp"
#include "enemy_deaths.hpp"
#include "guest_death.hpp"
#include "bullet_death.hpp"
#include "weapon_melee.hpp"
#include "world_bullets.hpp"
#include "guest_combat.hpp"
#include "wave_spawns.hpp"
#include "spawn_claims.hpp"
#include "wave_binding.hpp"
#include "twin_skeleton.hpp"
#include "host_deaths.hpp"
#include "host_wounds.hpp"
#include "victim_roots.hpp"
#include "victim_combo.hpp"
#include "host_victim.hpp"
#include "runner_taunts.hpp"
#include "r43_bullet_response.hpp"
#include "assault_deaths.hpp"
#include "player_melee.hpp"
#include "guest_enemy_chain.hpp"
#include "assault_waves.hpp"
#include "wave_delivery.hpp"
#include "standing_grab.hpp"
#include "standing_hold.hpp"
#include "runner_swings.hpp"
#include "runner_windup.hpp"
#include "runner_duration.hpp"
#include "idle_runner.hpp"
#include "host_runner.hpp"
#include "runner_strikes.hpp"
#include "host_windup_continuation.hpp"
#include "runner_approach.hpp"
#include "peer_deaths.hpp"
#include "hardware_bullets.hpp"
#include "terminal_bullets.hpp"
#include "host_death.hpp"
#include "enemy_playback.hpp"
#include "death_presentation.hpp"
#include "player_dodge.hpp"
#include "player_feedback.hpp"
#include "impact_feedback.hpp"
#include "rescue_camera_trace.hpp"
#include "solo_rescue.hpp"
#include "tw_movement.hpp"
#include "tw_channel.hpp"
#include "tw_player_locator.hpp"
#include "tw_player_trace.hpp"
#include "tw_duplex.hpp"
#include "tw_root_commit.hpp"
#include "tw_root_hardware.hpp"
#include "command_delivery.hpp"
#include "tw_root_owner.hpp"
#include "player_traversal.hpp"
#include "tw_ingress.hpp"
#include "partner_probe_delay.hpp"
#include "tw_player_animation.hpp"
#include "partner_clip_lookup.hpp"
#include "aim_face_assets.hpp"
#include "aim_face_replay.hpp"
#include "aim_masks.hpp"
#include "aim_bank_selection.hpp"

static void TestPartnerAimFace(){
    aim_bank_selection_tests::Run();
    aim_face_asset_tests::Run();
    aim_mask_tests::Units();
    aim_face_replay_tests::Run();
}
#include "tw_frame_phase.hpp"
#include "enemy_leaves.hpp"
#include "partner_appearance.hpp"
#include "join_outfits.hpp"
#include "partner_native_draw.hpp"
#include "repeat_melee.hpp"
#include "r23_repeat_melee.hpp"
#include "enemy_retarget.hpp"
#include "enemy_segments.hpp"
#include "runner_practice.hpp"
#include "runner_trace.hpp"
#include "script_context.hpp"
#include "awareness.hpp"
#include "r50_awareness.hpp"
#include "enemy_stun.hpp"
#include "enemy_weapons.hpp"
#include "enemy_shots.hpp"
#include "human_shot_handoff.hpp"
#include "shield_trace.hpp"
#include "human_clip_lookup.hpp"
void HumanStockPlaybackTests();
void TestLimbReceiveWindow();
void CombinedReplayJobs(bool,bool,std::uint64_t);
void TestMovedInfectedPublisher();
void TestHumanReceiverMove(const std::filesystem::path&,const std::filesystem::path&);
void ReplaySparseInfected(const char*,const char*,unsigned depth=0,bool phases=false);
#include "assault_clocks.hpp"
#include "player_participants.hpp"
#include "throw_contacts.hpp"
#include "player_throw_damage.hpp"
#include "human_melee_hooks.hpp"
#include "human_melee_load.hpp"
#include "combined_writer.hpp"
#include "clicker_frenzy.hpp"
#include "../src/enemy_animation_samples.hpp"
#include "players.hpp"
#include "audio.hpp"
#include "lobby.hpp"
#include "lobby_report.hpp"
#include "enemy_perception.hpp"
#include "contacts.hpp"
#include "contact_geometry.hpp"
#include "victim_commands.hpp"
void R17EnemyCommandLoadUnits();
void R23NativePlayerFacePlayback();
#include "active_difficulty.hpp"
static void PacketHashAndCostUnits(){
    const auto hex=[](const join_flow::Bytes32& bytes){
        constexpr char digits[]="0123456789abcdef";std::string result;
        for(auto byte:bytes){result+=digits[byte>>4];result+=digits[byte&15];}return result;
    };
    auto signedPackets=std::async(std::launch::async,[&]{
        for(unsigned i=0;i<64;++i){
            const auto mac=join_flow::Sha(join_flow::Text("key"),{join_flow::Text("The quick brown fox "),join_flow::Text("jumps over the lazy dog")});
            Check(hex(mac)=="f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8","signed packet digest across parts");
        }
    });
    for(unsigned i=0;i<64;++i)Check(hex(join_flow::Sha({}, {join_flow::Text("a"),join_flow::Text("bc")}))==
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","independent unkeyed digest");
    signedPackets.get();
    standalone::FrameCost cost;cost.Sample(100,10000,10,false);cost.Sample(1100,5010000,70,false);
    cost.Sample(2100,6010000,80,true);cost.Sample(3100,20010000,120,true);cost.Sample(19000,90000000,200,true);
    std::ostringstream report;cost.Write(report);
    Check(report.str().find("\"unpaired\":{\"wallMs\":1000,\"frames\":60,\"processCpuMs\":500")!=std::string::npos&&
          report.str().find("\"paired\":{\"wallMs\":1000,\"frames\":40,\"processCpuMs\":1400")!=std::string::npos,
          "paired CPU totals exclude role changes and long interruptions");
}
static void Units() {
    r50_awareness_tests::Units();
    enemy_stun_tests::Units();
    r39_combat_tests::Units();
    std::cout<<"PASS r39 guest root continuity, measured damage, and delayed local finisher\n";
    r47_shot_tests::Units();
    r45_bullet_tests::Units();
    r44_death_tests::Units();
    r44_death_tests::HumanGrabArchive();
    r43_bullet_tests::Units();
    r42_root_tests::Units();
    r51_combo_tests::Units();
    r62_host_victim::Units();
    human_lookup_tests::Run();HumanStockPlaybackTests();human_handoff_tests::Run();
    r63_taunts::Units();r64_assault_tests::Units();r65_player_melee::Units();r66_enemy_phase::Units();r67_weapons::Units();r68_shots::Units();r70_assault_tests::Units();r71_player_participants::Units();
    {
        namespace samples=standalone::enemy_animation_samples;
        samples::Journal journal;std::uint32_t seq=1;
        while(!samples::Selected(seq))++seq;
        samples::Sample row{{11,23,1,1,2},7,53,61,81,0,seq,0,1};
        for(unsigned stage=1;stage<=3;++stage){row.stage=stage;journal.Add(row);journal.Add(row);}
        row.guestId=0;journal.Add(row);
        const auto json=journal.Json();
        Check(std::count(json.begin(),json.end(),'{')==3&&json.find("\"captureUs\":0")!=std::string::npos,
              "capture, storage and draw are separate events for the same sampled enemy command");
        std::cout<<"PASS r72 ordinary enemy animation samples and stage identity\n";
    }
    r52_death_tests::Units();
    r53_dodge_tests::Units();
    impact_tests::Run();
    rescue_camera_tests::Run();
    solo_rescue_tests::Run();
    r54_feedback_tests::Units();
    r55_wave_tests::Units();
    r83_wave_tests::Units();
    ArchivedArchetypes(); // The wave fixture closed its synthetic room.
    r84_grab_tests::Units();
    r85_hold_tests::Units();
    r86_swing_tests::Units();
    r87_windup_tests::Units();
    r88_swing_tests::Units();
    r89_idle_runner::Units();
    r90_host_runner::Units();
    r91_approach_tests::Units();
    r41_wound_tests::Units();
    r48_wound_tests::Units();
    r40_wave_tests::Units();
    r56_claim_tests::Units();
    r57_binding_tests::Units();
    r57_binding_tests::ClaimControls();
    ArchivedArchetypes();
    r59_host_death_tests::Units();
    r34_weapon_tests::Units();
    r35_bullet_tests::Units();TestTwelveWeeksMovement();tw_channel_tests::Units();tw_ingress_tests::Units();partner_probe_delay_tests::Units();
    tw_player_animation_tests::Units();partner_clip_tests::Run();TestTwelveWeeksFramePhase();
    TestPartnerAimFace();
    tw_player_locator_tests::Units();tw_player_trace_tests::Units();tw_root_commit_tests::Units();tw_root_owner_tests::Units();
    std::cout<<"PASS r46 ordinary remote world position and facing across native updates\n";
    std::cout<<"PASS r38 playable world-frame locator and bounded two-seat observations\n";
    std::cout<<"PASS Twelve Weeks command encoding and native replay, ordered LAN ingress, reconnect, and retail frame ABI\n";
    std::cout<<"PASS r34 ordinary weapon melee schema, target retirement and one-shot native debit\n";
    r33_bullet_death_tests::Run();
    std::cout<<"PASS r33 numbered guest bullet death, native readback, retransmission and independent host kills\n";
    r31_bullet_tests::Units();
    std::cout<<"PASS r31 Jackson bullet provenance, signed contacts and host impact geometry\n";
    r30_health_fixture::Units();
    std::cout<<"PASS r30 Jackson health-only source, provenance, readback and receipt fixtures\n";
    r29_death_tests::Run();
    r124_guest_death_tests::Units();
    std::cout<<"PASS r29 guest-originated native death, scoped retransmission and deferred local pair fixtures\n";
    R21EnemyEvaluationTests();r21_coordinator_fixture::Run();
    R25DefenderSnapshotTests();
    R25PartnerProbeTests();
    R26RunnerRootTests();
    R26MeleeCameraTests();
    std::cout<<"PASS r26 runner defense presentation and partner melee camera fixtures\n";
    R27AttackRootWireTests();
    R27RunnerMotionTests();
    R27GuestDodgeTests();
    std::cout<<"PASS r27 runner root motion and guest contextual dodge fixtures\n";
    TestR28VictimDamage();
    R28GrabCases();
    std::cout<<"PASS r28 victim-owned dodge and grab damage fixtures\n";
    join_outfit_tests::Run();r24_enemy_appearance_tests::Run();R24EnemyEventTests();R24MeleeOwnerTests();R22EnemyCandidateTests();R24EnemyLeafUnits();R23EnemyClipTests();r23_partner_appearance_tests::Run();r23_native_draw_fixture::Run();R22RepeatMeleeUnits();R23RepeatMeleeUnits();R21PairAlignmentUnits();
    R20OffGuardUnits();R17MeleeUnits();HumanCloseTargetTests();R17EnemyPerceptionUnits();R17ContactUnits();R17ContactGeometryUnits();
    HumanPreferenceTests();
    human_fire_fixture::Run();human_cover_fixture::Run();
    R15ScriptContextUnits();
    R16LobbyDifficultyUnits();R16ActiveDifficultyUnits();R16LobbyReportUnits();
    PacketHashAndCostUnits();
    R15AwarenessUnits();R15AudioUnits();
    EnemyRootContinuityUnits();ArchivedArchetypes();EnemyRetargetUnits();EnemySegmentUnits();RunnerPracticeUnits();RunnerTraceUnits();
    practiceProfile=false;Check(ActiveHandshakeBuild()==HandshakeBuild,"normal handshake version");
    practiceProfile=true;Check(ActiveHandshakeBuild()!=HandshakeBuild,"practice and ordinary clients cannot join each other");practiceProfile=false;
    GuestHitUnits();GuestCaptureUnits();MovementUnits();PartnerEntryWaitUnits();EnemyUnits();ArchivedArchetypes();EquipmentUnits();PairedMeleeUnits();R17VictimCommandUnits();R23NativePlayerFacePlayback();R17EnemyCommandLoadUnits();
    static_assert(HandshakeBuild!=0x3254464e);
    static_assert(ReleaseBuild("standalone-r100")!=ReleaseBuild("standalone-r101"));
    for(const auto previousBuild:{0x3832524eu,0x3733524eu,0x3833524eu,0x3933524eu,0x3034524eu,0x3134524eu,0x3234524eu,0x3334524eu,0x3434524eu,0x3534524eu,0x3634524eu,0x3734524eu,0x3834524eu,0x3934524eu,0x3035524eu,0x3135524eu,0x3235524eu,0x3335524eu,0x3435524eu,0x3535524eu,0x3635524eu,0x3735524eu,0x3835524eu,0x3935524eu,0x3036524eu,0x3136524eu,0x3236524eu,0x3336524eu,0x3436524eu,0x3536524eu,0x3636524eu,0x3736524eu,0x3836524eu,0x3936524eu,0x3037524eu}){
        join_flow::HostSession currentHost(28771,HandshakeBuild);
        join_flow::ClientSession previousGuest(28771,previousBuild);
        const join_flow::Endpoint host{0x7f000001,28773},guest{0x7f000001,28778};
        currentHost.UseOpenCode(true);currentHost.Start(100);
        auto hello=previousGuest.Start(101,host,join_flow::OpenCode);
        auto reply=currentHost.OnDatagram(102,guest,hello);
        Check(reply.has_value(),"old standalone handshake receives a reason");
        previousGuest.OnDatagram(103,host,*reply);
        Check(previousGuest.LastReason()==join_flow::Reason::BuildMismatch,"an earlier peer cannot join the paired weapon-effects protocol");
    }
    const Place here{HubNode,TheaterTask,0},there{HubNode,AquariumTask,0},fight{4321,7654,1};
    Check(SamePlace(Scene::Hub,here,Scene::Hub,here),"same hideout");
    Check(!SamePlace(Scene::Hub,here,Scene::Hub,there),"different hideouts");
    Check(!SamePlace(Scene::Hub,here,Scene::Loading,here),"loading outside presentation");
    Check(!SamePlace(Scene::Encounter,{4321,7654,0},Scene::Encounter,{4321,7654,0}),"encounter requires host start");
    Check(!SamePlace(Scene::Encounter,fight,Scene::Encounter,{4321,7654,2}),"old encounter rejected");
    join_flow::Bytes32 key{};key[0]=43;
    Control a,b,wrong;a.Start(key,false);b.Start(key,true);key[0]=12;wrong.Start(key,true);
    Presence owner;owner.look=0x973b10e1bc98ab63ULL;owner.place=here;owner.scene=Scene::Hub;owner.body=Sample(17);owner.bodyReady=true;
    owner.fxIncarnation=0xb43d11ab2919f19cULL;
    const auto wire=a.Encode(ControlKind::State,owner);
    auto altered=wire;altered[96]^=1;
    ControlMessage message;
    Check(!b.Receive(altered,10,message)&&!wrong.Receive(wire,10,message),"altered pose and foreign session rejected");
    auto wrongBinding=wire;wrongBinding[144]^=1;
    Check(!b.Receive(wrongBinding,10,message),"body binding is authenticated with presence");
    Check(b.Receive(wire,10,message)&&message.presence.body.v==owner.body.v&&message.presence.place==here&&
          message.presence.fxIncarnation==owner.fxIncarnation,"pose and FX binding round-trip");
    Check(!b.Receive(wire,11,message),"repeated sequence refused");
    Check(!b.Fresh(5010),"stale connection");
    owner.body.v[0]=std::numeric_limits<float>::quiet_NaN();
    Check(!ValidBody(owner.body)&&b.Receive(a.Encode(ControlKind::State,owner),12,message)&&!message.presence.bodyReady&&
          !message.presence.fxIncarnation,"nonfinite pose also withdraws its FX binding");
    Check(!b.Receive(wire,13,message)&&!b.Peer().fxIncarnation,"older presence cannot restore the withdrawn body");
    owner.body=Sample(0);owner.body.v[7]=3;Check(!ValidBody(owner.body),"nonunit rotation");
    alignas(16) std::array<unsigned char,256> actor{};
    alignas(16) std::array<std::uintptr_t,3> slot{};slot[1]=reinterpret_cast<std::uintptr_t>(actor.data());
    const std::uint32_t generation=8;std::memcpy(actor.data()+0x94,&generation,4);
    native::Handle live{reinterpret_cast<std::uintptr_t>(slot.data()),generation};
    Check(native::Resolve(live)==slot[1],"local engine handle");++live.generation;
    Check(!native::Resolve(live),"recycled generation");--live.generation;actor[0x0c]=1;
    Check(!native::Resolve(live),"retired actor");
    auto read=[](auto at,auto& value){return native::Read(at,value);};
    Check(!standalone::GenerationGone(live,read),"deferred removal flag does not release the old generation");
    ++live.generation;Check(standalone::GenerationGone(live,read),"recycled slot released");--live.generation;
    slot[1]=0;Check(standalone::GenerationGone(live,read),"cleared storage released");
    standalone::Departure departure;Check(departure.Begin(3,7,0,100,1,true,2),"mouse entry");
    Check(!departure.Observe(7,100,20,true)&&!departure.Observe(8,101,20,true),"same game frame counted once");
    Check(!departure.Observe(8,110,21,false)&&!departure.Observe(8,115,22,true)&&departure.Observe(8,120,23,true)==8,"active writes reset the two quiet frames");
    Check(!departure.MayIssue(8,7)&&departure.MayIssue(8,8),"same authenticated sequence on both PCs");
    Check(!departure.Observe(8,15100,24,true)&&!departure.MayIssue(8,8),"timed out without starting");
    AnimationUnits(here);
    HudAndPartnerTravel();
    PartnerNavigation();
    PartnerWaitDiagnostics();
    EncounterBodyRead();
    standalone::LevelListener singleton;
    const native::Handle first{32,2},second{48,3};
    Check(singleton.Add(first,false)&&!singleton.Add(second,true)&&singleton.recipient==first,"one level-load subscription with two actors");
    Check(!singleton.Remove(true)&&singleton.recipient==first&&singleton.Remove(true),"partner leaving preserves the local subscription");
    Check(singleton.Add(first,false)&&!singleton.Add(second,true)&&!singleton.Remove(false)&&singleton.recipient==second,"promote remaining subscriber on local teardown");
    R15PlayerSessionUnits();
}
#include "join_run_board.hpp"
#include "boss_start.hpp"
struct Script {
    endpoint_run::Game& run;
    unsigned calls{};
    ej::Run Capture(){
        auto read=[&](std::uint64_t at,auto& value){return run.memory->ReadBytes(at,&value,sizeof(value));};
        return encounter_start::CaptureRun(read,0);
    }
    bool Paused(){return false;} bool InHub(){return true;}
    unsigned Thread(){return 1;} std::uint64_t Tick(){return GetTickCount64();}
    void Send(const std::array<std::uint64_t,3>& args){
        Check(args[0]==ej::PlayerNextTask&&reinterpret_cast<const ej::Box*>(args[1])->payload==1,"same board photo");
        ++calls;
    }
};
#include "peer_commands.hpp"
#include "peer_melee.hpp"
static void Endpoint(bool guest,Hub hub,unsigned port,int savedPreset,std::string_view ordering,bool menuSetup=false,bool overlap=false,bool together=false) {
    setup::enabled=menuSetup;
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"WinSock startup");
    const auto localPort=static_cast<std::uint16_t>(guest?port+5:port);
    join_flow::WindowConfig cfg;cfg.window=true;cfg.codeOff=true;cfg.bindIp=0x7f000001;cfg.bridgePort=localPort;
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",localPort+1));
    Check(network.Start(cfg),"control socket");
    const auto role=guest?ej::Role::Join:ej::Role::Host;
    ej::Session session(role,ej::RandomBoot());
    EncounterEnemyFixture enemy(guest,hub==Hub::Theater);
    enemy_fixture::PairNpcPose npcPose(guest);
    r17_peer_fixture::Commands victimCommands(guest,ordering);
    auto meleeSelector=std::make_unique<r20_peer_melee::Fixture>(guest,hub==Hub::Theater?1u:2u);
    ej::HookState hooks;ej::NetCounters net;ej::Address peer{};
    std::optional<ej::Signer> signer;
    const bool ellie=(hub==Hub::Theater)!=guest;
    const auto otherCharacter=hub==Hub::Theater?0x66bfa11ab9df3a09ULL:0x5ac2bca6be9fe044ULL;
    constexpr std::uint64_t elliePatrol=0xb24049aeb2888ba3ULL,molotov=0x2a3164cb4a1c95d9ULL,rifle=0x0ffbe6b3052573baULL;
    const auto ownLook=ellie?elliePatrol:otherCharacter;
    const auto peerLook=ellie?otherCharacter:elliePatrol;
    bool hubItems{},encounterItems{};
    const auto ownCharacter=ellie?0u:(hub==Hub::Theater?5u:1u);
    const auto ownTask=ownCharacter==1u?AquariumTask:TheaterTask;
    const auto wanted=hub==Hub::Theater?TheaterTask:AquariumTask;
    endpoint_run::Game run(guest,savedPreset,ownCharacter,ownLook,ownTask);
    std::optional<ej::HostRules> offer,received;
    if(!guest&&!menuSetup){offer=run.CreateHost();session.OfferRules(ej::RulesId(*offer));}
    shared.ready=true;shared.hostRunWait=shared.entryReturnSupported=together;
    if(guest){
        shared.Apply(shared.flow.EnterAddress(true));
        if(menuSetup){
            const auto target=setup::Invite::Read(L"127.0.0.1:"+std::to_wstring(port));
            Check(target&&shared.BeginJoining(shared.flow.Attempt(),*target,GetTickCount64()),"JOIN local address");
        }else Check(shared.ConfirmAddress(shared.flow.Attempt(),{0x7f000001,static_cast<std::uint16_t>(port)},L"127.0.0.1",GetTickCount64()),"typed host address");
    }else if(menuSetup){shared.menuHooks=true;Check(shared.BeginHosting(),"HOST immediately at menu");}
    else shared.NewRun();
    Scene scene=guest||menuSetup?Scene::Menu:Scene::Hub;
    std::uint64_t hubAt{},loadingAt{},encounterAt{},leaveAt{},promptAt{};bool heldStart{};bool sawPeerInFight{},sentStart{},removalSeen{};
    namespace wait=standalone::entry_wait;
    wait::Controller entryBarrier;entry_fixture::GameClock entryGame;
    const bool fastLoader=(hub==Hub::Theater)!=guest;
    std::uint32_t waitEpoch{};
    bool heldDuringLoad{},heldForPlacement{},entryWaitVerified{};
    std::uint64_t earlyAt{},hostRunAt{};
    bool checkedBoard{};
    Script script{run};standalone::Departure departure;
    namespace movement=standalone::tw_state;
    unsigned receivedPoses{},seenBends{},fightBends{};bool firstBend{},sawDelay{};
    Place boundPlace{};std::uint64_t boundTicket{};std::uint32_t drawnSeq{};
    const auto publishPose=[&](std::uint64_t now,float bend){
        const auto ticket=shared.flow.Attempt();
        if(boundTicket!=ticket||boundPlace!=shared.local.place){
            boundTicket=ticket;boundPlace=shared.local.place;drawnSeq=0;
            movement::frames.Bind(ticket,boundPlace,peerLook);
        }
        movement::Frame f;
        Check(movement::frames.Begin(f,ticket,shared.local.place,ownLook),"current sender scope bound");
        const float turn=(guest?-1.f:1.f)*bend;
        f.at=now;f.sourceUs=now*1000;f.locator.position={shared.local.body.v[0]+turn*4,0,0};
        f.locator.rotation={0,turn,0,std::sqrt(1-turn*turn)};
        for(std::size_t i=0;i<5;++i){
            f.spine[i*4+1]=turn;f.spine[i*4+3]=f.locator.rotation[3];
        }
        f.spineValid=true;f.ownerAlive=true;f.flags[3]=bend>.4f?1:0;
        f.flags[11]=static_cast<std::uint8_t>(bend*128.f);
        f.commands=tw_channel_tests::BindCommands(static_cast<std::uint32_t>(now));
        movement::frames.Publish(std::move(f));
    };
    const auto takeDraw=[&](float& bend){
        standalone::tw_movement::Display draw;
        movement::Remote latest;
        if(!movement::frames.Draw(boundTicket,boundPlace,peerLook,standalone::tw_movement::NowMs(),8.,latest,draw)||
           !draw.locatorValid||!draw.vectorsValid||drawnSeq==latest.seq)return false;
        drawnSeq=latest.seq;bend=latest.flags[11]/128.f;
        const auto sign=guest?1.f:-1.f;
        Check(latest.owner.look==peerLook&&latest.owner.place==shared.local.place&&latest.owner.stream&&latest.sourceUs,
              "authenticated partner and exact room in movement draw");
        Check(sign*draw.locator.rotation[1]>0.f&&sign*draw.vectors[1]>0.f&&
              sign*(draw.locator.position[0]-shared.other.body.v[0])>0.f&&
              std::abs(draw.locator.rotation[1])<1.01f,"owner rotation, translation and five-vector pose reach receiver");
        return true;
    };
    const auto begin=GetTickCount64();
    while(GetTickCount64()-begin<18000) {
        auto now=GetTickCount64();
        if(overlap&&!guest&&scene==Scene::Loading&&!sentStart&&shared.other.scene==Scene::Hub&&
            shared.peerFresh&&shared.boardsMatch&&shared.rulesMatch){
            Check(!shared.actorAllowed&&shared.WaitingForGuest(),"early arrival grants no actor");
            if(!earlyAt)earlyAt=now;
            if(now-earlyAt>=1200){
                std::cout<<"PASS r732 guest imported the board before host arrival\n";
                scene=Scene::Hub;
            }
        }
        shared.PublishFrameScene(scene,scene==Scene::Hub?hub:Hub::Unknown,session.CurrentSeq(),now);
        shared.local.character=ownCharacter;shared.local.look=ownLook;
        shared.local.place=scene==Scene::Hub?Place{HubNode,wanted,0}:Place{4321,7654,session.CurrentSeq()};
        shared.local.body=Sample(guest?7.0f:13.0f);
        shared.local.bodyReady=scene==Scene::Encounter||(scene==Scene::Hub&&departure.stage==standalone::Departure::Stage::Idle);
        const bool swapItems=scene==Scene::Encounter&&hub==Hub::Aquarium;
        shared.local.held={shared.local.bodyReady,(ellie!=swapItems)?molotov:rifle};
        shared.local.heldAt=now;
        now=network.Before(now);
        if(menuSetup&&shared.flow.State()==Stage::Failed&&!leaveAt&&!hubAt)
            throw std::runtime_error(FailureText(shared.flow.Error()));
        if(setup::lobby&&guest&&shared.flow.State()==Stage::Selecting){
            // Choose, get ready, take it back, get ready again. Only the network thread's
            // code may leave this stage, once the host has launched.
            shared.selectPending=false;
            static const auto since=now;
            shared.selectionValid=true;shared.selectedCharacter=ownCharacter;shared.selectedLook=ownLook;
            const auto spent=now-since;
            shared.preRun.SetSeat({ownCharacter,ownLook,(spent>=300&&spent<600)||spent>=900});
        }
        else if(guest&&shared.flow.State()==Stage::Selecting){
            shared.selectPending=false;
            if(menuSetup){
                Check(shared.preRun.link.verified&&!shared.preRun.targets.Outside()&&!shared.flow.Paired(),"verified local path before choice");
                shared.selectionValid=true;shared.selectedCharacter=ownCharacter;shared.selectedLook=ownLook;
                Check(shared.ChooseGuest()&&shared.flow.State()==Stage::WaitingHost,"guest waits after choice");
                std::cout<<"PASS r674 guest connected on local UDP and chose "<<(ellie?"Ellie":"Tommy")<<" before the host run\n";
            }else shared.Apply(shared.flow.CharacterConfirmed(now));
        }
        if(menuSetup&&!guest&&!offer&&shared.flow.State()==Stage::HostSetup){
            auto& link=shared.preRun.link;
            Check(link.verified&&!shared.flow.Paired(),"host menu before gameplay");
            if(setup::lobby){
                static unsigned changes{};static bool last{};static std::uint64_t readyAt{};
                if(!shared.preRun.seat.Chosen())shared.preRun.SetSeat({ownCharacter,ownLook,true});
                if(link.theirs.ready!=last){last=link.theirs.ready;++changes;readyAt=now;}
                if(!link.started&&last&&changes==3&&now-readyAt>=200){
                    Check(link.other.kind==setup::Kind::Lobby&&link.theirs.look==peerLook,"guest ready in the lobby, not committed");
                    auto seat=shared.preRun.seat;seat.starting=true;shared.preRun.SetSeat(seat);
                    link.Choose(ownCharacter,ownLook);link.started=true;link.next=0;
                    std::cout<<"PASS r835 host saw ready, taken back and ready again, then launched\n";
                }
            }else
            if(!link.ready)link.Choose(ownCharacter,ownLook);
            if(link.other.kind==setup::Kind::Ready){
                Check(link.other.character==(hub==Hub::Theater?5u:0u)&&link.other.look==peerLook&&!run.created,"host has guest choice before creating run");
                link.started=true;
                if(overlap)shared.FirstHub(hub);
                if(together&&!hostRunAt){
                    // The host's game loads for a while before it creates its run.
                    hostRunAt=now+1500;
                    link.departure={hub,static_cast<std::uint32_t>(run.Context().mode),{savedPreset,savedPreset,savedPreset,savedPreset,savedPreset,savedPreset}};
                    Check(link.departure.Valid(),"host start");scene=Scene::Loading;
                }
                if(now<hostRunAt){Sleep(5);continue;}
                offer=run.CreateHost();session.OfferRules(ej::RulesId(*offer));
                scene=overlap?Scene::Loading:Scene::Hub;
                std::cout<<"PASS r674 host received guest choice and confirmed simulated stock setup\n";
            }
        }
        join_flow::PairingView v;
        if(!signer&&join_flow::ReadPairing(&NoReturnJoinPairing,v)&&v.paired) {
            signer.emplace(v.key);waitEpoch=v.epoch;peer=ej::MakeAddress(L"127.0.0.1",v.peerBridgePort+1);
            enemy.hits.Pair(v.key);npcPose.Pair(v.key);victimCommands.Pair(v.key);meleeSelector->Pair(v.key);
        }
        const bool live=run.created&&scene!=Scene::Menu;
        if(signer) {
            auto fresh=[&]{return run.FreshBoard();};
            auto tx=[&](std::span<const std::uint8_t> b){
                if(guest&&b.size()==ej::EnemyWireBytes&&b[4]==ej::GuestBulletDeathsVersion&&b[5]==0&&!enemy.finishingMove&&!enemy.bulletReceipt)return true;
                if(guest&&b.size()==ej::EnemyWireBytes&&b[4]==ej::GuestDeathsVersion&&b[5]==0){
                    if(!enemy.finishingMove&&!enemy.rawReceipt)return true;
                    if(!enemy.dropProof){enemy.dropProof=true;return true;}
                    if(!enemy.duplicateProof){enemy.duplicateProof=true;udp.Send(peer,b);}
                }
                return udp.Send(peer,b);
            };
            auto rules=[&](const ej::HostRules& r){
                Check(guest&&ej::ValidRules(r)&&(!received||*received==r),"one signed offer belongs to the paired host");
                received=r;
            };
            ej::Progress pr{session.CurrentSeq(),scene==Scene::Encounter,0};
            enemy.Step(session,pr.loaded,now,npcPose.Complete());
            npcPose.Step(session,enemy.book,pr.loaded,now);
            victimCommands.Step(session,pr.loaded,now);meleeSelector->Step(session,pr.loaded,now);
            // The two real processes finish their local checks on different ticks.
            // Publish the host fixture NPC ID only after its own assertions pass.
            if(!guest&&sawPeerInFight&&entryWaitVerified&&enemy.Complete()&&npcPose.Complete()&&victimCommands.Complete()&&meleeSelector->Complete()&&hubItems&&encounterItems)pr.spawn=enemy.Id();
            auto hit=[&](std::span<const std::uint8_t> b,const sockaddr_in& from,std::uint64_t){return meleeSelector->Receive(b,from,peer,now)||victimCommands.Receive(b,from,peer,now)||enemy.ReceiveHits(b,now)||npcPose.Receive(b,from,peer,now);};
            ej::Pump(udp,*signer,peer,session,guest?&hooks.latch:nullptr,net,now,live,live?run.state:ej::BoardState{},
                     fresh,tx,pr,offer?&*offer:nullptr,rules,&enemy.book,nullptr,hit);
            enemy.TransmitHits(now,tx);npcPose.Send(now,tx);victimCommands.Send(now,tx);meleeSelector->Send(now,tx);
        }
        const auto& rulesNow=guest?received:offer;
        network.After(now,live,rulesNow.has_value(),rulesNow?static_cast<int>(rulesNow->mode):-1,rulesNow?ej::RulesId(*rulesNow):0,
                      run.state.known,run.state.digest,session.PeerPresent(now),live?std::string_view(run.canonical):std::string_view{});
        if(shared.actorAllowed)Check(run.created&&run.state.known&&run.Context().active&&(!guest||(run.confirmed&&run.writes)),
                                    "native ownership follows local run creation and verified board import");
        if(shared.actorAllowed&&shared.other.look==peerLook&&shared.other.scene==scene&&shared.other.place==shared.local.place&&shared.other.held.valid){
            Check(shared.other.held.id==((ellie!=swapItems)?rifle:molotov),"signed item belongs to the opposite owner in this scene");
            if(scene==Scene::Hub)hubItems=true;
            if(scene==Scene::Encounter)encounterItems=true;
        }
        wait::ObserveScene(scene==Scene::Encounter,session.CurrentSeq(),now);
        wait::Service(entryBarrier,now,waitEpoch,session,signer.has_value());
        entryGame.Frame(now);
        if(wait::encounterScene&&shared.actorAllowed)wait::clock.Script(entryGame,now,session.CurrentSeq());
        if(wait::WorldHeld(now)&&entryGame.frameRate==ej::HoldClock){
            if(shared.other.scene==Scene::Loading)heldDuringLoad=true;
            if(shared.other.scene==Scene::Encounter&&
               (entryBarrier.State()==wait::Reason::LocalReplica||entryBarrier.State()==wait::Reason::PeerReplica))
                heldForPlacement=true;
        }
        if(!entryWaitVerified&&entryBarrier.State()==wait::Reason::Released){
            Check(heldForPlacement&&(!fastLoader||heldDuringLoad)&&entryGame.holds>0,
                  "actual per-frame hold covers delayed level loads and replica placement");
            Check(shared.other.partnerSeenStart==session.CurrentSeq()&&shared.local.partnerSeenStart==session.CurrentSeq()&&
                  !wait::WorldHeld(now),"both endpoints acknowledged encounter placement before the clock released");
            entryWaitVerified=true;
        }
        if(together&&!guest&&shared.WaitingForGuest())heldStart=true;
        if(together&&guest&&shared.flow.Early()&&shared.flow.State()==Stage::ConfirmingRun){
            Check(!received&&!network.PendingBoard()&&!shared.flow.Paired()&&shared.admittedHostHub==hub&&shared.flow.StartRun(),
                  "guest leaves its menu before the host's run exists");
            scene=Scene::Loading;earlyAt=now;
        }
        if(together&&guest&&!run.created&&shared.flow.State()==Stage::LoadingRun&&!shared.flow.Early()){
            const auto pending=network.PendingBoard();
            Check(received&&pending&&shared.rulesMatch&&!shared.HoldRun(true)&&
                  shared.preRun.link.departure.difficulty[0]==static_cast<std::int32_t>(received->preset)&&now-earlyAt>1000&&HostTask(shared.admittedHostHub,HubNode,ownTask)==wanted,
                  "the host's run arrives while the guest loads");
            run.StageGuest(shared.hostType,*received,*pending);run.CreateGuest(*received,*pending);
            run.memory->Put(0x4162d28,wanted);scene=Scene::Hub;earlyAt=0;
            std::cout<<"PASS r821 guest loaded with the host and took its run on arrival\n";
        }
        if(menuSetup&&!guest&&(scene==Scene::Hub||(overlap&&scene==Scene::Loading))&&shared.sessionPresent&&shared.peerFresh&&shared.other.scene==Scene::Menu){
            Check(shared.WaitingForGuest(),"guest overwrite prompt blocks both board actions");heldStart=true;
        }
        if(guest&&shared.flow.State()==Stage::ConfirmingRun){
            if(menuSetup&&!promptAt)promptAt=now;
            if(menuSetup&&now-promptAt<500){Sleep(5);continue;} // Leave the guest at overwrite.
            const auto pending=network.PendingBoard();
            const auto joinedTask=HostTask(shared.admittedHostHub,HubNode,ownTask);
            Check(received&&pending&&!run.created&&!run.state.known&&joinedTask==wanted,"guest has signed rules, a transferred host board and the admitted hideout before creation");
            if(overlap){
                Check(shared.other.scene==Scene::Loading&&!shared.actorAllowed,"guest resumes during signed host load");
                std::cout<<"PASS r732 guest starts with the signed destination during host loading\n";
            }
            run.StageGuest(shared.hostType,*received,*pending);
            Check(shared.flow.StartRun(),"character confirmed after the authenticated host settings are staged");
            run.CreateGuest(*received,*pending);
            run.memory->Put(0x4162d28,joinedTask);scene=Scene::Hub;
        }
        if(overlap&&guest&&scene==Scene::Hub&&!hubAt){
            if(!shared.actorAllowed){
                Check(shared.BlockBoardStart(2)&&shared.BlockBoardStart(3),"early guest start reached stock");
                if(!earlyAt)earlyAt=now;
                checkedBoard=now-earlyAt>=500;
            }else{
                Check(checkedBoard&&shared.flow.Client()&&!shared.WaitingForArrival(),"missed joined guest handoff");
                std::cout<<"PASS r732 guest photo and menu held until matching host arrival\n";
            }
        }
        if(shared.actorAllowed&&scene==Scene::Hub&&shared.other.look==peerLook&&shared.other.bodyReady&&
           SamePlace(scene,shared.local.place,shared.other.scene,shared.other.place)) {
            Check(shared.other.body.v[0]==(guest?13.f:7.f),"partner movement");
            if(!hubAt)hubAt=now;
            if(departure.stage==standalone::Departure::Stage::Idle)publishPose(now,((now-hubAt)/90)%2?.5f:.25f);
            float bend{};
            if(takeDraw(bend)){
                Check(bend==.5f||bend==.25f,"partner's authenticated hideout state");
                if(!receivedPoses)firstBend=bend==.5f;else if(firstBend!=(bend==.5f))++seenBends;
                ++receivedPoses;
            }
        }
        if(!guest&&hubAt&&now-hubAt>500&&seenBends&&!sentStart) {
            if(menuSetup){
                Check(heldStart&&!shared.BlockBoardStart(2)&&!shared.BlockBoardStart(3),
                      "release host board actions only after signed hideout arrival");
                std::cout<<"PASS r674 host waited through guest overwrite before board departure\n";
            }
            departure.Begin(shared.flow.Attempt(),session.CurrentSeq(),0,now,1,false,2);
            session.BeginStart(1,false,run.FreshBoard(),now);sentStart=true;
        }
        if(guest&&hubAt&&hooks.latch.Now()==ej::Phase::Armed&&departure.stage==standalone::Departure::Stage::Idle)
            departure.Begin(shared.flow.Attempt(),0,session.CurrentSeq(),now,1,false,3);
        if(departure.stage==standalone::Departure::Stage::Draining){
            // Each endpoint removes its hideout partner and waits for the engine to free it.
            const bool quiet=now-departure.since>(guest?230u:40u);
            const bool partnerOwned=now-departure.since<=(guest?90u:320u);
            if(partnerOwned){
                Check(standalone::PlanPartner(true,true,true,true,removalSeen,true,true)==standalone::PartnerAction::Release,"partner removed before travel");
                removalSeen=true;
            }else Check(standalone::PlanPartner(false,true,true,true,false,true,true)==standalone::PartnerAction::Hold,"no replacement before the encounter");
            shared.local.readyStart=departure.Observe(session.CurrentSeq(),now,now/16,standalone::ReadyToTravel(quiet,partnerOwned));
            if(!quiet||partnerOwned){Check(!departure.MayIssue(shared.local.readyStart,shared.other.readyStart),"start waits for peer writers and partner removal");sawDelay=true;}
            if(departure.MayIssue(shared.local.readyStart,shared.other.readyStart)){
                if(guest){ej::AfterNative(hooks,script,ej::VmCallSite,19);Check(script.calls==1&&hooks.latch.Sends()==1,"one guest native start");}
                Check(sawDelay&&removalSeen&&seenBends&&receivedPoses>1,"two changing joint poses observed and partner removed before start");
                departure.stage=standalone::Departure::Stage::Issued;scene=Scene::Loading;loadingAt=now;
                movement::frames.Bind(0,{},0);boundTicket=0;boundPlace={};
            }
        }
        if(scene==Scene::Loading&&loadingAt&&now-loadingAt>(fastLoader?150u:1900u))scene=Scene::Encounter;
        if(scene==Scene::Encounter&&shared.local.scene==scene&&shared.actorAllowed&&shared.other.look==peerLook&&shared.other.bodyReady&&
           SamePlace(scene,shared.local.place,shared.other.scene,shared.other.place)) {
            if(!encounterAt)encounterAt=now;
            publishPose(now,((now-encounterAt)/90)%2?.75f:.375f);
            float bend{};
            if(takeDraw(bend)){
                Check(boundPlace.start==1&&(bend==.75f||bend==.375f),"the new encounter supplies its own movement");
                fightBends|=bend==.75f?1u:2u;
                if(now-encounterAt>(fastLoader?400u:2100u)){
                    shared.local.spawned=true;shared.local.replicaReadyStart=boundPlace.start;shared.local.replicaReadyAt=now;
                }
                sawPeerInFight=fightBends==3;
            }
        }
        const auto& peerProgress=session.PeerProgress();
        const bool hostFinished=peerProgress.loaded&&peerProgress.seq==session.CurrentSeq()&&peerProgress.spawn==111;
        const bool encounterVerified=run.created&&run.state.known&&(!guest||(run.confirmed&&run.writes))&&sawPeerInFight&&entryWaitVerified&&enemy.Complete()&&npcPose.Complete()&&victimCommands.Complete()&&meleeSelector->Complete()&&hubItems&&encounterItems;
        if(guest&&encounterVerified&&hostFinished&&!leaveAt){shared.Apply(shared.flow.Leave());leaveAt=now;}
        if(encounterVerified&&!shared.actorAllowed&&(!guest||(leaveAt&&now-leaveAt>650))){
            Check(movement::frames.stateSent>2&&movement::frames.commandsSent>2&&movement::frames.stateReceived>2&&
                  movement::frames.commandsReceived>2,"both paired movement streams crossed real UDP in both directions");
            std::cout<<"TW UDP sent="<<movement::frames.stateSent<<","<<movement::frames.commandsSent
                     <<" received="<<movement::frames.stateReceived<<","<<movement::frames.commandsReceived<<"\n";
            std::cout<<"PASS "<<(guest?"guest":"host")<<" joined hideout, applied "<<receivedPoses
                <<" moving and rotating skeletal samples, removed both partners before the start, applied changing poses in the same encounter, paired entry wait verified, owner equipment verified, infected position and facing verified, signed attack root travel verified, victim-owned dodge and grab damage verified, shared enemy health and death verified, "
                <<(enemy.finishingMove?"P2 melee finisher":"P2 lethal shot")
                <<" confirmed on P1, P1 kill mirrored on P2 on a separate spawn, repeated delivery and delayed health verified, P2 attacking and defending melee poses verified on P1, "
                <<(guest?"P2 bridged initial and post-melee 16.7-unit gaps and retargeted a position-driven pose":"host supplied changing named-joint translations")
                <<", and left; "<<victimCommands.Evidence()<<" "<<meleeSelector->Evidence()<<enemy.HitEvidence()<<" "<<run.Evidence()<<"\n";return;
        }
        Sleep(8);
    }
    std::ostringstream why;
    why<<"two-PC fixture timed out. movement="<<sawPeerInFight<<" wait="<<entryWaitVerified<<" enemy="<<enemy.Complete()
       <<" "<<victimCommands.Evidence()<<" "<<meleeSelector->Evidence()<<" infectedPose="<<npcPose.Complete()<<" rootBegin="<<npcPose.joinedSmoothly<<" rootReturn="<<npcPose.returnedSmoothly
       <<" coreLow="<<npcPose.sawLowJoint<<" coreHigh="<<npcPose.sawHighJoint<<" first="<<npcPose.first<<" turned="<<npcPose.turned
       <<" victimDamageQueued="<<npcPose.damage.queued<<" mirrored="<<npcPose.damage.mirrored<<" native="<<npcPose.damage.native<<" hp="<<npcPose.damage.health
       <<" signedRootStart="<<npcPose.authoredStart<<" signedRootLunge="<<npcPose.authoredLunge
       <<" offense="<<npcPose.offensive<<" defense="<<npcPose.defensive<<" resumed="<<npcPose.resumed<<" hubItems="<<hubItems<<" encounterItems="<<encounterItems
       <<" hp="<<enemy.health<<" applications="<<enemy.applies<<" acknowledgments="<<enemy.hits.acknowledged.load()
       <<" lastPeerSpawn="<<session.PeerProgress().spawn<<" barrier="<<entryBarrier.Json(GetTickCount64())<<" network="<<network.Status();
    throw std::runtime_error(why.str());
}
void TestInfectedClipBanks();
#include "idle_face_stream.hpp"
#include "playable_face_streams.hpp"
#include "contextual_dodge_motion.hpp"
#include "ground_motion.hpp"
#include "r98_dodge_targets.hpp"
#include "dodge_targets.hpp"
#include "dodge_merge.hpp"
#include "dodge_world.hpp"
#include "dodge_authority.hpp"
#include "runner_contacts.hpp"
#include "runner_local_hits.hpp"
#include "guest_runner_landing.hpp"
#include "runner_windup_selection.hpp"
#include "runner_strike_reach.hpp"
#include "stalker_swings.hpp"
#include "stalker_branches.hpp"
#include "infected_hit_sequence.hpp"
#include "infected_flinch_tracks.hpp"
#include "infected_melee_positions.hpp"
#include "finisher_owner_timing.hpp"
#include "finisher_after_death.hpp"
#include "infected_finisher_handoff.hpp"
#include "player_free_swing.hpp"
#include "infected_native_draw.hpp"
#include "physical_infected_melee.hpp"
#include "paired_infected_impact.hpp"
#include "infected_start_frame.hpp"
#include "knife_windups.hpp"
#include "first_knife_impact.hpp"
#include "native_impact_pair.hpp"
#include "contextual_impact.hpp"
#include "contact_frames.hpp"
#include "returned_dodge.hpp"
#include "dodge_inputs.hpp"
#include "dodge_opening.hpp"
#include "runner_opening_frames.hpp"
#include "runner_strike_frames.hpp"
#include "generic_stage_inputs.hpp"
#include "host_human_attack.hpp"
#include "human_melee_replication.hpp"
#include "signed_dodge_target.hpp"
#include "signed_finisher.hpp"
#include "runner_contact_readback.hpp"
#include "dodge_counter_inputs.hpp"
#include "dodge_callback_target.hpp"
#include "signed_stage_adapters.hpp"
#include "finisher_occupancy.hpp"
#include "runner_contact.hpp"
#include "finisher_camera.hpp"
#include "failed_encounter_camera.hpp"
#include "signed_knife_chain.hpp"
#include "signed_flinch.hpp"
#include "engaged_interrupt.hpp"
#include "stage_priority.hpp"
#include "signed_occupancy.hpp"
#include "owner_contact_evidence.hpp"
#include "partner_grab_prompt.hpp"
#include "grapple_rescue.hpp"
#include "rescue_alignment.hpp"
#include "rescue_continuity.hpp"
#include "rescue_speech.hpp"
#include "rescue_camera_target.hpp"
#include "rescue_dialog.hpp"
#include "voice_rows.hpp"
#include "engaged_buddy_save.hpp"
#include "rescue_placed_gap.hpp"
#include "rescue_grant.hpp"
#include "rescue_approach.hpp"
#include "breakable_glass.hpp"
#include "door_sync.hpp"
#include "partner_bench.hpp"
#include "extra_bench.hpp"
#include "hideout_positions.hpp"
#include "stalled_chain.hpp"
#include "windup_retry.hpp"
#include "prior_signed_release.hpp"
#include "killing_move_roles.hpp"
#include "stunned_runner_prompt.hpp"
#include "stun_finder_trace.hpp"
#include "assault_evidence.hpp"
#include "partner_melee_camera.hpp"
#include "one_start_rule.hpp"
#include "partner_fight.hpp"
#include "bound_confirmation.hpp"
#include "lethal_timing.hpp"
#include "host_wave.hpp"
#include "infected_hold.hpp"
#include "signed_reach.hpp"
#include "combat_journals.hpp"
#include "host_frame_service.hpp"
#include "host_kill_credit.hpp"
#include "signed_predecessor.hpp"
#include "dodge_admission.hpp"
#include "grab_entry.hpp"
#include "infected_clips.hpp"
#include "paired_body_placement.hpp"
#include "host_hang.hpp"
#include "holdout_stability.hpp"
#include "admitted_placement.hpp"
#include "finisher_presentation.hpp"
#include "rescue_status_size.hpp"
#include "relocated_infected.hpp"
#include "attribution.hpp"
#include "assault_director.hpp"
#include "capture_events.hpp"
#include "assault_members.hpp"
#include "rendered_participants.hpp"
#include "ordinary_animation.hpp"
#include "host_freeze.hpp"
#include "bystander.hpp"
#include "whole_actions.hpp"
#include "paired_facing.hpp"
#include "pair_reference.hpp"
#include "session_evidence.hpp"
#include "native_reads.hpp"
#include "root_precheck.hpp"
#include "player_reads.hpp"
#include "ordinary_outcome.hpp"
#include "paired_release.hpp"
#include "displayed_handoff.hpp"
#include "weapon_anim_job.hpp"
#include "status_and_rescue.hpp"
#include "partner_return.hpp"
#include "glides.hpp"
#include "post_flow_release.hpp"
#include "bystander_order.hpp"
#include "source_and_rearm.hpp"
#include "bystander_routes.hpp"
#include "melee_trace.hpp"
#include "native_first.hpp"
#include "wave_roster.hpp"
#include "birth_death.hpp"
#include "clicker_parity.hpp"
#include "clicker_motion_wounds.hpp"
#include "clicker_wound_layer.hpp"
#include "clicker_grab_roots.hpp"
#include "owner_role_draws.hpp"
#include "reference_playback.hpp"
#include "grabbed_partner.hpp"
#include "clicker_fend_off.hpp"
#include "clicker_performer.hpp"
#include "clicker_credit.hpp"
#include "player_layer.hpp"
#include "clicker_wound_playback.hpp"
#include "thrown_wound.hpp"
#include "host_projectile.hpp"
#include "grab_choice.hpp"
#include "clicker_performer_frames.hpp"
#include "standing_reference.hpp"
#include "standing_grab_placement.hpp"
#include "stalker_counter.hpp"
#include "stalker_combat.hpp"
#include "stalker_chest.hpp"
#include "terminal_handoffs.hpp"
#include "partner_blend_trace.hpp"
#include "finisher_draw_pass.hpp"
#include "stalker_motion_chain.hpp"
#include "runner_stage_placement.hpp"
#include "ordinary_infected_motion.hpp"
#include "ordinary_gap_follow.hpp"
#include "enemy_motion.hpp"
#include "human_replication.hpp"
#include "human_continuity.hpp"
#include "infected_continuity.hpp"
#include "partner_layer_packages.hpp"
#include "finisher_release.hpp"
#include "enemy_motion_writers.hpp"
#include "pair_motion.hpp"
#include "stalker_root_locator.hpp"
#include "host_motion.hpp"
#include "infected_locomotion.hpp"
#include "status_requests.hpp"
#include "human_motion_stance.hpp"
#include "infected_render.hpp"
namespace infected_binding_tests {void Run();}
namespace human_follow_tests {void Run();}
#include "stalker_playback.hpp"
#include "stalker_handoff.hpp"
#include "run_outcome.hpp"
#include "rescue_pair.hpp"
#include "rescue_pause.hpp"
#include "rescue_settlement.hpp"
#include "rescue_reference.hpp"
#include "revive_routes.hpp"
#include "revive_health.hpp"
#include "encounter_stability.hpp"
#include "revive_play.hpp"
#include "revive_marker.hpp"
#include "patient_hits.hpp"
#include "mark_timing.hpp"
#include "mark_lifetime.hpp"
#include "cover_marking.hpp"
#include "mark_widget.hpp"
#include "enemy_stock.hpp"
#include "crash.hpp"
#include "failed_board.hpp"
#include "guest_failed_board.hpp"
#include "detached_score.hpp"
#include "revive_ring.hpp"
#include "revive_animation.hpp"
#include "revive_attempt.hpp"
#include "patient_target.hpp"
#include "death_scene.hpp"
#include "owner_equipment.hpp"
#include "partner_item_events.hpp"
#include "preload.hpp"
#include "revive.hpp"
#include "public_join.hpp"
#include "join_editor.hpp"
#include "down.hpp"
#include "board.hpp"
#include "anim.hpp"
#include "partner_look.hpp"
#include "join_caret.hpp"
#include "r261_revive.hpp"
#include "flashlight.hpp"
#include "enemy_wound_delivery.hpp"
#include "enemy_wound_native.hpp"
#include "enemy_wound_surface.hpp"
#include "backpack.hpp"
#include "backpack_handoff.hpp"
#include "backpack_publication.hpp"
#include "backpack_drawn.hpp"
#include "backpack_placement.hpp"
#include "backpack_open.hpp"
#include "bench_backpack.hpp"
#include "backpack_orientation.hpp"
#include "player_collision.hpp"
#include "partner_collision_solver.hpp"
#include "collision_ingress.hpp"
#include "wounds.hpp"
#include "gunshot_visuals.hpp"
#include "gunshot_observer_draw.hpp"
#include "gunshot_routing.hpp"
#include "limb_loss.hpp"
#include "continuous_fire_enemy.hpp"
#include "enemy_wound_observer.hpp"
#include "exposure_cue.hpp"
#include "disconnected_board.hpp"
#include "failed_results_return.hpp"
#include "interaction_history.hpp"
#include "hit_screen.hpp"
#include "infected_motion.hpp"
#include "boss_infected.hpp"
#include "boss_infected_motion.hpp"
#include "boss_infected_channels.hpp"
#include "boss_rooms.hpp"
#include "boss_schedule.hpp"
#include "action_entry.hpp"
#include "melee_blend.hpp"
#include "infected_visibility.hpp"
#include "relocated_lethal.hpp"
#include "paired_lethal_shot.hpp"
#include "start_state.hpp"
#include "internet_join.hpp"
#include "direct_internet.hpp"
#include "invite_join.hpp"
#include "join_code.hpp"
#include "replication.hpp"
#include "r264_inventory.hpp"
#include "r264_flashlight.hpp"
#include "revive_timing.hpp"
#include "r263_flashlight.hpp"
#include "body_bag.hpp"
#include "inventory.hpp"
#include "presentation.hpp"
#include "upgrades.hpp"
#include "revive_target.hpp"
#include "enemy_ping_hud.hpp"
#include "enemy_ping_loopback.hpp"
#include "enemy_ping_transport.hpp"
#include "ping_voice.hpp"
#include "marking_voice.hpp"
#include "directional_marks.hpp"
#include "ellie_marks.hpp"
#include "voice_submit.hpp"
#include "runner_binding.hpp"
#include "swing_playback.hpp"
#include "pending_finisher_intro.hpp"
#include "partner_action_wait.hpp"
#include "lethal_owner_roles.hpp"
#include "wave_spawn_ids.hpp"
#include "cover_partner_motion.hpp"
#include "impact_end.hpp"
#include "cover_trace.hpp"
#include "paired_action_relocation.hpp"
#include "partner_stage_relocation.hpp"
#include "playing_finisher.hpp"
#include "shared_death.hpp"
#include "death_settlement.hpp"
#include "human_death.hpp"
#include "runner_hit_position.hpp"
#include "guest_runner_position.hpp"
#include "infected_finisher_order.hpp"
#include "lethal_blow.hpp"
#include "terminal_replay.hpp"
#include "finisher_settlement.hpp"
#include "r354_humans.hpp"
#include "hit_visuals.hpp"
#include "limb_submission.hpp"
#include "attached_wounds.hpp"
#include "knife_finish_health.hpp"
#include "paired_melee_hit.hpp"
#include "limb_decisions.hpp"
#include "pair_direction.hpp"
#include "shared_contacts.hpp"
#include "finished_target.hpp"
#include "blocked_notice.hpp"
#include "fight_owner.hpp"
#include "explosion_start.hpp"
#include "finisher_selection.hpp"
#include "hostage.hpp"
#include "captive_sync.hpp"
#include "knee_reaction.hpp"
#include "stun_follow.hpp"
#include "stun_schedules.hpp"
#include "hostage_release.hpp"
#include "hit_service_clock.hpp"
#include "runner_motion_clock.hpp"
#include "provisional_infected_flinch.hpp"
#include "infected_knife_combo.hpp"
#include "guest_runner_strike.hpp"
#include "physical_finisher_clock.hpp"
#include "infected_position_recovery.hpp"
#include "infected_root_life.hpp"
#include "replica_root_writes.hpp"
#include "replica_bound_frame.hpp"
#include "leg_ground_inputs.hpp"
#include "post_anim_velocity.hpp"
#include "partner_inputs.hpp"
#include "partner_health.hpp"
#include "paired_down.hpp"
#include "grab_replay_checks.hpp"
#include "standing_bite.hpp"
#include "bite_down.hpp"
#include "action_draw.hpp"
#include "deadly_bite.hpp"
#include "replica_job_cost.hpp"
#include "infected_matcher_tests.hpp"
#include "infected_navigation.hpp"
#include "runner_chase.hpp"
#include "release_version.hpp"
#include "boss_phase.hpp"
#include "encounter_scaling.hpp"
#include "hunted_settings.hpp"
#include "hunted_births.hpp"
#include "encounter_buddy.hpp"
#include "encounter_spawn.hpp"
#include "world_resources.hpp"
#include "world_loot.hpp"
#include "throwable_pickup.hpp"
static void CombinedReplay(const std::filesystem::path& ini){
    namespace en=standalone::enemies;
    namespace hm=standalone::host_motion;
    namespace hc=standalone::human_clip;
    en::ReadRootLocatorOption(ini.c_str());hc::ReadLookupOption(ini.c_str());
    const bool matched=en::matchedTiming.load(),stock=hc::stockMode.load();
    en::host_root::State state;
    hm::Source sample{};sample.sequence=1;sample.received=sample.captured=1000000;sample.pose.position[0]=2.f;
    Check(state.stream.Push(sample),"first ordinary root");state.timed.clock.Packet(sample);
    state.timed.clock.Clip(1,1,sample.captured);
    const auto draw=[&](unsigned frame,hm::Time now){
        return en::host_root::Select(state,frame,hm::Owner::Ordinary,true,now,now);
    };
    const auto first=draw(10,sample.received);
    Check(first.Ready()&&first.capture==sample.captured,"first ordinary draw uses its available host sample");
    sample.sequence=2;sample.received=sample.captured=1064000;sample.pose.position[0]=12.f;
    Check(state.stream.Push(sample),"next ordinary root");state.timed.clock.Packet(sample);
    if(state.timed.locomotion.Active())state.timed.locomotion.Push(sample);
    const auto chosen=draw(11,sample.received);
    // Newest presents one render (16 ms) behind this receipt; matched starts its 100 ms blend here.
    Check(chosen.Ready()&&chosen.capture==(matched?1000000u:1048000u)&&
          chosen.pose.position[0]==(matched?2.f:9.5f),"INI selects the reviewed clock");
    const auto middle=draw(12,sample.received+50000);
    Check(middle.Ready()&&middle.capture==(matched?1032000u:1064000u)&&
          middle.pose.position[0]==(matched?7.f:12.f),"matched infected blend while newest keeps the received endpoint");
    CombinedReplayJobs(matched,stock,matched?chosen.capture:middle.capture);
    namespace fp=standalone::finisher_presentation;
    std::cout<<"finisher switches "<<fp::stageFirst.load()<<' '<<fp::ownsDeath.load()<<' '<<fp::noEmptyPose.load()<<'\n';
    std::cout<<"combined INI "<<(matched?"matched":"newest")<<' '<<(stock?"stock":"strict")<<'\n';
}
#include "player_progress.hpp"
#include "physical_participant_fixture.hpp"
#include "crash_reports.hpp"
#include "coop_profile.hpp"
#include "startup_defaults.hpp"
#include "exit_reasons.hpp"
#include "victim_camera_checks.hpp"

#include "solo_rescue_dispatch.hpp"
#include "session_fixes.hpp"
#include "wave_gate.hpp"
#include "birth_lifetime.hpp"
#include "holdout_start.hpp"
#include "wave_stage_delivery.hpp"
#include "coop_time.hpp"
#include "hunted_routing.hpp"
#include "host_join.hpp"
#include "host_punch.hpp"
#include "invite_pace.hpp"
#include "punch_routes.hpp"
#include "host_reply.hpp"
#include "setup_menu.hpp"
#include "lobby_menu.hpp"
#include "shared_pause.hpp"
#include "voice_wheel_checks.hpp"
#include "setup_replay.hpp"
#include "setup_return.hpp"
#include "combat_decisions.hpp"
#include "rescue_health.hpp"
#include "recorder_deadlines.hpp"
#include "combat_observation.hpp"
#include "stun_watch.hpp"
#include "wound_decisions.hpp"
#include "wound_schedules.hpp"
#include "receipt_evidence.hpp"
#include "combat_history.hpp"
#include "combat_history_decisions.hpp"
#include "standing_preparation.hpp"
#include "camera_history.hpp"
#include "recorder_windows.hpp"
#include "trace_writing.hpp"
#include "dog_presentation.hpp"
#include "play2_fixes.hpp"
#include "partner_fire.hpp"
int main(int argc,char** argv){
    if(argc==3&&std::string_view(argv[1])=="public-launch")return coop_profile_tests::PublicLaunch(argv[2]);
    // Offline observation suites exercise the recording path explicitly.
    standalone::trace_options::Configure([](auto){return 1;});
    if(argc==2&&std::string_view(argv[1])=="play2-fixes"){
        try{play2_tests::Run();partner_fire_tests::Run();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="dog-presentation"){
        try{dog_tests::Run();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if((argc==2||argc==3)&&std::string_view(argv[1])=="boss-start"){
        try{boss_start_tests::Run(argc==3?argv[2]:nullptr);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="trace-writing"){
        try {trace_writing_tests::Run();return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if((argc==2||argc==3)&&std::string_view(argv[1])=="hit-receipts"){
        try{hit_receipt_tests::Run(argc==3?argv[2]:nullptr);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==4&&std::string_view(argv[1])=="recorder-windows"){
        try{recorder_windows_tests::Run(argv[3],argv[2]);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc>=2&&std::string_view(argv[1])=="camera-history"){
        try {camera_history_tests::Run(argc==3?argv[2]:nullptr);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc>2&&(std::string_view(argv[1])=="recorders-off"||std::string_view(argv[1])=="recorders-on")){
        const bool on=std::string_view(argv[1])=="recorders-on";
        standalone::limb_record::enabled=on;standalone::interactions::enabled=on;
        standalone::obs::enabled=on;standalone::continuity::enabled=on;
        standalone::partner_backpack::orientation::enabled=on;
        standalone::combat_history::archive=on;
        standalone::camera_history::enabled=on;
        standalone::continuous_fire::enabled=on;
        --argc;++argv;
        if(argc==3&&std::string_view(argv[1])=="backpack-pass"){
            standalone::partner_backpack::drawTrackPeer=true;
            backpack_orientation_tests::Save(argv[2],"",backpack_orientation_tests::Pickups(on));
            return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="rescue-pass"){
            std::ofstream decisions(argv[2],std::ios::binary);
            rescue_health_tests::Run(&decisions);return decisions.good()?0:1;
        }
    }
    if(argc>2&&std::string_view(argv[1])=="observation-off"){
        standalone::combat_observation::enabled=false;--argc;++argv;
    }
    if(argc==2&&std::string_view(argv[1])=="wound-schedules"){
        try{wound_schedule_tests::Run();return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==3&&std::string_view(argv[1])=="wound-chronology"){
        try{wound_decision_tests::WoundChronology(argv[2]);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==3&&std::string_view(argv[1])=="wound-order"){
        try{wound_decision_tests::WoundOrder(argv[2]);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==3&&std::string_view(argv[1])=="wound-moves"){
        try{wound_decision_tests::WoundMoves(argv[2]);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==3&&std::string_view(argv[1])=="combined-action"){
        try{wound_decision_tests::CombinedAction(argv[2]);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==3&&std::string_view(argv[1])=="wound-continuity"){
        try{wound_decision_tests::ContinuityCases(argv[2]);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==3&&std::string_view(argv[1])=="wound-edges"){
        try{wound_decision_tests::EdgeCases(argv[2]);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==3&&std::string_view(argv[1])=="wound-window"){
        try{wound_decision_tests::WindowCases(argv[2]);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==3&&std::string_view(argv[1])=="wound-decisions"){
        try{wound_decision_tests::Run(argv[2]);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc>=2&&std::string_view(argv[1])=="stun-watch"){
        try{
            if(argc==3)stun_watch_tests::Run(argv[2]);else stun_watch_tests::Benchmark();
            return 0;
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="standing-preparation"){
        try{standing_preparation_tests::Run();return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="combat-history-decisions"){
        try{combat_history_tests::Decisions();return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc>=2&&std::string_view(argv[1])=="combat-history"){
        try{combat_history_tests::Run(argc==3?argv[2]:nullptr);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc>=2&&std::string_view(argv[1])=="combat-observation"){
        try{
            if(argc==3)observation_tests::Run(argv[2],standalone::combat_observation::enabled.load());
            else observation_tests::Benchmark();
            return 0;
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="human-death"){
        try{human_death_tests::Run();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="spawn-choice-rows"){
        try{birth_lifetime_tests::RegionRows(std::cin,std::cout);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if((argc==2||argc==4)&&std::string_view(argv[1])=="birth-lifetime"){
        try{
            birth_lifetime_tests::Run();
            if(argc==4)birth_lifetime_tests::Archived(argv[2],argv[3]);
            return 0;
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc>=2&&std::string_view(argv[1])=="wave-gate"){
        try{
            if(argc==4||argc==5){
                std::ifstream data(argv[2]);std::ofstream out(argv[3]);out.precision(10);
                Check(data.good()&&out.good(),"wave replay streams");
                wave_gate_fixture::Replay(data,out,argc==5?std::stoull(argv[4]):0);return out.good()?0:1;
            }
            wave_gate_fixture::Run();r40_wave_tests::Units();r83_wave_tests::Units();
            r55_wave_tests::Units();r56_claim_tests::Units();r57_binding_tests::Units();r57_binding_tests::ClaimControls();
            return 0;
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="captive-sync"){
        try{captive_tests::Run();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="hostage-release"){
        try{hostage_release_tests::Run();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="hostage-melee"){
        try{hostage_tests::Run();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="finisher-selection"){
        try{
            finisher_selection_tests::Run();
            paired_lethal_shot_tests::Run();infected_finisher_order_tests::Run();
            r228_tests::GuestDamageSettlement();return 0;
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="impact-feedback"){
        try {impact_tests::Run();rescue_camera_tests::Run();solo_rescue_tests::Run();r54_feedback_tests::Units();finisher_camera_tests::Run();
        failed_encounter_camera_tests::Run();partner_melee_camera_tests::Run();return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="session-fixes"){
        session_fix_tests::Run();hunted_settings_tests::Run();encounter_scaling_tests::Units();boss_phase_tests::Run();return 0;
    }

    if(argc==2&&(std::string_view(argv[1])=="victim-camera"||std::string_view(argv[1])=="victim-camera-off")){
        try {victim_camera_tests::Run(std::string_view(argv[1])=="victim-camera");return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==2&&std::string_view(argv[1])=="paired-kill"){paired_kill_tests::Run();return 0;}
    if(argc==2&&std::string_view(argv[1])=="network-idle"){
        try {direct_internet_tests::ListenerStartup();return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==3&&std::string_view(argv[1])=="crash-reports"){
        try {
            exit_tests::Check();
            crash_report_tests::Run(argv[2]);
            r206_tests::Run();
            r198_tests::Run();
            return 0;
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    if(argc==3&&std::string_view(argv[1])=="exit-child")return exit_tests::Child(argv[2]);
    if(argc==3&&std::string_view(argv[1])=="report-child")
        return crash_report_tests::Child(argv[2]);
    if(argc==2&&std::string_view(argv[1])=="player-progress"){
        player_progress_tests::Run();
        supply_inventory_tests::Physical();
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="encounter-scoreboard"){encounter_score_tests::Run();score_section_tests::Run();return 0;}
    if(argc==1){
        encounter_score_tests::Run();score_section_tests::Run();
        if(!physical_participant_fixture::Run())return 1;
        std::puts("PASS r497 physical participant sampler handles missing player and preserves matched role");
    }

    ArchivedArchetypes();
    try {
        if(argc==2&&std::string_view(argv[1])=="join-outfits"){join_outfit_tests::Run();r23_partner_appearance_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="short-code"){rendezvous_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="host-reply"){host_reply_tests::Run();host_reply_tests::Deadlines();return 0;}
        if(argc==2&&std::string_view(argv[1])=="host-join"){host_join_tests::Run();punch_routes::Run();host_punch_tests::Run();invite_pace::Run();host_reply_tests::Run();setup_menu_tests::History();setup_return_tests::Run();return 0;}
        if(argc==3&&std::string_view(argv[1])=="setup-replay"){
            setup_menu_tests::Replay(std::cin,argv[2]);return 0;
        }
        if(argc==5&&std::string_view(argv[1])=="setup-menu"){
            setup_menu_tests::Run(std::string_view(argv[2])=="guest",unsigned(std::stoul(argv[3])),argv[4]);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="lobby"){lobby_tests::Run();return 0;}
        if((argc==4||argc==5)&&std::string_view(argv[1])=="host-lobby-loop"){
            setup::lobby=true;
            Endpoint(std::string_view(argv[2])=="guest",argc==5?Hub::Theater:Hub::Aquarium,static_cast<unsigned>(std::stoul(argv[3])),2,"haymaker",true,true,true);
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="voice-wheel"){voice_wheel_tests::Run();return 0;}
        if((argc==4||argc==5)&&std::string_view(argv[1])=="host-together-loop"){
            Endpoint(std::string_view(argv[2])=="guest",argc==5?Hub::Theater:Hub::Aquarium,static_cast<unsigned>(std::stoul(argv[3])),2,"haymaker",true,true,true);
            return 0;
        }
        if((argc==4||argc==5)&&std::string_view(argv[1])=="host-load-loop"){
            Endpoint(std::string_view(argv[2])=="guest",argc==5?Hub::Theater:Hub::Aquarium,static_cast<unsigned>(std::stoul(argv[3])),2,"haymaker",true,true);
            return 0;
        }
        if((argc==4||argc==5)&&std::string_view(argv[1])=="host-join-loop"){
            Endpoint(std::string_view(argv[2])=="guest",argc==5?Hub::Theater:Hub::Aquarium,static_cast<unsigned>(std::stoul(argv[3])),2,"haymaker",true);
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="invite-lan"){invite_join_tests::LiveControl();return 0;}
        if(argc==2&&std::string_view(argv[1])=="direct-internet"){
            invite_join_tests::Run();
            direct_internet_tests::Run();r270_tests::Run();join_code_tests::Run();
            r258_public_join_tests::Run();r258_join_editor_tests::Run();r260_join_caret_tests::Run();
            return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="replica-job-cost"){
            std::ofstream out(argv[2]);replica_job_cost::output=&out;
            replica_bound_frame_tests::Dispatch(&replica_job_cost::Scene);return out.good()?0:1;
        }
        if(argc==2&&std::string_view(argv[1])=="partner-item-events"){
            partner_item_tests::Run();revive_outcome_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="throwable-pickup-checks"){
            world_resource_tests::Run();
            world_loot_tests::Run();
            supply_inventory_tests::Run();
            throwable_pickup_tests::Run();
            r256_owner_equipment_tests::Run();
            r257_upgrades::Run();
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="replica-bound-frame"){replica_bound_frame_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="replica-root-writes"){
            replica_root_write_tests::Run();
            tw_player_locator_tests::Units();tw_root_commit_tests::Units();tw_root_owner_tests::Units();
            TestTwelveWeeksMovement();
            movement_fixture::VisualStorage({1,2,3});movement_fixture::VerifiedPostWork({1,2,3});
            std::puts("PASS replica root writers, same-generation relocation, owner/cache and movement");
            return 0;
        }
        if(argc==4&&std::string_view(argv[1])=="melee-blend-checks"){
            melee_blend_tests::Run(argv[2]);melee_blend_tests::RoleClip(argv[3]);return 0;
        }
        if(argc==4&&std::string_view(argv[1])=="partner-delay"){
            std::ofstream receipt(argv[3]);partner_probe_delay_tests::Run(argv[2],&receipt);return receipt.good()?0:1;
        }
        if(argc==4&&std::string_view(argv[1])=="hit-candidate-replay"){r356_tests::CandidateArchive(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="hit-visual-replay"){r356_tests::Archive(argv[2],argv[3]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="hit-candidate-checks"){r356_tests::Candidates();return 0;}
        if(argc==2&&std::string_view(argv[1])=="recorder-deadlines"){recorder_deadlines::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="combat-decisions"){combat_decision_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="rescue-health"){rescue_health_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="stunned-target-checks"){stunned_runner_prompt_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="engaged-buddy-save-checks"){engaged_buddy_tests::Run();return 0;}
        if(argc==3&&std::string_view(argv[1])=="backpack-orientation"){
            backpack_orientation_tests::Run(argv[2]);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="bench-backpack-checks"){
            bench_backpack_tests::Run();
            r263_body_bag_tests::Run();r264_inventory_tests::Run();r267_backpack_tests::Run();
            backpack_handoff_tests::Run();backpack_publication_tests::Run();backpack_drawn_tests::Run();
            backpack_placement_tests::Run();backpack_open_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="partner-bench-checks"){partner_bench_tests::Run();hideout_position_tests::Run();extra_bench_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="door-sync-checks"){door_sync_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="stage-priority"){stage_priority_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="pair-direction"){pair_direction_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="engaged-contact-checks"){engaged_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="human-motion-json"){pair_motion_tests::Batches(true);return 0;}
        if(argc==2&&std::string_view(argv[1])=="human-shared-melee"){
            human_shared_tests::Run();pair_motion_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="shared-melee-checks"){
            human_shared_tests::Run();pair_motion_tests::Run();
            shared_melee_tests::RecoveryOrders();shared_melee_tests::Roots();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="paired-melee-hit-checks"){
            R17ContactUnits();
            std::puts("PASS r609 38 ms stomp requires direct owner evidence");
            fight_owner_tests::Timelines();fight_owner_tests::Shove();blocked_notice_tests::Run();explosion_start_tests::Run();
            paired_melee_hit_tests::Run();r30_health_fixture::Units();r39_combat_tests::Units();knife_finish_health_tests::Run();r34_weapon_tests::Units();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="failed-board-checks"){
            r254_failed_board_tests::Run();r255_guest_failed_board_tests::Run();r265_disconnected_board_tests::Run();
            failed_results_tests::RunCases();detached_score_tests::Run();r221_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="terminal-results-checks"){
            r256_death_tests::Run();HudAndPartnerTravel();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="encounter-stability"){
            nr_enemy::Signer signer(encounter_join::Digest{});
            r249_revive_health_tests::Run([&](auto bytes){return signer.Mac(bytes);});
            encounter_stability_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="revive-checks"){
            nr_enemy::Signer signer(encounter_join::Digest{});
            const auto sign=[&](auto bytes){return signer.Mac(bytes);};
            revive_outcome_tests::Run();revive_pair_tests::Run();
            r249_revive_route_tests::Run();r249_revive_play_tests::Run();
            r251_revive_target_tests::Run();r251_patient_hit_tests::Run(sign);
            r255_revive_ring_tests::Run(sign);r255_revive_animation_tests::Run();
            r256_revive_attempt_tests::Run(sign);r256_patient_target_tests::Run();
            r258_revive_tests::Run();r259_down_tests::Run();r261_revive_tests::Run();
            r263_revive_timing_tests::Run();r251_revive_marker_tests::Run(sign);
            r249_revive_health_tests::Run(sign);r249_revive_transport_tests::Run(sign);
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="revive-retry-checks"){
            nr_enemy::Signer signer(encounter_join::Digest{});
            const auto sign=[&](auto bytes){return signer.Mac(bytes);};
            r256_revive_attempt_tests::Run(sign);r249_revive_transport_tests::Run(sign);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="interaction-checks"){
            nr_enemy::Signer signer(encounter_join::Digest{});
            auto sign=[&](auto bytes){return signer.Mac(bytes);};
            r256_revive_attempt_tests::Run(sign);r249_revive_transport_tests::Run(sign);
            grapple_rescue_tests::HostPress();failed_results_tests::RunCases();r221_tests::Run();
            interaction_history_tests::Run();return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "knowledge-slot") {
            knowledge_slot_tests::Run();
            return 0;
        }
        if ((argc == 2 || argc == 3) && std::string_view(argv[1]) == "parry-fit-guard") {
            parry_fit_tests::Run(argc == 3 ? argv[2] : nullptr);
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="rescue-alignment"){rescue_alignment_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="rescue-reference-checks"){rescue_reference_tests::Run();return 0;}
        if (argc == 2 && std::string_view(argv[1]) == "fit-vm-checks") {
            rescue_capture_controls::Run();
            rescue_condition_tests::Run();
            rescue_event_tests::Run();
            return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="infected-pair-start-replay"){finisher_draw_pass_tests::InfectedArchive(argv[2]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="finisher-draw-pass"){finisher_draw_pass_tests::Run();return 0;}
        if(argc==3&&std::string_view(argv[1])=="rescue-stock-replay"){rescue_approach_tests::ReplaySelections(argv[2]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="rescue-grant"){rescue_grant_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="rescue-approach-checks"){rescue_approach_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="voice-rows"){voice_row_tests::Run();R15AudioUnits();return 0;}
        if(argc==2&&std::string_view(argv[1])=="rescue-dialog-checks"){rescue_dialog_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="rescue-speech-checks"){standalone::speech::TestSpeech();return 0;}
        if(argc==2&&std::string_view(argv[1])=="rescue-owner-checks"){grapple_rescue_tests::Run();rescue_camera_target_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="rescue-continuity"){rescue_continuity_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="host-rescue-checks"){grapple_rescue_tests::HostPress();return 0;}
        if(argc==2&&std::string_view(argv[1])=="partner-blend-inputs"){partner_blend_tests::Run();return 0;}
        if(argc==4&&std::string_view(argv[1])=="partner-body-streams"){partner_layer_tests::BodyStreamChecks(argv[2],argv[3]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="partner-package-checks"){partner_layer_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="partner-finisher-frames"){r237_tests::Run();r239_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="partner-clip-checks"){partner_clip_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="combined-recorders"){
            limb_read_tests::together=true;
            standalone::continuous_fire::Watch(GetTickCount64());
            TestLimbReceiveWindow();limb_wound_tests::Run();r356_tests::delivery_fixture::Run();
            limb_submission_tests::Run();limb_decision_tests::Run();
            recorder_deadlines::Run();combat_decision_tests::Run();limb_read_tests::Report();
#ifdef NR_LIMB_READ_TEST
            // Camera fixtures reuse the same counter slots for different decisions.
            limb_read_tests::coverage={};
            camera_history_tests::Run(nullptr);
            unsigned windows{},attempts{};
            for(const auto& slot:limb_read_tests::coverage){windows+=slot.windows;attempts+=slot.reads;}
            Check(windows==48&&attempts,"all camera decision windows measured");
            standalone::continuous_fire::through=0;
            recorder_deadlines::LimbMode allOn(true);
            continuous_fire_tests::Run();
            std::printf("PASS r751 combined recorders, %u camera windows, %u reads, zero extra and no nested fire reads\n",
                        windows,attempts);
#endif
            std::puts("PASS r719 combined recorder decision bytes and deferred rescue action after both guest wounds");
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="limb-deadlines"){
            TestLimbReceiveWindow();limb_wound_tests::Run();r356_tests::delivery_fixture::Run();
            limb_submission_tests::Run();limb_decision_tests::Run();limb_read_tests::Report();
            r41_wound_tests::Units();r48_wound_tests::Units();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="continuous-fire"){
            continuous_fire_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="limb-loss"){
            limb_loss_tests::Run();TestLimbReceiveWindow();r262_enemy_wound_native_tests::Run();r262_enemy_wound_delivery_tests::Run();
            gunshot_visual_tests::Run();gunshot_routing_tests::Run();enemy_wound_observer_tests::Run();return 0;
        }
        if(argc==5&&std::string_view(argv[1])=="limb-replay"){limb_loss_tests::Replay(argv[2],argv[3],argv[4]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="hit-visual-checks"){r356_tests::Run();attached_wound_tests::Run();return 0;}
        if(argc==4&&std::string_view(argv[1])=="combined-writer"){combined_writer_tests::Run(std::string_view(argv[2])=="human",argv[3]);return 0;}
        if(argc==3&&std::string_view(argv[1])=="startup-defaults"){startup_defaults_tests::Run(argv[2]);return 0;}
        if(argc==3&&std::string_view(argv[1])=="combined-replay"){CombinedReplay(std::filesystem::absolute(argv[2]));return 0;}
        if(argc==3&&std::string_view(argv[1])=="rescue-status-size"){rescue_status_size_tests::Run(argv[2]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="human-grab-death"){r44_death_tests::Units();r44_death_tests::HumanGrabArchive();return 0;}
        if(argc==2&&std::string_view(argv[1])=="host-melee-settlement"){r276_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="finisher-settlement"){finisher_tests::Run();return 0;}
        if(argc==4&&std::string_view(argv[1])=="infected-body-tape"){body_archive::Playback(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="infected-relocation-tape"){body_archive::Playback(argv[2],argv[3],true);return 0;}
        if(argc==4&&std::string_view(argv[1])=="infected-status-cadence"){infected_locomotion_tests::ReplayStatusService(argv[2],argv[3]);return 0;}
        if((argc==2||argc==3)&&std::string_view(argv[1])=="infected-matcher"){
            infected_matcher_tests::Run(argc==3?argv[2]:nullptr);return 0;
        }
        if(argc==4&&std::string_view(argv[1])=="infected-matcher-archive"){infected_matcher_tests::Archive(argv[2],argv[3]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="infected-binding"){infected_binding_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="boss-schedule"){boss_schedule_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="boss-rooms"){boss_room_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="arcade-timing"){boss_room_tests::Timing(&std::cout);return 0;}
        if(argc==2&&std::string_view(argv[1])=="boss-infected"){boss_infected_tests::Run();boss_infected_tests::motion::Run();boss_infected_tests::channels::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="human-follow"){human_follow_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="infected-body-render"){infected_render_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="shield-observe"){shield_tests::Run();r68_shots::Units();r68_shots::ServiceTests();return 0;}
        if(argc==2&&std::string_view(argv[1])=="infected-continuity"){infected_continuity_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="human-continuity"){human_continuity_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="human-stock-playback"){HumanStockPlaybackTests();return 0;}
        if(argc==4&&std::string_view(argv[1])=="human-receiver-off"){
            standalone::continuity::enabled=false;TestHumanReceiverMove(argv[2],argv[3]);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="human-draw-posture"){human_replication_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="downed-no-target"){
            nr_enemy::Signer signer(encounter_join::Digest{});
            const auto guard=standalone::player_feedback::PatientHitResponse;
            if(guard(false,1,2,2,2000)||!guard(true,1,2,2,2000)||guard(true,1,0,2,2000)||guard(true,1,2,2,0))
                throw std::runtime_error("patient response must pass first down and refuse the following attributed hit");
            r251_patient_hit_tests::Run([&](auto bytes){return signer.Mac(bytes);});
            r251_revive_target_tests::Run();
            r256_patient_target_tests::Run();
            {
                using namespace standalone::r15_awareness;
                SightNote previous{};
                const nr_enemy::Link room{};
                const Target target{};
                const standalone::enemy_awareness::Sight sight{};
                for(unsigned mask:{0u,1u,1u,2u,0u})
                    NoteSight(previous,room,target,1,sight,sight,sight,0,0,mask);
                const auto log=sightHistory.Json();
                Check(log.find("\"total\":4")!=std::string::npos&&log.find("\"tick\":0,")==std::string::npos&&
                      log.find("\"localPatientMask\":1")!=std::string::npos&&log.find("\"localPatientMask\":2")!=std::string::npos,
                      "sight changes retain injury seat and local time without logging duplicate frames");
            }
            std::puts("PASS r402 downed target and hostile contact checks");return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="stun-native-window-archive"){
            stun_finder_tests::NativeArchive(argv[2]);return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="stun-strike-archive"){
            stun_finder_tests::Archive(argv[2]);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="stun-schedules"){stun_schedule_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="stun-follow"){stun_follow_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="partner-knee"){knee_tests::Run();return 0;}
        if(argc==3&&std::string_view(argv[1])=="partner-knee-archive"){knee_tests::Archive(argv[2]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="grab-choice"){grab_choice_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="stun-finder"){
            enemy_stun_tests::Units();stunned_runner_prompt_tests::Run();stun_finder_tests::Run();r238_tests::Run();
            r229_tests::Run();r230_tests::Run();r231_tests::Run();return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="human-pair-frame-archive"){
            human_melee_replication_tests::PairFrameArchive(argv[2]);return 0;
        }
        if(argc==6&&std::string_view(argv[1])=="host-human-archive"){
            host_human_attack_tests::Archive(argv[2],std::stoul(argv[3]),std::stoul(argv[4]),std::stoul(argv[5]));return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="human-pair-placement"){human_melee_replication_tests::PlacementArchive(argv[2]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="ellie-marks"){ellie_mark_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="enemy-mark-voice"){
            directional_mark_tests::Run();
            r250_marking_voice_tests::Run();
            r250_voice_submit_tests::Run();
            r247_ping_voice_tests::Run();
            nr_enemy::Signer signer(encounter_join::Digest{});
            enemy_ping_tests::Run([&](auto payload){return signer.Mac(payload);});
            std::puts("PASS enemy marking voice selection, retry and transport");
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="human-melee-replication"){human_melee_replication_tests::Wire();generic_stage_input_tests::Run();return 0;}
        if(argc==3&&std::string_view(argv[1])=="host-human-contact-replay"){human_melee_replication_tests::Replay(argv[2],false,true);return 0;}
        if(argc==3&&std::string_view(argv[1])=="human-melee-input-replay"){human_melee_replication_tests::Replay(argv[2]);return 0;}
        if(argc==3&&std::string_view(argv[1])=="native-pair-input-replay"){human_melee_replication_tests::Replay(argv[2],true);return 0;}
        if(argc==2&&std::string_view(argv[1])=="paired-facing"){paired_facing_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="status-requests"){r218_tests::Status();status_request_tests::Run();return 0;}
        if(argc==5&&std::string_view(argv[1])=="ordinary-command-delivery"){
            command_delivery_tests::Replay(argv[2],argv[3],static_cast<unsigned>(std::stoul(argv[4])));return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="enemy-command-trace"){TestEnemyCommandTrace();return 0;}
        if(argc==2&&std::string_view(argv[1])=="enemy-motion-journal"){
            enemy_motion_tests::Run();enemy_motion_tests::WriterReplay();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="infected-locomotion"){infected_locomotion_tests::Controls();return 0;}
        if(argc==4&&std::string_view(argv[1])=="human-receiver-move"){TestHumanReceiverMove(argv[2],argv[3]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="infected-publisher-move"){TestMovedInfectedPublisher();return 0;}
        if(argc==5&&std::string_view(argv[1])=="infected-command-history"){ReplaySparseInfected(argv[2],argv[3],std::stoul(argv[4]));return 0;}
        if(argc==4&&std::string_view(argv[1])=="infected-pose-phase"){ReplaySparseInfected(argv[2],argv[3],0,true);return 0;}
        if(argc==4&&std::string_view(argv[1])=="infected-sparse-bracket"){ReplaySparseInfected(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="locomotion-pose-replay"){infected_locomotion_tests::ReplayPose(argv[2],argv[3]);return 0;}
        if(argc==5&&std::string_view(argv[1])=="locomotion-gap-replay"){infected_locomotion_tests::Replay(argv[2],argv[3],argv[4]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="locomotion-replay"){infected_locomotion_tests::Replay(argv[2],argv[3]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="r347-controls"){infected_locomotion_tests::Controls();r347_tests::Run();host_timing_tests::Controls();human_motion_tests::Controls();return 0;}
        if(argc==4&&std::string_view(argv[1])=="human-timing-replay"){host_timing_tests::Replay(argv[2],argv[3],true);return 0;}
        if(argc==4&&std::string_view(argv[1])=="infected-timing-replay"){host_timing_tests::Replay(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="host-motion-replay"){r347_tests::Replay(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="partner-root-replay"){reference_playback_tests::ReplayRoots(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="pair-reference-replay"){reference_playback_tests::Replay(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="runner-stage-rebind"){runner_stage_tests::RebindArchive(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="runner-stage-order"){runner_stage_tests::Order(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="runner-stage-gates"){runner_stage_tests::Gates(argv[2],argv[3]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="runner-stage-check"){runner_stage_tests::Run();return 0;}
        if(argc==4&&std::string_view(argv[1])=="runner-stage-replay"){runner_stage_tests::Replay(argv[2],argv[3]);return 0;}
        if(argc==3&&std::string_view(argv[1])=="player-collision-solver"){partner_collision_solver_tests::Run(argv[2]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="release-version")return release_version_tests::Run(argv[2],argv[3]);
        if(argc==4&&std::string_view(argv[1])=="scaled-assault"){encounter_scaling_tests::Endpoint(std::string_view(argv[2])=="guest",std::stoul(argv[3]));return 0;}
        if(argc==4&&std::string_view(argv[1])=="hunted-births"){hunted_birth_tests::Replay(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="encounter-buddy"){buddy_tests::Run(argv[2],argv[3]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="coop-time"){coop_time_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="shared-pause"){shared_pause_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="hunted-routing"){hunted_routing_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="assault-time"){r70_assault_tests::Units();return 0;}
        if(argc==2&&std::string_view(argv[1])=="wave-stages"){wave_stage_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="wave-director"){r202_tests::Run();r203_tests::Run();capture_event_tests::Units();return 0;}
        if(argc==4&&std::string_view(argv[1])=="capture-events"){capture_event_tests::Archive(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="holdout-start"){holdout_start_tests::Run(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="encounter-spawn"){encounter_spawn_tests::Run(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="encounter-scaling-scripts"){encounter_scaling_tests::Scripts(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="r224-order-replay")return r224_tests::Archive(argv[2],argv[3]);
        if(argc==2&&std::string_view(argv[1])=="paired-body-placement"){r197_tests::Run();return 0;}
        if(argc==3&&std::string_view(argv[1])=="whole-action-replay"){r208_tests::Run(argv[2]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="reference-return-replay"){return r209_tests::Replay(argv[2],argv[3]);}
        if(argc==4&&std::string_view(argv[1])=="r210-archive")return r210_tests::Archive(argv[2],argv[3]);
        if(argc==4&&std::string_view(argv[1])=="r210-phases")return r210_tests::PhaseFile(argv[2],argv[3]);
        if(argc==4&&std::string_view(argv[1])=="paired-release-replay"){return r215_tests::Replay(argv[2],argv[3]);}
        if(argc==4&&std::string_view(argv[1])=="paired-layer-control"){return r215_tests::LayerReplay(argv[2],argv[3]);}
        if(argc==4&&std::string_view(argv[1])=="paired-world-replay"){return r207_tests::Replay(argv[2],argv[3]);}
        if(argc==4&&std::string_view(argv[1])=="freeze-bracket"){return r206_tests::Fixture(argv[2],argv[3]);}
        if(argc==4&&std::string_view(argv[1])=="host-hang-stall"){r198_tests::Stall(argv[2],argv[3]);return 0;}
        if(argc==3&&std::string_view(argv[1])=="placement-archive"){r199_tests::Archive(argv[2]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="assault-director-archive"){r202_tests::Archive(argv[2],argv[3]);return 0;}
    if(argc==4&&std::string_view(argv[1])=="ordinary-animation-archive"){r205_tests::Archive(argv[2],argv[3]);return 0;}
    if(argc==4&&std::string_view(argv[1])=="rendered-participants-archive"){r204_tests::Archive(argv[2],argv[3]);return 0;}
    if(argc==4&&std::string_view(argv[1])=="assault-members-archive"){r203_tests::Archive(argv[2],argv[3]);return 0;}
        if(argc==4&&std::string_view(argv[1])=="assault-director-scripts"){r202_tests::Scripts(argv[2],argv[3]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="attributable-diagnostics"){r201_tests::Run(true);return 0;}
        if(argc==3&&std::string_view(argv[1])=="attributable-camera-archive"){
            partner_melee_camera_tests::Archive(argv[2]);r201_tests::Camera(true);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="relocated-infected-archive"){r200_tests::Archive();return 0;}
        if(argc==2&&std::string_view(argv[1])=="infected-clip-resolver"){r196_tests::Run();return 0;}
        if(argc==3&&std::string_view(argv[1])=="signed-stage-archive"){
            one_start_rule_tests::Archive(argv[2]);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="partner-stage-relocation"){partner_stage_relocation_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="paired-action-relocation"){paired_action_relocation_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="grab-entry"){grab_entry_tests::Run();stalker_motion_chain_tests::Run();return 0;}
        if(argc==3&&std::string_view(argv[1])=="grab-entry-archive"){grab_entry_tests::Archive(argv[2]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="signed-predecessor"){r195_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="signed-predecessor-archive"){
            r195_tests::Archive();return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="partner-melee-camera-archive"){
            partner_melee_camera_tests::Archive(argv[2]);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="dodge-callback-retail"){
            dodge_callback_tests::Retail();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="infected-navigation"){
            infected_navigation_tests::Run();guest_chase_tests::Run();return 0;
        }
        if(argc==4&&(std::string_view(argv[1])=="enemy-puppet-replay"||std::string_view(argv[1])=="enemy-puppet-displacement")){
            enemy_puppet_tests::Archive(argv[2],argv[3],std::string_view(argv[1])=="enemy-puppet-displacement");return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="infected-root-locator"){
            stalker_root_tests::Run(static_cast<unsigned>(std::stoul(argv[2])));return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="stalker-root-locator"){
            stalker_root_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="infected-root-life"){
            infected_root_life_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="infected-position-recovery"){
            infected_recovery_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="infected-finisher-owner-clock"){
            finisher_clock_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="runner-strike-continuity"){
            r95_runner_strikes::Units();guest_runner_strike_tests::Units();host_windup_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="stalker-strike-stages"){
            stalker_swing_tests::Run();stalker_branch_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="runner-strike-unverified-replay"){
            runner_strike_reach_tests::Replay(false);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="runner-strike-reach-replay"){
            runner_strike_reach_tests::Replay();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="runner-strike-reach"){
            runner_strike_reach_tests::Run();
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="runner-guest-native-replay"){
            std::uint64_t hostEnemy{},guestEnemy{},root{},strike{};
            unsigned hostFirst{};
            while(std::cin>>hostEnemy>>guestEnemy>>root>>strike>>hostFirst){
                if(!hostEnemy||!guestEnemy||hostFirst>1||standalone::runner_swing::RunnerStrikeFor(root)!=strike)return 1;
                for(bool relocated:{false,true})guest_runner_strike_tests::Replay(hostEnemy,guestEnemy,root,strike,hostFirst!=0,relocated);
                std::cout<<"matched "<<hostEnemy<<' '<<guestEnemy<<' '<<root<<' '<<strike<<' '<<hostFirst<<'\n';
            }
            return std::cin.eof()?0:1;
        }
        if(argc==2&&std::string_view(argv[1])=="runner-strike-replay"){
            std::string seat;
            std::uint64_t hostEnemy{},guestEnemy{},root{},strike{};unsigned elapsed{};
            while(std::cin>>seat>>hostEnemy>>guestEnemy>>root>>strike>>elapsed){
                if(standalone::runner_swing::RunnerStrikeFor(root)!=strike||!elapsed)return 1;
                if(seat=="P2")r95_runner_strikes::HostObserver(hostEnemy,guestEnemy,root,strike,elapsed);
                else if(seat=="P1")r95_runner_strikes::GuestObserver(hostEnemy,guestEnemy,root,strike,elapsed);
                else return 1;
                std::cout<<"matched "<<seat<<' '<<root<<' '<<strike<<' '<<elapsed<<'\n';
            }
            return std::cin.eof()?0:1;
        }
        if(argc==2&&std::string_view(argv[1])=="human-fire-replay"){
            human_fire_fixture::Replay(std::cin);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="human-target-choice"){
            human_fire_fixture::Run();human_cover_fixture::Run();
            HumanCloseTargetTests();R17EnemyPerceptionUnits();HumanPreferenceTests();
            std::cout<<"PASS r466 human host proximity, stock sight and preference ownership\n";return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="runner-host-target"){
            R94RunnerHostTargetTests();
            std::cout<<"PASS r94 runner can prefer a closer visible P1 between moves\n";return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="runner-host-target-replay"){
            unsigned hostMm{},guestMm{};
            int target{},seen{};
            std::uint64_t move{};
            while(std::cin>>target>>seen>>move>>hostMm>>guestMm){
                const auto choice=standalone::r17_perception::CloseHostApproach(
                    true,false,target,seen>=0&&(seen&1),move,hostMm*.001f,guestMm*.001f);
                std::cout<<(choice==standalone::r17_perception::HostApproach::Prefer?"P1":"stock")<<'\n';
            }
            return std::cin.eof()?0:1;
        }
        if(argc==2&&std::string_view(argv[1])=="rescue-settlement"){rescue_settlement_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="rescue-pause"){rescue_pause_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="runner-contacts"){
            r93_contact_tests::Run();
            runner_local_hits_tests::Run();
            guest_runner_landing_tests::Run();
            runner_windup_selection_tests::Run();
            runner_strike_reach_tests::Run();
            stalker_swing_tests::Run();
            stalker_branch_tests::Run();
            infected_hit_sequence_tests::Run();
            infected_flinch_track_tests::Run();
            infected_flinch_track_tests::CheckRoles(standalone::player_dodge::ReactionRoles);
            infected_melee_position_tests::Run();
            finisher_owner_timing_tests::Run();
            finisher_after_death_tests::Run();
            infected_finisher_handoff_tests::Run();
            player_free_swing_tests::Run();
            infected_native_draw_tests::Run();
            physical_infected_melee_tests::Run();
            paired_infected_impact_tests::Run();
            infected_start_frame_tests::Run();
            knife_windup_tests::Run();
            guest_runner_position_tests::Run();
            infected_finisher_order_tests::Run();
            lethal_blow_tests::Run();
            terminal_replay_tests::Run();
            finisher_tests::Run();
            provisional_flinch_tests::Run([](const auto&... args){return standalone::player_dodge::PlayerPairFromReadings(args...);});
            infected_knife_combo_tests::Run();
            first_knife_impact_tests::Run();
            selected_impact_tests::Run();
            selected_impact_tests::ReleasedScriptCases();
            contextual_impact_tests::Run();
            contact_frame_tests::Run();
            runner_opening_frame_tests::Run();
            runner_strike_frame_tests::Run();
            generic_stage_input_tests::Run();
            human_melee_replication_tests::Wire();
            cover_partner_motion_tests::Run();
            impact_release_tests::Run();
            cover_trace_tests::Run();
            paired_action_relocation_tests::Run();
            partner_stage_relocation_tests::Run();
            playing_finisher_tests::Run();
            shared_death_tests::Units();
            death_settlement_tests::Run();
            human_death_tests::Run();
            runner_hit_position_tests::Run();
            knife_finish_health_tests::Run();
            hit_service_clock_tests::Run();
            runner_motion_clock_tests::Run();
            std::cout<<"PASS r105 physical runner damage, bounded partner contact and delayed host proposals on both roles\n";
            std::cout<<"PASS r93 signed runner contact and victim reaction on both receiving roles\n";return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="dodge-admission"){
            dodge_admission_tests::Run();
            R27GuestDodgeTests();TestR28VictimDamage();R28GrabCases();r53_dodge_tests::Units();
            std::puts("PASS victim timing, grab exclusions and signed dodge ordering");
            contextual_dodge_motion_tests::Run();r98_dodge_targets::Run();r108_dodge_targets::Run();
            shipyard_returned_dodge_tests::Run();dodge_input_tests::Run();shipyard_dodge_input_tests::Run();
            signed_dodge_target_tests::Run();dodge_counter_input_tests::Run();dodge_callback_tests::Run();
            r109_dodge_merge_tests::Run();r118_dodge_world_tests::Run();r120_dodge_authority::Run();
            one_start_rule_tests::Run();partner_fight_tests::Run();bound_confirmation_tests::Run();
            signed_occupancy_tests::Run();prior_release_tests::Run();r191_tests::Run();r195_tests::Run();
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="player-dodge-motion"){
            dodge_admission_tests::Run();
            contextual_dodge_motion_tests::Run();
            ground_motion_tests::Run();
            r98_dodge_targets::Run();
            r108_dodge_targets::Run();
            shipyard_returned_dodge_tests::Run();
            dodge_input_tests::Run();
            shipyard_dodge_input_tests::Run();
            signed_dodge_target_tests::Run();
            dodge_counter_input_tests::Run();
            dodge_callback_tests::Run();
            finisher_occupancy_tests::Run();
            runner_contact_parent_tests::Run();
            finisher_camera_tests::Run();
            failed_encounter_camera_tests::Run();
        signed_knife_chain_tests::Run();
            signed_flinch_tests::Run();
            signed_occupancy_tests::Run();
            owner_contact_evidence_tests::Run();
            partner_grab_prompt_tests::Run();
            voice_row_tests::Run();
            rescue_dialog_tests::Run();
            standalone::speech::TestSpeech();
            grapple_rescue_tests::Run();
            rescue_continuity_tests::Run();
            camera_history_tests::Run(nullptr);
            combat_history_tests::Run(nullptr);
            rescue_alignment_tests::Run();
            rescue_reference_tests::Run();
            combat_decision_tests::Run();
            rescue_health_tests::Run();
            rescue_camera_target_tests::Run();
            rescue_grant_tests::Run();
            rescue_approach_tests::Run();
            rescue_pause_tests::Run();
            rescue_settlement_tests::Run();
            breakable_glass_tests::Run();
            door_sync_tests::Run();
            partner_bench_tests::Run();hideout_position_tests::Run();extra_bench_tests::Run();
            stalled_chain_tests::Run();
            windup_retry_tests::Run();
            prior_release_tests::Run();
            killing_move_role_tests::Run();
            stunned_runner_prompt_tests::Run();
            grab_choice_tests::Run();
            knee_tests::Run();
            stun_follow_tests::Run();
            stun_finder_tests::Run();
            thrown_wound_tests::Run();
            host_projectile_tests::Run();
            r183_tests::Run();
            partner_melee_camera_tests::Run();
            one_start_rule_tests::Run();
            partner_fight_tests::Run();
            bound_confirmation_tests::Run();
            lethal_timing_tests::Run();
            r189_tests::Run();
            r190_tests::Run();
            r191_tests::Run();
            r192_tests::Run();
            r193_tests::Run();
            r194_tests::Run();
            r195_tests::Run();
            human_shared_tests::Run();pair_motion_tests::Run();
    grab_entry_tests::Run();
            r197_tests::Run();
            r198_tests::Run();
            holdout_stability_tests::Input();
            holdout_stability_tests::Scheduler();
            holdout_stability_tests::Activity();
            r199_tests::Run();finisher_presentation_tests::Run();
            r200_tests::Run();
            r201_tests::Run();
            r202_tests::Run();
            capture_event_tests::Units();
    r203_tests::Run();
    r204_tests::Run();
    r205_tests::Run();
    dog_tests::Run();
    camera_fault_tests::Run();
    ground_probe_tests::Run();
    r206_tests::Run();
    r207_tests::Run();
    paired_down_tests::Run();
    grab_replay_checks::Run();
    standing_bite_tests::Run();standing_preparation_tests::Run();action_draw_tests::Run();
    bite_tests::Run();
    bite_down_tests::Run();
    paired_facing_tests::Run();
    r208_tests::Run();
    r209_tests::Run();
    r210_tests::Run();
    r211_tests::Run();
    r212_tests::Run();
    r213_tests::Run();
    r214_tests::Run();
    r215_tests::Run();
    r216_tests::Run();
    r217_tests::Run();
    r218_tests::Run();
    status_request_tests::Run();
    r219_tests::Run();
    r220_tests::Run();
    r221_tests::Run();
    r222_tests::Run();
    r223_tests::Run();
    r224_tests::Run();
    r225_tests::Run();
    r226_tests::Run();
    r227_tests::Run();
    encounter_scaling_tests::Units();
    boss_phase_tests::Run();
    coop_time_tests::Run();shared_pause_tests::Run();
    play2_tests::Run();
    partner_fire_tests::Run();
    hunted_routing_tests::Run();
    hunted_settings_tests::Run();
    r228_tests::Run();
    r228_tests::GuestDamageSettlement();
    shared_melee_tests::Roots();
    shared_melee_tests::Priority();
    shared_melee_tests::Continuation();
    shared_melee_tests::Contacts();
    r229_tests::Run();
    r230_tests::Run();
    r231_tests::Run();
    r232_tests::Run();
    owner_role_draw_tests::Run();
    reference_playback_tests::Run();
    r233_tests::Run();
    r234_tests::Run();
    r235_tests::Run();
    r236_tests::Run();
    r237_tests::Run();
    r238_tests::Run();
    r239_tests::Run();
    r240_tests::Run();
    standing_grab_placement_tests::Run();
    r242_tests::Run();
    r243_tests::Run();
    r244_tests::Run();
    r276_tests::Run();
    finisher_draw_pass_tests::Run();
    stalker_motion_chain_tests::Run();
    ordinary_gap_follow_tests::Run();
    victim_camera_tests::Bounds();
    paired_kill_tests::Run();
    enemy_motion_tests::Run();
    shield_tests::Run();
    human_replication_tests::Run();
    partner_blend_tests::Run();
    partner_layer_tests::Run();
    finisher_release_tests::Run();
    r68_shots::ServiceTests();
    r354_tests::Run();
    r356_tests::Run();
    attached_wound_tests::Run();
    enemy_motion_tests::WriterReplay();
    runner_stage_tests::Run();
    ordinary_infected_motion_tests::Run();
    boss_infected_tests::Run();
    boss_room_tests::Run();
    boss_schedule_tests::Run();
    r245_tests::Run();
    r248_stalker_tests::Run();
    revive_outcome_tests::Run();
    partner_item_tests::Run();
    revive_pair_tests::Run();
    r249_revive_route_tests::Run();
    r249_revive_play_tests::Run();
    std::puts("PASS r249 rescue poses, prompt input and actor ownership on both roles");
    enemy_ping_hud_fixture::Run();
    nr_enemy::Signer pingTestSigner(encounter_join::Digest{});
    enemy_ping_tests::Run([&](auto payload){return pingTestSigner.Mac(payload);});
    r263_cover_marking_tests::Run([&](auto payload){return pingTestSigner.Mac(payload);});
    r251_revive_target_tests::Run();
    r251_patient_hit_tests::Run([&](auto bytes){return pingTestSigner.Mac(bytes);});
    mark_timing_tests::Run([&](auto bytes){return pingTestSigner.Mac(bytes);});
    mark_lifetime_tests::Run([&](auto bytes){return pingTestSigner.Mac(bytes);});
    r252_mark_widget_tests::Run();
    r253_enemy_stock_tests::Run();
    knowledge_slot_tests::Run();
    parry_fit_tests::Run();
    r254_crash_tests::Run();
    r254_failed_board_tests::Run();
    detached_score_tests::Run();
    r255_guest_failed_board_tests::Run();
    r255_revive_ring_tests::Run([&](auto bytes){return pingTestSigner.Mac(bytes);});
    r255_revive_animation_tests::Run();
    interaction_history_tests::Run();
    r256_revive_attempt_tests::Run([&](auto bytes){return pingTestSigner.Mac(bytes);});
    r256_patient_target_tests::Run();
    r256_death_tests::Run();
    r256_owner_equipment_tests::Run();
    r257_preload_tests::Run();
    r258_revive_tests::Run();
    r258_public_join_tests::Run();
    r258_join_editor_tests::Run();
    r259_down_tests::Run();
    r259_board_tests::Run();
    r259_anim_tests::Run();
    partner_look_tests::Run();
    r260_join_caret_tests::Run();
    r261_revive_tests::Run();
    r261_flashlight_tests::Run();
    r262_enemy_wound_delivery_tests::Run();
    r262_enemy_wound_native_tests::Run();
    tests_r262_enemy_wound_surface::Run();
    r267_backpack_tests::Run();
    backpack_handoff_tests::Run();
    backpack_publication_tests::Run();
    backpack_drawn_tests::Run();
    backpack_placement_tests::Run();
    backpack_open_tests::Run();
    bench_backpack_tests::Run();
    backpack_orientation_tests::Run();
    r267_player_collision_tests::Run();
    r267_collision_ingress_tests::Run();
    r267_wound_tests::Run();
    gunshot_visual_tests::Run();
    gunshot_observer_tests::Run();
    gunshot_routing_tests::Run();
    enemy_wound_observer_tests::Run();
    r265_exposure_tests::Run();
    r265_disconnected_board_tests::Run();
    failed_results_tests::RunCases();
    failed_results_tests::StockControls();
    failed_results_tests::ReviewCases();
    r265_hit_screen_tests::Run();
    r266_tests::Run();
    r268_tests::Run();
    {
        char fixture[4096]{};
        GetEnvironmentVariableA("NR_POLICE_REPLAY",fixture,sizeof(fixture));
        const std::filesystem::path inputs(fixture);
        melee_blend_tests::Run(inputs);
        melee_blend_tests::RoleClip();
        infected_visibility_tests::Run(inputs);
        relocated_lethal_tests::Run(inputs);
        paired_lethal_shot_tests::Run();
    }
    r269_tests::Run();
    pin_entry_tests::Run();
    r270_tests::Run();
    direct_internet_tests::Run();
    invite_join_tests::Run();
    join_code_tests::Run();
    replication_tests::Run();
    player_progress_tests::Run();
    r264_inventory_tests::Run();
    r264_flashlight_tests::Run();
    r263_revive_timing_tests::Run();
    r263_flashlight_tests::Run();
    r263_body_bag_tests::Run();
    r257_inventory_tests::Run();
    r257_presentation_tests::Run();
    r257_upgrades::Run();
    r251_revive_marker_tests::Run([&](auto bytes){return pingTestSigner.Mac(bytes);});
    r249_revive_health_tests::Run([&](auto payload){return pingTestSigner.Mac(payload);});
    encounter_stability_tests::Run();
    std::puts("PASS r249 native lethal accounting, owner and replica scope, restore and real wipe release");
    r249_revive_transport_tests::Run([&](auto payload){return pingTestSigner.Mac(payload);});
    std::puts("PASS r249 signed rescue, repeated downs, interrupted holds, disconnection and team outcomes");
    std::puts("PASS r249 fresh paired deaths survive a 422 ms hitch on both seats and stalled rescue input cancels");
    r247_ping_voice_tests::Run();
    r250_marking_voice_tests::Run();
    directional_mark_tests::Run();
    ellie_mark_tests::Run();
    world_resource_tests::Run();
    world_loot_tests::Run();
    supply_inventory_tests::Run();
    throwable_pickup_tests::Run();
    r250_voice_submit_tests::Run();
    enemy_ping_loopback_tests::Run();
    std::puts("PASS r247 two-player enemy ping, reticle selection, shared highlight and marking voice");
            r182_tests::Run();
            swing_playback_tests::Run();
            r181_tests::Run();
            r180_tests::Run();
            r179_tests::Run();
            r178_tests::Run();
            runner_contact_readback_tests::Run();
            signed_finisher_tests::Run();
            r109_dodge_merge_tests::Run();
            r118_dodge_world_tests::Run();
            r120_dodge_authority::Run();
            engaged_tests::Run();
            std::cout<<"PASS r92 signed dodge travel on both observers and all three r86 Jackson dodges\n";return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="runner-approach-json"){
            const std::string_view role=argv[2];
            if(role!="host"&&role!="guest")return 2;
            std::cout<<r91_approach_tests::Fixture(role=="host")<<'\n';return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="infected-core-pose"){r80_pose_test::Test();std::cout<<"PASS r80 infected core pose from native command to authenticated fragments and guest joints\n";return 0;}
        if(argc==2&&std::string_view(argv[1])=="partner-look"){
            r259_anim_tests::Run();partner_look_tests::Run();std::cout<<standalone::r97_players::HeadPoseStatus()<<"\n";return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="player-aim-face"){
            TestPartnerAimFace();
            std::cout<<"PASS player aim face bank selection, clip resolution, mask handling and owner-to-observer replay\n";
            return 0;
        }
        if((argc==3||argc==4)&&std::string_view(argv[1])=="player-idle-face"){
            idle_face_stream_tests::Run(argv[2],argc==4?argv[3]:"both");
            playable_face_tests::Run(argv[2]);
            std::cout<<"PASS player idle face archive playback and rig isolation in both network directions\n";
            return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="player-traversal"){player_traversal_tests::Run(argv[2]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="human-dodge-target"){signed_dodge_target_tests::Human();signed_dodge_target_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="gunshot-observer-draw"){gunshot_observer_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="clicker-root-membership"){r232_tests::PhysicalClaim();return 0;}
        if(argc==2&&std::string_view(argv[1])=="host-projectile"){
            r35_bullet_tests::Units();r43_bullet_tests::Units();r45_bullet_tests::Units();
            host_projectile_tests::Run();return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="thrown-wound-replay"){host_projectile_tests::ReplayArchive(argv[2]);return 0;}
        if(argc==2&&std::string_view(argv[1])=="thrown-wound"){thrown_wound_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="guest-throw-reactions"){r77_throw_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="infected-clip-banks"){TestInfectedClipBanks();std::cout<<"PASS r79 infected clip banks, source identity, native fallback and exact host phase\n";return 0;}
        if(argc==2&&std::string_view(argv[1])=="clicker-frenzy-controls"){r78_frenzy::MotionAndRecordingControls();r78_frenzy::TimingControls();std::cout<<"PASS r78 clicker timing and ownership controls\n";return 0;}
        if(argc==4&&(std::string_view(argv[1])=="clicker-host"||std::string_view(argv[1])=="clicker-guest")){
            r78_frenzy::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1])=="clicker-host");return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="leg-ground-inputs"){leg_ground_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="bite-down"){bite_down_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="finisher-presentation"){grab_replay_checks::Run();standing_bite_tests::Run();action_draw_tests::Run();bite_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="paired-down"){
            paired_down_tests::Run();r207_tests::Run();r249_revive_route_tests::Run();r249_revive_play_tests::Run();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="partner-health"){partner_health_tests::Run();r54_feedback_tests::Units();return 0;}
        if(argc==2&&std::string_view(argv[1])=="partner-burst"){partner_input_tests::Burst();return 0;}
        if(argc==2&&std::string_view(argv[1])=="partner-inputs"){partner_input_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="post-anim-velocity"){post_anim_velocity_tests::Run();return 0;}
        if(argc==1||(argc==2&&std::string_view(argv[1])=="coop-profile")){
            coop_profile_tests::Run();
            if(argc!=1)return 0;
        }
        if(argc==1)boss_start_tests::Run();
        if(argc==1){host_join_tests::Run();punch_routes::Run();host_punch_tests::Run();invite_pace::Run();host_reply_tests::Run();Units();partner_health_tests::Run();partner_input_tests::Run();post_anim_velocity_tests::Run();leg_ground_tests::Run();replica_bound_frame_tests::Run();infected_render_tests::Run();boss_infected_tests::motion::Run();boss_infected_tests::channels::Run();std::cout<<"PASS attachment overlap and pose continuity, retail clock and player-damage call contracts, partner entry wait, enemy replication and inherited standalone regressions\n";}
        else if(argc==4&&std::string_view(argv[1])=="tw-root-hardware")tw_root_hardware_tests::ReplayFile(argv[2],argv[3]);
        else if(argc==3&&std::string_view(argv[1])=="tw-duplex-trace")tw_duplex_tests::TracePair(argv[2]);
        else if(argc==3&&std::string_view(argv[1])=="tw-movement-capture")TestTwelveWeeksMovementCapture(argv[2]);
        else if(argc==4&&std::string_view(argv[1]).starts_with("shot20-"))r47_shot_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string(argv[1]+7));
        else if(argc==4&&std::string_view(argv[1])=="hardware-bullets")r45_bullet_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&std::string_view(argv[1]).starts_with("infected-shared-death-"))
            shared_death_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(std::string_view("infected-shared-death-").size()));
        else if(argc==4&&std::string_view(argv[1])=="peer-deaths")r44_death_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&std::string_view(argv[1])=="measured-impacts")r43_bullet_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==3&&std::string_view(argv[1])=="human-melee-load"){human_melee_hook_tests::Load(argv[2]);return 0;}
        else if(argc==3&&std::string_view(argv[1])=="human-melee-trace"){human_melee_hook_tests::Run(argv[2]);return 0;}
        else if(argc==3&&std::string_view(argv[1])=="guest-damage-replay"){r228_tests::RecordedGuestDamage(argv[2]);return 0;}
        else if(argc==2&&std::string_view(argv[1])=="guest-damage-settlement"){r228_tests::GuestDamageSettlement();r228_tests::Death(false,false);r228_tests::Death(true,true);return 0;}
        else if(argc==4&&std::string_view(argv[1])=="throw-explosion-health"){player_throw_damage_tests::Run(argv[2],argv[3]);return 0;}
        else if(argc==4&&std::string_view(argv[1])=="enemy-stun-jackson")enemy_stun_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&std::string_view(argv[1]).starts_with("awareness-"))r50_awareness_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(10));
        else if(argc==4&&std::string_view(argv[1]).starts_with("enemy-clock-"))r49_playback_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(12));
        else if(argc==4&&std::string_view(argv[1]).starts_with("assault-wave-"))r44_death_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(std::string_view("assault-wave-").size()));
        else if(argc==4&&std::string_view(argv[1]).starts_with("player-feedback-"))r54_feedback_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(std::string_view("player-feedback-").size()));
        else if(argc==4&&std::string_view(argv[1]).starts_with("assault-clock-"))r70_assault_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(std::string_view("assault-clock-").size()));
        else if(argc==4&&std::string_view(argv[1]).starts_with("enemy-shot-"))r68_shots::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(11));
        else if(argc==4&&std::string_view(argv[1]).starts_with("enemy-weapon-"))r67_weapons::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(13));
        else if(argc==4&&std::string_view(argv[1]).starts_with("guest-enemy-chain-"))r66_enemy_phase::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(std::string_view("guest-enemy-chain-").size()));
        else if(argc==4&&std::string_view(argv[1]).starts_with("player-melee-"))r65_player_melee::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(13));
        else if(argc==4&&std::string_view(argv[1]).starts_with("player-dodge-"))r53_dodge_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(std::string_view("player-dodge-").size()));
        else if(argc==4&&std::string_view(argv[1]).starts_with("death-presentation-"))r52_death_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(std::string_view("death-presentation-").size()));
        else if(argc==4&&std::string_view(argv[1]).starts_with("runner-taunt-"))r63_taunts::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(13));
        else if(argc==4&&std::string_view(argv[1]).starts_with("host-victim-"))r62_host_victim::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(12));
        else if(argc==4&&std::string_view(argv[1]).starts_with("victim-combo-"))r51_combo_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(13));
        else if(argc==4&&std::string_view(argv[1])=="victim-roots")r42_root_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&std::string_view(argv[1]).starts_with("retired-wound-"))r48_wound_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(14));
        else if(argc==4&&std::string_view(argv[1])=="host-wounds")r41_wound_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&(std::string_view(argv[1])=="early-wave-opening"||std::string_view(argv[1])=="early-wave-second"))
            r56_claim_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1])=="early-wave-second");
        else if(argc==4&&std::string_view(argv[1]).starts_with("twin-skeleton-"))
            r58_twin_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),argv[1]);
        else if(argc==4&&std::string_view(argv[1])=="peer-death-damage")
            r44_death_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),{},true);
        else if(argc==4&&std::string_view(argv[1])=="host-death-retries")r59_host_death_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&std::string_view(argv[1])=="wave-claim-combat")r57_binding_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),true);
        else if(argc==4&&std::string_view(argv[1])=="wave-binding")r57_binding_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&std::string_view(argv[1])=="jackson-wave")r40_wave_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&std::string_view(argv[1])=="guest-combat")r39_combat_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&std::string_view(argv[1])=="jackson-melee")r34_weapon_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&std::string_view(argv[1])=="jackson-bullets")r35_bullet_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc>=4&&argc<=6)Endpoint(std::string_view(argv[1])=="guest",std::string_view(argv[2])=="Theater"?Hub::Theater:Hub::Aquarium,
            static_cast<unsigned>(std::stoul(argv[3])),argc>=5?std::stoi(argv[4]):2,argc==6?argv[5]:"haymaker");
        else throw std::runtime_error("invalid fixture arguments");
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}return 0;
}
