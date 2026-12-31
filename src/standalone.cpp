#include "public_recording.hpp"
#include "standalone_version.hpp"
#include "coop_profile.hpp"
#include "start_report.hpp"
#include <winsock2.h>
#include <windows.h>
#include <psapi.h>
#include "rescue_alignment_file.hpp"
#include "pin_audit.hpp"
#include <iomanip>
#include <bit>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <intrin.h>
#include <mutex>
#include <optional>
#include "lib/run-join/encounter-join/join_net.hpp"
#include "lib/run-join/encounter-join/pins.hpp"
#include "script_clock.hpp"
#include "encounter_scaling_channel.hpp"
#include "limb_status.hpp"
#include "encounter_score_wire.hpp"
#include "encounter_score_trace.hpp"
#include "frame_cost.hpp"
#include "live_status_sample.hpp"
#include "host_hang_watchdog.hpp"
#include "action_group_observer.hpp"
#include "freeze_client.hpp"
#include "crash_menu.hpp"
#include "update_service.hpp"
#include "update_key.hpp"
#include "launch_snapshots.hpp"
#include "exit_watch.hpp"
#include "lib/run-join/run-settings/settings_core.hpp"
#include "lib/run-join/run-settings/pins.hpp"
#include "lib/run-join/world-import/board_import.hpp"
#include "lib/run-join/start-boundary/boundary_core.hpp"
#include "lib/run-join/start-boundary/support.hpp"
#include "lib/join-run/network.hpp"
#include "boss_test.hpp"
#include "lib/join-run/lobby_http.hpp"
#include "actors.hpp"
#include "player_progress.hpp"
#include "partner_post_anim_velocity.hpp"
#include "partner_draw_inputs.hpp"
#include "tw_player_native.hpp"
#include "tw_player_frame.hpp"
#include "player_throw_arrow.hpp"
#include "player_throw_mine.hpp"
#include "player_fire_twelve_weeks.hpp"
#include "player_fire_flame.hpp"
#include "player_shot_surface.hpp"
#include "breakable_glass_native.hpp"
#include "door_sync_native.hpp"
#include "posture_trace_native.hpp"
#include "shared_pause_native.hpp"
#include "chain_release_native.hpp"
#include "level_listener.hpp"
#include "retail_pins.hpp"
#include "enemies.hpp"
#include "combat_options.hpp"
#include "enemy_death_native.hpp"
#include "guest_combat.hpp"
#include "enemy_wound_bindings.hpp"
#include "enemy_wound_native.hpp"
#include "enemy_wound_surface.hpp"
#include "hit_visual_native.hpp"
#include "paired_melee_script.hpp"
#include "melee_script.hpp"
#include "victim_roots_native.hpp"
#include "player_dodge_native.hpp"
#include "human_melee_native.hpp"
#include "shield_observe.hpp"
#include "hostage_native.hpp"
#include "captive_native.hpp"
#include "hostage_release_native.hpp"
#include "shield_file.hpp"
#include "bystander_native.hpp"
#include "paired_kill_native.hpp"
#include "rendered_stage_native.hpp"
#include "player_hit_feedback_native.hpp"
#include "assault_waves.hpp"
#include "capture_events.hpp"
#include "capture_count.hpp"
#include "assault_clock_native.hpp"
#include "assault_director_script.hpp"
#include "encounter_buddy.hpp"
#include "peer_death_native.hpp"
#include "awareness_script.hpp"
#include "knowledge_slot_native.hpp"
#include "enemy_shots_native.hpp"
#include "human_cover.hpp"
#include "enemy_detail.hpp"
#include "run_gear.hpp"
#include "combat_coordinator.hpp"
#include "enemy_candidates.hpp"
#include "enemy_clip_checks.hpp"
#include "enemy_events.hpp"
#include "defender_snapshot.hpp"
#include "partner_probe.hpp"
#include "melee_camera.hpp"
#include "partner_melee_camera.hpp"
#include "prone_query.hpp"
#include "partner_grab_prompt.hpp"
#include "rescue_speech.hpp"
#include "combat_history_writer.hpp"
#include "grapple_rescue_native.hpp"
#include "rescue_dialog_native.inl"
#include "stunned_runner_prompt.hpp"
#include "dodge_challenge_journal.hpp"
#include "enemy_leaves.hpp"
#include "rescue_capture_native.hpp"
#include "contact_script.hpp"
#include "active_difficulty.hpp"
#include "lobby_report.hpp"
#include "enemy_ping_game.hpp"
#include "voice_wheel_native.hpp"
#include "encounter_spawn_native.hpp"
#include "partner_backpack_service.hpp"
#include "extra_bench_native.hpp"
#include "coop_revive_game.hpp"
#include "partner_item_event.hpp"
#include "runner_trace.hpp"
#include "melee_trace_client.hpp"
#include "engaged_native.hpp"
#include "fight_shove_native.hpp"
#include "blocked_notice.hpp"
#include "pair_direction_native.hpp"
#include "paired_down_native.hpp"
#include "grab_replay_native.hpp"
#include "rescue_contact_native.hpp"
#include "victim_camera_native.hpp"
#include "solo_rescue_native.hpp"
#include "camera_history_writer.hpp"
#include "camera_observers.hpp"

extern "C" {
    void NrLandingSelectionEntry();
    void* NrOriginalLandingCheck{};
    void* NrLandingWithoutAnimation{};
    alignas(8) std::uint64_t emptyLandingSelections{};
    void NrNoteEmptyLanding(void*){std::atomic_ref(emptyLandingSelections).fetch_add(1,std::memory_order_relaxed);}
    void NR_SelectPinnedScoreHud(const void* entry);
    void StandalonePromptDispatch();
    void* StandalonePromptResume{};
    void* StandalonePromptSkip{};
    alignas(8) std::uint64_t StandaloneMissingPrompts{};
    void StandaloneCheckActorEntry();
    void* StandaloneActorLookupResume{};
    void* StandaloneActorLookupNext{};
    alignas(8) std::uint64_t StandaloneEmptyActorEntries{};
    void StandaloneCheckLayerPlayback();
    void* StandaloneLayerPlaybackResume{};
    void* StandaloneLayerQueryFalse{};
    alignas(8) std::uint64_t StandaloneEmptyLayerPlaybacks{};
}

namespace standalone {
using namespace encounter_join;
static_assert(r21_combat_coordinator::PeerLostMs==encounter_join::PeerLostMs);
namespace nj=native_join;
#include "encounter_score_capture.inl"
#include "encounter_score_ui.inl"
using nj::native::Read;
using Native=std::uint64_t*(__fastcall*)(std::uint64_t*,std::uint64_t,const std::uint64_t*,void*);
inline std::uintptr_t gameBase{};
inline std::atomic<Role> joinRole{Role::Host};
inline std::atomic<Native> originalSeed{},originalSymbol{},originalBroadcast{};
inline Native originalHudEvent{},originalBannerCipher{},originalOutcomeInt{};
inline bool assaultEventLayout{};
inline constexpr settings_pin::Range PotentialMeleeTarget{0xe70be0,40,0x5ada4e0eb70365e0ULL,"potential melee target"};
inline constexpr settings_pin::Range CurrentMeleeTarget{0xe70b90,40,0xdcda0d9f6002e13fULL,"current melee target"};
inline Native originalPotentialTarget{},originalCurrentTarget{};
inline std::atomic<std::shared_ptr<const HostRules>> activeRules{};
inline HookState hooks;
inline std::atomic<unsigned> boardImport{}, boardReason{};
inline lobby_report::LastComparison lobbyComparison;
inline std::mutex postedMutex;
inline BoardState postedBoard;
#include "run_operations.inl"
#include "run_view.inl"
#include "hub.inl"

inline start_boundary::Setter originalSetter{};
inline void (__fastcall* originalPage)(int){};
inline void (__fastcall* originalStep)(int){};
inline void (__fastcall* originalFrameCall)(void*){};
using NameFn=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uint64_t,std::uintptr_t,std::uint64_t);
inline NameFn originalName{};
inline std::atomic<bool> callbacksReady{};
inline std::filesystem::path statusPath;
inline std::filesystem::path movementPath,speechPath;
inline std::filesystem::path launchStatusPath;
inline std::string snapshotPrefix;
inline std::string StampSnapshot(std::string json){
    json.replace(0,1,snapshotPrefix);
    return json;
}
inline void Save(std::string json){if(!statusPath.empty())status_writer::SaveText(statusPath,StampSnapshot(std::move(json)));}
inline void State(const char* label) {
    Save(std::string("{\"build\":\"" NR_STANDALONE_BUILD "\",\"state\":\"")+label+"\",\"nativeGameplayValidated\":false}");
}
void __fastcall MovementFrame() noexcept {
    if(!callbacksReady)return;
    try{
        const auto now=GetTickCount64();
        partner_backpack::orientation::Pending bags;
        tw_player_native::Frame(now,nj::shared.frames.load(),bags);
        enemies::OrdinaryMovementFrame(now);
        bags.Finish();
    }
    catch(...){++animation::captureRefused;}
}
// The pinned zero-argument quit-to-main-menu wrapper uses only its result pointer.
// It checks the main-menu task before dispatch, even while scripts are quiet.
void ServiceEntryReturn(std::uint64_t now){
    auto& join=nj::shared;
    const auto quit=[&]{
        std::uint64_t ignored{};
        if(failed_board::Hud{nullptr}.Call(failed_board::retail::QuitToMainMenu,{},ignored))++join.entryReturnCalls;
    };
    join.ServiceGuestExit([]{
        if(actors::departing||nj::native::CurrentScene()!=nj::Scene::Encounter)return nj::Place{};
        return actors::CurrentPlace(nj::Scene::Encounter);
    },[](std::uint64_t ticket,nj::Place place){
        return encounter_outcome::journal.UnfinishedGuest(ticket,place.start,place.sub);
    },quit);
    const auto attempt=join.entryReturnAttempt.load();
    if(!attempt)return;
    {
        std::lock_guard lock(join.mutex);
        if(!join.EntryReturnCurrent()){join.entryReturnAttempt=0;return;}
    }
    static entry_wait::MenuReturn recovery;
    const auto confirmed=recovery.Step(attempt,now,[&]{
        if(nj::native::CurrentScene()!=nj::Scene::Menu)return false;
        using Lookup=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uint64_t,std::uint64_t);
        const auto lookup=reinterpret_cast<Lookup>(gameBase+failed_board::retail::MenuTaskLookup);
        const auto task=lookup(gameBase+0x933c850,Sid("main-menu"),Sid("menu"));
        unsigned state{};
        return task&&nj::native::Read(task+0x60,state)&&state==3;
    },quit,join.MayQuit(nj::native::CurrentScene(),now));
    if(confirmed){
        std::lock_guard lock(join.mutex);
        if(join.EntryReturnCurrent()&&join.entryReturnAttempt==attempt){
            join.entryReturnAttempt=0;++join.entryMenuConfirmed;join.failurePending=true;
        }
    }
}
#include "crash_native.inl"
#include "update_native.inl"
inline const char* MenuLabel(std::uint64_t id){const auto* text=reports::Label(id);return text?text:update::Label(id);}
inline bool MenuDispatch(void* page,const void* message){return reports::Dispatch(page,message)||update::Dispatch(page,message);}
void __fastcall GameFrame(void* component) {
    static thread_local bool busy{};
    const bool watching=!busy&&reports::observing.load(std::memory_order_relaxed);
    if(watching)reports::VerifyMenu();
    else if(!busy&&reports::visible!=reports::Panel::None)reports::Withdraw();
    originalFrameCall(component);
    if(watching&&!reports::VerifyMenu())reports::Withdraw();
    if(busy||(!callbacksReady&&!nj::shared.ports.active))return;
    const auto error=GetLastError();busy=true;
    const auto beat=GetTickCount64();freeze::Frame(beat);melee_trace::Frame();
    ++grab_record::frameNumber;
    speech::frame.store(nj::shared.frames.load(std::memory_order_relaxed),std::memory_order_relaxed);
    const auto previousBeat=host_hang::journal.frameBeat.exchange(beat,std::memory_order_relaxed);
    enemy_ping::channel.ObserveFrameGap(previousBeat,beat);
    try {
        if(nj::shared.ports.active){
            nj::ui::PortFailureFrame();busy=false;SetLastError(error);return;
        }
        const auto now=GetTickCount64();
        const bool checkMenu=actors::PublishScene(now);
        bool confirmed{};
        if((nj::setup::enabled||actors::run_end::tracked.load())&&checkMenu&&
           failed_board::returnSupported&&nj::native::CurrentScene()==nj::Scene::Menu&&
           (failed_board::return_ui::MenuTaskState()==3||failed_board::Hud::AtRunMenu())){
            std::lock_guard lock(nj::shared.mutex);
            if(actors::run_end::tracked.load()){
                actors::run_end::Refuse(actors::run_end::tracked.load(),"confirmed menu");
                actors::run_end::End("confirmed menu");
            }
            if(nj::setup::enabled)confirmed=nj::shared.FinishAtMenu(true);
        }
        failed_board::return_ui::Frame(now,confirmed);
        scoreboard::PanelFrame(now);
        ServiceEntryReturn(now);
        world_resources::native::Frame(now);
        nj::ui::Frame(+[]{return !failed_board::returnSupported||failed_board::return_ui::MenuTaskState()==3;});
        if(watching)reports::NativeFrame();
        update::NativeFrame();
    }
    catch(...) {reports::StopMenu();std::lock_guard lock(nj::shared.mutex);nj::shared.Fail(nj::Failure::NativeRefused);}
    busy=false;SetLastError(error);
}
std::uintptr_t __fastcall PlayerName(std::uintptr_t actor,std::uint64_t id,std::uintptr_t flags,std::uint64_t name) {
    constexpr auto first=Sid("player"),partner=Sid("player-2");
    std::uintptr_t expected{};
    if(actors::spawningPartner && actor && actor!=nj::native::Player(0) && id==first && name==first &&
       actors::registeringActor.compare_exchange_strong(expected,actor)) {
        navigation::BeginConstruction(actor);
        actors::cameraPartner=actor;
        return originalName(actor,partner,flags,partner);
    }
    return originalName(actor,id,flags,name);
}
using AssistFn=void(__fastcall*)(void*,std::uintptr_t,int,const void*,void*,const void*,float*);
using PickFn=std::uint64_t*(__fastcall*)(std::uintptr_t,std::uint64_t*);
using LinkFn=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uintptr_t);
inline AssistFn originalAssist{};
inline PickFn originalPick{};
inline LinkFn originalAdd{},originalRemove{};
inline std::mutex listenerMutex;
inline LevelListener listener;
// The engine can move the partner after we spawn it. Its handle still identifies it.
inline bool IsCameraPartner(std::uintptr_t player) {
    const auto partner=actors::cameraPartner.load();
    return player&&partner&&(player==partner||navigation::IsPartner(player));
}
void __fastcall Assist(void* camera,std::uintptr_t player,int pad,const void* instance,void* joy,const void* settings,float* scale) {
    if(IsCameraPartner(player)){
        camera_history::Assist(player,unsigned(pad),camera,joy,true);return;
    }
    impact::Input(player,unsigned(pad),reinterpret_cast<std::uintptr_t>(joy));
    originalAssist(camera,player,pad,instance,joy,settings,scale);
    camera_history::Assist(player,unsigned(pad),camera,joy,false);
}
std::uint64_t* __fastcall Pick(std::uintptr_t state,std::uint64_t* out) {
    std::uintptr_t player{},controller{};
    if(actors::cameraPartner && out && Read(state+8,player) && IsCameraPartner(player) &&
       Read(state+0xe0,controller)&&!controller){*out=0;return out;}
    return originalPick(state,out);
}
std::uintptr_t __fastcall LinkListener(std::uintptr_t manager,std::uintptr_t node) {
    std::lock_guard lock(listenerMutex);
    nj::native::Handle recipient{};std::uintptr_t next{},prev{},back{},front{};
    if(node==gameBase+retail::listenerNode && Read(node+24,recipient) && Read(node+8,next) && Read(node+16,prev)) {
        recipient.reserved=0;
        const bool linked=next&&prev&&Read(next+16,back)&&Read(prev+8,front)&&back==node&&front==node;
        if(!listener.Add(recipient,linked)) {
            if(listener.recipient.slot)nj::native::Write(node+24,listener.recipient);
            return manager+0x481568;
        }
    }
    return originalAdd(manager,node);
}
std::uintptr_t __fastcall UnlinkListener(std::uintptr_t manager,std::uintptr_t node) {
    if(node==gameBase+retail::listenerNode) {
        std::lock_guard lock(listenerMutex);
        if(!listener.Remove(nj::native::Resolve(listener.recipient)!=0)) {
            nj::native::Write(node+24,listener.recipient);
            return 0;
        }
        std::uintptr_t next{},prev{};
        if(Read(node+8,next)&&Read(node+16,prev)&&(!next||!prev))return 0;
        return originalRemove(manager,node);
    }
    return originalRemove(manager,node);
}
struct ActorUpdateLock {~ActorUpdateLock(){actors::updating.clear();}};
inline Departure departure; // Accessed only while holding actors::updating.
inline std::atomic<unsigned> startWaits{},startReady{},startIssued{},startTimeouts{},startRevision{},travelRemovalWaits{};
inline std::atomic<std::uint32_t> readySequence{},peerReadySequence{};
std::uintptr_t __fastcall PlayerInitName(std::uintptr_t actor,std::uint64_t id,std::uintptr_t flags,std::uint64_t name) {
    // Retail initializes its two-entry name table to [player, 0].
    // Select only the partner whose constructor ran for our spawn.
    std::uint32_t seat{};
    auto expected=actor;
    if(actor&&id==0&&name==0&&actors::registeringActor.load()==actor&&
       nj::native::Read(actor+0x5528,seat)&&seat==1&&actors::registeringActor.compare_exchange_strong(expected,0)) {
        navigation::ConfirmName(actor);
        constexpr auto partner=Sid("player-2");
        return originalName(actor,partner,flags,partner);
    }
    return originalName(actor,id,flags,name);
}
void __fastcall Page(int page) {
    if(page==1) {
        encounter_buddy::card.Start(false);
        nj::ui::RestoreDifficulty();
        std::lock_guard lock(nj::shared.mutex);
        if(nj::shared.flow.State()!=nj::Stage::HostSetup)nj::shared.NewRun();
        joinRole=Role::Host;activeRules.store({});hooks.latch.Cancel();
    }
    if(page==5&&nj::ui::LobbySkipsSelector())return;
    nj::ui::TrackSetupPage();
    originalPage(page);
}
void __fastcall Step(int step) {
    if(step==9) {
        std::lock_guard lock(nj::shared.mutex);
        if(nj::setup::enabled&&nj::shared.unwindSetup)return;
        if(nj::shared.flow.State()==nj::Stage::HostSetup){
            auto& s=nj::shared.preRun;
            std::uint32_t mode{};
            if(s.link.started)return;
            if(!nj::native::Read(gameBase+0x4144614,mode)||mode>1){
                if(nj::ui::LobbyBack(nj::FailureText(nj::Failure::UnsupportedRun)))return;
                nj::shared.Fail(nj::Failure::UnsupportedRun);return;
            }
            const bool partner=nj::setup::lobby?s.link.theirs.ready:s.link.other.kind==nj::setup::Kind::Ready;
            if(!s.link.ready||!partner){
                if(nj::ui::LobbyBack("Your partner is no longer ready."))return;
                nj::shared.Fail(nj::Failure::MenuTransition);return;
            }
            s.link.started=true;s.loadBy=GetTickCount64()+nj::Flow::LoadMs;
            if(nj::setup::lobby)s.link.next=0; // The guest commits its choice on this.
        }
        if(nj::shared.flow.Client()) {
            const auto mode=nj::shared.hostType;
            if(mode<0||mode>1||!nj::shared.flow.Confirming()||(!nj::shared.flow.Early()&&!activeRules.load()))return;
            if(!nj::native::Write(gameBase+0x4144614,static_cast<std::uint32_t>(mode))||!nj::shared.flow.StartRun()) {
                nj::shared.Fail(nj::Failure::NativeRefused);return;
            }
        }
    }
    originalStep(step);
    if(step==9&&nj::setup::enabled){
        // Stock has chosen the hideout and begun loading. The guest can go too.
        std::lock_guard lock(nj::shared.mutex);
        auto& s=nj::shared.preRun;
        nj::setup::Departure go;go.hub=s.firstHub;
        if(nj::shared.flow.State()==nj::Stage::HostSetup&&!s.guest&&s.link.started&&
           !s.link.settings.rules&&nj::ui::ReadDeparture(go)){s.link.departure=go;s.link.next=0;}
    }
}
void __fastcall RunInfo(void* manager,std::uint64_t runTemplate,std::uint64_t structure) {
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress())-gameBase;
    const auto rules=activeRules.load();
    const auto target=nj::network.PendingBoard();
    const int test=joinRole==Role::Host&&!practice::room.enabled?boss_test::requested:0;
    if((joinRole==Role::Join&&rules&&target)||practice::room.enabled||test) {
        const auto before=NowContext();world_import::Settings live{};
        if(world_runtime::Eligibility(before,reinterpret_cast<std::uintptr_t>(manager),gameBase+start_boundary::ManagerRva,caller,runTemplate,live)==world_runtime::Gate::Eligible) {
            static world_import::BoardWork work;
            static std::atomic_flag busy;
            if(!busy.test_and_set()) {
                struct Release {std::atomic_flag& flag;~Release(){flag.clear();}} release{busy};
                auto read=BytesRead;auto set=SetField;auto create=NewModifiers;
                std::uint8_t resumed=1;
                const bool practiceFresh=practice::room.enabled&&Read(gameBase+run_settings::ResumedRva,resumed)&&!resumed;
                if(joinRole==Role::Host&&practice::room.enabled)practice::room.Bind(0);
                const auto status=[](const world_import::BoardOutcome& outcome){
                    boardImport=static_cast<unsigned>(outcome.state);boardReason=static_cast<unsigned>(outcome.reason);
                    return outcome.state==world_import::BoardResult::Applied||outcome.state==world_import::BoardResult::AlreadyMatched;
                };
                static boundary_graph::Graph graph;static world_import::Target candidate;
                if(joinRole==Role::Join&&rules&&target){
                    const auto id=RulesId(*rules);
                    // Flow cancellation changes its ticket before the network thread clears its retained board.
                    const auto ownsLocked=[&](std::uint64_t ticket){
                        return nj::shared.flow.LoadingGuest(ticket)&&joinRole==Role::Join&&activeRules.load()==rules
                            &&nj::network.PendingBoard()==target&&nj::shared.rulesMatch&&nj::shared.other.rules==id;
                    };
                    std::uint64_t ticket{};
                    {std::lock_guard lock(nj::shared.mutex);
                        // The run made before the host's arrived is about to be replaced.
                        const auto active=nj::shared.flow.Attempt();
                        if(ownsLocked(active)&&!nj::shared.OwnRunFirst())ticket=active;}
                    if(ticket){
                        auto current=[&]{
                            {std::lock_guard lock(nj::shared.mutex);if(!ownsLocked(ticket))return false;}
                            return NowContext()==before;
                        };
                        if(practice::room.enabled)practice::room.Bind(0);
                        const auto outcome=world_import::ImportBoard(read,set,create,current,gameBase,structure,live,*target,work);
                        std::lock_guard lock(nj::shared.mutex);
                        if(ownsLocked(ticket)){
                            lobbyComparison.Note(ticket,live,target->settings,outcome);
                            if(!status(outcome))nj::shared.Fail(nj::Failure::Incompatible);
                            else if(practiceFresh&&practice::Gas(target->encounters[0]))practice::room.Bind(structure);
                        }
                    }
                }else if(joinRole==Role::Host&&practiceFresh){
                    auto current=[&]{return joinRole==Role::Host&&NowContext()==before;};
                    run_settings::Board board;
                    run_settings::Inspect(read,gameBase,structure,live,graph,candidate,board);
                    if(board.portable&&practice::GasBoard(candidate)&&
                        status(world_import::ImportBoard(read,set,create,current,gameBase,structure,live,candidate,work)))practice::room.Bind(structure);
                }else if(test){
                    const auto owner=[]{
                        std::lock_guard lock(nj::shared.mutex);
                        return boss_test::Owner(nj::shared,nj::direct::service,nj::setup::enabled,
                                                joinRole==Role::Host,practice::room.enabled,GetTickCount64());
                    };
                    const auto ticket=owner();
                    if(boss_test::journal.Begin(ticket,test)){
                        auto current=[&]{
                            return owner()==ticket&&Read(gameBase+run_settings::ResumedRva,resumed)&&!resumed&&NowContext()==before;
                        };
                        boss_test::journal.Finish(boss_test::Apply(test,read,set,current,gameBase,structure,live,
                                                                  graph,candidate,work),structure);
                    }
                }
            }else if(test)boss_test::journal.Finish({test,"writer busy"},structure);
        }else if(test)boss_test::journal.Finish({test,"ineligible run"},structure);
    }
    originalSetter(manager,runTemplate,structure);
}
struct GameNatives {
    void* context;
    bool ReadClock(float& seconds) {
        return script_clock::native.Read(context,seconds);
    }
    bool SetClock(float rate) {
        return script_clock::native.Set(context,rate);
    }
    Run Capture() {auto read=[](std::uint64_t at,auto& v){return Read(at,v);};return encounter_start::CaptureRun(read,gameBase);}
    bool Ask(std::uintptr_t rva) {
        std::uint64_t out[2]{};
        reinterpret_cast<Native>(gameBase+rva)(out,0,nullptr,context);return out[0]!=0;
    }
    bool Paused(){return Ask(encounter_start_pin::Paused.rva);}
    bool InHub(){return Ask(encounter_start_pin::InHub.rva);}
    void Send(const std::array<std::uint64_t,3>& args){
        encounter_buddy::card.Start(true);
        std::uint64_t out[2]{};originalBroadcast.load()(out,args.size(),args.data(),context);
    }
    std::uint64_t Tick(){return GetTickCount64();}
    unsigned Thread(){return GetCurrentThreadId();}
};
#include "practice_room.inl"
void ServiceDeparture(void* context,std::uint64_t caller,std::uint64_t symbol,std::uint64_t now,std::uint64_t serial) {
    std::uint64_t ticket{};nj::Scene scene{};bool authorized{},fresh{};
    std::uint32_t advertised{},remote{};
    {
        std::lock_guard lock(nj::shared.mutex);
        ticket=nj::shared.flow.Attempt();scene=nj::shared.local.scene;
        authorized=nj::shared.actorAllowed&&nj::shared.flow.Paired();
        fresh=nj::shared.sessionPresent&&nj::shared.peerFresh&&nj::shared.otherAt&&
            now>=nj::shared.otherAt&&now-nj::shared.otherAt<=1000;
        advertised=nj::shared.local.readyStart;remote=nj::shared.other.readyStart;
    }
    if(!authorized||(departure.stage!=Departure::Stage::Idle&&departure.ticket!=ticket)){
        departure={};actors::departing=false;readySequence=peerReadySequence=0;return;
    }
    if(departure.stage==Departure::Stage::Issued&&scene==nj::Scene::Encounter){
        departure={};actors::departing=false;return;
    }
    const auto seq=actors::encounterStart.load();
    const bool guest=joinRole==Role::Join;
    if(guest&&departure.stage==Departure::Stage::Idle&&scene==nj::Scene::Hub&&seq&&seq!=advertised&&
       hooks.latch.Now()==Phase::Armed){
        departure.Begin(ticket,advertised,seq,now,hooks.latch.Index(),hooks.latch.Reroute(),3);
        actors::departing=true;assault_director::director.EndCount();animation::Bind({});++startWaits;++startRevision;
    }
    if(departure.stage!=Departure::Stage::Draining)return;
    // The SDK tick and script callback share the actor update lock. Unbinding also
    // waits for any in-flight render write before the first quiet frame is counted.
    // Frame() releases our partner while departing. The quiet-frame count restarts until the
    // engine has freed it, so neither PC lets the level loader inherit a partner.
    const bool partnerOwned=actors::owned.slot!=0;
    if(partnerOwned)++travelRemovalWaits;
    const auto ready=departure.Observe(seq,now,serial,ReadyToTravel(animation::Suspended(),partnerOwned));
    {
        std::lock_guard lock(nj::shared.mutex);
        if(!nj::shared.actorAllowed||ticket!=nj::shared.flow.Attempt())return;
        if(nj::shared.local.readyStart!=ready){nj::shared.local.readyStart=ready;if(ready)++startReady;++startRevision;}
        readySequence=ready;peerReadySequence=remote;
        if(departure.stage==Departure::Stage::TimedOut){
            ++startTimeouts;++startRevision;nj::shared.Fail(nj::Failure::TimedOut);return;
        }
    }
    if(!fresh||!departure.MayIssue(ready,remote))return;
    GameNatives natives{context};
    if(guest) {
        if(hooks.latch.Now()!=Phase::Armed||!Attempt(hooks,natives,caller,symbol))return;
    }else{
        if(RunGate(caller,natives.Capture())!=Gate::Eligible||!natives.InHub())return;
        EventArgs event(departure.index);event.reroute.payload=departure.reroute?1:0;
        encounter_buddy::card.Start(true);
        std::uint64_t out[2]{};originalBroadcast.load()(out,departure.argc,event.argv.data(),context);
    }
    departure.stage=Departure::Stage::Issued;++startIssued;++startRevision;
    std::lock_guard lock(nj::shared.mutex);
    nj::shared.travelAt=now;
}
bool WorldHeld(std::uint64_t now){return entry_wait::WorldHeld(now);}
void PublishEntryReplica(std::uint64_t now) {
    if(!nj::shared.actorAllowed||!entry_wait::encounterScene)return;
    const auto seq=actors::encounterStart.load();
    const auto place=actors::ownedPlace;
    const auto ticket=actors::ownedTicket;
    std::uint64_t confirmedAt{};
    const bool verified=seq&&place.start==seq&&!actors::retiring&&!actors::departing&&
        animation::VerifiedPartner(actors::ownerLife,actors::owned,place,ticket,now,&confirmedAt);
    std::lock_guard guard(nj::shared.mutex);
    auto& here=nj::shared.local;
    if(verified&&nj::shared.flow.Paired()&&nj::shared.flow.Attempt()==ticket&&here.spawned&&
       here.scene==nj::Scene::Encounter&&here.place==place&&here.bodyReady){
        here.replicaReadyStart=seq;here.replicaReadyAt=confirmedAt;
    }else{
        here.replicaReadyStart=here.partnerSeenStart=0;here.replicaReadyAt=0;
    }
}
void ServiceEntryClock(void* context,std::uint64_t symbol,std::uint64_t serial) {
    if(!symbol||!nj::shared.actorAllowed||!entry_wait::encounterScene||!entry_wait::clock.Requested())return;
    static std::atomic<std::uint64_t> serviced{~0ULL};
    static std::atomic_flag active=ATOMIC_FLAG_INIT;
    if(serviced.load()==serial||active.test_and_set())return;
    struct Release{std::atomic_flag& flag;~Release(){flag.clear();}} release{active};
    if(serviced.exchange(serial)==serial)return;
    if(nj::native::Paused())return;
    GameNatives natives{context};
    entry_wait::clock.Script(natives,GetTickCount64(),actors::encounterStart.load());
}
void ServiceEnemies(void* context,std::uint64_t caller,std::uint64_t symbol,std::uint64_t serial) {
    if(!symbol||caller!=VmCallSite)return;
    static std::atomic_flag processing=ATOMIC_FLAG_INIT;
    static std::atomic<std::uint64_t> serviced{~0ULL};
    if(serviced.load(std::memory_order_relaxed)==serial)return;
    if(processing.test_and_set(std::memory_order_acquire))return;
    struct Release {std::atomic_flag& flag;~Release(){flag.clear(std::memory_order_release);}} release{processing};
    if(serial!=nj::shared.frames.load(std::memory_order_relaxed)||serviced.exchange(serial,std::memory_order_relaxed)==serial)return;
    host_hang::Step service(host_hang::Scope::EnemyService);
    const auto now=GetTickCount64();
    const auto frameScope=joinRole==Role::Host&&nj::shared.actorAllowed&&enemies::worldActive?
        enemies::scopeVersion.load():0;
    host_frame::Frame frame(serial,frameScope,now);
    guest_combat::captive::Tick(context,now);
    const bool held=WorldHeld(now);
    if(context&&r15_context::OwnsIdleFrame()&&!held)carry::native::Tick(context,now);
    if(clicker_strike_search::enabled&&((nj::shared.actorAllowed&&enemies::worldActive)||grab_choice::Solo())&&!nj::practiceProfile)
        grab_choice::journal.Poll(context,now);
    if(shield_trace::enabled.load()){
        const auto version=shield_trace::published.load();
        bool busy=false;
        const auto room=enemies::channel.TryContext(now,&busy);
        if(busy||version!=enemies::scopeVersion.load()){++shield_trace::gaps;shield_trace::scope=0;}
        else if(nj::shared.actorAllowed&&enemies::worldActive)shield_trace::Tick(room,version,serial,now);
        else shield_trace::scope=0;
    }
    if(host_frame::current)player_dodge::SampleQueueDepth(frameScope,now);
    using host_frame::Part;
    if(!held)pair_direction::Tick(context,now);
    if(practice::room.token)PracticeFrame(context,symbol,held,now);
    host_frame::Measure(Part::Queue,[&]{
        host_hang::Step watching(host_hang::Scope::SignedStages);
        freeze::Span invocation(freeze::Op::Collect);
        player_dodge::Collect(context,now,held);
    });
    hit_visuals::owner.Seal(now);
    enemy_wounds::WoundFrame woundFrame;
    hit_visuals::SampleFrame(serial,[](std::uint64_t slot,unsigned generation,std::uint64_t group){
        return enemy_wound_surface::LiveParticle({slot,generation},group);
    });
    // Both seats submit stock outputs already received for this frame before either
    // the roster or the guest hit service can drive the target to zero HP.
    if(context&&!held&&nj::shared.actorAllowed&&enemies::worldActive.load(std::memory_order_relaxed)){
        host_frame::Timer woundCost(Part::Effects);
        hit_visuals::native::Present(context,now);
        enemy_wounds::Present(context,now,woundFrame,[now](std::uintptr_t victim,const enemy_wounds::Outcome& outcome){
            return std::visit([victim,now](const auto& fields){
                using Fields=std::decay_t<decltype(fields)>;
                if constexpr(std::is_same_v<Fields,enemy_wound_native::Fields>)
                    return enemy_wound_native::Present(victim,fields,now);
                else
                    return enemy_wound_surface::Present(victim,fields);
            },outcome);
        });
    }
    const bool serviceShield=context&&!held&&r15_context::OwnsIdleFrame();
    hostage_release::Begin(serviceShield);
    host_frame::Measure(Part::Enemies,[&]{
        host_hang::Step watching(host_hang::Scope::EnemyScript);
        enemies::Script(context,caller,symbol,held,[](wave_spawns::Scope scope){
            const auto place=actors::CurrentPlace(nj::Scene::Encounter);
            return place.start==scope.run&&assault_waves::journal.MayBackfill(place.node,{scope,place.sub,false});
        },boss_infected::current.load());
    });
    bystander::native::Script(context,GetTickCount64(),held,now);
    fight_shove::Service(context,GetTickCount64(),held);
    host_frame::Measure(Part::VictimRoots,[&]{victim_roots::Script(context,now,held);});
    host_frame::Measure(Part::Melee,[&]{r97_melee::Script(context,now,held);});
    if(context&&r15_context::OwnsIdleFrame())solo_rescue::Frame(GetTickCount64());
    grapple_rescue::ScriptTick(context,GetTickCount64(),held);
    grapple_rescue::VoiceFrame(context,GetTickCount64(),held);
    host_frame::Measure(Part::Queue,[&]{
        host_hang::Step watching(host_hang::Scope::SignedStages);
        freeze::Span invocation(freeze::Op::Service);
        player_dodge::Script(context,GetTickCount64(),held);
        bystander::native::AfterSignedStart(context,GetTickCount64(),held);
        bystander::native::UpdateFinisherVisual(context,GetTickCount64(),held);
        bystander::native::UpdateHeldVictim(context,GetTickCount64(),held);
    });
    paired_kill::native::Poll(context,held);
    host_frame::Measure(Part::Hits,[&]{guest_combat::Script(context,now,held);});
    if(serviceShield&&r15_context::OwnsIdleFrame())hostage_release::Finish(context);
    woundFrame.Finish([](const enemy_wounds::WoundFrame::Applied& a){
        return a.epoch==enemies::scopeVersion.load()&&nj::shared.actorAllowed&&enemies::worldActive?
            enemy_wounds::PresentationLife(a.body):-1;
    },[now](const enemy_wounds::WoundFrame::Applied& a){
        enemy_wounds::channel.AfterFrameDeath(a.h,a.epoch,now,a.body.generation);
    });
    host_frame::Measure(Part::Paired,[&]{paired_melee::ObserveScript(context,now,held);});
    host_frame::Measure(Part::Contact,[&]{r17_contact::Script(context,now,held);});
    host_frame::Measure(Part::Awareness,[&]{r15_awareness::Script(context,now,held);});
    host_frame::Timer effects(host_frame::Part::Effects);
    if(paired_down::enabled)paired_down::native::Tick(context,GetTickCount64(),held);
    coop_revive_game::Script(context,now,held);
    if(context&&!held&&r15_context::OwnsIdleFrame()){victim_camera::Frame(GetTickCount64());player_feedback::personal::Frame();}
    enemy_ping_game::Script(context,now,held);
    voice_wheel::native::Tick(context,now,held);
    shared_pause::native::Frame(context); // After the revive, whose list of allowed commands it replaces.
    player_throw_mine::Frame mineFrame(context);
    player_fire_flame::Pump(now,context,!held&&nj::shared.actorAllowed,serial);
    if(context&&!held){
        if(nj::shared.actorAllowed && enemies::worldActive.load(std::memory_order_relaxed)){
            if(gunshot_trace::journal.Pending()&&r15_context::OwnsIdleFrame()){
                const bystander::clips::Script game{nj::native::game,context};
                gunshot_trace::journal.Poll(guest_combat::Scope(enemies::CurrentLink()),GetTickCount64(),ordinary_transition::Frame(),
                    [&](const gunshot_trace::Row& row,bool& ended)->std::optional<float>{
                        const auto bound=[&]{
                            std::uintptr_t actor{},descriptor{};
                            const auto victim=r15_audio::identity::Resolve(row.contact.victim);
                            return victim&&melee_trace::Argument(row.controller+8,actor)&&actor==victim&&
                                melee_trace::Argument(row.controller+0x758,descriptor)&&descriptor==row.descriptor;
                        };
                        if(!bound()){ended=true;return {};}
                        const auto phase=game.CurrentPhase(row.contact.victim.id,row.clip);
                        ended=!bound();return phase;
                    });
            }
        }
        if(nj::shared.actorAllowed && doors::enabled)doors::native::Script(context,now);
        if(nj::shared.actorAllowed && doors::enabled && chains::enabled)chains::native::Script(context,now);
        enemy_shots::Pump(now);
        player_throw_impact::Pump(now);
    }
    if(context&&!held&&nj::shared.actorAllowed&&player_shots::channel.Enabled()){
        player_throw_native::Pump(now,serial);
        r15_audio::PumpPlayerShotSources(now);
        const auto verifiedEmitter=[&](const player_shots::Context& ctx,const player_shots::BodyPair& b)->std::uintptr_t{
            const auto lease=animation::publishedBinding.load();
            const auto partner=r15_audio::identity::Resolve(b.remote);
            if(!lease||!partner||!ctx.Fresh(now)||lease->place!=ctx.place||lease->look!=ctx.remoteLook||
               r15_audio::identity::Resolve(b.local)!=nj::native::Player(0)||partner!=nj::native::Player(1)||
               !animation::VerifiedPartner(lease->local,lease->partner,lease->place,lease->ticket,now))return 0;
            return partner;
        };
        if(r15_audio::HideoutPending()){
            const auto hub=player_shots::channel.HideoutGround(now);
            if(hub.Ready(now)&&verifiedEmitter(hub.context,hub.bodies))r15_audio::PresentHideout(context,now,hub);
        }
        player_shots::channel.Present(now,[&](const player_shots::Event& e,player_shots::BodyPair b,player_shots::SoundAttempt& pending){
            using Result=player_shots::Presentation;
            const auto partner=verifiedEmitter(player_shots::channel.Current(now),b);
            if(!partner){
                if(e.kind==player_shots::Kind::Flame)continuous_fire::effects.Add(now,"unverified partner","stream serial generation",
                    e.objectId,pending.serial,b.remote.generation);
                return Result::Pending;
            }
            if(e.kind==player_shots::Kind::Sound)return r15_audio::PresentPlayerShot(e,partner,pending);
            if(e.kind==player_shots::Kind::Throw)return player_throw_native::Present(e,b,pending,now);
            if(e.kind==player_shots::Kind::ThrowEnd)return player_throw_impact::Present(e,b,now);
            if(e.kind==player_shots::Kind::ThrowTrack)return player_throw_native::PresentTrack(e,b,pending,now);
            if(e.kind==player_shots::Kind::ArrowBurst)return player_throw_arrow::Present(e,b,context,now);
            if(e.kind==player_shots::Kind::Fire)return player_fire_twelve_weeks::Present(e,b,pending,now);
            if(e.kind==player_shots::Kind::Flame)return player_fire_flame::Present(e,b,pending,context,now);
            if(e.kind==player_shots::Kind::Surface)return player_shot_surface::Present(e,b,now);
            if(player_shots::IsMine(e.kind))return player_throw_mine::Present(e,b,pending,now);
            return r15_audio::PresentPlayerVisual(e,partner);
        });
    }
    if(!held&&nj::shared.actorAllowed&&enemies::worldActive.load()&&enemies::CurrentLink().Fresh(now)){
        r15_audio::Present(context,now,[](void* vm,std::uint64_t spawner,std::uint16_t ordinal)->std::uintptr_t{
            const auto row=enemies::book.TrialView(spawner,ordinal);
            if(!r97_melee::Bound(row))return 0;
            return enemies::AudioBody(row,enemies::Resolve(vm,row.key));
        });
    }
    if(runner_trace::Enabled()){
        const auto session=enemies::CurrentLink();
        runner_trace::State(practice::ActiveRoom(),practice::RunnerId(),session.host,
                            session.hostBoot,session.joinBoot,session.run,session.encounter);
    }
    if(context&&!held&&enemies::worldActive)rescue_damage::Sample(enemies::scopeVersion.load(),GetTickCount64());
}
std::uint64_t* __fastcall Symbol(std::uint64_t* out,std::uint64_t count,const std::uint64_t* argv,void* context) {
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress())-gameBase;
    auto* result=originalSymbol.load()(out,count,argv,context);
    const auto error=GetLastError();
    static std::atomic<std::uint64_t> servicedFrame{~0ULL},servicedSymbol{~0ULL};
    if(result&&callbacksReady&&context&&caller==VmCallSite){
        const auto serial=nj::shared.frames.load();
        if(servicedFrame.load(std::memory_order_relaxed)==serial&&
           (!*result||servicedSymbol.load(std::memory_order_relaxed)==serial)){SetLastError(error);return result;}
        // r97 serialized injected VM work. The retail argument stack is owned
        // by the current fiber, and a stock native may synchronously run a script.
        history_log::Batch publication(false);
        grapple_rescue::contact::Frame rescueSample;
        limb_record::ServiceBatch evidence; // drains after the VM scope and all frame guards
        r15_context::Scope nativeWork;
        if(!nativeWork){
            if(failed_board::lifetime.Active())++failed_board::unavailableVmCallbacks;
            SetLastError(error);return result;
        }
        evidence.Begin();
        publication.Begin();
        freeze::Span callback(freeze::Op::Callback,{},serial,*result);
        host_hang::Callback watching(serial);
        if(nj::shared.actorAllowed)tw_player_inputs::Script(context,nj::native::Player(0),serial);
        try{ServiceEnemies(context,caller,*result,serial);}
        catch(...){std::lock_guard lock(nj::shared.mutex);nj::shared.Fail(nj::Failure::NativeRefused);}
        // A presentation hold can unbind the signed bodies in actors::Frame.
        // Consume that proof after playback, before reconciliation can drop it.
        const auto signedPair=coop_death::channel.Active()!=coop_death::Mode::Idle?
            animation::retained.load():animation::OwnershipPtr{};
        if(signedPair)actors::RefreshPair(context);
        try{ServiceEntryClock(context,*result,serial);}
        catch(...){std::lock_guard lock(nj::shared.mutex);nj::shared.Fail(nj::Failure::EncounterClock);}
        if(*result)servicedSymbol.store(serial,std::memory_order_relaxed);
        if(servicedFrame.load()!=serial&&!actors::updating.test_and_set()){
            ActorUpdateLock release;
            if(servicedFrame.exchange(serial)!=serial){
                try{
                    const auto now=GetTickCount64();ServiceDeparture(context,caller,*result,now,serial);
                    actors::Frame(now,context);PublishEntryReplica(now);
                }
                catch(...){std::lock_guard lock(nj::shared.mutex);nj::shared.Fail(nj::Failure::NativeRefused);}
            }
        }
        // Service ordinary frames and any pair newly published this pass.
        if(!signedPair||animation::retained.load()!=signedPair)actors::RefreshPair(context);
        if(nj::shared.actorAllowed&&enemies::worldActive)rescueSample.Snapshot(serial);
    }
    SetLastError(error);return result;
}
thread_local bool readingMeleeTarget{};
template<bool activeSwing>
std::uint64_t* __fastcall MeleeTarget(std::uint64_t* out,std::uint64_t count,const std::uint64_t* args,void* vm){
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress())-gameBase;
    const auto original=activeSwing?originalCurrentTarget:originalPotentialTarget;
    if(readingMeleeTarget)return original(out,count,args,vm);
    readingMeleeTarget=true;
    auto* result=original(out,count,args,vm);
    const auto error=GetLastError();
    const bool query=result&&!count&&vm&&caller==VmCallSite&&callbacksReady&&nj::shared.actorAllowed;
    const bool finished=query&&*result&&guest_combat::FinishedTarget(*result);
    if(query&&(finished||(*result?guest_combat::captive::BlockId(*result):joinRole==Role::Join))){
        const auto seat=nj::native::Seat(0);const auto local=nj::native::Resolve(seat);
        std::uintptr_t contextPlayer{};
        if(local&&equipment::Context{}.Read(contextPlayer)&&contextPlayer==local){
            // Only the guest has a range, facing and sight checked alternative. Never query the VM recursively.
            const bool replaced=*result!=0;
            *result=0;
            if(!finished&&joinRole==Role::Join){
                const auto candidate=r17_contact::OpeningCandidate(activeSwing,GetTickCount64());
                if(candidate&&nj::native::Seat(0)==seat&&nj::native::Resolve(seat)==local&&
                   !guest_combat::captive::BlockId(candidate)&&!guest_combat::FinishedTarget(candidate))*result=candidate;
                if(replaced&&!*result)r17_contact::searchRequested=true;
            }
        }
    }
    readingMeleeTarget=false;SetLastError(error);return result;
}
// The local assault manager submits the wave boundary before entering the next state.
// Capture its arguments before the stock callback can synchronously dispatch another event.
std::uintptr_t AssaultEventFiber(){
    if(!r15_context::hasSlot||!r15_context::readSlot)return 0;
    __try{
        if(!r15_context::hasSlot(5))return gameBase+assault_waves::DefaultScriptFiber;
        std::uintptr_t fiber{};r15_context::readSlot(5,&fiber);return fiber;
    }__except(NR_FREEZE_FILTER(174, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
std::uint8_t __fastcall WriteDodgeCount(std::uintptr_t object,std::uint64_t property,int amount){
    namespace dc=dodge_challenge;
    if(!dc::installed||property!=dc::Counter)return dc::originalWrite(object,property,amount);
    const auto incoming=GetLastError();
    dc::Change row{};row.tick=GetTickCount64();
    if(callbacksReady&&enemies::worldActive&&nj::shared.actorAllowed&&!actors::departing){
        const auto link=enemies::CurrentLink();const auto place=actors::CurrentPlace(nj::Scene::Encounter);
        if(link.Fresh(row.tick)&&place.node==assault_waves::Mode&&place.start==link.run&&place.sub){
            row.scope=enemies::scopeVersion.load();row.run=link.run;row.encounter=link.encounter;
            row.seat=link.host?1:2;row.object=object;row.after=amount;
            row.physicalId=guest_combat::Identify(nj::native::Player(0)).id;
            row.partnerId=guest_combat::Identify(nj::native::Player(1)).id;
            if(assaultEventLayout)dc::EventSource(row,AssaultEventFiber(),[](auto at,auto& value){return Read(at,value);});
        }
    }
    const auto prior=dc::sampling;dc::sampling=row.scope?&row:nullptr;
    SetLastError(incoming);const auto answer=dc::originalWrite(object,property,amount);const auto outgoing=GetLastError();
    dc::sampling=prior;dc::credits.Applied(row,answer!=0);
    SetLastError(outgoing);return answer;
}
void __fastcall AssaultTimerTick(assault_clock::Id instance){
    namespace clock=assault_clock;
    namespace timer=assault_clock::retail;
    timer::Owner before{};
    const auto incoming=GetLastError();
    const bool eligible=callbacksReady&&enemies::worldActive&&nj::shared.actorAllowed&&!actors::departing&&timer::OwnerOf(instance,before);
    SetLastError(incoming);timer::original(instance);
    if(!eligible)return;
    const auto error=GetLastError();
    const auto observe=[&]{
        const auto now=GetTickCount64();const auto version=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();
        if(!link.Fresh(now)||!enemies::worldActive||actors::departing||!nj::shared.actorAllowed)return;
        const auto place=actors::CurrentPlace(nj::Scene::Encounter);
        if(place.node!=assault_waves::Mode||place.start!=link.run||!place.sub)return;
        timer::Owner actual{};timer::Services services{};timer::Sample sample;
        if(!timer::OwnerOf(instance,actual)||actual!=before||!timer::ReadServices(gameBase,actual,services))return;
        static thread_local std::array<timer::Layout,2> layouts;
        auto& layout=layouts[actual.script==clock::Manager?1:0];
        if(!timer::SampleFields(actual,services.schema,services.delta,layout,sample)||version!=enemies::scopeVersion.load())return;
        clock::clocks.Tick(link,version,place.sub,now,sample.frame,[&](unsigned field,float prior,float value){
            return version==enemies::scopeVersion.load()&&nj::shared.actorAllowed&&!actors::departing&&timer::Commit(sample,field,prior,value);
        });
    };
    observe();SetLastError(error);
}
void ObserveCaptureArgs(capture_events::Source source,std::uint64_t count,const std::uint64_t* argv){
    const auto version=enemies::scopeVersion.load();
    if(!capture_events::journal.Active(version)||actors::departing||nj::practiceProfile)return;
    std::array<std::uint64_t,7> args{};
    const auto n=(std::min)(count,static_cast<std::uint64_t>(args.size()));
    const auto ok=nj::native::ReadBytes(reinterpret_cast<std::uintptr_t>(argv),args.data(),n*sizeof(args[0]));
    const auto signal=capture_events::Decode(source,count,std::span(args).first(ok?n:0),
        [](auto p,auto& box){return Read(p,box);});
    if(version==enemies::scopeVersion.load())capture_events::journal.Note(version,GetTickCount64(),signal,enemies::book);
}
// True once the Capture count was forwarded. Otherwise only corrects an older one.
bool CaptureCount(std::uint64_t* out,std::uint64_t count,const std::uint64_t* argv,void* context){
    if(nj::practiceProfile||actors::departing||!enemies::worldActive)return false;
    const auto version=enemies::scopeVersion.load();const auto now=GetTickCount64();
    std::array<std::uint64_t,4> args{};capture_count::Boxes boxes{};
    const bool stock=count==4&&nj::native::ReadBytes(reinterpret_cast<std::uintptr_t>(argv),args.data(),sizeof(args))&&
        capture_count::Decode(args,[](auto p,auto& box){return Read(p,box);},boxes);
    if(!stock&&!capture_count::counter.Due(version,now))return false;
    const auto link=enemies::channel.Raw();
    if(!version||!link.connected||!link.run)return false;
    const int living=capture_count::Living(enemies::book,link.run,link.encounter,
        [](const auto& v){return !boss_infected::RattlerKey(v.key.spawner,v.key.id);});
    if(stock){
        bool opening=boxes[1].payload==1;
        const int shown=capture_count::counter.Stock(version,link.run,link.host,static_cast<int>(boxes[0].payload),living,now,opening);
        capture_count::Send(originalHudEvent,out,context,shown,opening);
        return true;
    }
    bool opening=false;
    const int shown=capture_count::counter.Follow(version,link.run,link.host,living,now,opening);
    std::uint64_t scratch{};
    if(shown>=0)capture_count::Send(originalHudEvent,&scratch,context,shown,opening);
    return false;
}
void ObserveOutcome(encounter_outcome::Event event,std::uint64_t symbol=0,std::uint64_t argument=0){
    // The widget is removed soon after the encounter ends.
    if(event==encounter_outcome::Event::CompleteBanner||event==encounter_outcome::Event::Complete)capture_count::counter.Stop();
    using Event=encounter_outcome::Event;
    // Stock can start results after disconnect has suspended the journal.
    if(encounter_outcome::LocalResult(event))nj::shared.guestExitAttempt=0;
    const auto scoreKey=event==Event::Score?encounter_outcome::journal.ActiveKey():encounter_outcome::ReturnKey{};
    if(event==Event::RunFailed||event==Event::ObjectiveFailed||event==Event::FailedBanner||
       event==Event::Abandoned||event==Event::PostFlow)assault_director::director.EndCount();
    if(event!=Event::Count&&event!=Event::CompleteBanner&&event!=Event::FailedBanner){
        const auto version=enemies::scopeVersion.load();
        if(capture_events::journal.Active(version)){
            capture_events::Signal signal{capture_events::Source::OutcomeEvent,symbol};
            signal.outcome=event;
            if(event==Event::Score)signal.values[0]=static_cast<std::int32_t>(argument);
            capture_events::journal.Note(version,GetTickCount64(),signal,enemies::book);
        }
    }
    if(event==Event::Statistics||event==Event::PostFlow||event==Event::Abandoned){
        const auto snapshot=scoreboard::ledger.View();
        if(snapshot.room&&snapshot.token&&snapshot.token==encounter_outcome::journal.ScoreToken(snapshot.room.start)){
            if(event==Event::Statistics)scoreboard::ledger.Statistics(snapshot.room,snapshot.token,GetTickCount64());
            else scoreboard::ledger.Retire(snapshot.room);
        }
    }
    const auto token=event==Event::Score?scoreKey.token:encounter_outcome::journal.Active();
    if(event!=Event::Score&&event!=Event::Count)actors::run_end::Event(event,token);
    if(event==encounter_outcome::Event::Count||!token)return;
    std::uint64_t issuingEvent{};
    if(assaultEventLayout){
        const auto current=assault_waves::CurrentEvent(AssaultEventFiber(),[](auto a,auto& v){return Read(a,v);});
        if(current)Read(current,issuingEvent);
    }
    if(event==Event::Score){
        const auto sample=encounter_outcome::Snapshot(actors::encounterStart.load(),symbol,argument,issuingEvent);
        actors::run_end::Score(encounter_outcome::journal,scoreKey,sample);
    }else if(event==Event::Credited){
        const auto link=enemies::channel.Raw();
        const auto sample=encounter_outcome::Snapshot(actors::encounterStart.load(),symbol,argument,issuingEvent);
        const auto room=!link.host?wave_trace::Of(enemies::DirectorScope(link)):wave_trace::Room{};
        encounter_outcome::journal.Note(token,event,sample,room);
    }else encounter_outcome::Observe(event,actors::encounterStart.load(),symbol,argument,issuingEvent);
}
std::uint64_t* __fastcall BannerCipher(std::uint64_t* out,std::uint64_t count,const std::uint64_t* argv,void* vm){
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress())-gameBase;
    const auto saved=GetLastError();
    std::array<std::uint64_t,2> args{};
    if(callbacksReady&&vm&&count==2&&caller==VmCallSite&&argv){
        const bool ok=nj::native::ReadBytes(reinterpret_cast<std::uintptr_t>(argv),args.data(),sizeof(args));
        const auto event=ok?encounter_outcome::Banner(args[1]):encounter_outcome::Event::Count;
        const auto version=enemies::scopeVersion.load();
        if(capture_events::journal.Active(version)){
            capture_events::Signal signal{capture_events::Source::Banner,ok?args[1]:0};
            signal.outcome=event;
            capture_events::journal.Note(version,GetTickCount64(),signal,enemies::book);
        }
        if(ok)ObserveOutcome(event,args[1],args[0]);
    }
    SetLastError(saved);return originalBannerCipher(out,count,argv,vm);
}
std::uint64_t* __fastcall OutcomeInt(std::uint64_t* out,std::uint64_t count,const std::uint64_t* argv,void* vm){
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress())-gameBase;
    const auto saved=GetLastError();
    std::uint64_t field{},score{};
    if(callbacksReady&&vm&&count>=2&&caller==VmCallSite&&argv&&Read(reinterpret_cast<std::uintptr_t>(argv),field)&&
       field==encounter_start::Sid("current-encounter-score")&&Read(reinterpret_cast<std::uintptr_t>(argv+1),score))
        ObserveOutcome(encounter_outcome::Event::Score,field,static_cast<std::uint32_t>(score));
    SetLastError(saved);return originalOutcomeInt(out,count,argv,vm);
}
int RecordAssault(assault_waves::Event event,const assault_waves::Boxes* boxes=nullptr){
    if(event.kind==assault_waves::Kind::None||actors::departing)return 0;
    const auto raw=enemies::channel.Raw();const auto scope=enemies::DirectorScope(raw);
    const auto place=actors::CurrentPlace(nj::Scene::Encounter);
    if(!scope||place.node!=assault_waves::Mode||place.start!=raw.run||!place.sub)return 0;
    const auto token=raw.host?0:assault_director::director.Token(scope);
    assault_waves::DeathActors death{};
    if(assaultEventLayout&&event.kind==assault_waves::Kind::Population){
        death=assault_waves::CurrentDeath(AssaultEventFiber(),[](auto address,auto& value){return Read(address,value);},raw.host);
        event.npcDiedVictim=death.victim;
    }
    const auto now=GetTickCount64();
    assault_director::director.Hud(scope,place.sub,event,now);
    if(event.npcDiedVictim){
        const auto row=enemies::book.Local(event.npcDiedVictim);
        if(raw.host&&raw.Fresh(now)&&row.key&&row.key.run==raw.run&&row.key.encounter==raw.encounter&&
           infected_archetype::Clicker(row.key.spawner)&&enemies::worldActive&&nj::shared.actorAllowed&&!nj::practiceProfile){
            namespace mem=native_join::native;
            clicker_outcome::Death d{raw.hostBoot,raw.joinBoot,raw.run,raw.encounter,row.key.book,row.key.spawner,
                row.key.occurrence,event.npcDiedVictim,row.peerId,now};
            d.nativeKiller=death.killer;
            if(d.nativeKiller){
                const std::array handles{mem::Seat(0),mem::Seat(1)};
                std::array<clicker_outcome::Id,2> ids{};
                for(unsigned seat=0;seat<handles.size();++seat){
                    const auto pawn=mem::Resolve(handles[seat]);
                    const auto actor=guest_combat::Identify(pawn);
                    if(pawn&&actor.handle==handles[seat]&&actor.Matches(pawn))ids[seat]=actor.id;
                }
                if(mem::Seat(0)==handles[0]&&mem::Seat(1)==handles[1])
                    d.nativeKillerSeat=clicker_outcome::KillerSeat(d.nativeKiller,ids);
            }
            const auto body=peer_death_damage::Resolve(mem::game,d.victim);
            const auto victim=guest_combat::Identify(body);
            if(victim.id==d.victim&&victim.Matches(body)){
                d.generation=victim.handle.generation;victim_roots::Action action{};
                if(victim_roots::ReadCurrent(victim,body,action)&&action.instance){
                    d.move=action.name;d.actionGeneration=action.generation;
                    std::array<mem::Handle,2> roles{};
                    if(mem::Read(action.instance+0x1108,roles)&&victim_roots::SameHandle(roles[1],victim.handle)){
                        for(unsigned seat=0;seat<2;++seat){
                            const auto h=mem::Seat(seat);if(!h.slot||!victim_roots::SameHandle(roles[0],h))continue;
                            const auto p=mem::Resolve(h);const auto actor=guest_combat::Identify(p);
                            const auto ctl=tw_player_paired::detail::Observe(mem::game,p,true);
                            victim_roots::Action still{};
                            if(actor.id&&actor.handle==h&&actor.Matches(p)&&ctl.action.live==action.instance&&
                               ctl.action.generation==action.generation&&victim_roots::ReadCurrent(victim,body,still)&&still==action&&
                               mem::Seat(seat)==h){d.orderedAttacker=actor.id;d.seat=seat;}
                        }
                    }
                }
            }
            clicker_outcome::history.Put(d);
        }
        enemies::waveMembers.Death(scope,assault_director::director.Ordinal(scope),event.npcDiedVictim,now);
        enemies::waveMembers.Service(scope,enemies::book,now,&enemies::waveOrders,&enemies::WaveFrame);
    }
    const auto link=enemies::CurrentLink();
    const bool fresh=enemies::worldActive&&nj::shared.actorAllowed&&!actors::departing&&
        link.Fresh(GetTickCount64())&&enemies::DirectorScope(link)==scope&&link.host==raw.host;
    const assault_waves::Room room{scope,place.sub,raw.host};
    const int substitute=raw.host?0:assault_director::director.Display(room,token,event,boxes,
        fresh&&raw.Fresh(now)&&!nj::practiceProfile);
    if(fresh)assault_waves::journal.Add(room,event,now,substitute);
    return substitute;
}
void ReleaseAssault(const assault_director::Release& item,void* context){
    if(!item.ordinal||!callbacksReady||nj::practiceProfile||actors::departing||
       !enemies::worldActive||!nj::shared.actorAllowed)return;
    const auto place=actors::CurrentPlace(nj::Scene::Encounter);
    const auto link=enemies::CurrentLink();
    const auto now=GetTickCount64();
    const assault_waves::Room room{enemies::DirectorScope(link),place.sub,link.host};
    if(!link.Fresh(now)||place.start!=link.run||place.node!=assault_waves::Mode||
       !assault_director::director.Claim(item,room))return;
    assault_waves::SendZero(originalHudEvent,context,item.boxes);
    assault_waves::journal.Add(room,{assault_waves::Kind::Release},now);
}
#include "wave_test_events.inl"
// Travel can still be draining the hideout partner when setup runs. Verify
// the actual encounter task and the issued board start independently of it.
boss_setup::Decision BossEntry(std::uint64_t route,std::uint64_t mode,std::uint64_t now){
    if(!nj::shared.actorAllowed||nj::practiceProfile)return {};
    boss_setup::Start start{};
    if(!boss_setup::entry.Read(start))return boss_setup::Entry::Busy();
    const auto place=actors::CurrentPlace(nj::Scene::Encounter);
    const auto attempt=nj::shared.actorAttempt.load();
    const boss_setup::Key key{start.key.host,start.key.guest,place.start,attempt,place.sub};
    return boss_setup::entry.Resolve(start,{key,place.node,route?route:place.sub,mode,now,
        nj::shared.actorAllowed&&readySequence.load()==place.start&&encounter_scaling::CanApplyRules()});
}
encounter_scaling::Life RatLife(std::uint64_t id){
    const auto body=peer_death_damage::Resolve(gameBase,id);
    const auto who=peer_death_damage::Identify(body,id);
    if(!who.body||!who.Same()||peer_death_damage::Resolve(gameBase,id)!=body)return {};
    return {who.actor.handle.slot,who.actor.handle.generation};
}
#include "encounter_scaling_events.inl"
#include "coop_time_events.inl"
std::uint64_t* __fastcall HudEvent(std::uint64_t* out,std::uint64_t count,const std::uint64_t* argv,void* context){
    constexpr auto limit=assault_director::script::scaling_vm::Code::EventArgs;
    if(count>=1&&count<=limit&&out&&argv&&context&&reinterpret_cast<std::uintptr_t>(_ReturnAddress())-gameBase==VmCallSite){
        const auto saved=GetLastError();std::array<std::uint64_t,limit> args{};
        if(nj::native::ReadBytes(reinterpret_cast<std::uintptr_t>(argv),args.data(),count*8)&&
           (ObserveSpawnChoice(out,std::span(args).first(count),context)||
            encounter_spawn::Event(out,std::span(args).first(count),context)||
            CoopTimeEvent(out,std::span(args).first(count))||
            ScalingEvent(out,std::span(args).first(count),context))){SetLastError(saved);return out;}
        SetLastError(saved);
    }
    if((count==2||count==4)&&out&&argv&&context&&reinterpret_cast<std::uintptr_t>(_ReturnAddress())-gameBase==VmCallSite){
        const auto saved=GetLastError();std::array<std::uint64_t,4> args{};
        const bool handled=nj::native::ReadBytes(reinterpret_cast<std::uintptr_t>(argv),args.data(),count*8)&&
            WaveTestEvent(out,std::span(args).first(count),context);
        SetLastError(saved);if(handled)return out;
    }
    if((count==2||count==3)&&out&&argv&&context&&reinterpret_cast<std::uintptr_t>(_ReturnAddress())-gameBase==VmCallSite){
        namespace director=assault_director;
        const auto saved=GetLastError();
        std::array<std::uint64_t,3> args{};
        if(nj::native::ReadBytes(reinterpret_cast<std::uintptr_t>(argv),args.data(),static_cast<std::size_t>(count)*8)){
            if(count==3&&args[0]==wave_test::BeforeSpawn){
                WaveTestEvent(out,args,context);SetLastError(saved);return out;
            }
            if(count==3&&args[0]==wave_test::Member){
                constexpr std::array types{encounter_start::Sid("infected-runner"),encounter_start::Sid("infected-stalker"),
                    encounter_start::Sid("infected-clicker"),encounter_start::Sid("infected-shambler"),encounter_start::Sid("infected-bloater")};
                const auto type=wave_test::Type(args[1]);
                if(type<types.size())infected_archetype::registry.Observe(enemies::scopeVersion.load(),args[2],types[type]);
                *out=0;
                SetLastError(saved);return out;
            }
            ObserveOutcome(encounter_outcome::Message(args[0]),args[0],args[1]);
            if(count==2&&args[0]==director::ScopeCommand){
                *out=director::director.Token(enemies::DirectorScope(enemies::channel.Raw()));SetLastError(saved);return out;
            }
            const auto it=std::find(director::Commands.begin(),director::Commands.end(),args[0]);
            if(count==3&&it!=director::Commands.end()){
                const auto link=enemies::channel.Raw();const auto scope=enemies::DirectorScope(link);
                const auto place=actors::CurrentPlace(nj::Scene::Encounter);
                const auto map=place.start==link.run&&place.node==assault_waves::Mode?place.sub:0;
                const auto site=static_cast<director::Site>(it-director::Commands.begin());
                if(r97_melee::playerDodges.SupportsAssaultDirector(enemies::scopeVersion.load()))director::director.Negotiate(scope);
                if(site==director::Site::InSuccess&&args[2]&&args[2]==director::director.Token(scope))
                    ObserveOutcome(encounter_outcome::Event::DirectorSuccess,args[0],args[1]);
                if(link.host&&scope&&site==director::Site::First&&args[1]==1&&args[2]&&args[2]==director::director.Token(scope)){
                    const bool supported=wave_test::ready&&r97_melee::playerDodges.SupportsWaveTest(enemies::scopeVersion.load());
                    std::lock_guard guard(wave_test::mutex);wave_test::Begin(scope,supported?wave_test::configured:wave_test::Counts{});
                }
                const auto ordinal=args[1]<=director::Limit?static_cast<unsigned>(args[1]):0u;
                const auto tick=GetTickCount64();
                director::Release release{};
                const auto decision=director::director.Gate(scope,map,site,ordinal,enemies::waveOrders.Contiguous(scope),tick,args[2],
                    link.host&&link.Fresh(tick)&&encounter_scaling::effective.At(tick).assault>1,&release);
                if(release.ordinal&&link.Fresh(tick))ReleaseAssault(release,context);
                *out=static_cast<unsigned>(decision);
                if((site==director::Site::First||site==director::Site::Next)&&*out==static_cast<unsigned>(director::Answer::Allow)){
                    wave_trace::Row row{};row.event=wave_trace::Event::Request;row.room=wave_trace::Of(scope);
                    row.scope=enemies::scopeVersion.load();row.host=link.host;row.tick=tick;row.ordinal=ordinal;
                    row.reason="assault request allowed";wave_trace::journal.Note(row);
                }
                SetLastError(saved);return out;
            }
        }
        SetLastError(saved);
    }
    if(callbacksReady&&out&&context&&argv&&count&&
       reinterpret_cast<std::uintptr_t>(_ReturnAddress())-gameBase==VmCallSite){
        const auto error=GetLastError();
        ObserveCaptureArgs(capture_events::Source::Hud,count,argv);
        if(CaptureCount(out,count,argv,context)){SetLastError(error);return out;}
        std::array<std::uint64_t,5> args{};
        if((count==4||count==5)&&nj::native::ReadBytes(reinterpret_cast<std::uintptr_t>(argv),args.data(),count*8)){
            assault_waves::Boxes boxes{};
            const auto event=assault_waves::DecodeHud(std::span(args).first(count),
                [](std::uintptr_t address,Box& box){return Read(address,box);},&boxes);
            const int substitute=RecordAssault(event,&boxes);
            if(substitute){
                SetLastError(error);
                return assault_waves::ForwardCount(originalHudEvent,out,argv,context,args,boxes[0],substitute);
            }
        }
        SetLastError(error);
    }
    return originalHudEvent(out,count,argv,context);
}
std::uint64_t* __fastcall Broadcast(std::uint64_t* out,std::uint64_t count,const std::uint64_t* argv,void* context) {
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress())-gameBase;
    if(out&&context&&callbacksReady&&caller==VmCallSite&&count>=1&&argv){
        const auto error=GetLastError();std::uint64_t symbol{};
        ObserveCaptureArgs(capture_events::Source::Broadcast,count,argv);
        if(Read(reinterpret_cast<std::uintptr_t>(argv),symbol)){
            if(nj::setup::enabled&&symbol==PlayerNextTask){
                std::lock_guard lock(nj::shared.mutex);
                if(nj::shared.BlockBoardStart(count)){*out=0;SetLastError(error);return out;}
            }
            if(bench::extra::enabled&&symbol==PlayerNextTask&&(count==2||count==3))
                bench::extra::travelRequested=true;
            if(symbol==PlayerNextTask&&(count==2||count==3)&&!nj::shared.actorAllowed)
                encounter_buddy::card.Start(false);
            if(count==1&&symbol==encounter_buddy::Ready){
                // The initial action can precede our first regular manager callback.
                const auto place=actors::CurrentPlace(nj::Scene::Encounter);
                if(!nj::practiceProfile&&encounter_buddy::definition&&place.node==boss_rooms::Boss&&boss_setup::HealthRoom(place.sub)){
                    for(const auto name:boss_setup::Managers(place.sub))if(name)
                        if(const auto schema=encounter_buddy::definition(name,nullptr))
                            assault_director::script::scaling_vm::EnsureRules(schema,name);
                }
                const bool suppress=encounter_buddy::MarkReady([]{return actors::CurrentPlace(nj::Scene::Encounter).node;});
                SetLastError(error);
                return encounter_buddy::ForwardReady(argv,suppress,[&](unsigned n,const std::uint64_t* args){
                    return originalBroadcast.load()(out,n,args,context);
                });
            }
            if(!nj::practiceProfile){
                ObserveOutcome(encounter_outcome::Message(symbol),symbol);
                if(count==1)RecordAssault(assault_waves::Broadcast(symbol));
            }
        }
        SetLastError(error);
    }
    if(out&&context&&callbacksReady&&caller==VmCallSite&&count==1&&argv&&practice::ActiveRoom()){
        std::uint64_t event{};if(Read(reinterpret_cast<std::uintptr_t>(argv),event)&&event==practice::Sid("encounter-complete")&&PracticeMatches(context)){
            ++practice::room.heldCompletions;*out=0;return out;}}
    if(out&&context&&callbacksReady&&nj::shared.actorAllowed&&caller==VmCallSite&&(count==2||count==3)&&argv) {
        std::array<std::uint64_t,3> args{};
        if(nj::native::ReadBytes(reinterpret_cast<std::uintptr_t>(argv),args.data(),static_cast<std::size_t>(count)*8)&&args[0]==PlayerNextTask) {
            // The mouse photo supplies only the index. The menu-select path also supplies a reroute boolean.
            const Box normal{0,0,encounter_start::BoolTag,0};
            if(count==2)args[2]=reinterpret_cast<std::uintptr_t>(&normal);
            const auto decoded=DecodeStart(3,args,[](std::uintptr_t p,Box& b){return Read(p,b);});
            if(decoded.valid) {
                if(practice::room.token&&(decoded.index!=0||decoded.reroute))practice::room.Bind(0);
                if(joinRole==Role::Join){*out=0;return out;}
                GameNatives n{context};const auto run=n.Capture();
                if(RunGate(caller,run)==Gate::Eligible){
                    if(actors::departing||actors::updating.test_and_set()){*out=0;return out;}
                    ActorUpdateLock release;
                    {
                        std::scoped_lock lock(postedMutex,nj::shared.mutex);
                        if(!nj::shared.flow.Paired()||!nj::shared.local.boardKnown||!nj::shared.boardsMatch||
                           !departure.Begin(nj::shared.flow.Attempt(),actors::encounterStart,0,GetTickCount64(),
                                            decoded.index,decoded.reroute,static_cast<std::uint32_t>(count))){*out=0;return out;}
                        actors::departing=true;assault_director::director.EndCount();nj::shared.local.readyStart=0;readySequence=0;
                        postedBoard.known=true;postedBoard.digest=nj::shared.local.board;
                        ObserveStart(hooks,decoded,caller,run,GetTickCount64(),0);
                    }
                    animation::Bind({});++startWaits;++startRevision;
                    *out=0;return out;
                }
            }
        }
    }
    return originalBroadcast.load()(out,count,argv,context);
}
template<class Fn> bool Hook(std::uintptr_t rva,Fn callback,Fn& original) {
    return MH_CreateHook(reinterpret_cast<void*>(gameBase+rva),reinterpret_cast<void*>(callback),reinterpret_cast<void**>(&original))==MH_OK;
}
bool VerifyPlayerLocator(std::uintptr_t base){return tw_player_locator::Verify(base);}
bool VerifyEnemyHealthMethods(std::uintptr_t base){return guest_combat::HealthMethodsMatch(base);}
bool VerifyPlayerRootCommit(std::uintptr_t base){return tw_player_root_commit::Verify(base)&&tw_player_root_owner::Verify(base)&&player_traversal::Verify(base);}
bool VerifyPeerDeathDamage(std::uintptr_t base){return peer_death_damage::Verify(base);}
bool VerifyEnemyDeathPresentation(std::uintptr_t base){return enemy_death::retail::Verify(base);}
bool VerifyAssaultClocks(std::uintptr_t base){return std::all_of(assault_clock::retail::Pins.begin(),assault_clock::retail::Pins.end(),[&](const auto& p){return enemies::Matches(base,p);});}
bool VerifyAssaultHud(std::uintptr_t base){return enemies::Matches(base,assault_waves::SendEvent);}
#include "partner_item_router.inl"
bool VerifyRevive(std::uintptr_t base){
    for(const auto& pin:retail::inventory_event::Pins)if(!pin_match::Matches(base,pin))return false;
    return coop_revive_outcome::Verify(base)&&coop_revive_health::Verify(base)&&coop_revive_play::Verify(base)&&coop_revive_target::Verify(base)&&coop_death_native::Verify(base);}
bool VerifyPartnerSelection(std::uintptr_t base){
    return equipment::Verify([base](const auto& pin){
        return tw_player_inputs::detail::Matches(base,{pin.name,pin.rva,pin.length,pin.fingerprint});
    });
}
bool VerifyFailedReturn(std::uintptr_t base){
    if(!failed_board::retail::MenuReturnSupported(base))return false;
    for(const auto& pin:retail::failed_results::Pins)if(!pin_match::Matches(base,pin))return false;
    return true;
}
bool VerifyFailedBoard(std::uintptr_t base){return failed_board::retail::Verify(base);}
bool VerifyVoiceWheel(std::uintptr_t base){return voice_wheel::native::Verify(base);}
bool VerifyEnemyMarking(std::uintptr_t base){return enemy_ping_hud::Verify(base)&&ping_voice::Verify(base);}
bool VerifyEnemyShots(std::uintptr_t base){return enemy_shots::Verify(base);}
bool VerifyThrowableRanges(std::uintptr_t base){
    return tw_player_inputs::detail::Matches(base,player_throw_mine::FloorQuery)&&
           tw_player_inputs::detail::Matches(base,player_throw_impact::Detonate);
}
bool VerifyFlamethrower(std::uintptr_t base){return player_fire_flame::Verify(base);}
bool VerifyStaticBulletSurface(std::uintptr_t base){return player_shot_surface::Verify(base);}
bool VerifyEnemyWeapons(std::uintptr_t base){return enemy_weapons::Verify(base);}
bool VerifyPlayerFeedback(std::uintptr_t base){return player_feedback::Verify(base);}
bool VerifyPlayerMeleeParticipants(std::uintptr_t base){
    return std::all_of(player_melee_participants::Pins.begin(),player_melee_participants::Pins.end(),
        [base](const auto& pin){return enemies::Matches(base,pin);});
}
bool VerifyPartnerCollision(std::uintptr_t base){return partner_collision::native::Verify(base);}
bool VerifyWoundReactionListenerPins(std::uintptr_t base){
    if(!base)return false;
    for(const auto tap:{melee_trace::TakeHit,melee_trace::Reaction}){
        const auto* address=reinterpret_cast<const void*>(base+melee_trace::pins[tap].rva);
        if(!melee_trace::MatchPin(tap,address))return false;
    }
    return true;
}
void PublishMeleeTraceEnabled(){melee_trace::Enabled();}
bool EnemyWoundHooksReady(){
    return enemy_wound_native::image!=0 && enemy_wound_surface::Ready();
}
bool PhysicalMeleePlacementReady(){
    return enemies::readPhysicalAction.load(std::memory_order_acquire)==&infected_melee_draw::PhysicalAction&&
           enemies::readIndependentRunner.load(std::memory_order_acquire)==&infected_melee_draw::IndependentRunner&&
           enemies::readNavigationAction.load(std::memory_order_acquire)==&infected_melee_draw::NavigationForSpawner;
}
bool VerifyPlayerDodge(std::uintptr_t base){
    return enemies::Matches(base,victim_roots::Pins[2])&&enemies::Matches(base,victim_roots::Pins[1])&&
        enemies::Matches(base,encounter_join_pin::ObjectLocator);
}
bool VerifyEnemyContinuation(std::uintptr_t base){
    return enemies::Matches(base,victim_roots::Pins[6])&&enemies::Matches(base,victim_roots::Pins[7]);
}
bool VerifyR15AwarenessBindings(std::uintptr_t base){
    return std::all_of(r15_awareness::Pins.begin(),r15_awareness::Pins.end(),
        [base](const auto& pin){return enemies::Matches(base,pin);});
}
bool VerifyEnemyAwareness(std::uintptr_t base){
    return std::all_of(enemy_awareness::RetailPins.begin(),enemy_awareness::RetailPins.end(),
        [base](const auto& pin){return enemies::Matches(base,pin);});
}
bool VerifyEnemyStuns(std::uintptr_t base){
    return std::all_of(enemy_stun::Pins.begin(),enemy_stun::Pins.end(),
        [base](const auto& pin){return enemies::Matches(base,pin);});
}
void ConfigureClickerStrikeTrace(bool enabled){clicker_strike_search::enabled=enabled;}
void ConfigureRescueCaptures(bool search,bool fit){
    search_capture::rescue=search;search_capture::fitVm=fit;
    bystander::observeLease=search?+[](const bystander::Lease* l){rescue_reference::leaseView.Publish(l);}:nullptr;
}
void ConfigureDiagnosticTraces(const wchar_t* ini){
    recording::options.Load(ini);
    enemy_motion::journal.saving=recording::options.Motion();
    const auto option=[ini](const wchar_t* key){
        if(std::wstring_view(key).starts_with(L"Trace"))return recording::options(key);
        return GetPrivateProfileIntW(coop_profile::Section(ini),key,1,ini)!=0;
    };
    trace_options::Configure(option);
    interactions::enabled=history_log::Configure([&](std::wstring_view key){
        return recording::options(key)||(key==L"TraceCombatDecisions"&&recording::options(L"TraceCombatHistory"));
    });
    obs::enabled=option(L"TraceCombatObservation")!=0;
    rescue_damage::readAction=[](rescue_damage::Event& e){
        rescue_reference::Row row{};
        row.bodies[2]=e.body;
        const auto a=rescue_reference::ReadAction(row,2,true);
        if(a.resident==1&&e.watch.enemy.Matches(e.body)){
            e.activeMove=a.move;e.actionGeneration=a.generation;
        }
    };
    guest_combat::hitReceipts.enabled=option(L"TraceHitReceipts")!=0;
    continuous_fire::enabled=option(L"TraceContinuousFire")!=0;
    limb_record::enabled=option(L"TraceLimbLoss")!=0;
    enemies::ReadRootLocatorOption(ini);
    knee_reaction::enabled=option(L"PartnerKneeReaction")==1;
    bite_down::enabled=GetPrivateProfileIntW(coop_profile::Section(ini),L"BiteDown",0,ini)==1;
    grab_replay::enabled=GetPrivateProfileIntW(coop_profile::Section(ini),L"FinisherPresentation",1,ini)==1;
    rescue_alignment::enabled=option(L"TraceRescueAlignment")!=0;
    speech::recordFile=option(L"TraceRescueSpeech")!=0;
    deadly_bite::enabled=(grab_replay::enabled||bite_down::enabled)&&GetPrivateProfileIntW(coop_profile::Section(ini),L"DeadlyBite",1,ini)==1;
    grab_replay::standingPlayback=grab_replay::enabled&&deadly_bite::enabled&&GetPrivateProfileIntW(coop_profile::Section(ini),L"DeadlyBitePlayback",1,ini)==1;
    deadly_bite::local=&coop_revive::channel.Bite();
    deadly_bite::current=&grab_replay::native::CurrentHold;
    rescue_trace::watchStanding=grab_replay::standingPlayback;
    rescue_trace::enabled=option(L"TraceRescueEvidence");
    if(grab_replay::enabled||bite_down::enabled){
        coop_revive::canPresent=&grab_replay::native::CanPresent;
        grab_replay::capture=&grab_replay::native::Capture;
        grab_replay::service=&grab_replay::native::Service;
        if(grab_replay::standingPlayback&&!bite_down::enabled)grab_replay::prime=&grab_replay::native::Prime;
    }
    paired_down::enabled=bite_down::LegacyPair(GetPrivateProfileIntW(coop_profile::Section(ini),L"PairedKillDown",0,ini)==1);
    if(paired_down::enabled){
        paired_down::intercept=&paired_down::native::Intercept;
        paired_down::capture=&paired_down::native::Capture;
        paired_down::holding=&paired_down::native::Holding;
        paired_down::measure=&paired_down::native::Measure;
    }
    coop_revive_health::downedNoTarget=GetPrivateProfileIntW(coop_profile::Section(ini),L"DownedNoTarget",1,ini)!=0;
    human_state::enabled.store(human_state::FromIni(ini),std::memory_order_relaxed);
    hideout_positions::journal.enabled=option(L"TraceHideoutPositions")!=0;
    scoreboard::section::enabled=option(L"StatisticsSection")!=0;
    scoreboard::section::trace.enabled=option(L"TraceStatisticsSection")!=0;
    nj::lobby::trace::enabled=option(L"TraceShortJoin")!=0;
    hunted_prep::enabled=option(L"SharedHuntedPreparation")!=0;
    shared_pause::native::enabled=option(L"CoopLivePauseMenu")!=0;
    encounter_scaling::traceHunted=option(L"TraceHuntedCap")!=0;
    paired_kill::native::enabled=option(L"TracePairedKills")!=0;
    impact::ring.enabled=option(L"TraceImpactFeedback")||option(L"TraceCameraHistory");
    camera_history::enabled=option(L"TraceCameraHistory");
    victim_camera::journal.enabled=option(L"TraceVictimCamera")!=0;
    downed_watch::journal.enabled=option(L"TraceVictimCamera")!=0;
    bench::extra::enabled=option(L"ExtraBench")!=0;
    bench::trace=option(L"TraceBench")!=0;
    partner_input::enabled=option(L"TracePartnerInputs")!=0;
    partner_input::capturePackets=&partner_input::CapturePackets;
    partner_input::captureDraws=&partner_input::CaptureDraws;
    partner_input::encodeDraws=&partner_input::EncodeDraws;
    partner_input::outfitName=&nr::LookName;
    leg_ground_trace::enabled=option(L"TraceLegGroundInputs")!=0;
    partner_blend::enabled.store(option(L"TracePartnerBlendInputs")!=0);
    continuity::enabled=option(L"TraceHumanContinuity")!=0;
    infected_history::enabled=option(L"TraceInfectedContinuity")!=0;
    human_melee_trace::native::Configure(option(L"TraceHumanMelee")!=0);
    melee_trace::selectedFacing=[](const melee_trace::Call& call,melee_trace::U descriptor,melee_trace::U definition,melee_trace::U move){
        auto read=[](auto address,auto& result){return melee_trace::Argument(address,result);};
        paired_facing::Observe(descriptor,definition,move,read,[&](auto actor,auto& rotation){
            tw_movement::Locator pose{};
            if(!animation::TraceSkeletonWith(actor,pose,read))return false;
            rotation=pose.rotation;return true;
        },[&](unsigned role,const paired_facing::Cast& cast,const paired_facing::Role& r){
            call.Data(melee_trace::SelectedFacing,r.entity,cast.slot,cast.generation,r.clip,
                      melee_trace::Bits(r.rigYaw,r.inputYaw),static_cast<melee_trace::H>(role));
        });
    };
    ConfigureRescueCaptures(option(L"TraceRescueSearch")==1,option(L"TraceFitVm")==1);
    inventory_trace::enabled=option(L"TracePhysicalInventory")==1;
    interaction_history::enabled=option(L"TraceCoopInteraction")!=0;
    engaged::traceGates=option(L"TraceEngagedDecisions")!=0;
    partner_velocity::enabled=option(L"TracePartnerVelocity")==1;
    ConfigureClickerStrikeTrace(option(L"TraceClickerStrikeChoice")!=0);
    prototype_decisions::tracePuppet=option(L"TracePuppetBinding")==1;
    prototype_decisions::traceFlinch=option(L"TraceFlinchDecisions")==1;
    // This opt-in changes the host's player-attack route.
    melee_trace::alternate=GetPrivateProfileIntW(coop_profile::Section(ini),L"TraceRouteAlternate",0,ini)!=0;
}
bool Prepare(std::uintptr_t base,bool withPractice,std::string_view imageHash) {
    practice::SetEnabled(withPractice);
    if(knee_reaction::enabled){
        // The registration is known from the VM observer. Match the loaded
        // entry to this process's already fingerprinted, read-locked image.
        const auto entry=pin_audit::worker.Disk(retail::KneeQuery,40);
        knee_reaction::enabled=!withPractice&&imageHash==retail::gameHash&&entry.size()==40&&
            pin_match::Strict(base+retail::KneeQuery,entry.size(),pin_match::Hash(entry));
    }
    practice::onVmFunction=&runner_trace::Vm;
    practice::onKnee=!withPractice&&clicker_strike_search::enabled?&grab_choice::StockKnee:nullptr;
    practice::onStockStun=withPractice?&r20_off_guard::ObserveStockStun:nullptr;
    practice::matchesRoom=&PracticeMatches;
    gameBase=base;
    limb_record::image=base;
    nj::native::game=gameBase;
    victim_camera::Configure(base);
    scheduler_waits::Prepare(base);
    encounter_spawn::available=!withPractice&&encounter_spawn::Verify(base);
    // The DC00 global definition lookup used by the VM is already pinned for melee.
    const auto& definition=r24_enemy_leaves::Pins[9];
    if(RangePinned({definition.rva,definition.length,definition.fingerprint,definition.name}))
        encounter_buddy::definition=reinterpret_cast<encounter_buddy::Definition>(base+definition.rva);
    enemy_ping_game::available=VerifyEnemyMarking(base);
    nj::shared.entryReturnSupported=failed_board::retail::MenuReturnSupported(base);
    failed_board::returnSupported=VerifyFailedReturn(base);
    {
        const auto& top=retail::failed_results::Top;
        const bool known=failed_board::returnSupported||pin_match::Matches(base,top);
        if(!known&&nj::setup::enabled)return start_report::Refused(__LINE__);
        if(known)nj::ui::setupForeground=reinterpret_cast<nj::ui::StackPage>(base+top.rva);
    }
    failed_board::supported=VerifyFailedBoard(base);
    if(failed_board::supported)failed_board::retirement::run_end::readStack=failed_board::ReadRunEndStack;
    grapple_rescue::camera::Prepare(base);
    if(!VerifyRevive(base))return start_report::Refused(__LINE__);
    for(const auto& pin:nj::pin::All)if(!nj::native::Match(pin))return start_report::Refused(__LINE__);
    for(const auto& pin:retail::pins)if(!retail::Matches(gameBase,pin))return start_report::Refused(__LINE__);
    if(!withPractice&&(!VerifyEnemyAwareness(base)||!VerifyEnemyStuns(base)||!VerifyEnemyDeathPresentation(base)||!VerifyPeerDeathDamage(base)||!VerifyAssaultHud(base)||!VerifyAssaultClocks(base)))return start_report::Refused(__LINE__);
    if(!VerifyR15AwarenessBindings(base))return start_report::Refused(__LINE__);
    for(const auto& pin:r22_enemy_candidates::ProductionPins)if(!RangePinned({pin.rva,pin.length,pin.fingerprint,pin.name}))return start_report::Refused(__LINE__);
    for(const auto& pin:r24_enemy_events::Pins)if(!RangePinned({pin.rva,pin.length,pin.fingerprint,pin.name}))return start_report::Refused(__LINE__);
    for(const auto& pin:r25_defender_snapshot::Pins)if(!RangePinned({pin.rva,pin.length,pin.fingerprint,pin.name}))return start_report::Refused(__LINE__);
    for(const auto& pin:r25_partner_probe::Pins)if(!RangePinned({pin.rva,pin.length,pin.fingerprint,pin.name}))return start_report::Refused(__LINE__);
    for(const auto& pin:partner_melee_camera::Pins)if(!enemies::Matches(base,pin))return start_report::Refused(__LINE__);
    for(const auto& pin:r26_melee_camera::Pins)if(!RangePinned({pin.rva,pin.length,pin.fingerprint,pin.name}))return start_report::Refused(__LINE__);
    for(const auto& pin:r21_enemy_evaluation::Pins)if(!RangePinned({pin.rva,pin.length,pin.fingerprint,pin.name}))return start_report::Refused(__LINE__);
    if(withPractice){
        for(const auto& pin:r22_enemy_candidates::Pins)if(!RangePinned({pin.rva,pin.length,pin.fingerprint,pin.name}))return start_report::Refused(__LINE__);
        for(const auto& pin:r24_enemy_leaves::Pins)if(!RangePinned({pin.rva,pin.length,pin.fingerprint,pin.name}))return start_report::Refused(__LINE__);
        for(const auto& pin:r23_enemy_clip_checks::Pins)if(!RangePinned({pin.rva,pin.length,pin.fingerprint,pin.name}))return start_report::Refused(__LINE__);
    }
    if(!r21_combat_coordinator::Verify([](const auto& pin){
        return RangePinned({pin.rva,pin.length,pin.fingerprint,pin.name});
    }))return start_report::Refused(__LINE__);
    const auto& offGuard=r20_off_guard::Predicate;
    if(!RangePinned({offGuard.rva,offGuard.length,offGuard.fingerprint,offGuard.name}))return start_report::Refused(__LINE__);
    const auto& flinch=r17_contact::Flinch;
    if(!RangePinned({flinch.rva,flinch.length,flinch.fingerprint,flinch.name})||!RangePinned(PotentialMeleeTarget)||!RangePinned(CurrentMeleeTarget))return start_report::Refused(__LINE__);
    if(!RemovalPinned()||!ModifierPins()||!ActiveDifficultyPinned()||!RangePinned(settings_pin::SeedNative))return start_report::Refused(__LINE__);
    // The original desk also uses get-boolean for the stock backpack swap.
    if(!bench::extra::enabled&&!pin_match::Matches(base,retail::extra_bench::LightState))return start_report::Refused(__LINE__);
    if(bench::extra::enabled)for(const auto& pin:retail::extra_bench::Pins)
        if(!pin_match::Matches(base,pin))return start_report::Refused(__LINE__);
    for(const auto& pin:retail::bench::Pins)if(!pin_match::Matches(base,pin))return start_report::Refused(__LINE__);
    if(!VerifyPartnerSelection(base)||!equipment::upgrade_native::Verify(base))return start_report::Refused(__LINE__);
    if(!equipment::VerifyCarryRetail(base))return start_report::Refused(__LINE__);
    if(!script_clock::native.Bind(gameBase,[](const script_clock::Wrapper& w){
        return RangePinned({w.entry,w.length,w.fingerprint,w.entry==script_clock::CurrentTime.entry?"current time":"clock multiplier"});
    }))return start_report::Refused(__LINE__);
    if(!tw_player_root_owner::Verify(base)||!tw_player_locator::Prepare(base)||!tw_player_weapon::Verify(base)||MH_Initialize()!=MH_OK||!nj::ui::Prepare()||
       !action_group::Prepare(base)||
       !tw_player_root_commit::Prepare(base,&tw_player_root_owner::Select,native_join::shared.actorAllowed)||!player_traversal::Prepare(base)||
       !tw_player_inputs::Prepare(base)||
       !partner_collision::native::Prepare(base,&tw_player_native::CollisionRoom)||
       !tw_player_frame::Prepare(base,&MovementFrame))return start_report::Refused(__LINE__);
    partner_flashlight::InstallFrame(base);
    if(!knowledge_slot::Install(base))return start_report::Refused(__LINE__);
    if(!equipment::upgrade_native::Install(base))return start_report::Refused(__LINE__);
    partner_backpack::Prepare(base);
    partner_velocity::admitProbe=[](std::uint64_t actor){
        const auto lease=animation::publishedBinding.load(std::memory_order_acquire);
        const auto session=tw_player_native::publicSession.load(std::memory_order_acquire);
        return partner_collision::native::ActivePartner(actor,lease,session,
            []{return native_join::shared.actorAllowed.load();},
            [&]{return animation::publishedBinding.load()==lease&&tw_player_native::publicSession.load()==session;});
    };
    if(!partner_velocity::Prepare(base))return start_report::Refused(__LINE__);
    // An unrecognized controller layout only disables target attribution.
    partner_head::targetVerified=std::all_of(retail::partner_look::Pins.begin(),retail::partner_look::Pins.end(),
        [base](auto pin){return pin_match::Matches(base,pin);});
    namespace post = retail::partner_post_anim;
    if(!pin_match::Matches(base,post::DeltaInput)||!pin_match::Matches(base,post::LandingInput))
        return start_report::Refused(__LINE__);
    post_anim_velocity::assign=reinterpret_cast<post_anim_velocity::Stock>(base+retail::controllerVelocity);
    post_anim_velocity::ownsPartnerController=[](std::uintptr_t controller){
        return motion_guard::Owns(controller,[]{return native_join::shared.actorAllowed.load();});
    };
    melee_trace::Prepare(base,withPractice,imageHash);
    if(!r21_combat_coordinator::Install(base,withPractice))return start_report::Refused(__LINE__);
    if(!rendered_native::Prepare(base,withPractice,[](std::uintptr_t rva,auto callback,auto& original){return Hook(rva,callback,original);}))return start_report::Refused(__LINE__);
    if(!r21_enemy_evaluation::Prepare(base,[](std::uintptr_t rva,auto callback,auto& original){return Hook(rva,callback,original);}))return start_report::Refused(__LINE__);
    if(!player_fire_flame::Verify(base)||!Hook(player_fire_flame::PhysicalAdd,&player_fire_flame::PhysicalHook,player_fire_flame::stockPhysical)||
       !enemies::Matches(base,enemy_shots::EmitSite)||
       !Hook(enemy_shots::EmitSite.rva,&enemy_shots::Emit,enemy_shots::stockEmit)||!player_throw_arrow::Install(base)||
       !player_throw_mine::Install(base)||!player_shot_surface::Install(base)||
       !breakables::native::Install(base)||!doors::native::Install(base))return start_report::Refused(__LINE__);
    shared_pause::native::Install(base); // Without it one player still stops his own game.
    if(downed_watch::journal.enabled)posture_trace::native::Install(base); // Diagnostic: may stay off.
    world_resources::native::processLookup=[](std::uint64_t id){return peer_death_damage::Resolve(gameBase,id);};
    world_resources::native::enemyLookup=[](std::uint64_t id,world_resources::loot::Enemy& enemy){
        nr_enemy::View row;
        if(!enemies::book.TryLocal(id,row))return false;
        if(row.key&&row.key.id==id&&row.key.run==world_resources::book.World().start)
            enemy={row.key.spawner,row.key.occurrence};
        return true;
    };
    world_resources::native::generationLookup=[](std::uint64_t spawner,unsigned occurrence,std::uint64_t& hostId)->unsigned{
        const auto row=enemies::book.TryTrialView(spawner,static_cast<std::uint16_t>(occurrence));
        if(!row.key||row.key.run!=world_resources::book.World().start)return 0;
        hostId=row.key.id;return row.observedHostGeneration;
    };
    if(!world_resources::native::Install(base,player_throw_mine::stockPickup,player_throw_mine::stockRetire))
        return start_report::Refused(__LINE__);
    enemy_wound_native::selectedLethalJoint=guest_combat::SelectedLethalJoint;
    const unsigned injury=enemy_wound_native::Install(base)?static_cast<unsigned>(enemy_wounds::Feature::Injury):0u;
    const unsigned blood=enemy_wound_surface::Ready()?static_cast<unsigned>(enemy_wounds::Feature::Blood):0u;
    enemy_wounds::EnableCapture(injury|blood);
    if(injury&&blood&&encounter_spawn::Verify(base)&&std::all_of(retail::hit_visual::Pins.begin(),retail::hit_visual::Pins.end(),
            [base](auto pin){return pin_match::Matches(base,pin);})&&
       Hook(0x11a0280,&player_shot_surface::BulletVictimHook,player_shot_surface::bulletVictim)&&
       Hook(0x1643230,&player_shot_surface::SubmitRayHook,player_shot_surface::submitRay)&&
       Hook(0x38a260,&hit_visuals::mask::Hook,hit_visuals::mask::original))
        hit_visuals::available=true;
    player_fire_twelve_weeks::projectileGuardInstalled=true;
    if(!prone_query::Prepare(base,[](std::uintptr_t rva,auto fn,auto& stock){return Hook(rva,fn,stock);}))return start_report::Refused(__LINE__);
    if(!coop_revive_target::Prepare([](std::uintptr_t rva,auto fn,auto& stock){return Hook(rva,fn,stock);}))return start_report::Refused(__LINE__);
    if(!coop_death_native::Install(base))return start_report::Refused(__LINE__);
    if(!Hook(retail::inventory_event::Add.rva,&partner_item::InventoryAddEntry,partner_item::OriginalInventoryAdd))
        return start_report::Refused(__LINE__);
    if(!Hook(coop_revive_outcome::DispatchRva,&partner_item::ItemEventEntry,coop_revive_outcome::original))return start_report::Refused(__LINE__);
    enemies::refuseSignedPatientContact=[](std::uintptr_t victim,std::uint64_t now){
        if(!coop_revive_health::PatientContactTarget(victim,now))return false;
        ++coop_revive_health::signedPatientContacts;
        return true;
    };
    actors::partnerMode=&coop_revive_health::PartnerMode;
    coop_revive_game::available=true;
    if(!withPractice){
        for(const auto& pin:victim_roots::Pins)if(!RangePinned({pin.rva,pin.length,pin.fingerprint,pin.name}))return start_report::Refused(__LINE__);
        assaultEventLayout=std::all_of(assault_waves::DeathEventPins.begin(),assault_waves::DeathEventPins.end(),[&](const auto& p){return enemies::Matches(base,p);});
        if(!scoreboard::Install(base))return start_report::Refused(__LINE__);
        encounter_join::EnemyBook::scoreDeath=[](std::uint64_t host,std::uint64_t guest,const nr_enemy::Key& key,bool mirrored){
            std::optional<scoreboard::Seat> killer;
            if(mirrored)killer=scoreboard::Seat::Guest;
            scoreboard::ledger.Enemy({host,guest,key.run,key.encounter},{key.spawner,key.id,key.occurrence},killer,true);
        };
        const auto prepareDodgeCredit=[&]{
            for(const auto& pin:dodge_challenge::Pins)if(!enemies::Matches(base,pin))return start_report::Refused(__LINE__);
            dodge_challenge::originalWrite=reinterpret_cast<dodge_challenge::Write>(base+dodge_challenge::Pins[2].rva);
            dodge_challenge::originalLookup=reinterpret_cast<dodge_challenge::Lookup>(base+dodge_challenge::Pins[4].rva);
            for(const unsigned site:{0u,1u})if(MH_CreateCallHook(reinterpret_cast<void*>(base+dodge_challenge::Pins[site].rva),
                reinterpret_cast<void*>(dodge_challenge::originalWrite),reinterpret_cast<void*>(&WriteDodgeCount))!=MH_OK)return start_report::Refused(__LINE__);
            return MH_CreateCallHook(reinterpret_cast<void*>(base+dodge_challenge::Pins[3].rva),reinterpret_cast<void*>(dodge_challenge::originalLookup),
                reinterpret_cast<void*>(&dodge_challenge::Field))==MH_OK;
        };
        dodge_challenge::installed=prepareDodgeCredit();
        if(!RangePinned({0x1e8e960,48,0xa1804b7a7697952cULL,"banner cipher"})||!RangePinned({0x1ffd540,48,0xa448c41411403283ULL,"outcome integer"})||
           !Hook(0x1e8e960,&BannerCipher,originalBannerCipher)||!Hook(0x1ffd540,&OutcomeInt,originalOutcomeInt))return start_report::Refused(__LINE__);
        if(!Hook(coop_revive_interact::SetVisible,&partner_hud::SetVisible,partner_hud::originalVisible))
            return start_report::Refused(__LINE__);
        if(!Hook(assault_clock::retail::SchemaSite,&assault_director::script::ResolveManager,assault_director::script::originalResolve)||
           !Hook(assault_waves::SendEvent.rva,&HudEvent,originalHudEvent)||
           !Hook(assault_clock::retail::TickSite,&AssaultTimerTick,assault_clock::retail::original))return start_report::Refused(__LINE__);
        // The first two hooks install and answer the script's question. Practice has neither.
        {std::lock_guard lock(nj::shared.mutex);nj::shared.hostRunWait=true;}
        if(!enemy_shots::Verify(base)||!enemy_shots::replay.Prepare()||
           !human_fire::Prepare(base,[](std::uintptr_t rva,auto callback,auto& original){return Hook(rva,callback,original);})||!human_cover::Prepare(base)||!enemy_detail::Prepare(base)||
           !Hook(enemy_shots::AttemptSite.rva,&enemy_shots::Attempt,enemy_shots::stockAttempt))return start_report::Refused(__LINE__);
        guest_combat::localEnemyBullet=&enemy_shots::LocalCollision;
        if(!enemy_weapons::Verify(base)||!Hook(enemy_weapons::SwitchMethod.rva,&enemy_weapons::Select,enemy_weapons::stockSwitch))return start_report::Refused(__LINE__);
        const auto& clipPin=r23_enemy_clip_checks::Pins[5];
        if(RangePinned({clipPin.rva,clipPin.length,clipPin.fingerprint,clipPin.name}))
            player_dodge::pairHasClip=reinterpret_cast<player_dodge::PairHasClip>(base+clipPin.rva);
        if(!bystander::clips::Verify(base)||!bystander::combat::Prepare(base))return start_report::Refused(__LINE__);
        bystander::losingCopy=&bystander::native::LosingCopy;
        bystander::returnBodyAlive=&bystander::native::ReturnBodyAlive;
        r97_players::performerDemand.store(&bystander::native::PerformerFor);
    player_dodge::returnSurvivor=&bystander::native::ReturnCopyFromNative;
    player_dodge::survivingClip=[](void* context,const player_dodge::Pair& p,const player_dodge::Action& a,std::uint64_t& clip,float& phase){
        using namespace bystander::native;
        namespace mem=native_join::native;
        if(!a.instance||pd::StageController(p.attacker,p.attackerBody)!=a)return start_report::Refused(__LINE__);
        std::array<mem::Handle,4> roles{};
        if(!mem::Read(a.instance+0x1108,roles)||!vr::SameHandle(roles[0],p.attacker.handle)||
           !(vr::NoActor(roles[1])||vr::SameHandle(roles[1],p.defender.handle))||!vr::NoActor(roles[2])||!vr::NoActor(roles[3]))return start_report::Refused(__LINE__);
        clip=ExitClip(p.attacker,p.attackerBody,a,0);
        const auto sample=clip?bystander::clips::Script{mem::game,context}.CurrentPhase(p.attacker.id,clip):std::nullopt;
        if(!sample||pd::StageController(p.attacker,p.attackerBody)!=a)return start_report::Refused(__LINE__);
        phase=*sample;return true;
    };
        bystander::scopeLive=[](std::uint64_t scope){return scope==enemies::scopeVersion.load()&&enemies::worldActive&&nj::shared.actorAllowed&&!actors::departing;};
        bystander::returnCopyFromNative=[](std::uintptr_t body,const finisher_release::Stream& stream){
            bystander::native::ReturnCopyFromNative(enemies::scopeVersion.load(),body,&stream);
        };
        if(!VerifyPlayerMeleeParticipants(base)||!VerifyPlayerDodge(base)||!victim_roots::Prepare(base)||!player_dodge::Prepare(base,imageHash)||!player_feedback::Prepare(base))return start_report::Refused(__LINE__);
        if(!partner_grab_prompt::Prepare(base)||!stunned_runner_prompt::Prepare(base))return start_report::Refused(__LINE__);
        if(obs::enabled.load())clicker_reaction::native_stun::ObserveRequests(base);
        if(!grapple_rescue::PrepareInput(base))return start_report::Refused(__LINE__);
        bystander::native::rescueGrabEnd=&grapple_rescue::GuestGrabEnd;
        bystander::native::rescuePresenting=&grapple_rescue::OwnsPair;
        grapple_rescue::ownerSync=&grapple_rescue::AllowSync;
        grapple_rescue::physicalMeleeSample=&stunned_runner_prompt::PhysicalMeleeSample;
        player_dodge::signedClickerInput=&bystander::native::ReceivedClickerMove;
    }
    if(!r24_enemy_events::Prepare(base))return start_report::Refused(__LINE__);
    if(!r25_defender_snapshot::Prepare(base))return start_report::Refused(__LINE__);
    if(!r25_partner_probe::Prepare(base))return start_report::Refused(__LINE__);
    const bool recordInput=camera_history::enabled||downed_watch::journal.enabled;
    const bool inputReady=game_input::Prepare(base,recordInput,voice_wheel::native::Prepare(base));
    if(!inputReady)voice_wheel::native::available=false; // The mouse would turn the camera too.
    if(!r26_melee_camera::Prepare(base)||!camera_history::Prepare(base)||(recordInput&&!inputReady)||
       (trace_options::wave&&!run_gear::Prepare(base)))return start_report::Refused(__LINE__);
    if(!r22_enemy_candidates::Prepare(base,withPractice))return start_report::Refused(__LINE__);
    if(withPractice&&!r23_enemy_clip_checks::Prepare(base))return start_report::Refused(__LINE__);
    if((withPractice||search_capture::rescue)&&!r24_enemy_leaves::Prepare(base))return start_report::Refused(__LINE__);
    speech::Prepare(base); // An unavailable observer must not disable rescue.
    if(!rescue_capture_native::Prepare(base))return start_report::Refused(__LINE__);
    if(!Hook(offGuard.rva,&r20_off_guard::Eligibility,r20_off_guard::original))return start_report::Refused(__LINE__);
    if(!RangePinned({0xe08ccf,33,0x038b23f84698e3afULL,"landing selection"})||!RangePinned({0xe093e9,177,0x5e6a54e9778274f5ULL,"landing continuation"}))return start_report::Refused(__LINE__);
    if(!player_progress::Prepare(base,actors::registeringActor))return start_report::Refused(__LINE__);
    NrLandingWithoutAnimation=reinterpret_cast<void*>(base+0xe093e9);
    if(MH_CreateHook(reinterpret_cast<void*>(base+0xe08ce4),reinterpret_cast<void*>(&NrLandingSelectionEntry),&NrOriginalLandingCheck)!=MH_OK)return start_report::Refused(__LINE__);
    finisher_presentation::watchHitReaction=[](std::uint64_t body){
        const auto link=enemies::CurrentLink();const auto now=GetTickCount64();
        const auto actor=guest_combat::Identify(body);std::uintptr_t component{};
        if(!link.Fresh(now)||!actor.id||!actor.Matches(body)||!native_join::native::Read(body+0x610,component))
            return finisher_presentation::Entry{};
        return finisher_presentation::ledger.ReactionWatch(component,actor.handle.slot,actor.handle.generation,now,guest_combat::Scope(link));
    };
    guest_combat::observeReplicaLethalStep=&enemies::ObserveReplicaLethalStep;
    guest_combat::rescueOwnsSet=&grapple_rescue::OwnsHealthSet;
    if(!r15_audio::Install(base)||!enemies::Install(base)||!guest_combat::Install(base)||!practice::Install(base)||!r97_look::SetGate(practice::original,&enemies::WaitForLook))return start_report::Refused(__LINE__);
    if(bite_down::enabled){
        if(!bite_down::quiet.Prepare())return start_report::Refused(__LINE__);
        bite_down::issuer=[]()->std::uint64_t{
            const auto* f=player_feedback::activeAction.Current();
            return f?f->action:0;
        };
    }
    if(paired_kill::native::enabled||bite_down::enabled)paired_kill::native::Install(base);
    if(bite_down::enabled&&!(paired_kill::installed.load()&2u))return start_report::Refused(__LINE__);
    r97_players::InstallFrames(base);
    r97_players::BindFrameSeats(&animation::CurrentSeat);
    practice::dispatchStock=&player_feedback::personal::Dispatch<&player_feedback::screen::Dispatch<&partner_melee_camera::Dispatch<&r97_look::Dispatch>>>;
    Native seed{},symbol{},broadcast{};FirstHubFn first{};StoreHubFn store{};
    originalFrameCall=reinterpret_cast<decltype(originalFrameCall)>(gameBase+retail::frameCallee);
    originalName=reinterpret_cast<NameFn>(gameBase+retail::nameCallee);
    originalAssist=reinterpret_cast<AssistFn>(gameBase+retail::cameraAssist);
    originalAdd=reinterpret_cast<LinkFn>(gameBase+retail::addListener);
    StandalonePromptSkip=reinterpret_cast<void*>(gameBase+retail::promptSkip);
    StandaloneActorLookupNext=reinterpret_cast<void*>(gameBase+retail::actorLookupNext);
    StandaloneLayerQueryFalse=reinterpret_cast<void*>(gameBase+retail::layerQueryFalse);
    hud::originalFirstChild=reinterpret_cast<hud::FirstChild>(gameBase+retail::widgetFirstChild);
    hud::originalQuery=reinterpret_cast<hud::CameraQuery>(gameBase+retail::cameraHudQuery);
    spores::nameSource=[](spores::Id body,spores::Event& e){
        const auto actor=guest_combat::Identify(body);
        victim_roots::Action move{};
        if(!actor.id||!actor.Matches(body))return;
        e.owner=actor.id;
        if(victim_roots::ReadCurrent(actor,body,move))e.serial=move.name;
    };
    spores::allowDirect=&enemies::cloud_native::Direct;
    if(!Hook(retail::worldCloud,&enemies::cloud_native::World,enemies::cloud_native::world)||
       !Hook(retail::startCloud,&enemies::cloud_native::Start,enemies::cloud_native::start))return start_report::Refused(__LINE__);
    if(!Hook(retail::killProcessTree, &failed_board::retirement::KillTree,
        failed_board::retirement::originalKillTree))return start_report::Refused(__LINE__);
    hud::originalCleanup=reinterpret_cast<decltype(hud::originalCleanup)>(gameBase+retail::hudCleanup);
    namespace scoreRetire = failed_board::retirement;
    scoreRetire::originalPlayerDestroy = reinterpret_cast<decltype(scoreRetire::originalPlayerDestroy)>(gameBase+retail::playerDestroy);
    if (MH_CreateCallHook(reinterpret_cast<void*>(gameBase+retail::playerDestroyCall),
        reinterpret_cast<void*>(scoreRetire::originalPlayerDestroy), reinterpret_cast<void*>(&scoreRetire::DestroyPlayer)) != MH_OK)
        return start_report::Refused(__LINE__);
    NR_SelectPinnedScoreHud(reinterpret_cast<void*>(gameBase+retail::hudCleanup));
    const bool hudHook = Hook(retail::hudCleanup, &scoreRetire::CleanupHud, scoreRetire::originalHudCleanup);
    NR_SelectPinnedScoreHud(nullptr);
    if (!hudHook) return start_report::Refused(__LINE__);
    navigation::originalBuddy=reinterpret_cast<navigation::Update>(gameBase+retail::buddyPathUpdate);
    navigation::originalPlayer=reinterpret_cast<navigation::Update>(gameBase+retail::playerPathUpdate);
    if(MH_CreateHook(reinterpret_cast<void*>(gameBase+retail::promptDispatch),reinterpret_cast<void*>(&StandalonePromptDispatch),&StandalonePromptResume)!=MH_OK||
       MH_CreateHook(reinterpret_cast<void*>(gameBase+retail::actorLookupCompare),reinterpret_cast<void*>(&StandaloneCheckActorEntry),&StandaloneActorLookupResume)!=MH_OK||
       MH_CreateHook(reinterpret_cast<void*>(gameBase+retail::layerPlaybackDispatch),reinterpret_cast<void*>(&StandaloneCheckLayerPlayback),&StandaloneLayerPlaybackResume)!=MH_OK||
       MH_CreateCallHook(reinterpret_cast<void*>(gameBase+retail::widgetFirstChildCall),reinterpret_cast<void*>(hud::originalFirstChild),reinterpret_cast<void*>(&hud::FirstChildIfPresent))!=MH_OK||
       MH_CreateCallHook(reinterpret_cast<void*>(gameBase+retail::buddyPathUpdateCall),reinterpret_cast<void*>(navigation::originalBuddy),reinterpret_cast<void*>(&navigation::UpdateBuddy))!=MH_OK||
       MH_CreateCallHook(reinterpret_cast<void*>(gameBase+retail::playerPathUpdateCall),reinterpret_cast<void*>(navigation::originalPlayer),reinterpret_cast<void*>(&navigation::UpdatePlayer))!=MH_OK||
       MH_CreateCallHook(reinterpret_cast<void*>(gameBase+retail::cameraHudQueryCall),reinterpret_cast<void*>(hud::originalQuery),reinterpret_cast<void*>(&hud::CameraQueryIfPresent))!=MH_OK||
       MH_CreateCallHook(reinterpret_cast<void*>(gameBase+retail::conditionalHudCleanupCall),reinterpret_cast<void*>(hud::originalCleanup),reinterpret_cast<void*>(&failed_board::ObserveHudCleanup<&hud::CleanupIfLocalPlayerGone>))!=MH_OK||
       !Hook(retail::attachments,&animation::Attachments,animation::original)||
       MH_CreateCallHook(reinterpret_cast<void*>(gameBase+retail::frameCall),reinterpret_cast<void*>(originalFrameCall),reinterpret_cast<void*>(&GameFrame))!=MH_OK||
       MH_CreateCallHook(reinterpret_cast<void*>(gameBase+retail::nameCall),reinterpret_cast<void*>(originalName),reinterpret_cast<void*>(&PlayerName))!=MH_OK||
       MH_CreateCallHook(reinterpret_cast<void*>(gameBase+retail::initNameCall),reinterpret_cast<void*>(originalName),reinterpret_cast<void*>(&PlayerInitName))!=MH_OK||
       MH_CreateCallHook(reinterpret_cast<void*>(gameBase+retail::assistCall),reinterpret_cast<void*>(originalAssist),reinterpret_cast<void*>(&Assist))!=MH_OK||
       MH_CreateCallHook(reinterpret_cast<void*>(gameBase+retail::addListenerCall),reinterpret_cast<void*>(originalAdd),reinterpret_cast<void*>(&LinkListener))!=MH_OK||
       !Hook(retail::removeListener,&UnlinkListener,originalRemove)||!Hook(retail::pickCamera,&Pick,originalPick)||
       !Hook(nj::pin::NewRunPage.rva,&Page,originalPage)||!Hook(nj::pin::NewRunStep.rva,&Step,originalStep)||
       !Hook(start_boundary::SetterRva,&RunInfo,originalSetter)||!Hook(settings_pin::SeedNative.rva,&SeedHook,seed)||
       !Hook(encounter_start_pin::CurrentSymbol.rva,&Symbol,symbol)||!Hook(encounter_start_pin::Send.rva,&Broadcast,broadcast)||
       !Hook(PotentialMeleeTarget.rva,&MeleeTarget<false>,originalPotentialTarget)||!Hook(CurrentMeleeTarget.rva,&MeleeTarget<true>,originalCurrentTarget)||
       !Hook(0x104ce50,&ChooseFirstHub,first)||!Hook(0x104be10,&StorePairedHub,store))return start_report::Refused(__LINE__);
    originalFirstHub=first;originalStoreHub=store;originalSymbol=symbol;originalBroadcast=broadcast;originalSeed=seed;
    nj::ui::pageFunction=originalPage;
    nj::ui::startHostPage=&Page;
    nj::ui::readJoinDifficulty=[](std::uint64_t ticket,nj::lobby_difficulty::Values& out){
        std::lock_guard lock(nj::shared.mutex);
        const auto& flow=nj::shared.flow;
        if(!flow.Confirming()||flow.Attempt()!=ticket)return start_report::Refused(__LINE__);
        if(flow.Early()){
            // The signed values are applied again when this game creates the run.
            const auto& go=nj::shared.preRun.link.departure;
            if(!go.Valid())return start_report::Refused(__LINE__);
            out=go.difficulty;return true;
        }
        const auto rules=activeRules.load();
        const auto board=nj::network.PendingBoard();
        if(!rules||!board||!nj::shared.rulesMatch||RulesId(*rules)!=nj::shared.other.rules)return start_report::Refused(__LINE__);
        return nj::lobby_difficulty::FromHost(nj::shared.hostType,rules.get(),&board->settings,out);
    };
    return true;
}
#include "session.inl"
// Evidence for a refused binding: the refusing line, the last pin range that
// failed, its page protection, live bytes against the exe file, and the ASIs loaded.
inline std::string RefusedState(std::uintptr_t base){
    std::vector<std::wstring> loaded;
    std::ostringstream out;
    const auto& audit=pin_audit::worker;
    const auto rva=audit.failure.name?audit.failure.rva:start_report::pinRva.load();
    const auto length=audit.failure.name?audit.failure.size:static_cast<std::size_t>(start_report::pinLength.load());
    out<<"{\"build\":\"" NR_STANDALONE_BUILD "\",\"state\":\"retail_binding_refused\",\"nativeGameplayValidated\":false,\"refusedAtLine\":"
       <<start_report::refusedLine.load()<<",\"pinRva\":"<<rva<<",\"pinLength\":"<<length;
    if(const auto& failure=grapple_rescue::search::registration;failure.failure)
        out<<",\"rescueGuardRefusal\":"<<std::quoted(failure.failure)
           <<",\"rescueGuardSite\":"<<std::quoted(failure.site);
    if(audit.failure.name)
        out<<",\"pinName\":"<<std::quoted(audit.failure.name)<<",\"expectedHash\":"<<audit.failure.expected
           <<",\"observedHash\":"<<audit.observed;
    audit.Status(out);
    std::array<std::uint8_t,64> live{},file{};
    const auto count=static_cast<std::size_t>((std::min<std::uintptr_t>)(length?length:live.size(),live.size()));
    SIZE_T copied{};
    MEMORY_BASIC_INFORMATION page{};
    const bool liveOk=rva&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(base+rva),live.data(),count,&copied)&&copied==count;
    if(rva&&VirtualQuery(reinterpret_cast<const void*>(base+rva),&page,sizeof(page)))out<<",\"protect\":"<<page.Protect;
    const auto prefix=audit.Disk(rva,count);
    const bool fileOk=rva && prefix.size()==count;
    if(fileOk)std::copy(prefix.begin(),prefix.end(),file.begin());
    const auto hex=[&](const std::array<std::uint8_t,64>& bytes){
        std::ostringstream h;h<<std::hex<<std::setfill('0');
        for(std::size_t i=0;i<count;++i)h<<std::setw(2)<<unsigned(bytes[i]);
        return h.str();
    };
    if(liveOk)out<<",\"live\":\""<<hex(live)<<"\"";
    if(fileOk)out<<",\"file\":\""<<hex(file)<<"\"";
    if(liveOk&&fileOk)out<<",\"firstDiff\":"<<start_report::FirstDiff(std::span(live).first(count),std::span(file).first(count));
    out<<",\"asi\":[";
    std::array<HMODULE,1024> modules{};DWORD needed{};
    if(K32EnumProcessModules(GetCurrentProcess(),modules.data(),static_cast<DWORD>(sizeof(modules)),&needed)){
        bool first=true;
        for(std::size_t i=0;i<(std::min<std::size_t>)(needed/sizeof(HMODULE),modules.size());++i){
            wchar_t name[MAX_PATH]{};
            const auto n=K32GetModuleBaseNameW(GetCurrentProcess(),modules[i],name,MAX_PATH);
            if(n<5||_wcsicmp(name+n-4,L".asi"))continue;
            loaded.emplace_back(name,n);
            std::string ascii;
            for(DWORD c=0;c<n;++c)ascii.push_back(name[c]>=32&&name[c]<127&&name[c]!=L'"'&&name[c]!=0x5c?static_cast<char>(name[c]):'?');
            out<<(first?"":",")<<"\""<<ascii<<"\"";first=false;
        }
    }
    out<<"]}";
    const bool changed=(audit.failure.name&&audit.observed!=audit.failure.expected)||
        (liveOk&&fileOk&&!std::equal(live.begin(),live.begin()+count,file.begin()));
    blocked_notice::Show(changed?blocked_notice::Why::Changed:blocked_notice::Why::Unknown,loaded);
    return out.str();
}
DWORD WINAPI RunWorker(void* module) {
    try {
        // Helper programs in the game folder load every ASI too; they must not run the plugin or write its files.
        const auto game=GetModuleHandleW(nullptr);
        const auto exe=boundary_support::ModulePath(game);
        if(!start_report::HostIsGame(exe))return 0;
        gameBase=reinterpret_cast<std::uintptr_t>(game);
        pin_audit::StartupResources releaseStartup;
        const bool snapshotOk=pin_audit::worker.Snapshot(gameBase);
        const auto gameDir=std::filesystem::path(exe).parent_path();
        const auto folder=recording::Directory(gameDir);
        const snapshots::Owner launch{GetCurrentProcessId(),freeze::Birth(GetCurrentProcess())};
        snapshotPrefix=snapshots::Prefix(launch);
        statusPath=launchStatusPath=snapshots::Named(folder,"NoReturnCoop.status",launch);
        speechPath=snapshots::Named(folder,"NoReturnCoop.rescue-speech",launch);
        movementPath=snapshots::Named(folder,"NoReturnCoop.movement",launch);
        const auto iniPath=coop_profile::ReadPath(gameDir);
        const auto* section=coop_profile::Section(iniPath.c_str());
        tw_player_root_commit::ReadCopyPassOption(iniPath.c_str());
        player_dodge::bystanderSignedOrder.store(GetPrivateProfileIntW(section,L"BystanderSignedOrder",1,
            iniPath.c_str())!=0);
        std::ifstream encounterIni(gameDir/L"NoReturnCoopEncounters.ini",std::ios::binary);
        encounter_scaling::configured=encounter_scaling::Parse(encounterIni);
        engaged::enabled=GetPrivateProfileIntW(section,L"EngagedNoInterrupt",1,iniPath.c_str())!=0;
        voice_wheel::native::key=GetPrivateProfileIntW(section,L"VoiceWheelKey",'O',iniPath.c_str()); // 0 turns the wheel off.
        engaged::reactionGate=&engaged::Reaction;
        engaged::selectionGate=&engaged::Selection;
        speech::soloRecord=&solo_rescue::NativeSpeech;
        rescue_camera_trace::soloSample=&solo_rescue::NativeCamera;
        player_dodge::soloBirth=&solo_rescue::Birth;
        human_melee_trace::actionBirth=&victim_roots::RecordContestBirth;
        victim_roots::ownsLosingPlayerStage=&player_dodge::OwnsLosingStage;
        guest_combat::terminalGuestDispatch=&lethal_blow::HostShot;
        terminal_finisher::probePhysical=[](std::uintptr_t body,std::uint64_t id,terminal_finisher::PhysicalWitness* witness){
            return enemies::FinisherPhysical(peer_death_damage::Identify(body,id),witness);
        };
        terminal_finisher::observePhysicalInput=&enemies::ObserveReturnedPhysicalInput;
        partner_velocity::encounterFor=[](std::uint64_t host,std::uint64_t guest,std::uint64_t run)->std::uint64_t{
            const auto link=enemies::CurrentLink();
            return link.Fresh(GetTickCount64())&&link.hostBoot==host&&link.joinBoot==guest&&link.run==run?link.encounter:0;
        };
        ReadCombatOptions(iniPath);
        wchar_t traversalMode[24]{};
        GetPrivateProfileStringW(section,L"PartnerTraversalRoot",L"legacy",traversalMode,static_cast<DWORD>(std::size(traversalMode)),iniPath.c_str());
        wchar_t rootMode[24]{}, pairMode[24]{};
        GetPrivateProfileStringW(section,L"PartnerRoot",L"",rootMode,static_cast<DWORD>(std::size(rootMode)),iniPath.c_str());
        GetPrivateProfileStringW(section,L"SignedPairPlayback",L"native",pairMode,static_cast<DWORD>(std::size(pairMode)),iniPath.c_str());
        playback_options::Configure(pairMode,rootMode,traversalMode);
        bystander::native::rescueReferenceCurrent=&grapple_rescue::ReferenceCastCurrent;
        playback_options::referenceHold.store(&bystander::native::ReferenceHolds);
        player_traversal::mode.store(playback_options::ownerRoot ? player_traversal::Mode::Owner : player_traversal::Mode::Legacy);

        doors::enabled=GetPrivateProfileIntW(section,L"DoorSync",1,iniPath.c_str())!=0;
        chains::enabled=GetPrivateProfileIntW(section,L"ChainRelease",1,iniPath.c_str())!=0;
        partner_input::prefix=folder/(L"NoReturnCoop.partner-input."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(freeze::Birth(GetCurrentProcess())));
        ConfigureDiagnosticTraces(iniPath.c_str());
        if(partner_input::enabled)motion_journal::Start(partner_input::prefix.wstring()+L".motion.bin");
        finisher_victim::enabled=GetPrivateProfileIntW(section,L"FinisherVictimHold",0,iniPath.c_str())==1;
        finisher_release::enabled=GetPrivateProfileIntW(section,L"FinisherReleaseBlend",1,iniPath.c_str())==1;
        if(finisher_victim::enabled)r97_players::BindFinisherVictim(&bystander::native::DrawHeldVictim);
        prototype_decisions::bundle=(playback_options::ownerRoot?1u:0u)|(playback_options::reference?2u:0u)|
            (enemies::requestHostMotion.load()?8u:enemies::copyMotion==ordinary_locator::CopyMotion::Puppet?4u:0u);
        constexpr std::array types{L"Runner",L"Stalker",L"Clicker",L"Shambler",L"Bloater"};
        for(unsigned i=0;i<types.size();++i){
            const unsigned value=GetPrivateProfileIntW(section,types[i],0,iniPath.c_str());
            if(value>wave_spawns::Capacity){wave_test::invalidConfiguration=true;break;}
            wave_test::configured[i]=static_cast<std::uint8_t>(value);
        }
        if(!wave_test::Valid(wave_test::configured))wave_test::invalidConfiguration=true;
        if(wave_test::invalidConfiguration)wave_test::configured={};
        bystander::readAttackOption=[]{
            const auto ini=coop_profile::ReadPath(statusPath.parent_path().parent_path().parent_path());
            return GetPrivateProfileIntW(coop_profile::Section(ini.c_str()),L"BystanderPlayerAttacks",0,ini.c_str())!=0;
        };
        bystander::requestedPlayerAttacks.store(bystander::readAttackOption(),std::memory_order_relaxed);
        // Hold the same disk image read-only while hashing it and resolving pin RVAs.
        const bool diskOk=pin_audit::worker.OpenDisk(exe.c_str());
        const auto imageHash=boundary_support::FileHash(exe);
        if(imageHash!=retail::gameHash){State("unsupported_game");blocked_notice::Show(blocked_notice::Why::OtherGame,{});return 0;}
        if(!snapshotOk||!diskOk){State("retail_pin_image_unavailable");return 0;}
        pin_audit::BeginChecks();
        const bool traceShield=recording::options(L"TraceHumanShield");
        shield_trace::StartChecks(gameBase);
        hostage_release::Verify(gameBase);
        std::string pluginHash;
        try {
            pluginHash=boundary_support::FileHash(boundary_support::ModulePath(static_cast<HMODULE>(module)));
            if(recording::options(L"TraceMelee")&&std::filesystem::path(exe).filename()==L"tlou-ii.exe")
                melee_trace::Start(folder,gameBase,imageHash,pluginHash,iniPath);
        }catch(const std::exception&){melee_trace::initError=ERROR_NOT_ENOUGH_MEMORY;}
        // File presence also covers competing ASIs that the loader has not initialized yet.
        for(const auto* conflict:{L"T2R.ModClient.asi",L"NoReturnOnline.asi",L"NoReturnEncounterJoin.asi",L"CoopControl.asi",L"T2R.OnlineCoop.asi"}) {
            const auto blocked=[&]{State("use_standalone_game_profile");blocked_notice::Show(blocked_notice::Why::Conflict,{conflict});};
            if(GetModuleHandleW(conflict)){blocked();return 0;}
            for(const auto* dir:{L"",L"scripts",L"plugins",L"update"})
                if(std::filesystem::exists(gameDir/dir/conflict)){blocked();return 0;}
        }
        reports::MenuLifetime reportLifetime;
        const bool upload=reports::Configured(iniPath);
        const bool capture=recording::options.Freeze()||upload;
        if(capture){
            try {
                if(const auto retail=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr))){
                    const auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(retail);
                    fault_memory::Arm(retail,reinterpret_cast<const IMAGE_NT_HEADERS*>(retail+dos->e_lfanew)->OptionalHeader.SizeOfImage);
                }
                if(!reports::StartCapture(launch.birth,imageHash,pluginHash,upload))
                    OutputDebugStringW(L"No Return public capture unavailable");
            }catch(...){OutputDebugStringW(L"No Return report channel unavailable");}
            // Never start an older helper left in the game root.
            const auto captureError=freeze::Start(folder,gameDir/L"NoReturnCoop"/freeze::HelperName,static_cast<HMODULE>(module));
            if(captureError)host_hang::watchdog.WorkerError(captureError);
        }else{
            exit_receipt::Open(folder/(freeze::Stem(launch.pid,launch.birth)+L".exit.bin"),launch.pid,launch.birth,true);
        }

        WSADATA sockets{};
        if(WSAStartup(MAKEWORD(2,2),&sockets)){State("winsock_failed");return 0;}
        const auto marker=gameDir/L"NoReturnCoop.practice";
        std::ifstream profile(marker,std::ios::binary);std::string flag;std::getline(profile,flag);
        if(!flag.empty()&&flag.back()=='\r')flag.pop_back();
        const bool withPractice=flag=="gas-station-single-runner-v1"||flag=="gas-station-single-runner-r13";
        nj::practiceProfile=withPractice;
        boss_test::requested=withPractice?0:boss_test::Option(iniPath.c_str());
        nj::setup::enabled=nj::setup::Enabled(iniPath.c_str());
        nj::setup::lobby=nj::setup::Lobby(iniPath.c_str());
        nr_netsim::Configure(GetPrivateProfileIntW(section,L"NetDelayMs",0,iniPath.c_str()),
            GetPrivateProfileIntW(section,L"NetJitterMs",0,iniPath.c_str()),
            GetPrivateProfileIntW(section,L"NetLossPct",0,iniPath.c_str()));
        nj::join_observation::enabled=nj::setup::enabled&&recording::options(L"TraceJoinTransport");
        if(nj::setup::enabled)nj::setup::internetAllowed=GetPrivateProfileIntW(section,L"InternetJoin",1,iniPath.c_str())!=0;
        std::error_code packError;
        runner_approach::enabled.store(!withPractice && (std::filesystem::is_regular_file(
            gameDir/L"mods"/L"NoReturn-Coop-Jackson-One-Runner-v0.1.psarc",packError)||
            std::filesystem::is_regular_file(gameDir/L"mods"/L"NoReturn-Standalone-Jackson-One-Runner-v0.1.psarc",packError)),std::memory_order_relaxed);
        const auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(gameBase);
        const auto nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(gameBase+dos->e_lfanew);
        runner_trace::Configure(folder,nt->OptionalHeader.SizeOfImage,withPractice&&recording::options(L"TraceRunner"));
        join_flow::WindowConfig cfg;cfg.window=true;cfg.codeOff=true;cfg.host=true;cfg.bridgePort=28771;
        std::optional<Udp> transport;
        const auto* channel=reports::capture.load();
        if(!nj::network.Configure(cfg,channel&&channel->allowed.load()?&reports::CloseWindow:nullptr)){
            State("join_port_unavailable");return 0;
        }
        if(!nj::network.Idle()&&!nj::network.OpenListeners(transport,AnyAddress(static_cast<unsigned>(cfg.bridgePort)+1))){
            State("join_port_unavailable");return 0;
        }
        if(!Prepare(gameBase,withPractice,imageHash)){Save(RefusedState(gameBase));return 0;}
        if(!pin_audit::worker.Ready()){Save(RefusedState(gameBase));return 0;}
        std::jthread shieldWriter;
        if(traceShield&&!withPractice&&shield_trace::verified){
            try {
                shieldWriter=std::jthread(shield_trace::Serve,folder,launch.birth);
            }catch(...){shield_trace::ioError.store(ERROR_NOT_ENOUGH_MEMORY);}
        }
        partner_input::Writer incidentWriter;
        nj::ui::reportLabel=&MenuLabel;
        nj::ui::reportDispatch=&MenuDispatch;
        if(MH_EnableHook(MH_ALL_HOOKS)!=MH_OK){
            MH_DisableHook(MH_ALL_HOOKS);
            if(pin_audit::worker.racedAt){
                pin_audit::worker.WriteFailure(pin_audit::worker.racedAt-gameBase,pin_audit::worker.racedSize);
                Save(RefusedState(gameBase));
            }else State("hook_enable_failed");
            return 0;
        }
        pin_audit::EndChecks();
        pin_audit::worker.Enabled(GetTickCount64());
        guest_combat::WatchHealthWriters(gameBase);
        PublishMeleeTraceEnabled();
        nj::shared.menuHooks=true;nj::shared.prepared=true;nj::shared.ready=true;callbacksReady=true;
        reportLifetime.Start(folder,launch.birth,failed_board::returnSupported);
        if(!withPractice&&GetPrivateProfileIntW(section,L"UpdateCheck",1,iniPath.c_str())!=0)
            update::Start(update::Revision(NR_STANDALONE_BUILD),update::PublicKey,
                {boundary_support::ModulePath(static_cast<HMODULE>(module)),gameDir/L"NoReturnCoop"/L"update"});
        const bool internetEnabled=nj::setup::enabled?nj::setup::internetAllowed:GetPrivateProfileIntW(section,L"InternetJoin",1,
            iniPath.c_str())!=0;
        std::jthread faceWorker([gameDir](std::stop_token stop){r97_players::ServeFaceStreams(gameDir,stop);});
        const bool statusEnabled=recording::options.any&&LiveStatusSchedule::ReadOption(iniPath.c_str());
        if(!recording::options.any)State("ready");
        NetworkLoop(transport,cfg.bridgePort,internetEnabled,statusEnabled,shieldWriter);
        result_trace::Finish(faceWorker,"face worker");
    } catch(const std::exception&) {
        r21_combat_coordinator::admission.Clear();callbacksReady=false;State("standalone_runtime_error");
    }
    return 0;
}
}
BOOL APIENTRY DllMain(HMODULE self,DWORD reason,LPVOID) {
    if(reason==DLL_PROCESS_DETACH){
        standalone::reports::CloseWindow();
        standalone::melee_trace::Finish();
    }
    if(reason==DLL_PROCESS_ATTACH){
        DisableThreadLibraryCalls(self);
        if(const auto worker=CreateThread(nullptr,0,&standalone::RunWorker,self,0,nullptr))CloseHandle(worker);
    }
    return TRUE;
}
