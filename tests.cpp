#include <winsock2.h>
#include <iostream>
#include <limits>
#include <future>
#include "src/frame_cost.hpp"
#include "src/run-join/native-encounter-join/join_net.hpp"
#include "src/native-join-run/network.hpp"
#include "src/native-join-run/native_memory.hpp"
#include "src/level_listener.hpp"
#include "src/animation_native.hpp"
#include "src/encounter_departure.hpp"
#include "src/local_hud.hpp"
#include "src/partner_navigation.hpp"
#include "src/partner_wait.hpp"
#include "src/body_read.hpp"

using namespace native_join;
namespace ej=encounter_join;
static void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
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
#include "tests_guest_hits.hpp"
#include "tests_r30_health_only.hpp"
#include "tests_r31_bullets.hpp"
#include "tests_movement.hpp"
#include "tests_partner_wait.hpp"
#include "tests_enemies.hpp"
#include "tests_r80_infected_pose.hpp"
#include "tests_equipment.hpp"
#include "tests_paired_encounter.hpp"
#include "tests_guest_capture.hpp"
#include "tests_paired_melee.hpp"
#include "tests_enemy_roots.hpp"
#include "tests_r17_melee.hpp"
#include "tests_r20_off_guard.hpp"
#include "tests_r21_enemy_evaluation.hpp"
#include "tests_r21_combat_coordinator.hpp"
#include "tests_r21_pair_alignment.hpp"
#include "tests_r22_enemy_candidates.hpp"
#include "tests_r23_enemy_clip_checks.hpp"
#include "tests_r24_enemy_appearance.hpp"
#include "tests_r24_enemy_events.hpp"
#include "tests_r24_melee_owner.hpp"
#include "tests_r25_defender_snapshot.hpp"
#include "tests_r25_partner_probe.hpp"
#include "tests_r26_runner_root.hpp"
#include "tests_r26_melee_camera.hpp"
#include "tests_r27_runner_motion.hpp"
#include "tests_r27_guest_dodge.hpp"
#include "tests_r27_attack_root_wire.hpp"
#include "tests_r28_victim.hpp"
#include "tests_r28_grab.hpp"
#include "tests_r29_enemy_deaths.hpp"
#include "tests_r124_guest_death.hpp"
#include "tests_r33_bullet_death.hpp"
#include "tests_r34_weapon_melee.hpp"
#include "tests_r35_world_bullets.hpp"
#include "tests_r39_guest_combat.hpp"
#include "tests_r40_wave_spawns.hpp"
#include "tests_r56_spawn_claims.hpp"
#include "tests_r57_wave_binding.hpp"
#include "tests_r58_twin_skeleton.hpp"
#include "tests_r59_host_deaths.hpp"
#include "tests_r41_host_wounds.hpp"
#include "tests_r42_victim_roots.hpp"
#include "tests_r51_victim_combo.hpp"
#include "tests_r62_host_victim.hpp"
#include "tests_r63_runner_taunts.hpp"
#include "tests_r43_bullet_response.hpp"
#include "tests_r64_assault_deaths.hpp"
#include "tests_r65_player_melee.hpp"
#include "tests_r66_guest_enemy_chain.hpp"
#include "tests_r55_assault_waves.hpp"
#include "tests_r83_wave_delivery.hpp"
#include "tests_r84_standing_grab.hpp"
#include "tests_r85_standing_hold.hpp"
#include "tests_r86_runner_swings.hpp"
#include "tests_r87_runner_windup.hpp"
#include "tests_r88_runner_duration.hpp"
#include "tests_r89_idle_runner.hpp"
#include "tests_r90_host_runner.hpp"
#include "tests_r95_runner_strikes.hpp"
#include "tests_host_windup_continuation.hpp"
#include "tests_r91_runner_approach.hpp"
#include "tests_r44_peer_deaths.hpp"
#include "tests_r45_hardware_bullets.hpp"
#include "tests_r47_terminal_bullets.hpp"
#include "tests_r48_host_death.hpp"
#include "tests_r49_enemy_playback.hpp"
#include "tests_r52_death_presentation.hpp"
#include "tests_r53_player_dodge.hpp"
#include "tests_r54_player_feedback.hpp"
#include "tests_tw_movement.hpp"
#include "tests_tw_channel.hpp"
#include "tests_tw_player_locator.hpp"
#include "tests_tw_player_trace.hpp"
#include "tests_tw_duplex.hpp"
#include "tests_tw_root_commit.hpp"
#include "tests_tw_root_hardware.hpp"
#include "tests_tw_root_owner.hpp"
#include "tests_tw_ingress.hpp"
#include "tests_tw_player_animation.hpp"
#include "tests_aim_face_assets.hpp"
#include "tests_aim_face_replay.hpp"
#include "tests_aim_masks.hpp"
#include "tests_aim_bank_selection.hpp"

static void TestPartnerAimFace(){
    aim_bank_selection_tests::Run();
    aim_face_asset_tests::Run();
    aim_mask_tests::Units();
    aim_face_replay_tests::Run();
}
#include "tests_tw_frame_phase.hpp"
#include "tests_r24_enemy_leaves.hpp"
#include "tests_r23_partner_appearance.hpp"
#include "tests_r23_partner_native_draw.hpp"
#include "tests_r22_repeat_melee.hpp"
#include "tests_r23_repeat_melee.hpp"
#include "tests_enemy_retarget.hpp"
#include "tests_enemy_segments.hpp"
#include "tests_runner_practice.hpp"
#include "tests_runner_trace.hpp"
#include "tests_r15_script_context.hpp"
#include "tests_r15_awareness.hpp"
#include "tests_r50_awareness.hpp"
#include "tests_enemy_stun.hpp"
#include "tests_r67_enemy_weapons.hpp"
#include "tests_r68_enemy_shots.hpp"
#include "tests_r70_assault_clocks.hpp"
#include "tests_r71_player_participants.hpp"
#include "tests_r77_throw_contacts.hpp"
#include "tests_player_throw_damage.hpp"
#include "tests_r78_clicker_frenzy.hpp"
#include "src/enemy_animation_samples.hpp"
#include "tests_r15_players.hpp"
#include "tests_r15_audio.hpp"
#include "tests_r16_lobby.hpp"
#include "tests_r16_lobby_report.hpp"
#include "tests_r17_enemy_perception.hpp"
#include "tests_r17_contacts.hpp"
#include "tests_r17_contact_geometry.hpp"
#include "tests_r17_victim_commands.hpp"
void R17EnemyCommandLoadUnits();
void R23NativePlayerFacePlayback();
#include "tests_r16_active_difficulty.hpp"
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
    r43_bullet_tests::Units();
    r42_root_tests::Units();
    r51_combo_tests::Units();
    r62_host_victim::Units();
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
    r54_feedback_tests::Units();
    r55_wave_tests::Units();
    r83_wave_tests::Units();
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
    r59_host_death_tests::Units();
    r34_weapon_tests::Units();
    r35_bullet_tests::Units();TestTwelveWeeksMovement();tw_channel_tests::Units();tw_ingress_tests::Units();
    tw_player_animation_tests::Units();TestTwelveWeeksFramePhase();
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
    r24_enemy_appearance_tests::Run();R24EnemyEventTests();R24MeleeOwnerTests();R22EnemyCandidateTests();R24EnemyLeafUnits();R23EnemyClipTests();r23_partner_appearance_tests::Run();r23_native_draw_fixture::Run();R22RepeatMeleeUnits();R23RepeatMeleeUnits();R21PairAlignmentUnits();
    R20OffGuardUnits();R17MeleeUnits();R17EnemyPerceptionUnits();R17ContactUnits();R17ContactGeometryUnits();
    R15ScriptContextUnits();
    R16LobbyDifficultyUnits();R16ActiveDifficultyUnits();R16LobbyReportUnits();
    PacketHashAndCostUnits();
    R15AwarenessUnits();R15AudioUnits();
    EnemyRootContinuityUnits();EnemyRetargetUnits();EnemySegmentUnits();RunnerPracticeUnits();RunnerTraceUnits();
    practiceProfile=false;Check(ActiveHandshakeBuild()==HandshakeBuild,"normal handshake version");
    practiceProfile=true;Check(ActiveHandshakeBuild()!=HandshakeBuild,"practice and ordinary clients cannot join each other");practiceProfile=false;
    GuestHitUnits();GuestCaptureUnits();MovementUnits();PartnerEntryWaitUnits();EnemyUnits();EquipmentUnits();PairedMeleeUnits();R17VictimCommandUnits();R23NativePlayerFacePlayback();R17EnemyCommandLoadUnits();
    static_assert(HandshakeBuild==0x3254464e);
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
#include "tests_join_run_board.hpp"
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
#include "tests_r17_peer_commands.hpp"
#include "tests_r20_peer_melee.hpp"
static void Endpoint(bool guest,Hub hub,unsigned port,int savedPreset,std::string_view ordering) {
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
    if(!guest){offer=run.CreateHost();session.OfferRules(ej::RulesId(*offer));}
    shared.ready=true;
    if(guest){
        shared.Apply(shared.flow.EnterAddress(true));
        Check(shared.ConfirmAddress(shared.flow.Attempt(),{0x7f000001,static_cast<std::uint16_t>(port)},L"127.0.0.1",GetTickCount64()),"typed host address");
    } else shared.NewRun();
    Scene scene=guest?Scene::Menu:Scene::Hub;
    std::uint64_t hubAt{},loadingAt{},encounterAt{},leaveAt{};bool sawPeerInFight{},sentStart{},removalSeen{};
    namespace wait=standalone::entry_wait;
    wait::Controller entryBarrier;entry_fixture::GameClock entryGame;
    const bool fastLoader=(hub==Hub::Theater)!=guest;
    std::uint32_t waitEpoch{};
    bool heldDuringLoad{},heldForPlacement{},entryWaitVerified{};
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
        const auto now=GetTickCount64();
        shared.local.scene=scene;shared.local.character=ownCharacter;shared.local.look=ownLook;
        shared.local.hub=scene==Scene::Hub?hub:Hub::Unknown;
        shared.local.place=scene==Scene::Hub?Place{HubNode,wanted,0}:Place{4321,7654,session.CurrentSeq()};
        shared.local.body=Sample(guest?7.0f:13.0f);
        shared.local.bodyReady=scene==Scene::Encounter||(scene==Scene::Hub&&departure.stage==standalone::Departure::Stage::Idle);
        const bool swapItems=scene==Scene::Encounter&&hub==Hub::Aquarium;
        shared.local.held={shared.local.bodyReady,(ellie!=swapItems)?molotov:rifle};
        shared.local.heldAt=now;
        network.Before(now);
        if(guest&&shared.flow.State()==Stage::Selecting){shared.selectPending=false;shared.Apply(shared.flow.CharacterConfirmed(now));}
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
            auto hit=[&](std::span<const std::uint8_t> b,const sockaddr_in& from){return meleeSelector->Receive(b,from,peer,now)||victimCommands.Receive(b,from,peer,now)||enemy.ReceiveHits(b,now)||npcPose.Receive(b,from,peer,now);};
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
        if(guest&&shared.flow.State()==Stage::ConfirmingRun){
            const auto pending=network.PendingBoard();
            const auto joinedTask=HostTask(shared.admittedHostHub,HubNode,ownTask);
            Check(received&&pending&&!run.created&&!run.state.known&&joinedTask==wanted,"guest has signed rules, a transferred host board and the admitted hideout before creation");
            run.StageGuest(shared.hostType,*received,*pending);
            Check(shared.flow.StartRun(),"character confirmed after the authenticated host settings are staged");
            run.CreateGuest(*received,*pending);
            run.memory->Put(0x4162d28,joinedTask);scene=Scene::Hub;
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
        if(scene==Scene::Loading&&now-loadingAt>(fastLoader?150u:1900u))scene=Scene::Encounter;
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
#include "tests_idle_face_stream.hpp"
#include "tests_contextual_dodge_motion.hpp"
#include "tests_ground_motion.hpp"
#include "tests_r98_dodge_targets.hpp"
#include "tests_r108_dodge_targets.hpp"
#include "tests_r109_dodge_merge.hpp"
#include "tests_r118_dodge_world.hpp"
#include "tests_r120_dodge_authority.hpp"
#include "tests_runner_contacts.hpp"
#include "tests_runner_local_hits.hpp"
#include "tests_guest_runner_landing.hpp"
#include "tests_runner_windup_selection.hpp"
#include "tests_stalker_swings.hpp"
#include "tests_stalker_branches.hpp"
#include "tests_infected_hit_sequence.hpp"
#include "tests_infected_flinch_tracks.hpp"
#include "tests_infected_melee_positions.hpp"
#include "tests_finisher_owner_timing.hpp"
#include "tests_finisher_after_death.hpp"
#include "tests_infected_finisher_handoff.hpp"
#include "tests_player_free_swing.hpp"
#include "tests_infected_native_draw.hpp"
#include "tests_physical_infected_melee.hpp"
#include "tests_paired_infected_impact.hpp"
#include "tests_r122_infected_start_frame.hpp"
#include "tests_r125_knife_windups.hpp"
#include "tests_r126_first_knife_impact.hpp"
#include "tests_r131_native_impact_pair.hpp"
#include "tests_r132_contextual_impact.hpp"
#include "tests_r133_contact_frames.hpp"
#include "tests_r142_returned_dodge.hpp"
#include "tests_r142_dodge_inputs.hpp"
#include "tests_r155_dodge_opening.hpp"
#include "tests_r144_runner_opening_frames.hpp"
#include "tests_r157_runner_strike_frames.hpp"
#include "tests_r159_generic_stage_inputs.hpp"
#include "tests_r160_signed_dodge_target.hpp"
#include "tests_r161_signed_finisher.hpp"
#include "tests_r162_runner_contact_readback.hpp"
#include "tests_r163_dodge_counter_inputs.hpp"
#include "tests_r164_dodge_callback_target.hpp"
#include "tests_signed_stage_adapters.hpp"
#include "tests_r165_finisher_occupancy.hpp"
#include "tests_r166_runner_contact.hpp"
#include "tests_r167_finisher_camera.hpp"
#include "tests_r168_signed_knife_chain.hpp"
#include "tests_r169_signed_flinch.hpp"
#include "tests_r170_signed_occupancy.hpp"
#include "tests_r171_owner_contact_evidence.hpp"
#include "tests_r172_partner_grab_prompt.hpp"
#include "tests_r173_stalled_chain.hpp"
#include "tests_r174_windup_retry.hpp"
#include "tests_r175_prior_signed_release.hpp"
#include "tests_r176_killing_move_roles.hpp"
#include "tests_r177_stunned_runner_prompt.hpp"
#include "tests_r183_assault_evidence.hpp"
#include "tests_r184_partner_melee_camera.hpp"
#include "tests_r185_one_start_rule.hpp"
#include "tests_r186_partner_fight.hpp"
#include "tests_r187_bound_confirmation.hpp"
#include "tests_r188_lethal_timing.hpp"
#include "tests_r189_host_wave.hpp"
#include "tests_r190_infected_hold.hpp"
#include "tests_r191_signed_reach.hpp"
#include "tests_r192_combat_journals.hpp"
#include "tests_r193_host_frame_service.hpp"
#include "tests_r194_host_kill_credit.hpp"
#include "tests_r195_signed_predecessor.hpp"
#include "tests_r196_infected_clips.hpp"
#include "tests_r197_paired_body_placement.hpp"
#include "tests_r198_host_hang.hpp"
#include "tests_r199_admitted_placement.hpp"
#include "tests_r200_relocated_infected.hpp"
#include "tests_r201_attribution.hpp"
#include "tests_r202_assault_director.hpp"
#include "tests_r203_assault_members.hpp"
#include "tests_r204_rendered_participants.hpp"
#include "tests_r205_ordinary_animation.hpp"
#include "tests_r206_host_freeze.hpp"
#include "tests_r207_bystander.hpp"
#include "tests_r208_whole_actions.hpp"
#include "tests_r209_pair_reference.hpp"
#include "tests_r210_session_evidence.hpp"
#include "tests_r211_native_reads.hpp"
#include "tests_r212_root_precheck.hpp"
#include "tests_r213_player_reads.hpp"
#include "tests_r214_ordinary_outcome.hpp"
#include "tests_r215_paired_release.hpp"
#include "tests_r182_runner_binding.hpp"
#include "tests_r181_pending_finisher_intro.hpp"
#include "tests_r180_partner_action_wait.hpp"
#include "tests_r179_lethal_owner_roles.hpp"
#include "tests_r178_wave_spawn_ids.hpp"
#include "tests_r145_cover_partner_motion.hpp"
#include "tests_r154_impact_end.hpp"
#include "tests_r146_cover_trace.hpp"
#include "tests_r134_playing_finisher.hpp"
#include "tests_r135_shared_death.hpp"
#include "tests_r127_runner_hit_position.hpp"
#include "tests_r123_guest_runner_position.hpp"
#include "tests_infected_finisher_order.hpp"
#include "tests_r128_knife_finish_health.hpp"
#include "tests_r129_hit_service_clock.hpp"
#include "tests_r130_runner_motion_clock.hpp"
#include "tests_provisional_infected_flinch.hpp"
#include "tests_r120_infected_knife_combo.hpp"
#include "tests_guest_runner_strike.hpp"
#include "tests_physical_finisher_clock.hpp"
#include "tests_infected_position_recovery.hpp"
#include "tests_infected_root_life.hpp"
#include "tests_infected_navigation.hpp"
#include "tests_r147_runner_chase.hpp"
int main(int argc,char** argv){
    try {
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
        if(argc==2&&std::string_view(argv[1])=="runner-host-target"){
            R94RunnerHostTargetTests();
            std::cout<<"PASS r94 runner can prefer a closer visible P1 between moves\n";return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="runner-host-target-replay"){
            unsigned hostMm{},guestMm{};
            int target{},seen{};
            std::uint64_t move{};
            while(std::cin>>target>>seen>>move>>hostMm>>guestMm){
                const auto choice=standalone::r17_perception::RunnerHostApproach(
                    true,false,target,seen>=0&&(seen&1),move,hostMm*.001f,guestMm*.001f);
                std::cout<<(choice==standalone::r17_perception::HostApproach::Prefer?"P1":"stock")<<'\n';
            }
            return std::cin.eof()?0:1;
        }
        if(argc==2&&std::string_view(argv[1])=="runner-contacts"){
            r93_contact_tests::Run();
            runner_local_hits_tests::Run();
            guest_runner_landing_tests::Run();
            runner_windup_selection_tests::Run();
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
            cover_partner_motion_tests::Run();
            impact_release_tests::Run();
            cover_trace_tests::Run();
            playing_finisher_tests::Run();
            shared_death_tests::Units();
            runner_hit_position_tests::Run();
            knife_finish_health_tests::Run();
            hit_service_clock_tests::Run();
            runner_motion_clock_tests::Run();
            std::cout<<"PASS r105 physical runner damage, bounded partner contact and delayed host proposals on both roles\n";
            std::cout<<"PASS r93 signed runner contact and victim reaction on both receiving roles\n";return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="player-dodge-motion"){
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
        signed_knife_chain_tests::Run();
            signed_flinch_tests::Run();
            signed_occupancy_tests::Run();
            owner_contact_evidence_tests::Run();
            partner_grab_prompt_tests::Run();
            stalled_chain_tests::Run();
            windup_retry_tests::Run();
            prior_release_tests::Run();
            killing_move_role_tests::Run();
            stunned_runner_prompt_tests::Run();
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
            r197_tests::Run();
            r198_tests::Run();
            r199_tests::Run();
            r200_tests::Run();
            r201_tests::Run();
            r202_tests::Run();
    r203_tests::Run();
    r204_tests::Run();
    r205_tests::Run();
    r206_tests::Run();
    r207_tests::Run();
    r208_tests::Run();
    r209_tests::Run();
    r210_tests::Run();
    r211_tests::Run();
    r212_tests::Run();
    r213_tests::Run();
    r214_tests::Run();
    r215_tests::Run();
            r182_tests::Run();
            r181_tests::Run();
            r180_tests::Run();
            r179_tests::Run();
            r178_tests::Run();
            runner_contact_readback_tests::Run();
            signed_finisher_tests::Run();
            r109_dodge_merge_tests::Run();
            r118_dodge_world_tests::Run();
            r120_dodge_authority::Run();
            std::cout<<"PASS r92 signed dodge travel on both observers and all three r86 Jackson dodges\n";return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="runner-approach-json"){
            const std::string_view role=argv[2];
            if(role!="host"&&role!="guest")return 2;
            std::cout<<r91_approach_tests::Fixture(role=="host")<<'\n';return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="infected-core-pose"){r80_pose_test::Test();std::cout<<"PASS r80 infected core pose from native command to authenticated fragments and guest joints\n";return 0;}
        if(argc==2&&std::string_view(argv[1])=="player-aim-face"){
            TestPartnerAimFace();
            std::cout<<"PASS player aim face bank selection, clip resolution, mask handling and owner-to-observer replay\n";
            return 0;
        }
        if((argc==3||argc==4)&&std::string_view(argv[1])=="player-idle-face"){
            idle_face_stream_tests::Run(argv[2],argc==4?argv[3]:"both");
            std::cout<<"PASS player idle face archive playback and rig isolation in both network directions\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="guest-throw-reactions"){r77_throw_tests::Run();return 0;}
        if(argc==2&&std::string_view(argv[1])=="infected-clip-banks"){TestInfectedClipBanks();std::cout<<"PASS r79 infected clip banks, source identity, native fallback and exact host phase\n";return 0;}
        if(argc==2&&std::string_view(argv[1])=="clicker-frenzy-controls"){r78_frenzy::MotionAndRecordingControls();r78_frenzy::TimingControls();std::cout<<"PASS r78 clicker timing and ownership controls\n";return 0;}
        if(argc==4&&(std::string_view(argv[1])=="clicker-host"||std::string_view(argv[1])=="clicker-guest")){
            r78_frenzy::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1])=="clicker-host");return 0;
        }
        if(argc==1){Units();std::cout<<"PASS attachment overlap and pose continuity, retail clock and player-damage call contracts, partner entry wait, enemy replication and inherited standalone regressions\n";}
        else if(argc==4&&std::string_view(argv[1])=="tw-root-hardware")tw_root_hardware_tests::ReplayFile(argv[2],argv[3]);
        else if(argc==3&&std::string_view(argv[1])=="tw-duplex-trace")tw_duplex_tests::TracePair(argv[2]);
        else if(argc==3&&std::string_view(argv[1])=="tw-movement-capture")TestTwelveWeeksMovementCapture(argv[2]);
        else if(argc==4&&std::string_view(argv[1]).starts_with("shot20-"))r47_shot_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string(argv[1]+7));
        else if(argc==4&&std::string_view(argv[1])=="hardware-bullets")r45_bullet_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&std::string_view(argv[1]).starts_with("infected-shared-death-"))
            shared_death_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])),std::string_view(argv[1]).substr(std::string_view("infected-shared-death-").size()));
        else if(argc==4&&std::string_view(argv[1])=="peer-deaths")r44_death_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
        else if(argc==4&&std::string_view(argv[1])=="measured-impacts")r43_bullet_tests::Endpoint(std::string_view(argv[2])=="guest",static_cast<unsigned>(std::stoul(argv[3])));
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
