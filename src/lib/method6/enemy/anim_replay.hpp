#pragma once
#include <span>
#include "../../../ordinary_binding.hpp"
#include "../../../ordinary_frame.hpp"
#include "../../../dog_jobs.hpp"
#include "../../../host_motion_timing_api.hpp"
// r44 enemy AnimCmdList replay prototype (Twelve Weeks' puppet animation, GPL-3.0, adapted to P1-owned zombies).
// P1: the census hook (anim_census.hpp) publishes each mapped original's translated list here (Publish); the network
//     thread sends the newest one per zombie at EnemyReplayHz (Sync::SendReplay, segmented_pose.hpp).
// P2: received lists are decoded, validated and stored per copy with P1's capture time on the copy's root-stream timeline
//     (Sync::ReceiveReplay). The mover hook permits replay only while the copy is driven by P1's stream and not owned
//     by a local paired interaction and only for the rig it saw (Permit / Deny). An ordinary swing keeps local contact. In
//     CreateAnimCmds the copy then draws P1's list at its root playback time instead of its own (TryReplay); otherwise its
//     own Method6 animation runs as before. Method6 keeps running underneath, so a release falls back to it.
// The animation job path takes no locks and allocates nothing: seqlocked copies, one lock-free game lookup per clip
// (LookupAnimExact 0x1351a30: hash probe of the global resource table), guarded reads and one guarded write.
// EnemyReplay=0 in NoReturnEncounterJoin.ini turns it off on that PC (both PCs need it on); EnemyReplayHumans=1 adds human
// enemies; EnemyReplayHz (10-60, default 30) is P1's send rate per zombie.
// The Join loop and mover refresh permission. A short clock or packet gap can redraw this mapping's last clean host pose;
// a hard release invalidates it. A different clip hierarchy is counted in clipOtherHierarchy.
// r46: drawnAt / Drawing (timeline rp = drew P1's list in the last 150 ms; r45 rp stayed 1 after a copy stopped being drawn).
// r56: every missing clip is logged with its game package (clip_miss_log.hpp); for the other player's character a missing
// clip no longer refuses the whole list (clip_fallback.hpp, PlayerClipFallback=0 in NoReturnEncounterJoin.ini restores the
// r55 refusal) and its player animation package is requested here through NoReturnOnline.
// r57: the other player's character follows Twelve Weeks: the owner's list replaces the copy's own CreateAnimCmds (no span
// limit, anim_census.hpp PlayerHook) and the last good list is held for up to 1.5 s when the newest cannot be drawn.
#include "anim_replay_core.hpp"
#include "clip_fallback.hpp"
#include "../../../human_layers.hpp"
#include "../../../infected_binding_trace.hpp"
#include "clip_miss_log.hpp"
#include "../../../limb_record.hpp"
#include "infected_clip_banks.hpp"
#include "infected_clip_journal.hpp"
#include "infected_pose_window.hpp"
#include "enemy_root_clock.hpp"
#include "human_replay.hpp"
#include "player_assets.hpp"
#include "player_face.hpp"
#include "player_frames.hpp"
#include "pose_snapshots.hpp"
#include <Windows.h>
#include <array>
#include <atomic>
#include <cstdio>
#include <string>
#include <vector>

namespace nr_replay {
namespace ib=::standalone::infected_binding;
inline constexpr unsigned Slots=34,Ring=8; // r52: 32 / 33 = the players (nr_player_replay); r66: 8 lists (per-frame player lists)
inline constexpr std::uint64_t PermitMs=250; // = segmented "driven" window (stream applied by the mover in the last 250 ms)
inline constexpr std::int64_t HoldUs=400000;              // newest list older than this at the playback time: back to native
inline constexpr std::uintptr_t LookupExactRva=0x1351a30,ClipData=0x38,HierarchyId=0x04,SkelHierarchy=0x50,InstanceOffset=0x1c0,ResourceOffset=0x28;
inline std::uintptr_t game{};inline const char* reason="not_configured";
inline std::atomic<bool> on{},humans{};inline std::atomic<unsigned> sendHz{30};
#ifdef NR_SEGMENTED_FIXTURE_CLOCK
inline std::uint64_t fixtureNowUs{};
#endif
inline std::uint64_t NowUs(){ // identical to nr_enemy::segmented::PublishClockUs: P1's capture times and P2's playback clock
#ifdef NR_SEGMENTED_FIXTURE_CLOCK
    if(fixtureNowUs)return fixtureNowUs;
#endif
    static const auto frequency=[](){LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return static_cast<std::uint64_t>(f.QuadPart);}();
    LARGE_INTEGER c{};QueryPerformanceCounter(&c);const auto ticks=static_cast<std::uint64_t>(c.QuadPart);
    return (ticks/frequency)*1000000+(ticks%frequency)*1000000/frequency;
}
inline bool ReadQ(std::uintptr_t at,std::uintptr_t& v){if(at<0x10000)return false;__try{v=*reinterpret_cast<const std::uintptr_t*>(at);return true;}__except(NR_FREEZE_FILTER(9, EXCEPTION_EXECUTE_HANDLER)){return false;}}
inline bool ReadD(std::uintptr_t at,std::uint32_t& v){if(at<0x10000)return false;__try{v=*reinterpret_cast<const std::uint32_t*>(at);return true;}__except(NR_FREEZE_FILTER(10, EXCEPTION_EXECUTE_HANDLER)){return false;}}
inline human::Rig BodyRig(std::uintptr_t skeleton,std::uintptr_t hierarchy){
    human::Rig rig{};
    if(!skeleton||!hierarchy||!ib::Observed(ReadD(skeleton+0x34,rig.skeleton),ib::JobId)||!ib::Observed(ReadD(hierarchy+HierarchyId,rig.hierarchy),ib::JobHierarchyId)
        ||!ib::Observed(ReadD(skeleton+0x48,rig.joints),ib::Joints)||!rig)return {};
    return rig;
}
inline bool RigDiffers(human::Rig expected,human::Rig actual){
    const bool differs=expected!=actual;
    if(differs&&ib::active&&ib::active->draw){
        ib::Fail(actual&&expected.skeleton==actual.skeleton&&expected.hierarchy==actual.hierarchy?
            ib::JointMismatch:ib::Rig);
        ib::Result(ib::RigRefusal);
    }
    return differs;
}
// The visible character skeleton can override the one used by the animation job.
struct BodySkeleton {std::uint32_t id{};const char* failure{};};
inline BodySkeleton ProbeTwinSkeleton(std::uintptr_t actor){
    std::uintptr_t instance{},resource{};std::uint32_t id{};
    if(!actor)return {0,"actor absent"};
    if(!ib::Observed(ReadQ(actor+InstanceOffset,instance),ib::Instance))return {0,"animation instance pointer unreadable"};
    if(!instance)return {0,"animation instance pointer null"};
    const bool primary=ib::Observed(ReadQ(instance+0x1b0,resource),ib::Override);
    const bool fallback=!primary||!resource;
    if(fallback){
        if(!ib::Observed(ReadQ(instance+ResourceOffset,resource),ib::Base))
            return {0,primary?"current resource null, fallback resource unreadable":"current and fallback resource pointers unreadable"};
        if(!resource)return {0,primary?"current and fallback resource pointers null":"current resource unreadable, fallback resource null"};
    }
    if(!ib::Observed(ReadD(resource+0x34,id),ib::VisibleId))return {0,fallback?"fallback skeleton ID unreadable":"current skeleton ID unreadable"};
    if(!id)return {0,fallback?"fallback skeleton ID zero":"current skeleton ID zero"};
    if(!primary)ib::Recovered();
    return {id,nullptr};
}
inline std::uint32_t TwinSkeleton(std::uintptr_t actor){return ProbeTwinSkeleton(actor).id;}
enum class RigInput {Ready, WaitingForFresh, Different};
struct TwinReceiver {
    std::atomic<std::uint64_t> binding{},id{};
    std::atomic<std::uint32_t> generation{};
    std::atomic<std::uintptr_t> handle{};
    std::atomic<RigInput> input{RigInput::Ready};
    std::atomic<standalone::ordinary_binding::Gate*> gate{};
    std::atomic<unsigned> lease{};
    std::atomic<std::uint64_t> look{};
    standalone::ordinary_binding::Ticket Admission()const{return {gate.load(),lease.load()};}
    bool Live(std::uintptr_t actor,std::uint64_t epoch,unsigned* observed=nullptr)const{
        std::uintptr_t who{},slot{},current{};std::uint32_t local{},flags{};auto& gen=observed?*observed:local;
        const auto expected=handle.load();std::uint64_t currentLook{};
        return ib::Test(epoch!=0,ib::Epoch)&&ib::Test(actor!=0,ib::Actor)&&ib::Test(binding.load()==epoch,ib::Binding)&&ib::Test(ib::Observed(ReadD(actor+0xc,flags),ib::Flags),ib::FlagsRead)&&ib::Test(!(flags&1),ib::Removed)&&
            ib::Test(ib::Observed(ReadQ(actor+0xc0,who),ib::BodyId),ib::IdRead)&&ib::Test(who==id.load(),ib::Identity)&&ib::Test(ib::Observed(ReadD(actor+0x94,gen),ib::Gen),ib::GenRead)&&ib::Test(gen==generation.load(),ib::Generation)&&
            (!gate.load()||(ib::Test(ib::Observed(ReadQ(actor+0x180,currentLook),ib::Appearance),ib::LookRead)&&ib::Test(currentLook==look.load(),ib::Look)))&&
               (!expected||(ib::Test(ib::Observed(ReadQ(actor+0x80,slot),ib::BackPointer),ib::BackRead)&&ib::Test(slot==expected,ib::Back)&&ib::Test(ib::Observed(ReadQ(slot+8,current),ib::HandleBody),ib::HandleRead)&&ib::OccupantMatches(current,actor)))&&ib::Test(binding.load()==epoch,ib::Rebound);
    }
    void Wait(){
        auto ready=RigInput::Ready;input.compare_exchange_strong(ready,RigInput::WaitingForFresh);
    }
};
inline std::array<TwinReceiver,Slots> twinReceivers{};
using HoldEvidence=standalone::infected_pose_recovery::HoldEvidence;
using HoldReason=standalone::infected_pose_recovery::HoldReason;
using OrdinaryDraw=void(*)(unsigned,std::uintptr_t,std::uint64_t,std::uint32_t,std::int64_t,bool,std::int64_t,HoldEvidence,const std::uint32_t*,unsigned);
inline std::atomic<OrdinaryDraw> ordinaryDraw{};
inline human::Rig JobRig(std::uintptr_t ctx){
    std::uintptr_t skeleton{},hierarchy{};
    return ReadQ(ctx,skeleton)&&ReadQ(skeleton+SkelHierarchy,hierarchy)?BodyRig(skeleton,hierarchy):human::Rig{};
}
inline bool WriteBytes(std::uintptr_t at,const void* p,std::size_t n){if(at<0x10000)return false;__try{std::memcpy(reinterpret_cast<void*>(at),p,n);return true;}__except(NR_FREEZE_FILTER(11, EXCEPTION_EXECUTE_HANDLER)){return false;}}
inline std::uintptr_t LookupExact(std::uint32_t skelId,std::uint64_t nameId){
    if(!game||!skelId||!nameId)return 0;using Fn=void*(__fastcall*)(void*,std::uint32_t,std::uint64_t);
    alignas(16) unsigned char out[32]{};
    __try{reinterpret_cast<Fn>(game+LookupExactRva)(out,skelId,nameId);}__except(NR_FREEZE_FILTER(12, EXCEPTION_EXECUTE_HANDLER)){return 0;}
    std::uintptr_t p{};std::memcpy(&p,out+16,8);return p>=0x10000&&p<0x7fffffffffffULL?p:0;
}

struct Counters {
    std::atomic<std::uint64_t> published{},featherDowngrades{},tooLong{},txRecords{},txDatagrams{},txBytes{},txTables{},txEncodeFailed{},txSendFailed{},
        rxDatagrams{},rxRecords{},rxStored{},rxBad{},rxNoTable{},rxInvalid{},rxOld{},rxNoMapping{},rxNoClock{},rxContext{},rxMac{},
        frames{},interpolated{},shapeSwitch{},extrapolated{},held{},early{},stale{},empty{},notPermitted{},rigMismatch{},clipMissing{},clipGate{},
        writeFailed{},torn{},toReplay{},toNative{},permits{},denies{};
};
inline Counters counters;
inline std::atomic<std::uint64_t> humanFrames{},humanRigRefused{},humanNativeSent{},humanNativeReceived{},humanMissingClip{},humanNativeSpanRefused{};
// r56: the other player's character. humanMissingClip still counts every list refused for a missing clip (enemies and,
// with the fallback off or refused, this copy); these split the copy out.
inline std::atomic<std::uint64_t> enemyFallbackLists{},enemyLayersZeroed{};
inline std::atomic<bool> playerFallback{true};
inline std::atomic<std::uint64_t> playerClipsMissing{},playerFallbackLists{},playerLayersZeroed{},playerRefusedFootPlacement{},
    playerRefusedFinalPose{},playerRefusedSlotRange{},playerRefusedMissingClip{};
inline std::atomic<std::uint64_t> playerFaceExact{},playerFaceRemapped{},playerFaceMissing{};
// r57 Twelve Weeks hold-last-good for the other player's character (TryReplay `fail`): the last cleanly drawn list (before clip
// resolution) is re-drawn for at most PlayerHoldMs = their kAnimStaleMs. PlayerHoldLastGood=0 in NoReturnEncounterJoin.ini: off.
inline constexpr std::uint64_t PlayerHoldMs=1500;
inline constexpr std::uint64_t HumanVisualGraceMs=2000;
inline std::atomic<bool> playerHoldLastGood{true};
struct HeldBlend {
    nr_pose_snap::Key older{},newer{};
    float alpha{};
    std::uint64_t revision{};
};
struct LastGood {
    std::atomic<bool> busy{};
    std::uint32_t n{},pick[2]{};
    std::uint64_t epoch{},atMs{},receivedUs{},spawner{},revision{},binding{},clockReadAt{},look{};
    std::uintptr_t actor{},skeleton{},hierarchy{};
    human::Rig rig{};
    nr_enemy::segmented::RootClock clock{};
    HeldBlend blend{};
    std::int64_t rootTime{};
    std::array<std::uint32_t,PlayerMaxDwords> d{};
    bool Matches(std::uintptr_t copy,std::uintptr_t skel,std::uintptr_t hier,std::uint64_t generation,std::uint64_t stream,bool moved=false)const{
        return n&&(actor==copy||moved)&&skeleton==skel&&hierarchy==hier&&binding==generation&&revision==stream;
    }
};
inline LastGood lastGood{};
inline std::atomic<std::uint64_t> playerHeldLastGood{},playerHoldExpired{},playerCursorMoved{};
// r60 Twelve Weeks hold through a stream gap (r59 live: the copy switched to its own animation 101 / 140 times in ~210 s
// paired, mostly at once-per-second stream breaks). A lapsed permit (the stream went briefly stale or was reset), a busy
// receive lock or a reset receive queue re-draws the last good list for the same bind epoch, copy and rig, within PlayerHoldMs
// of the last clean draw, instead of returning to the copy's own CreateAnimCmds. Twelve Weeks' receiver has no such gates; it
// simply re-draws its last good list until kAnimStaleMs.
inline std::atomic<std::uint64_t> playerHoldLapsedPermit{},playerHoldReceiveBusy{},playerHoldQueueReset{},playerHoldOwnerClock{};
// r60: a missing owner body clock (Online timeline lock busy for one read, or Online paused) carries the last clock forward in
// real time for up to OwnerClockCarryUs, as Twelve Weeks' play clock never stops; beyond that the hold above applies.
inline constexpr std::uint64_t OwnerClockCarryUs=250000;
inline std::atomic<std::uint64_t> playerOwnerClock{},playerOwnerClockAtUs{},playerOwnerClockCarried{};
// r57 switches and counters of the census player hook (anim_census.hpp PlayerHook / Observe), declared here for the status files.
inline std::atomic<bool> playerReplaceNative{true};inline std::atomic<std::uint64_t> playerNativeSkipped{};
inline std::atomic<std::uintptr_t> overlayRemap{};inline std::atomic<std::uint64_t> overlayRemapped{},overlayFaults{};

// ---------------------------------------------------------------- P1: newest translated list per original
inline constexpr unsigned OwnerPlayerSlot=32,RemotePlayerSlot=33;
inline std::array<LastGood,OwnerPlayerSlot> enemyLastGood{};
struct EnemyGapCounts {
    std::atomic<std::uint64_t> held{},heldBlend{},expired{},permit{},clockGap{},clockCarried{},receiveBusy{};
};
struct NativeGapCounts {std::atomic<std::uint64_t> advanced{},held{},recovered{},clamped{};};
inline std::array<NativeGapCounts,3> nativeGaps{}; // player, infected, human
inline std::atomic<std::uint64_t> missingPlayerTablesHeld{};
inline constexpr std::uint64_t GapRecoveryUs=80000;
inline std::array<EnemyGapCounts,2> enemyGaps{}; // infected, human
using RootTimeFn=std::uint64_t(__fastcall*)(std::uintptr_t);
inline std::atomic<RootTimeFn> playerRootTime{},playerGapTime{};
inline std::atomic<std::uintptr_t> playerCopyActor{};
inline std::atomic<std::uint64_t> ownerAction{},ownerJobAt{},ownerJobEpoch{},drawBoot{},drawJobAt{};
inline std::atomic<std::uintptr_t> ownerJobResource{},drawResource{};
inline std::atomic<std::uint32_t> drawSequence{},presentedSequence{},drawAction{};
// Standalone can change an enemy from native publisher to recipient during a paired move.
inline std::array<std::atomic<std::uint64_t>,Slots> captureBindings{};
inline std::array<std::atomic<std::uintptr_t>,Slots> ordinaryTwinActors{};
inline std::atomic<std::uint64_t> twinNativeJobs{},twinUnknownSource{},twinLayerClips{},twinUnresolvedClips{};

// Keep asset identity and readability separate from the authored hierarchy.
enum class ClipMatch { Exact, Name, Source, Data, Hierarchy };
inline ClipMatch CompareTwinClip(std::uintptr_t asset,std::uint32_t source,std::uint64_t name,std::uint32_t hierarchy,std::uint32_t& authored){
    std::uint64_t found{};std::uint32_t foundSource{},foundHierarchy{};std::uintptr_t data{};
    if(!asset||!ReadQ(asset+nr_census::ClipNameId,found)||found!=name)return ClipMatch::Name;
    if(!ReadD(asset+nr_census::ClipSkelId,foundSource)||foundSource!=source)return ClipMatch::Source;
    if(!ReadQ(asset+ClipData,data)||!data||!ReadD(data+HierarchyId,foundHierarchy))return ClipMatch::Data;
    authored=foundHierarchy;
    return foundHierarchy==hierarchy?ClipMatch::Exact:ClipMatch::Hierarchy;
}
struct CaptureTicket {unsigned slot{Slots};std::uint64_t binding{};};
inline thread_local CaptureTicket currentCapture{};
struct CaptureJob {
    CaptureTicket prior{currentCapture};
    explicit CaptureJob(unsigned slot){currentCapture={slot,captureBindings[slot].load(std::memory_order_acquire)};}
    ~CaptureJob(){currentCapture=prior;}
};
struct Bank {std::uint64_t action{},serial{},captureBinding{};std::atomic<std::uint32_t> gen{};std::atomic<bool> busy{};std::uint32_t n{},us{};human::Tag tag{};std::array<std::uint32_t,PlayerMaxDwords> d{};};
inline std::array<Bank,Slots> bank{};
inline std::array<std::atomic<std::uint64_t>,Slots> humanEpochs{};
inline std::array<std::atomic<std::uint64_t>,Slots> humanDrawEpoch{};
// r66 (Twelve Weeks sends one animation packet per frame): PlayerSendEveryFrame=1 in NoReturnEncounterJoin.ini sends each
// published list of this PC's player at once (no EnemyReplayHz cap); the Join loop waits on playerPublished between passes.
inline std::atomic<bool> playerSendEveryList{};
inline std::atomic<HANDLE> playerPublished{};
// r68 (user: the same per-frame method for the infected): EnemySendEveryFrame=1 sends each infected copy's new list and root
// at once (no EnemyReplayHz cap); the Join loop's idle wait wakes on enemyPublished, and a short timer batches the copies that
// publish in the same frame into one datagram of each kind.
inline std::atomic<bool> enemySendEveryList{};
// Per-slot observations are monotonic. Bind them to a life using the sender's poll and epoch.
inline std::array<std::atomic<std::uint64_t>,Slots> originalJobs{},originalDecision{};
inline std::atomic<HANDLE> enemyPublished{};
// r66: while the Join scripts the other player's character (NoReturnJoinPeerScriptedUntil: a hideout clip, an action beat or a
// grab played natively on it), its own CreateAnimCmds plays that clip. r60-r65 treated the owner clock NoReturnOnline withholds
// then as a stream gap (carried 250 ms, held up to 1.5 s): the scripted clip showed late or never (r65 live: 1,793 held frames).
inline volatile LONG64* playerScriptedUntil{};
inline std::atomic<std::uint64_t> playerScriptedNative{};
inline bool PlayerScripted(std::uint64_t nowMs){const auto* s=playerScriptedUntil;if(!s)return false;const auto until=static_cast<std::uint64_t>(*s);return until&&nowMs<until;}
inline void Publish(unsigned slot,const std::uint32_t* list,std::uint32_t n,std::uint32_t us,human::Tag tag={},std::uintptr_t resource=0){
    if(slot>=Slots||!on.load(std::memory_order_relaxed)||tag.epoch!=humanEpochs[slot].load(std::memory_order_acquire))return;
    const bool player=slot==OwnerPlayerSlot;
    const auto capture=currentCapture.slot==slot?currentCapture.binding:0;
    if(slot<OwnerPlayerSlot&&capture!=captureBindings[slot].load(std::memory_order_acquire))return;
    if(n>(tag.rig?PlayerMaxDwords:MaxDwords)){++counters.tooLong;if(!player)return;n=0;}
    auto& b=bank[slot];if(b.busy.exchange(true,std::memory_order_acquire)){if(player)ownerAction.store(0,std::memory_order_release);return;}
    const auto g=b.gen.load(std::memory_order_relaxed);b.gen.store(g+1,std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_release);
    if(player){
        if(!n)b.action=0;
        else if(!b.action||tag.epoch!=b.tag.epoch||tag.rig!=b.tag.rig||resource!=ownerJobResource.load(std::memory_order_relaxed)||!SameShape(b.d.data(),b.n,list,n)){
            ++b.serial;if(!static_cast<std::uint32_t>(b.serial))++b.serial;b.action=b.serial;
        }
        ownerJobResource.store(resource,std::memory_order_relaxed);
        ownerJobAt.store(GetTickCount64(),std::memory_order_relaxed);ownerJobEpoch.store(tag.epoch,std::memory_order_relaxed);
        ownerAction.store(b.action,std::memory_order_release);
    }
    if(tag.epoch&&slot<OwnerPlayerSlot)if(auto* t=standalone::human_layers::tracing.Get())t->result.captureUs=us;
    if(n)std::memcpy(b.d.data(),list,n*4ull);b.n=n;b.us=us;b.tag=tag;b.captureBinding=capture;
    const auto changed=tag.rig?0u:DowngradeFeathers(b.d.data(),b.n);
    std::atomic_thread_fence(std::memory_order_release);
    b.gen.store(g+2,std::memory_order_release);b.busy.store(false,std::memory_order_release);
    ++counters.published;if(changed)counters.featherDowngrades+=changed;
    if(player){if(const auto h=playerPublished.load(std::memory_order_acquire))SetEvent(h);} // r66: the Join loop sends it now
    else if(slot<OwnerPlayerSlot&&enemySendEveryList.load(std::memory_order_relaxed))
        if(const auto h=enemyPublished.load(std::memory_order_acquire))SetEvent(h); // A mapped enemy published a new list.
}
inline bool TakeBank(unsigned slot,std::uint32_t* to,std::uint32_t& n,std::uint32_t& us,std::uint32_t& gen,human::Tag& tag,std::uint64_t* action=nullptr,std::uint64_t binding=0){
    auto& b=bank[slot];if(b.busy.exchange(true,std::memory_order_acquire))return false;
    gen=b.gen.load(std::memory_order_relaxed);n=b.n;us=b.us;tag=b.tag;
    const bool valid=gen&&n<=(tag.rig?PlayerMaxDwords:MaxDwords)&&(!binding||b.captureBinding==binding);if(action)*action=b.action;if(valid&&n)std::memcpy(to,b.d.data(),n*4ull);
    b.busy.store(false,std::memory_order_release);return valid;
}
// network thread state per original
inline constexpr unsigned TableRefreshInterval=8;
struct Tx {std::uint64_t action{};std::uint32_t gen{},seq{},hash{};std::uint64_t sentUs{},spawner{},epoch{};std::uint16_t occurrence{};unsigned sinceChange{99},sinceTable{99};};
inline std::array<Tx,Slots> tx{};
inline std::uint32_t humanSequence{}; // network thread, monotonic across sender slot changes
// Retain caller-owned codec scratch through the final accept or refuse decision.
struct Decoded {
    std::uint32_t words[PlayerMaxDwords];
    std::uint32_t count{};
    human::Rig rig{};
    template<class Load=decltype(&standalone::limb_record::Loaded)>
    auto Inspect(Load load=standalone::limb_record::Loaded)const{
        standalone::limb_record::List clips{rig.skeleton,rig.hierarchy};
        clips.Decode(words,count,false,load);
        return clips;
    }
};
// network thread: the next payload for an original, at most sendHz per second, newest list only
inline bool NextPayload(unsigned slot,std::uint64_t spawner,std::uint16_t occurrence,std::uint64_t nowUs,std::vector<std::uint8_t>& payload,std::uint32_t& seq,std::uint32_t& us,std::uint64_t epoch=0,std::uint64_t binding=0,bool requireRig=false,Decoded* observation=nullptr){
    if(slot>=Slots||!on.load(std::memory_order_relaxed))return false;auto& t=tx[slot];
    if(t.spawner!=spawner||t.occurrence!=occurrence||t.epoch!=epoch){t=Tx{};t.spawner=spawner;t.occurrence=occurrence;t.epoch=epoch;}
    const auto hz=(std::max)(10u,(std::min)(60u,sendHz.load(std::memory_order_relaxed)));
    const bool everyList=(slot==OwnerPlayerSlot&&playerSendEveryList.load(std::memory_order_relaxed)) // r66
        ||(slot<OwnerPlayerSlot&&enemySendEveryList.load(std::memory_order_relaxed));
    if(!everyList&&t.sentUs&&nowUs>=t.sentUs&&nowUs-t.sentUs<1000000ULL/hz)return false;
    std::uint32_t local[PlayerMaxDwords];auto* list=observation?observation->words:local;
    std::uint32_t n{},gen{};
    human::Tag tag{};
    if(!TakeBank(slot,list,n,us,gen,tag,&t.action,binding)||gen==t.gen||tag.epoch!=epoch)return false;
    const auto native=[&]{
        payload.assign(1,human::Native);t.gen=gen;t.sentUs=nowUs;seq=++humanSequence;t.sinceChange=0;
        ++humanNativeSent;++counters.txRecords;return true;};
    if(requireRig&&!tag.rig){++twinUnknownSource;return native();}
    if(epoch&&!n)return native();
    Table table{};if(!BuildTable(list,n,table)){++counters.txEncodeFailed;t.gen=gen;return epoch&&native();}
    if(table.hash!=t.hash){t.hash=table.hash;t.sinceChange=0;}
    const bool withTable=t.sinceChange<6||t.sinceTable>=TableRefreshInterval; // a new table rides in six packets in a row, and in every eighth after
    payload.clear();if(!Encode(list,n,table,withTable,payload,static_cast<bool>(tag.rig))){++counters.txEncodeFailed;t.gen=gen;return epoch&&native();}
    t.gen=gen;t.sentUs=nowUs;seq=++t.seq;++t.sinceChange;t.sinceTable=withTable?0:t.sinceTable+1;if(withTable)++counters.txTables;
    if(tag.rig)human::Wrap(payload,tag.rig);
    if(observation){observation->rig=tag.rig;observation->count=n;}
    if(epoch)seq=++humanSequence;
    ++counters.txRecords;return true;
}

// ---------------------------------------------------------------- P2: received lists per copy
struct RxEntry {std::uint32_t sequence{},action{};std::atomic<std::uint32_t> gen{};std::uint64_t stream{},receivedUs{},arrivalUs{};std::int64_t t{};std::uint32_t n{};std::array<std::uint32_t,PlayerMaxDwords> d{};};
// The ordinary infected share a 100 ms delayed root clock. At per-frame publication
// eight arrivals can all be newer than that clock. Retain 32 knots (over 100 ms at 240 Hz).
inline constexpr unsigned InfectedRing=32;
struct Rx {std::span<RxEntry> e{};std::uint64_t spawner{},epoch{};std::uint16_t occurrence{};std::uint32_t lastSeq{};unsigned next{};Table table{};human::Rig rig{};};
template<unsigned N> struct ReceiveQueue : Rx {
    std::array<RxEntry,N> storage{};
    ReceiveQueue(){e=storage;}
    ReceiveQueue(const ReceiveQueue&)=delete;
    ReceiveQueue& operator=(const ReceiveQueue&)=delete;
};
inline std::array<ReceiveQueue<InfectedRing>,Slots> rx{};
inline std::array<ReceiveQueue<Ring>,Slots> humanRx{};
inline Rx& Queue(unsigned slot,bool human){
    if(human)return humanRx[slot];
    return rx[slot];
}
inline std::array<SRWLOCK,Slots> humanRxLocks{};
struct ReadHumanQueue {
    SRWLOCK* lock{};
    void Release(){if(lock){ReleaseSRWLockShared(lock);lock=nullptr;}}
    ~ReadHumanQueue(){Release();}
};
// seqlock writer (network thread only): odd while writing, even and nonzero when complete
inline std::uint32_t BeginWrite(RxEntry& e){const auto odd=e.gen.load(std::memory_order_relaxed)|1u;e.gen.store(odd,std::memory_order_release);std::atomic_thread_fence(std::memory_order_release);return odd;}
inline void EndWrite(RxEntry& e,std::uint32_t odd){std::atomic_thread_fence(std::memory_order_release);e.gen.store(odd+1,std::memory_order_release);}
inline void Invalidate(RxEntry& e){const auto odd=BeginWrite(e);e.n=0;e.t=0;EndWrite(e,odd);}
// The network thread owns the infected receive queue. A reused slot waits for its own commands and clip table.
inline std::array<std::atomic<std::uint64_t>,Slots> poseRevision{};
// A permit may lapse while the same copy and rig still own the stream. A new identity, rig, native marker, cleared
// history or explicit enemy handoff invalidates the stored commands.
inline std::array<std::atomic<std::uint64_t>,Slots> streamRevision{};
// Moving a verified copy preserves its commands and their original receipt times.
inline std::array<std::atomic<std::uint64_t>,Slots> relocatedStream{};
// Until the roster confirms the moved human, every receipt crosses the move.
// Later input on the confirmed body uses ordinary hold rules, even on the same stream.
inline std::array<std::atomic<std::uint64_t>,Slots> humanCarryThroughUs{};
namespace continuity=::standalone::continuity;
inline void ObserveClear(unsigned slot,const Rx& q,std::uint64_t revision,continuity::Reset cause){
    if(q.epoch&&q.rig&&q.lastSeq)continuity::Lost(slot,q.epoch,revision,cause);
}
using NativeInfectedJob=bool(*)(unsigned,std::uintptr_t,std::uint64_t);
inline std::atomic<NativeInfectedJob> nativeInfectedJob{}, nativeThrownJob{};
struct MeleeHandoff {
    std::atomic<std::uint64_t> nativeBinding{},releasedBinding{},releasedAt{};
};
inline std::array<MeleeHandoff,Slots> meleeHandoffs{};
inline void ClearHistory(unsigned slot,bool humanQueue){
    ib::ih::Changes changes(slot);
    AcquireSRWLockExclusive(&humanRxLocks[slot]);++poseRevision[slot];const auto resetRevision=++streamRevision[slot];
    auto& q=Queue(slot,humanQueue);if(humanQueue)ObserveClear(slot,q,resetRevision,continuity::Clear);
    changes.Note(resetRevision,continuity::Clear|(unsigned(humanQueue)<<8),q.lastSeq);
    for(auto& entry:q.e)Invalidate(entry);
    q.spawner=0;q.occurrence=0;q.lastSeq=0;q.table={};q.next=0;ReleaseSRWLockExclusive(&humanRxLocks[slot]);
}
inline void ResetEnemyQueue(unsigned slot){ClearHistory(slot,false);}
// network thread. hostT = P1's capture time on the copy's root-stream timeline.
// The caller can retain the decoder's own scratch for inspection after Store returns.
// No queue entry or table reference escapes the receive lock.
template<auto Clock=NowUs>
inline bool Store(unsigned slot,std::uint64_t spawner,std::uint16_t occurrence,std::uint32_t seq,std::int64_t hostT,const std::uint8_t* payload,std::size_t size,std::uint64_t epoch=0,std::uint32_t action=0,const char** refusal=nullptr,std::uint64_t arrivalUs=0,Decoded* output=nullptr){
    const auto reject=[&](const char* detail){if(refusal)*refusal=detail;return false;};
    if(output){output->count=0;output->rig={};}
    if(slot>=Slots)return reject("slot outside replay table");
    human::Rig rig{};
    const bool wrapped=epoch||(size&&(payload[0]==human::Frame||payload[0]==human::Native));
    if(wrapped&&!human::Unwrap(payload,size,rig)){++counters.rxInvalid;return reject("invalid replay envelope");}
    ib::ih::Changes changes(epoch?Slots:slot,seq);
    struct WriteHumanQueue {SRWLOCK* lock{};~WriteHumanQueue(){if(lock)ReleaseSRWLockExclusive(lock);}} guard;
    guard.lock=&humanRxLocks[slot];AcquireSRWLockExclusive(guard.lock);
    if(epoch&&humanEpochs[slot].load(std::memory_order_acquire)!=epoch)return reject("queue epoch changed");
    auto& r=Queue(slot,epoch!=0);
    if(r.spawner!=spawner||r.occurrence!=occurrence||r.epoch!=epoch){++poseRevision[slot];const auto resetRevision=++streamRevision[slot];
        if(epoch)ObserveClear(slot,r,resetRevision,continuity::Identity);else changes.Note(resetRevision,continuity::Identity,r.lastSeq);
        for(auto& e:r.e)Invalidate(e);r.spawner=spawner;r.occurrence=occurrence;r.lastSeq=0;r.table={};r.epoch=epoch;r.rig={};}
    if(r.lastSeq&&(epoch?static_cast<std::int32_t>(seq-r.lastSeq)<=0:seq<=r.lastSeq)){++counters.rxOld;return reject("old replay sequence");}
    if(wrapped&&!size){
        if(r.rig||(slot<OwnerPlayerSlot&&r.lastSeq)){++poseRevision[slot];const auto resetRevision=++streamRevision[slot];
            if(epoch)ObserveClear(slot,r,resetRevision,continuity::NativeMarker);else changes.Note(resetRevision,continuity::NativeMarker,r.lastSeq);
            for(auto& e:r.e)Invalidate(e);}
        humanDrawEpoch[slot].store(0,std::memory_order_release);
        r.lastSeq=seq;r.rig={};r.table={};++humanNativeReceived;return true;
    }
    std::uint32_t local[PlayerMaxDwords];auto* list=output?output->words:local;std::uint32_t n{};
    Table table=r.table; // A rejected packet must not replace the last successfully decoded clip table.
    const int result=Decode(payload,size,table,list,n,static_cast<bool>(rig));
    if(result){
        if(result==2)++counters.rxNoTable;else if(result==3)++counters.rxInvalid;else ++counters.rxBad;
        if(slot==RemotePlayerSlot&&result==2&&r.rig==rig&&r.rig&&r.lastSeq){++missingPlayerTablesHeld;return reject("missing player clip table");}
        if(slot==RemotePlayerSlot){++streamRevision[slot];for(auto& e:r.e)Invalidate(e);r.lastSeq=seq;r.rig={};humanDrawEpoch[slot].store(0);}
        if(result==2)ib::Result(ib::Table);
        return reject(result==2?"missing clip table":result==3?"invalid command list":"bad command encoding");
    }
    if(r.rig!=rig){++poseRevision[slot];const auto resetRevision=++streamRevision[slot];
        if(epoch)ObserveClear(slot,r,resetRevision,continuity::RigChange);else changes.Note(resetRevision,continuity::RigChange,r.lastSeq);
        humanDrawEpoch[slot].store(0,std::memory_order_release);for(auto& e:r.e)Invalidate(e);r.rig=rig;}
    r.table=table;r.lastSeq=seq;auto& e=r.e[r.next++%r.e.size()];
    const auto odd=BeginWrite(e);e.sequence=seq;e.action=action;e.stream=streamRevision[slot].load(std::memory_order_acquire);changes.assigned=e.stream;
    e.receivedUs=Clock();e.arrivalUs=arrivalUs?arrivalUs:e.receivedUs;e.t=hostT;e.n=n;std::memcpy(e.d.data(),list,n*4ull);EndWrite(e,odd);++counters.rxStored;
    ReleaseSRWLockExclusive(guard.lock);guard.lock=nullptr;
    if(output){output->count=n;output->rig=rig;}return true;
}

// ---------------------------------------------------------------- P2: permission from the mover hook
struct Permission {
    std::atomic<std::uintptr_t> humanInstance{};
    std::atomic<std::uintptr_t> actor{};std::atomic<std::uint64_t> binding{},until{},epoch{};std::atomic<std::int64_t> offset{};std::atomic<std::uintptr_t> hierarchy{};
    SRWLOCK clockLock=SRWLOCK_INIT;nr_enemy::segmented::RootClock rootClock{};
    struct Display {std::uintptr_t actor{};std::uint64_t binding{},stream{},at{};std::int64_t time{};float recovery{1.f};bool gap{};std::uint64_t timeline{};bool heldPose{};std::uint32_t sequence{};};
    SRWLOCK displayLock=SRWLOCK_INIT;Display display{};
};
inline std::array<Permission,Slots> permission{};inline std::array<std::atomic<bool>,Slots> active{};
// Queue, native owner, release and clock already belong to this binding. Re-key only
// address-bearing records. Never refresh a draw time, receipt or stream on a move.
inline void FollowReceiver(unsigned slot,std::uint64_t binding,std::uintptr_t body,bool human=false){
    const auto stream=streamRevision[slot].load();
    if(human)humanCarryThroughUs[slot]=UINT64_MAX;
    relocatedStream[slot].store(stream,std::memory_order_release);
    auto& p=permission[slot];
    AcquireSRWLockExclusive(&p.displayLock);
    if(p.display.binding==binding&&p.display.stream==stream)p.display.actor=body;
    ReleaseSRWLockExclusive(&p.displayLock);
    if(!human){
        auto& pose=nr_infected_pose::entries[slot];
        AcquireSRWLockExclusive(&pose.lock);
        if(pose.job.binding==binding&&pose.job.stream==stream&&!pose.job.host)pose.job.actor=body;
        ReleaseSRWLockExclusive(&pose.lock);
    }
    if(auto* n=nr_pose_snap::nodes[slot].load();n&&n->generation==binding)n->actor=body;
    auto& good=enemyLastGood[slot];
    if(!good.busy.exchange(true,std::memory_order_acquire)){
        if(good.binding==binding&&good.revision==stream)good.actor=body;
        good.busy.store(false,std::memory_order_release);
    }
}
inline bool NativeMeleeJob(unsigned slot,std::uintptr_t actor,std::uint64_t binding,std::uint64_t now,bool allowMelee=true){
    const auto stun=nativeThrownJob.load(std::memory_order_acquire);
    const auto owns=allowMelee?nativeInfectedJob.load(std::memory_order_acquire):nullptr;
    if(!binding||(!owns&&!stun))return false;
    auto& handoff=meleeHandoffs[slot];
    if((stun&&stun(slot,actor,binding))||(owns&&owns(slot,actor,binding))){
        handoff.nativeBinding.store(binding,std::memory_order_release);
        return true;
    }
    auto expected=binding;
    if(!handoff.nativeBinding.compare_exchange_strong(expected,0)||permission[slot].binding.load()!=binding)return false;
    // A fresh stock frame covers the handback. The next received list starts
    // the next stream, so an idle cached before the hit cannot reappear.
    ++poseRevision[slot];const auto releasedRevision=++streamRevision[slot];
    if(ib::active&&ib::active->binding==binding&&ib::active->slot==slot)ib::active->history.handback=releasedRevision;
    if(humanEpochs[slot].load()==binding)continuity::Lost(slot,binding,releasedRevision,continuity::Handback);
    handoff.releasedAt.store(now,std::memory_order_relaxed);
    handoff.releasedBinding.store(binding,std::memory_order_release);
    return true;
}
inline std::array<std::atomic<std::uint64_t>,Slots> drawnAt{}; // r46: GetTickCount64 of the last list drawn
inline bool Drawing(unsigned slot,std::uint64_t nowMs){
    if(slot>=Slots||!active[slot].load(std::memory_order_relaxed))return false;const auto at=drawnAt[slot].load(std::memory_order_relaxed);
    return at&&(nowMs<at||nowMs-at<=150);
}
inline bool DrawingEnemy(unsigned slot,std::uintptr_t actor,std::uint64_t binding,std::uint64_t now){
    return slot<OwnerPlayerSlot&&binding&&on.load(std::memory_order_relaxed)
        &&permission[slot].binding.load(std::memory_order_acquire)==binding
        &&permission[slot].actor.load(std::memory_order_relaxed)==actor&&Drawing(slot,now);
}
inline bool DrawingHuman(unsigned slot,std::uint64_t epoch,std::uint64_t now){
    if(!epoch||slot>=Slots||humanDrawEpoch[slot].load(std::memory_order_acquire)!=epoch
        ||humanEpochs[slot].load(std::memory_order_acquire)!=epoch)return false;
    if(slot<OwnerPlayerSlot){
        if(permission[slot].binding.load(std::memory_order_acquire)!=epoch)return false;
    }else if(permission[slot].until.load(std::memory_order_acquire)<now)return false;
    return Drawing(slot,now);
}
inline std::uintptr_t HierarchyOf(std::uintptr_t actor,unsigned* failure=nullptr,std::uintptr_t* observedInstance=nullptr){ // actor+0x1c0 instance -> +0x28 skeleton resource -> +0x50 hierarchy (segmented_pose.hpp Bind)
    std::uintptr_t instance{},resource{},hierarchy{};
    const bool a=ib::Observed(ReadQ(actor+InstanceOffset,instance),ib::Instance);
    const bool b=a&&ib::Observed(ReadQ(instance+ResourceOffset,resource),ib::Base);
    const bool hierarchyRead=b&&ib::Observed(ReadQ(resource+SkelHierarchy,hierarchy),ib::BodyHierarchy);
    if(failure&&!hierarchy)*failure=!a?1:!instance?2:!b?3:!resource?4:!hierarchyRead?5:6;
    if(observedInstance)*observedInstance=instance;
    return hierarchyRead?hierarchy:0;
}
inline void Deny(unsigned slot,unsigned why=0);
// Return the instance from this exact hierarchy walk only when permission was granted.
inline std::uintptr_t Permit(unsigned slot,std::uintptr_t actor,std::int64_t offsetUs,bool human,std::uint64_t nowMs,std::uint64_t epoch=0,const nr_enemy::segmented::RootClock& clock={},std::uint64_t binding=0,void(*denied)(unsigned,unsigned,unsigned)=nullptr){
    if(slot>=Slots||!on.load(std::memory_order_relaxed))return 0;
    auto& p=permission[slot];unsigned step{},gen{};std::uintptr_t instance{};
    const auto h=HierarchyOf(actor,&step,&instance);
    if(!h||(human&&!humans.load(std::memory_order_relaxed))){
        // An unreadable instance can still have a verified job and cached pose. Preserve that
        // exact lease without renewing its deadline; authoritative removal still calls Deny.
        if(!h&&!human&&binding&&p.binding.load()==binding&&p.actor.load()==actor&&
           ordinaryTwinActors[slot].load()==actor&&twinReceivers[slot].Live(actor,binding,&gen)){
            twinReceivers[slot].Wait();p.until.store(0,std::memory_order_release);return 0;
        }
        if(denied&&!human&&step&&ib::ih::Active()&&(p.binding.load()||p.until.load()))denied(slot,step,gen);
        if(slot<OwnerPlayerSlot)Deny(slot,1|(human?0:step<<8));else p.until.store(0,std::memory_order_release);
        return 0;
    }
    // Enemy jobs copy this short snapshot without waiting on the mover or network worker.
    const bool enemy=slot<OwnerPlayerSlot;
    if(enemy){AcquireSRWLockExclusive(&p.clockLock);p.rootClock=clock;}
    if(enemy&&human)p.humanInstance.store(instance,std::memory_order_relaxed);
    p.actor.store(actor,std::memory_order_relaxed);p.binding.store(binding?binding:epoch,std::memory_order_relaxed);
    p.hierarchy.store(h,std::memory_order_relaxed);p.epoch.store(epoch,std::memory_order_relaxed);
    p.offset.store(offsetUs,std::memory_order_relaxed);p.until.store(nowMs+PermitMs,std::memory_order_release);
    if(enemy)ReleaseSRWLockExclusive(&p.clockLock);
    ++counters.permits;return instance;
}
inline void Deny(unsigned slot,unsigned why){
    if(slot>=Slots)return;
    ib::ih::Changes changes(slot);
    const auto wasBound=slot<OwnerPlayerSlot?permission[slot].binding.exchange(0,std::memory_order_acq_rel):0;
    if(permission[slot].until.exchange(0,std::memory_order_acq_rel)||wasBound){
        ++counters.denies;++poseRevision[slot];
        if(slot<OwnerPlayerSlot){
            const auto revision=++streamRevision[slot];
            changes.Note(revision,continuity::Denied|(why<<8),unsigned(wasBound));
            continuity::Lost(slot,humanEpochs[slot].load(),revision,continuity::Denied);
        }
    }
    if(slot<OwnerPlayerSlot&&active[slot].exchange(false,std::memory_order_acq_rel))++counters.toNative;
    humanDrawEpoch[slot].store(0,std::memory_order_release);
}

// r77 (r70 Holdout: 42% of human copy jobs refused, which rig field differed was not recorded): count the differing fields
// and record both rigs once per slot until the pair changes (EnemyRig: a = sent skeleton<<32 | hierarchy, c0 sent joints,
// c1-c3 local skeleton, hierarchy, joints).
inline std::array<std::atomic<std::uint64_t>,Slots> refusedRigs{};
inline std::atomic<std::uint64_t> humanRigSkeleton{},humanRigHierarchy{},humanRigJoints{};
inline void NoteRigRefused(unsigned slot,const human::Rig& sent,const human::Rig& local){
    const unsigned bits=(sent.skeleton!=local.skeleton?1u:0u)|(sent.hierarchy!=local.hierarchy?2u:0u)|(sent.joints!=local.joints?4u:0u);
    if(bits&1)++humanRigSkeleton;if(bits&2)++humanRigHierarchy;if(bits&4)++humanRigJoints;
    if(slot>=Slots||(slot<OwnerPlayerSlot&&!nr_player_frames::EnemiesOn()))return;
    const std::uint64_t key=((std::uint64_t(sent.skeleton)<<32|sent.hierarchy)*0x9E3779B97F4A7C15ULL)^(std::uint64_t(local.skeleton)<<32|local.hierarchy)^(std::uint64_t(sent.joints)<<16)^local.joints^1;
    if(refusedRigs[slot].exchange(key,std::memory_order_relaxed)==key)return;
    const auto* d=nr_player_frames::draw;
    nr_player_frames::Event(nr_player_frames::EnemyRig,static_cast<std::uint8_t>(bits),0,static_cast<std::int64_t>(std::uint64_t(sent.skeleton)<<32|sent.hierarchy),
        d?d->b:slot,static_cast<std::int32_t>(sent.joints),static_cast<std::int32_t>(local.skeleton),static_cast<std::int32_t>(local.hierarchy),static_cast<std::int32_t>(local.joints));
}
// ---------------------------------------------------------------- P2: CreateAnimCmds for a mapped copy (animation job)
struct Meta {std::uint32_t gen{},n{};std::int64_t t{};};
// The job can follow a verified relocation without changing the worker's lease.
inline constexpr std::uintptr_t ReceiverControlOffset=0x1b8;
struct ReceiverMove {
    std::uintptr_t body{},control{};
    std::uint64_t binding{};
    bool Carried(unsigned slot,std::uint64_t stream)const{return body||(stream&&relocatedStream[slot].load(std::memory_order_acquire)==stream);}
};
inline bool CopyEntry(const RxEntry& e,const Meta& m,std::uint32_t* to){
    std::memcpy(to,e.d.data(),m.n*4ull);std::atomic_thread_fence(std::memory_order_acquire);return e.gen.load(std::memory_order_acquire)==m.gen;
}
inline void Note(unsigned slot,bool replaying){const bool was=active[slot].exchange(replaying,std::memory_order_relaxed);if(was!=replaying){if(replaying)++counters.toReplay;else ++counters.toNative;}}
// Returns the header-count pointer CreateAnimCmds returns (replayed: the original must not run), or 0 (run the original).
// r57 replaceNative (the other player's character, Twelve Weeks order): the copy's own CreateAnimCmds has NOT run; the list
// is written at the list's start cursor (nativeStart) with no span limit, exactly like Twelve Weeks' ReplayOntoNpc.
template<class Lookup=decltype(&LookupExact),auto Clock=NowUs>
inline std::uintptr_t TryReplay(unsigned slot,std::uintptr_t ctx,std::uintptr_t list,std::uint64_t nowMs,std::uint64_t epoch=0,
    std::uint32_t nativeStart=UINT32_MAX,Lookup lookup=&LookupExact,bool replaceNative=false,nr_infected_pose::Issue* issue=nullptr,
    standalone::human_clip::StockTables stockTables={},ReceiverMove move={},bool protectedJob=false,
    std::optional<standalone::limb_record::Job>* observation=nullptr){
    if(slot>=Slots||!on.load(std::memory_order_relaxed))return 0;
    namespace pf=nr_player_frames; // r61 recorder: every pf:: call is a no-op unless PlayerHook set pf::draw for this call
    auto& p=permission[slot];const auto until=p.until.load(std::memory_order_acquire);
    const bool player=slot==RemotePlayerSlot,enemy=slot<OwnerPlayerSlot;
    const auto registered=p.actor.load(std::memory_order_acquire);
    const auto copyAddress=move.body?move.body:registered;
    const auto binding=p.binding.load(std::memory_order_acquire);
    const bool twin=enemy&&registered&&ordinaryTwinActors[slot].load(std::memory_order_acquire)==registered;
    auto& receiver=twinReceivers[slot];
    const bool ordinaryReceiver=twin&&binding&&receiver.binding.load()==binding;
    const bool guardedTwin=ordinaryReceiver&&!epoch;
    namespace dog=standalone::dog;
    const auto canine=enemy?dog::Registered(slot,binding):dog::Token{};
    const auto dogFrame=canine?standalone::ordinary_transition::Frame():0;
    if(canine&&(!guardedTwin||!replaceNative||protectedJob||move.body||!dogFrame||!dog::Live(canine,copyAddress)))return 0;
    const bool movedHuman=move.body&&ordinaryReceiver&&epoch&&epoch==binding;
    namespace ob=standalone::ordinary_binding;
    const auto ticket=guardedTwin?receiver.Admission():ob::Ticket{};
    const auto admission=ticket.Read();
    const auto moveCurrent=[&]{
        if(!move.body)return true;
        std::uintptr_t control{},look{};
        // Recheck the same live occupant and lease when a draw precedes the roster update.
        const bool family=guardedTwin||(movedHuman&&humans.load()&&humanEpochs[slot].load()==epoch&&p.epoch.load()==epoch);
        return family&&binding==move.binding&&captureBindings[slot].load()==binding&&p.until.load()>=nowMs&&
            ordinaryTwinActors[slot].load()==registered&&p.actor.load()==registered&&p.binding.load()==binding&&
            (movedHuman||receiver.input.load()==RigInput::Ready)&&receiver.Live(copyAddress,binding)&&
            ib::Observed(ReadQ(copyAddress+0x180,look),ib::Appearance)&&ib::Test(look==receiver.look.load(),ib::Look)&&
            ib::Observed(ReadQ(copyAddress+ReceiverControlOffset,control),ib::Control)&&ib::Test(control==move.control,ib::Controller)&&
            ib::Test(HierarchyOf(copyAddress)==p.hierarchy.load(),ib::Hierarchy)&&
            (!ticket.gate||(ticket.Read()==admission&&ob::Gate::State(admission)==ob::Mode::Ready));
    };
    auto* observed=enemy&&epoch?standalone::human_layers::DecisionForJob():nullptr;
    namespace lr=standalone::limb_record;
    unsigned drawReason{};
    const auto refused=[&](continuity::Check check)->std::uintptr_t{
        drawReason=unsigned(check);
        if(observed)observed->check=check;
        return 0;
    };
    if(!moveCurrent()){ib::Fail(ib::Job);return refused(continuity::Movement);}
    const bool pinned=admission&&ob::Gate::State(admission)!=ob::Mode::Ready;
    if(canine&&(!admission||pinned))return 0;
    if((ticket.gate&&!admission)||(guardedTwin&&(!receiver.Live(copyAddress,binding)||receiver.input.load()==RigInput::Different))){
        ib::Fail(ticket.gate&&!admission?ib::Lease:ib::Rig);
        Note(slot,false);return refused(continuity::Admission);
    }
    const auto nativeMelee=[&]{return twin&&replaceNative&&NativeMeleeJob(slot,copyAddress,binding,nowMs,
        !epoch||movedHuman||standalone::host_timing::humanAllStates.load());};
    if(nativeMelee()){
        if(observed)observed->Sample(slot,epoch);
        Note(slot,false);pf::Path(pf::Scripted);return refused(continuity::Participant);
    }
    const bool enemyHold=enemy&&!canine&&replaceNative&&binding&&copyAddress&&(!epoch||humans.load(std::memory_order_relaxed));
    auto& cached=enemy?enemyLastGood[slot]:lastGood;
    auto& gap=enemyGaps[epoch?1:0];
    const bool sameBinding=p.epoch.load(std::memory_order_relaxed)==epoch&&epoch==humanEpochs[slot].load(std::memory_order_acquire);
    const bool permitted=until&&nowMs<=until&&sameBinding;
    // r60: hold = draw only the last good list. A lapsed permit for the same bound copy is a stream gap, not a release.
    const bool holdEnabled=enemyHold||(player&&epoch&&replaceNative&&playerHoldLastGood.load(std::memory_order_relaxed));
    bool hold=pinned||(!permitted&&holdEnabled&&sameBinding);
    HoldEvidence holdEvidence{};
    if(hold)holdEvidence.reason=pinned?HoldReason::Admission:HoldReason::Permit;
    if(permitted)pf::Set(pf::Permitted);
    if(player&&PlayerScripted(nowMs)){++playerScriptedNative;Note(slot,false);pf::Path(pf::Scripted);return 0;} // r66: its scripted clip plays
    if(!permitted&&!hold){++counters.notPermitted;Note(slot,false);pf::Path(pf::NotPermitted);return refused(continuity::Permit);}
    if(hold){
        if(player){++playerHoldLapsedPermit;pf::Set(pf::HoldLapsedPermit);}
        else ++gap.permit;
    }
    std::uintptr_t skel{},hier{};std::uint32_t hierId{};
    if(!ib::Observed(ReadQ(ctx,skel),ib::JobSkeleton)||!ib::Observed(ReadQ(skel+SkelHierarchy,hier),ib::JobHierarchy)||hier!=p.hierarchy.load(std::memory_order_relaxed)||!ib::Observed(ReadD(hier+HierarchyId,hierId),ib::JobHierarchyId)){ib::Fail(ib::Rig);ib::Result(ib::RigRefusal);++counters.rigMismatch;Note(slot,false);pf::Path(pf::RigMismatch);return refused(continuity::Hierarchy);}
    const auto nowUs=Clock();
    auto T=static_cast<std::int64_t>(nowUs)+p.offset.load(std::memory_order_relaxed);
    nr_enemy::segmented::RootClock rootClock{};
    const auto revision=poseRevision[slot].load(std::memory_order_acquire);
    const auto stream=streamRevision[slot].load(std::memory_order_acquire);
    const bool carriedHuman=ordinaryReceiver&&epoch&&epoch==binding&&standalone::host_timing::humanAllStates.load()&&move.Carried(slot,stream);
    const bool relocated=carriedHuman||(guardedTwin&&move.Carried(slot,stream));
    // The first job can precede the worker, or the worker can find a busy cache.
    // Match retained data by the verified slot, generation, stream and exact rig.
    const auto sameCache=[&]{return cached.Matches(copyAddress,skel,hier,binding,stream,relocated);};
    if(relocated&&move.body)if(auto* n=nr_pose_snap::nodes[slot].load();n&&n->generation==binding&&
        n->skeleton==skel&&n->hierarchy==hier)n->actor=copyAddress;
    const auto receiptExpired=[&](std::uint64_t at){
        return relocated&&(!at||Clock()-at>PermitMs*1000)&&
            (!carriedHuman||move.body||at<=humanCarryThroughUs[slot].load());
    };
    std::int64_t displayTime{};
    std::uint64_t clockReadAt{},receiptUs{};
    std::uint64_t matchedTime{};
    bool projectedRoot{};
    if(!player&&!hold){
        if(TryAcquireSRWLockShared(&p.clockLock)){
            rootClock=p.rootClock;
            const bool current=p.hierarchy.load(std::memory_order_relaxed)==hier&&p.epoch.load(std::memory_order_relaxed)==epoch
                &&p.actor.load(std::memory_order_relaxed)==registered&&p.binding.load(std::memory_order_relaxed)==binding
                &&p.until.load(std::memory_order_acquire)>=nowMs;
            ReleaseSRWLockShared(&p.clockLock);
            if(!current){Note(slot,false);pf::Path(pf::EnemyNotCurrent);return refused(continuity::ClockOwner);}
            clockReadAt=nowMs;
        }else{
            if(!enemyHold){pf::Path(pf::EnemyClockBusy);return refused(continuity::ClockBusy);}
            if(!cached.busy.exchange(true,std::memory_order_acquire)){
                if(sameCache()&&cached.clock.first&&cached.clockReadAt
                    &&nowMs>=cached.clockReadAt&&nowMs-cached.clockReadAt<=OwnerClockCarryUs/1000){
                    rootClock=cached.clock;clockReadAt=cached.clockReadAt;
                }
                cached.busy.store(false,std::memory_order_release);
            }
            if(!clockReadAt){hold=true;holdEvidence.reason=HoldReason::Clock;++gap.clockGap;pf::Set(pf::HoldOwnerClock);}
            else if(rootClock.Presented(nowUs)){++gap.clockCarried;pf::Set(pf::OwnerClockCarried);}
        }
        if(canine){
            const auto clock=dog::clock.load();
            const auto stamp=clock?clock(canine,copyAddress,dogFrame):0;
            if(!stamp||!rootClock.first)return 0;
            T=rootClock.last+static_cast<std::int32_t>(stamp-static_cast<std::uint32_t>(rootClock.last));
        }else if((guardedTwin||(twin&&epoch&&receiver.binding.load()==binding&&standalone::host_timing::humanEnabled.load()))&&!hold)if(const auto read=standalone::host_timing::readClock.load(std::memory_order_relaxed))
            matchedTime=read(copyAddress,receiver.id.load(),receiver.generation.load(),projectedRoot);
        if(!canine&&matchedTime&&rootClock.first)
            T=rootClock.last+static_cast<std::int32_t>(static_cast<std::uint32_t>(matchedTime)-static_cast<std::uint32_t>(rootClock.last));
        else if(!canine&&!hold&&rootClock.first){
            T=rootClock.Presented(nowUs);
            if(!T){++counters.stale;if(!enemyHold){Note(slot,false);pf::Path(pf::Stale);return refused(continuity::ClockTime);}hold=true;holdEvidence.reason=HoldReason::Clock;++gap.clockGap;pf::Set(pf::HoldOwnerClock);}
        }
    }
    const auto clockFn=playerRootTime.load(std::memory_order_acquire);
    auto ownerTime=player&&clockFn&&!hold?clockFn(copyAddress):0;
    if(auto* d=pf::draw;d&&player)d->b=ownerTime; // r67: an enemy record keeps its copy identity in b
    if(player&&clockFn&&!hold){
        if(ownerTime){playerOwnerClock.store(ownerTime,std::memory_order_relaxed);playerOwnerClockAtUs.store(nowUs,std::memory_order_relaxed);}
        else{const auto last=playerOwnerClock.load(std::memory_order_relaxed),at=playerOwnerClockAtUs.load(std::memory_order_relaxed);pf::Set(pf::OwnerClockZero);
            if(last&&at&&nowUs>=at&&nowUs-at<=OwnerClockCarryUs){ownerTime=last+(nowUs-at);++playerOwnerClockCarried;pf::Set(pf::OwnerClockCarried);}
            else if(holdEnabled&&sameBinding){hold=true;++playerHoldOwnerClock;pf::Set(pf::HoldOwnerClock);}
            else{Note(slot,false);pf::Path(pf::NoOwnerClock);return 0;}}
    }
    struct Scratch {bool busy{};std::uint32_t composed[PlayerMaxDwords+64]{};std::uint32_t a[PlayerMaxDwords],b[PlayerMaxDwords],out[PlayerMaxDwords+32],pre[PlayerMaxDwords];};
    static thread_local Scratch scratch{};
    // A moved receiver checks the receipt again at submission, including on
    // retries. Set up the watch only after the last decision and both locks.
    struct FinishScratch {
        std::optional<lr::Job>* output;
        std::uintptr_t actor;
        unsigned cursor;
        const unsigned& reason;
        unsigned capture,sequence{};
        bool peer{};
        Scratch* used{};
        std::optional<lr::MissMap<PlayerMaxDwords>> offsets;
        ~FinishScratch(){
            if(output&&lr::Watching()){
                auto& job=output->emplace();
                job.through=lr::shots.total.load();job.watch.actor=actor;
                job.cursor=cursor;job.valid=cursor!=UINT32_MAX;job.reason=reason;
                job.peer=peer;job.sequence=sequence;job.capture=capture;
                if(used&&offsets)offsets->Save(job,used->pre);
            }
            if(used)used->busy=false;
        }
    } finish{enemy?observation:nullptr,copyAddress,nativeStart,drawReason,unsigned(nowUs)};
    auto& r=Queue(slot,epoch!=0);ReadHumanQueue guard{};
    if(!hold){
        if(!TryAcquireSRWLockShared(&humanRxLocks[slot])){
            if(!(holdEnabled&&sameBinding)){pf::Path(pf::ReceiveBusy);return refused(continuity::ReceiveBusy);}
            hold=true;holdEvidence.reason=HoldReason::ReceiveBusy;
            if(player){++playerHoldReceiveBusy;pf::Set(pf::HoldReceiveBusy);}
            else ++gap.receiveBusy;
        }else guard.lock=&humanRxLocks[slot];
    }
    if(observed){
        if(guard.lock)observed->Sample(slot,epoch);
        if(sameBinding&&binding==epoch&&stream<=0xfffffff)observed->stream=static_cast<unsigned>(stream);
    }
    if(!hold&&twin){
        const auto body=TwinSkeleton(copyAddress);
        if(guardedTwin&&ib::active){ib::active->sender=r.rig.skeleton;ib::active->visible=body;}
        if(guardedTwin&&r.rig&&enemyHold&&(!body||receiver.input.load()==RigInput::WaitingForFresh)){
            ib::Fail(ib::Rig);
            if(!body)receiver.Wait();
            hold=true;holdEvidence.reason=HoldReason::RigWaiting;
        }else if(!r.rig||r.rig.skeleton!=body){
            if(r.rig){ib::Fail(ib::Rig);ib::Result(ib::RigRefusal);}
            if(r.lastSeq)++twinNativeJobs;
            Note(slot,false);pf::Path(pf::RigRefused);
            return refused(!r.rig&&r.epoch==epoch?continuity::EmptyQueue:continuity::Rig);
        }
    }
    if(!hold&&epoch&&(r.epoch!=epoch||!r.rig)){
        if(!(holdEnabled&&sameBinding)){Note(slot,false);pf::Path(pf::QueueReset);return refused(continuity::QueueEpoch);}
        hold=true;holdEvidence.reason=HoldReason::QueueReset;
        if(player){++playerHoldQueueReset;pf::Set(pf::HoldQueueReset);}
    }
    // r60: the lambdas below read this rig, not the queue's, so a hold can run without the receive lock.
    human::Rig rig=hold?human::Rig{}:r.rig;
    bool rich=hold?player:static_cast<bool>(rig);
    if(!hold&&rich&&RigDiffers(rig,BodyRig(skel,hier))){
        ++humanRigRefused;
        {ib::Scope diagnosticOnly(nullptr);NoteRigRefused(slot,rig,BodyRig(skel,hier));}
        Note(slot,false);pf::Path(pf::RigRefused);return refused(continuity::Rig);
    }
    if(scratch.busy){Note(slot,false);pf::Path(pf::ScratchBusy);return refused(continuity::Scratch);}scratch.busy=true;
    finish.used=&scratch;
    const auto replacePre=[&]{
        if(finish.offsets)finish.offsets->Replace();
        return scratch.pre;
    };
    auto& a=scratch.a;auto& b=scratch.b;auto& out=scratch.out;std::uint32_t n{};
    struct Pick {std::uint32_t sequence{},action{};std::uint64_t spawner{};bool receipt{};};
    // Translate one selected list into this PC's command buffer (clip identities -> this PC's ArtItemAnim, P1's own skeleton id,
    // so the same asset P1 played; feathers materialized; r56 per-clip fallback) and write it with the CreateAnimCmds epilogue.
    // r45: no hierarchy gate (an empty pose in an additive slot distorts the body; the rig is checked above, the difference is
    // only counted). Returns 0 when it cannot be drawn; `revoked` = the permission changed meanwhile (then nothing is held).
    bool revoked=false,continuing=false;const std::uint32_t* phaseBase=nullptr;
    std::uint64_t faceLook{};
    const bool lookReadable=player&&nr_player_assets::Read(copyAddress+0x180,faceLook);
    const auto* snapshotLook=player?&faceLook:nullptr;
    bool usedFace=false;
    std::int64_t sourceEvidence{};
    auto& nativeCounts=nativeGaps[player?0:epoch?2:1];
    auto* layerTrace=twin&&epoch?standalone::human_layers::tracing.Get():nullptr;
    if(layerTrace&&layerTrace->actor!=copyAddress)layerTrace=nullptr;
    namespace hc=standalone::human_clip;
    const bool humanCopy=twin&&epoch,stockHuman=humanCopy&&(hc::stockMode.load(std::memory_order_relaxed)||standalone::host_timing::humanAllStates.load());
    const auto liveHuman=[&]{
        std::uint64_t look{};std::uintptr_t instance{},current{},currentHierarchy{};
        return captureBindings[slot].load()==binding&&receiver.Live(copyAddress,binding)&&
            ReadQ(copyAddress+0x180,look)&&look==receiver.look.load()&&nr_player_assets::Rig(copyAddress,instance,current)&&
            current==skel&&(!carriedHuman||instance==p.humanInstance.load())&&
            ReadQ(current+SkelHierarchy,currentHierarchy)&&currentHierarchy==hier&&
            ordinaryTwinActors[slot].load()==registered&&moveCurrent();
    };
    if(stockHuman&&!liveHuman()){++hc::totals.lifeChanges;Note(slot,false);return refused(continuity::Life);}
    const auto readAsset=[](std::uintptr_t at,auto& value){return nr_player_assets::Read(at,value);};
    static thread_local hc::Dependencies dependencies;
    static thread_local hc::RawCandidates candidates;
    const auto resolve=[&](std::uint32_t* words,std::uint32_t count,bool held,unsigned observedSequence,bool retained=false)->std::uint32_t{
        if(issue&&!held&&!continuing)*issue={};
        if(layerTrace)layerTrace->expected=standalone::human_layers::Output({words,count},[](std::uint64_t id,float phase){
            return standalone::human_layers::Layer{id,phase,1,0};
        });
        if(!ListValid(words,count,rich)){++counters.rxInvalid;return 0;}
        std::uint32_t o=0;std::uintptr_t playerTable{};bool tableTried=false;nr_player_assets::LayerTables peerLayers{};
        const auto baseTable=[&]{
            if(!tableTried){playerTable=nr_player_assets::BaseTable(copyAddress,skel);tableTried=true;}
            return playerTable;
        };
        const bool fallback=rich&&(!player||playerFallback.load(std::memory_order_relaxed));ClipFallback layers{};
        const bool infected=twin&&rich&&!epoch&&!canine;
        const bool sampleRequired=layerTrace&&layerTrace->life&&rich&&!held&&!continuing;
        const bool probing=sampleRequired||(stockHuman&&rich);
        hc::JobPairs jobPairs;
        if(sampleRequired)dependencies.Reset();
        const auto observeRequired=[&](const unsigned* c){
            if(!sampleRequired)return;
            std::uint64_t actorId{};unsigned generation{};
            if(captureBindings[slot].load()!=binding||p.actor.load()!=registered||p.binding.load()!=binding||!moveCurrent()||
               !ReadQ(copyAddress+0xc0,actorId)||actorId!=layerTrace->life.guest||
               !ReadD(copyAddress+0x94,generation)||generation!=layerTrace->life.generation)return;
            auto required=dependencies.Required(c);
            constexpr auto overflow=1u<<16;
            if(!required||(required&overflow))hc::journal.Untracked();
            required&=~overflow;
            while(required){
                const auto& raw=dependencies.misses[std::countr_zero(required)];required&=required-1;
                hc::journal.Miss(layerTrace->life,layerTrace->frame,raw,layerTrace->samples,[&](hc::Sample& s){
                    const auto read=[](std::uintptr_t at,auto& v){return nr_player_assets::Read(at,v);};
                    s.consumer=CmdOp(c[0]);s.binding=binding;read(copyAddress+0x180,s.look);
                    s.assetLookup=raw.assetLookup;s.layerReadable=raw.layerReadable;s.layerLimit=raw.layerLimit;
                    s.signedRig=rig.skeleton;s.signedHierarchy=rig.hierarchy;s.signedJoints=rig.joints;
                    const auto actual=BodyRig(skel,hier);s.rig=actual.skeleton;s.hierarchy=actual.hierarchy;s.joints=actual.joints;
                    const auto save=[&](std::uintptr_t table,std::uintptr_t p){s.candidates[s.count++]={table,hc::Inspect(p,read)};};
                    save(0,raw.exact);save(raw.baseTable,raw.base);
                    for(unsigned j=0;j<raw.layerCount;++j)save(raw.table[j],raw.layer[j]);
                    const auto packageIndex=nr_clip_miss::PackageOf(raw.clip,raw.source,true);
                    if(packageIndex<nr_clip_packages::PackageCount){
                        s.package=nr_clip_packages::Names[packageIndex];s.indexedKiB=nr_clip_packages::Kilobytes[packageIndex];
                        s.resident=hc::ResidentAtMiss(hc::managerAddress.load(),hc::BankKey(s.package),read);
                    }
                });
            }
        };
        nr_infected_clips::ResolverKey journalKey{};
        if(infected){
            ReadQ(copyAddress+0xc0,journalKey.actorId);
            ReadD(copyAddress+0x94,journalKey.generation);
            journalKey.binding=binding;journalKey.bodySkeleton=rig.skeleton;journalKey.jobHierarchy=hierId;
        }
        const auto refuse=[&]{
            if(layerTrace&&(layers.refused==ClipFallback::Refusal::FootPlacement||layers.refused==ClipFallback::Refusal::FinalPose))
            {
                layerTrace->result.required=true;layerTrace->result.fallback=true;
                layerTrace->result.fallbacks|=layers.refused==ClipFallback::Refusal::FootPlacement?
                    standalone::human_layers::RequiredFeet:standalone::human_layers::RequiredOutput;
            }
            if(player)switch(layers.refused){
            case ClipFallback::Refusal::FootPlacement:++playerRefusedFootPlacement;break;
            case ClipFallback::Refusal::FinalPose:++playerRefusedFinalPose;break;
            case ClipFallback::Refusal::SlotRange:++playerRefusedSlotRange;break;
            default:break;}
            if(layers.missing)++humanMissingClip;return 0u;};
        bool hasClip=false;
        for(std::uint32_t i=0;i<count;){const auto sz=CmdSize(words[i]);
            if(canine){
                switch(CmdOp(words[i])){
                case nr_census::OpClip:hasClip=true;break;
                case nr_census::OpHeader:case nr_census::OpTerm:case nr_census::OpBlend:
                case nr_census::OpFeather:case nr_census::OpFlip:case nr_census::OpMirror:
                case nr_census::OpEmpty:break;
                default:return 0;
                }
            }
            if(CmdOp(words[i])==nr_census::OpClip){std::uint64_t id{};std::memcpy(&id,words+i+2,8);
                const auto face=player?nr_player_face::FindTrack(id):nr_player_face::Track{};
                std::uintptr_t anim{};
                if(face){
                    const auto* receivingFaceBank=rich?nr_player_face::Receiver(faceLook,rig.skeleton,rig.hierarchy):nullptr;
                    const auto tables=[&](const auto& accept){
                        if(accept(nr_player_assets::Clip(baseTable(),id)))return;
                        if(!peerLayers.read)peerLayers.Capture(copyAddress,skel,playerTable);
                        for(unsigned k=0;k<peerLayers.count;++k)
                            if(accept(nr_player_assets::Clip(peerLayers.tables[k],id)))return;
                    };
                    const auto describe=[](std::uintptr_t asset,nr_player_face::Asset& out){
                        std::uintptr_t data{};
                        return nr_player_assets::Read(asset+nr_player_face::ItemName,out.sid)&&
                            ReadD(asset+nr_player_face::ItemSource,out.source)&&ReadQ(asset+ClipData,data)&&data&&
                            ReadD(data+HierarchyId,out.hierarchy)&&nr_player_assets::Read(data+0x22,out.frames);
                    };
                    const bool advance=continuing&&phaseBase&&phaseBase[i+5]!=words[i+5];
                    const float previous=advance?F(phaseBase[i+5]):0.f;
                    const auto selected=nr_player_face::Resolve(face,receivingFaceBank,words[i+1],F(words[i+5]),
                        advance?&previous:nullptr,lookup,describe,tables);
                    anim=selected.pointer;
                    if(anim){
                        words[i+5]=U(selected.phase);usedFace=true;
                        if(selected.clamped)++nativeCounts.clamped;
                        if(selected.remapped)++playerFaceRemapped;else ++playerFaceExact;
                    }else ++playerFaceMissing;
                }else anim=lookup(words[i+1],id);
                if(probing){
                    candidates.clip=id;candidates.source=words[i+1];candidates.slot=words[i+4];
                    candidates.exact=anim;candidates.base=candidates.baseTable=0;candidates.layerCount=0;
                }
                const bool strictTwin=twin&&rich;
                bool rejectedCandidate=false;
                bool acrossHierarchy=false;
                std::uint32_t selectedHierarchy{};
                auto strictReason=hc::Decision::NoTableAsset;
                const auto compatibleTwin=[&](std::uintptr_t asset){
                    if(!asset)return false;
                    std::uint32_t authored{};
                    const auto match=CompareTwinClip(asset,words[i+1],id,hierId,authored);
                    if(match==ClipMatch::Exact)return true;
                    if(humanCopy){
                        if(match==ClipMatch::Hierarchy)strictReason=hc::Decision::Strict;
                        else if(strictReason==hc::Decision::NoTableAsset)
                            strictReason=match==ClipMatch::Name?hc::Decision::WrongSid:match==ClipMatch::Source?hc::Decision::WrongSource:hc::Decision::Data;
                    }
                    if(infected&&match==ClipMatch::Hierarchy){
                        acrossHierarchy=true;selectedHierarchy=authored;return true;
                    }
                    if(infected&&issue&&!held&&!continuing){
                        switch(match){
                        case ClipMatch::Name: ++nr_infected_pose::nameRefusals;break;
                        case ClipMatch::Source: ++nr_infected_pose::sourceRefusals;break;
                        case ClipMatch::Data: ++nr_infected_pose::dataRefusals;break;
                        default:break;
                        }
                    }
                    rejectedCandidate=true;return false;
                };
                if(strictTwin&&!compatibleTwin(anim))anim=0;
                if(!face&&!anim&&rich){
                    const auto table=baseTable();
                    if(probing)candidates.baseTable=table;
                    anim=nr_player_assets::Clip(table,id,infected?&rejectedCandidate:nullptr,probing?&candidates.base:nullptr);
                    if(strictTwin&&!compatibleTwin(anim))anim=0;
                    // Twelve Weeks' second and last tier is the receiving rig's native
                    // base AnimTable lookup. It includes the table's own retarget sources.
                    if(!anim&&!infected&&(player||strictTwin)){
                        if(!peerLayers.read)peerLayers.Capture(copyAddress,skel,playerTable);
                        for(unsigned layer=0;layer<peerLayers.count&&!anim;++layer){
                            if(probing){
                                candidates.table[layer]=peerLayers.tables[layer];
                                candidates.layer[layer]=0;candidates.layerCount=layer+1;
                            }
                            const auto asset=nr_player_assets::Clip(peerLayers.tables[layer],id,nullptr,probing?&candidates.layer[layer]:nullptr);
                            std::uintptr_t assetData{};std::uint32_t assetHierarchy{};
                            if(strictTwin){
                                if(compatibleTwin(asset)){anim=asset;++twinLayerClips;}
                            }else if(asset&&ReadQ(asset+ClipData,assetData)&&assetData&&ReadD(assetData+HierarchyId,assetHierarchy)&&assetHierarchy==hierId){
                                anim=asset;
                            }
                        }
                    }
                }
                bool mappedHuman=false;
                if(humanCopy&&rich){
                    hc::Selection chosen{anim,anim?hc::Decision::Same:strictReason};
                    if(!anim&&stockHuman){
                        const auto phase=continuing&&phaseBase?F(phaseBase[i+5]):F(words[i+5]);
                        chosen=hc::FromActorTables(candidates,rig,phase,stockHuman,readAsset,[&](const hc::Pair& pair){
                            return jobPairs.Get(pair,[&](const hc::Pair& key){
                                return hc::CheckPair(key,skel,hc::retargetImage.load(),readAsset,stockTables.row,stockTables.skeleton);
                            });
                        });
                        anim=chosen.asset;mappedHuman=anim!=0;
                    }
                    hc::totals.Note(words[i+1],rig.skeleton,chosen.decision);
                }
                if(infected&&!held&&(acrossHierarchy||!anim)&&captureBindings[slot].load(std::memory_order_acquire)==binding){
                    journalKey.sourceSkeleton=words[i+1];
                    using nr_infected_clips::Resolution;
                    const auto result=anim?Resolution::AcrossHierarchy:
                        rejectedCandidate?Resolution::RefusedCandidate:Resolution::TrueMiss;
                    nr_infected_clips::resolverJournal.Note(slot,journalKey,id,result,selectedHierarchy);
                }
                if(strictTwin&&!canine&&!epoch&&!held&&!continuing&&nr_infected_clips::Index(words[i+1])!=nr_infected_clips::Count){
                    if(anim)nr_infected_clips::banks.Resolved(words[i+1],id);
                    else{
                        const auto exact=nr_clip_miss::PackageOf(id,words[i+1],true);
                        nr_infected_clips::banks.Missing(words[i+1],id,nr_clip_miss::PackageName(exact),rejectedCandidate,nowMs);
                    }
                }
                std::uintptr_t data{};std::uint32_t clipHier{};
                if(canine){
                    std::uint16_t frames{};
                    if(!anim||!ReadQ(anim+ClipData,data)||!data||!ReadD(data+HierarchyId,clipHier)||clipHier!=hierId||
                       !nr_player_assets::Read(data+0x22,frames)||!frames||!std::isfinite(F(words[i+5]))||
                       F(words[i+5])<0||F(words[i+5])>float(frames-1))return 0;
                }
                if(!anim){++counters.clipMissing;if(strictTwin)++twinUnresolvedClips;
                    if(finish.output){
                        if(!finish.offsets)finish.offsets.emplace();
                        if(retained&&i+6<=PlayerMaxDwords)
                            finish.offsets->Mark(i,rejectedCandidate,observedSequence,unsigned(displayTime),rig.skeleton);
                        else ++finish.offsets->omitted;
                    }
                    if(continuing&&phaseBase&&phaseBase[i+5]!=words[i+5])return 0;
                    if(!held&&!face)nr_clip_miss::Record(player?nr_clip_miss::Kind::Player:nr_clip_miss::Kind::Enemy,slot,words[i+1],id);
                    // Only a lookup miss can produce an empty slot. If a returned
                    // asset failed identity or data validation, leave this list uncommitted.
                    if(infected&&rejectedCandidate)return 0;
                    if(player)++playerClipsMissing;
                    if((epoch||face)&&!fallback){if(player)++playerRefusedMissingClip;++humanMissingClip;return 0;}
                    const auto slotIndex=words[i+4];
                    if(fallback&&!layers.Missing(slotIndex))return refuse();
                    if(sampleRequired){
                        candidates.assetLookup=nr_player_assets::engine.lookup!=nullptr;
                        candidates.layerReadable=peerLayers.readable;candidates.layerLimit=peerLayers.bounded;
                        dependencies.Missing(candidates);
                    }
                    words[o]=MakeCmd(nr_census::OpEmpty,2);words[o+1]=slotIndex;o+=2;}
                else{if(!ReadQ(anim+ClipData,data)||!ReadD(data+HierarchyId,clipHier)||clipHier!=hierId)++counters.clipGate; // counted only
                    if(!face&&continuing&&phaseBase&&words[i+5]!=phaseBase[i+5]){
                        std::uint16_t frames{};
                        if(!data||(!infected&&!mappedHuman&&clipHier!=hierId)||!nr_player_assets::Read(data+0x22,frames)||frames<2)return 0;
                        const auto last=static_cast<float>(frames-1),base=F(phaseBase[i+5]);
                        if(!std::isfinite(base)||base<0.f||base>last)return 0;
                        if(F(words[i+5])>last){words[i+5]=U(last);++nativeCounts.clamped;}
                    }
                    std::memmove(words+o,words+i,24);const std::uint64_t pointer=anim;std::memcpy(words+o+2,&pointer,8);
                    if(fallback&&!layers.Command(words+o))return refuse();
                    if(sampleRequired)dependencies.Command(words+o);
                    o+=6;}}
            else{if(rich&&CmdOp(words[i])==nr_census::OpFeather&&!nr_player_assets::Materialize(copyAddress,skel,rig.skeleton,words+i,slot))return 0;
                if(o!=i)std::memmove(words+o,words+i,sz*4ull);
                if(fallback&&!layers.Command(words+o,infected)){observeRequired(words+o);return refuse();}
                if(sampleRequired)dependencies.Command(words+o);
                o+=sz;}
            i+=sz;}
        if(canine&&!hasClip)return 0;
        if(layers.missing&&layerTrace){layerTrace->result.fallback=true;layerTrace->result.fallbacks|=standalone::human_layers::EmptyOptional;}
        if(layers.missing){if(player){++playerFallbackLists;playerLayersZeroed+=layers.zeroed;}
            else{++enemyFallbackLists;enemyLayersZeroed+=layers.zeroed;}}
        return o;
    };
    auto commands=continuity::Commands::Direct;
    const auto submit=[&](const std::uint32_t* words,std::uint32_t o,const Pick& pick,std::uint32_t saved,HeldBlend blend={},nr_pose_snap::Node* node=nullptr)->std::uintptr_t{
        // Clip lookup or a cached-frame retry can span an appearance change.
        if(twin){
            const auto body=TwinSkeleton(copyAddress);
            if(guardedTwin&&ib::active){ib::active->sender=rig.skeleton;ib::active->visible=body;}
            const bool cachedOnly=guardedTwin&&hold&&!saved;
            if(!rig||(!body?!cachedOnly:body!=rig.skeleton)||RigDiffers(rig,BodyRig(skel,hier))||
               (guardedTwin&&(!receiver.Live(copyAddress,binding)||receiver.input.load()==RigInput::Different||
                              (!cachedOnly&&receiver.input.load()!=RigInput::Ready)))){
                if(guardedTwin){ib::Fail(ib::Rig);ib::Result(ib::RigRefusal);}
                ++twinNativeJobs;revoked=true;return 0;
            }
        }
        std::uint64_t lookNow{};
        if((lookReadable&&(!nr_player_assets::Read(copyAddress+0x180,lookNow)||lookNow!=faceLook))||
           (usedFace&&BodyRig(skel,hier)!=rig)){
            revoked=true;return 0;
        }
        if(ticket.gate&&ticket.Read()!=admission){ib::Fail(ib::Lease);revoked=true;return 0;}
        if(humanEpochs[slot].load(std::memory_order_acquire)!=epoch||p.epoch.load(std::memory_order_relaxed)!=epoch
            ||(!hold&&p.until.load(std::memory_order_acquire)<nowMs)
            ||(hold?streamRevision[slot].load(std::memory_order_acquire)!=stream:poseRevision[slot].load(std::memory_order_acquire)!=revision)
            ||p.actor.load()!=registered||p.binding.load()!=binding||p.hierarchy.load()!=hier){ib::Fail(ib::Job);revoked=true;return 0;}
        std::uintptr_t buffer{};std::uint32_t cursor{};
        if(!ReadQ(list,buffer)||!ReadD(list+12,cursor)){++counters.writeFailed;return 0;}
        if(replaceNative){
            if(cursor!=nativeStart){if(player)++playerCursorMoved;else ++counters.writeFailed;return 0;}
        }else if(epoch){
            if(nativeStart>cursor||o>cursor-nativeStart){++humanNativeSpanRefused;return 0;}
            cursor=nativeStart;
        }
        // Each actor has its own persistent referenced pose blocks. Compose with them only while their writer is held.
        nr_pose_snap::Access gapAccess;const auto group=player?0:epoch?2:1;
        if(!node&&replaceNative&&(player||enemyHold)&&gapAccess.Lock(slot,copyAddress,skel,hier,binding,nr_pose_snap::stats[group],snapshotLook))node=gapAccess.node;
        const auto localDraws=guardedTwin?nr_infected_pose::entries[slot].localDraws.load(std::memory_order_acquire):0;
        const bool sameLastDraw=node&&node->localDraws==localDraws;
        enum class Mix {Normal,Advance,Hold,Recover};Mix mix=Mix::Normal;
        nr_pose_snap::Node::Gap nextGap{};float recovery=1.f;
        if(!matchedTime&&node&&replaceNative&&(player||enemyHold)){
            if(sameLastDraw)nextGap=node->gap;
            if(nextGap.stream!=stream||nextGap.revision!=revision||nextGap.timeline!=rootClock.timeline||nowUs<nextGap.drawnUs||
               (sourceEvidence&&sourceEvidence+nr_pose_snap::MaxSpanUs<nextGap.source)||
               (nextGap.drawnUs&&nowUs-nextGap.drawnUs>(enemy&&epoch?HumanVisualGraceMs:PlayerHoldMs)*1000))nextGap={};
            if(nextGap.source&&sourceEvidence>nextGap.source&&!hold&&!nextGap.recoverUs)nextGap.recoverUs=nowUs;
            if(nextGap.recoverUs){
                if(nowUs<nextGap.recoverUs)nextGap={};
                else if(nowUs-nextGap.recoverUs<GapRecoveryUs){
                    recovery=static_cast<float>(nowUs-nextGap.recoverUs)/static_cast<float>(GapRecoveryUs);mix=Mix::Recover;
                }else nextGap={};
            }
            if(mix==Mix::Normal){
                if(continuing&&(!nextGap.source||nextGap.source!=sourceEvidence||displayTime>nextGap.display)){
                    mix=Mix::Advance;
                    const auto first=nextGap.source==sourceEvidence?nextGap.drawnUs:nowUs;
                    nextGap={stream,revision,first,0,sourceEvidence,displayTime,rootClock.timeline};
                }
                else if(nextGap.source){mix=Mix::Hold;displayTime=nextGap.display;}
            }
            if(mix!=Mix::Normal){
                if(o<4||o+12>std::size(scratch.composed))return 0;
                auto* cmd=scratch.composed;unsigned len=o-2;std::memcpy(cmd,words,len*sizeof(*cmd));
                // Preserve endpoint stores in the original job, including when a restored pose supplies the final draw.
                if(mix==Mix::Hold)len+=nr_pose_snap::Ref(cmd+len,0x21,0,node->pose[2]);
                else{
                    if(mix==Mix::Advance)len+=nr_pose_snap::Ref(cmd+len,0x22,0,node->pose[2]);
                    else{cmd[1]=(std::max)(cmd[1],2u);len+=nr_pose_snap::Recover(cmd+len,node->pose[2],recovery);}
                }
                cmd[len++]=MakeCmd(nr_census::OpTerm,2);cmd[len++]=0;words=cmd;o=len;
            }
        }
        standalone::infected_pose_recovery::Sample locomotion{};
        auto shownTime=displayTime;
        if(node && matchedTime && guardedTwin && enemyHold && !pinned && displayTime){
            const auto last=sameLastDraw?node->locomotion:standalone::infected_pose_recovery::Sample{};
            locomotion=standalone::infected_pose_recovery::Select(last,
                {stream,revision,rootClock.timeline,admission},standalone::ordinary_transition::Frame(),nowUs,displayTime);
            if(locomotion.saved){
                unsigned capacity{};
                const unsigned available=ReadD(list+8,capacity)&&cursor<=capacity?capacity-cursor:0;
                const auto len=nr_pose_snap::LocomotionTail(scratch.composed,
                    (std::min)(available,static_cast<unsigned>(std::size(scratch.composed))),
                    words,o,node->pose[2],last,locomotion);
                if(len){
                    words=scratch.composed;o=len;shownTime=locomotion.shown;
                }else {locomotion.saved=false;locomotion.shown=displayTime;}
            }
        }
        if(nativeMelee()||(twin&&streamRevision[slot].load(std::memory_order_acquire)!=stream)){revoked=true;return 0;}
        if(matchedTime){
            const auto read=standalone::host_timing::readClock.load(std::memory_order_relaxed);
            bool stillProjected{};
            if(!read||read(copyAddress,receiver.id.load(),receiver.generation.load(),stillProjected)!=matchedTime || stillProjected!=projectedRoot){revoked=true;return 0;}
        }
        if(stockHuman){
            if(!liveHuman()||BodyRig(skel,hier)!=rig){++hc::totals.lifeChanges;revoked=true;return 0;}
            unsigned capacity{};
            if(!ReadD(list+8,capacity)||cursor>capacity||o>capacity-cursor){
                ++hc::totals.bufferRefusals;revoked=true;return 0;
            }
        }
        if(guardedTwin&&(matchedTime||canine)&&replaceNative){
            unsigned capacity{};
            if(!ReadD(list+8,capacity)||cursor>capacity||o>capacity-cursor)return 0;
        }
        if(relocated){
            // Human ownership was rechecked by nativeMelee above, including the AI handoff.
            const auto owns=guardedTwin?standalone::host_timing::nativeInfected.load():nullptr;
            if(protectedJob||(owns&&owns(copyAddress,receiver.id,receiver.generation))||receiptExpired(receiptUs)){
                ib::Fail(ib::Job);revoked=true;return 0;
            }
        }
        if(!moveCurrent()){ib::Fail(ib::Job);revoked=true;return 0;}
        // The list is private until this callback returns. Restore the complete
        // cursor and tail before falling through to stock if placement loses ownership.
        std::array<std::uint32_t,4> original{};
        if(canine){
            if(!buffer||!dog::Live(canine,copyAddress)||dog::Registered(slot,binding)!=canine||
               dog::Of(JobRig(ctx))!=dog::ForJob(slot,binding).rig||ticket.Read()!=admission||
               !nr_player_assets::Read(list+12,original)||original[0]!=cursor)return 0;
        }
        if(cursor>UINT32_MAX-o||!WriteBytes(buffer+4ull*cursor,words,o*4ull)){++counters.writeFailed;return 0;}
        const std::uint32_t next=cursor+o;const std::uint64_t zero8=0;const std::uint32_t zero4=0;
        if(canine){
            const std::uint32_t pending[]{next,0,0,0};
            const auto place=dog::place.load();
            if(!place||!WriteBytes(list+12,pending,sizeof(pending))||ticket.Read()!=admission||
               captureBindings[slot].load()!=binding||streamRevision[slot].load()!=stream||
               !place(canine,copyAddress,static_cast<unsigned>(displayTime),receiptUs,dogFrame)){
                if(!WriteBytes(list+12,original.data(),sizeof(original)))++counters.writeFailed;
                ++dog::refused;return 0;
            }
            ++dog::applied;
        }else if(!WriteBytes(list+12,&next,4)||!WriteBytes(list+16,&zero8,8)||!WriteBytes(list+24,&zero4,4)){++counters.writeFailed;return 0;}
        if(node&&replaceNative&&(player||enemyHold)){node->gap=nextGap;node->locomotion=locomotion;node->localDraws=localDraws;}
        // Only describe the successful submission. Held retries use the existing
        // fallback evidence and cannot inherit a failed attempt's command path.
        if(observed&&!hold)observed->commands=continuing?continuity::Commands::Advanced:commands;
        if(mix==Mix::Advance)++nativeCounts.advanced;
        if(mix==Mix::Hold)++nativeCounts.held;
        if(mix==Mix::Recover)++nativeCounts.recovered;
        if(enemyHold&&displayTime&&TryAcquireSRWLockExclusive(&p.displayLock)){
            const bool heldPose=mix==Mix::Hold||(hold&&mix==Mix::Normal&&!continuing);
            p.display={copyAddress,binding,stream,nowMs,displayTime,recovery,mix!=Mix::Normal||continuing,rootClock.timeline,heldPose,pick.sequence};ReleaseSRWLockExclusive(&p.displayLock);
        }
        if(layerTrace){
            auto& evidence=layerTrace->result;evidence.peer=true;evidence.sequence=pick.sequence;
            evidence.after=blend.newer.sequence;evidence.alpha=blend.alpha;
            if(blend.older.sequence)evidence.sequence=blend.older.sequence;
            evidence.fallback|=hold||mix!=Mix::Normal;
            if(hold||mix==Mix::Hold)evidence.fallbacks|=standalone::human_layers::Held;
            if(mix==Mix::Recover)evidence.fallbacks|=standalone::human_layers::Recovery;
            if(blend.newer.sequence)layerTrace->expected={}; // The two endpoint weights belong to the composed job.
        }
        if(guardedTwin&&ib::active&&!hold&&mix!=Mix::Hold){
            ib::active->history.selected=stream;ib::active->history.selectedBinding=binding;
        }
        if(guardedTwin)ib::Played(pick.sequence,hold||mix==Mix::Hold,unsigned(mix==Mix::Hold&&!hold?HoldReason::GapPose:holdEvidence.reason));
        if(finish.output){finish.peer=true;finish.sequence=pick.sequence;finish.capture=unsigned(shownTime);}
        if(!canine&&(guardedTwin||(humanCopy&&matchedTime))){if(const auto note=ordinaryDraw.load())note(slot,copyAddress,binding,pick.sequence,shownTime,hold||mix==Mix::Hold,displayTime,
            mix==Mix::Hold&&!hold?HoldEvidence{HoldReason::GapPose}:holdEvidence,words,o);}
        ++counters.frames;if(epoch)++humanFrames;drawnAt[slot].store(nowMs,std::memory_order_relaxed);Note(slot,true);
        if(epoch)humanDrawEpoch[slot].store(epoch,std::memory_order_release);
        if(player&&pick.receipt&&!continuing&&mix!=Mix::Recover&&mix!=Mix::Hold){drawResource.store(skel,std::memory_order_relaxed);drawBoot.store(pick.spawner,std::memory_order_relaxed);drawJobAt.store(nowMs,std::memory_order_relaxed);
            drawAction.store(pick.action,std::memory_order_relaxed);drawSequence.store(pick.sequence,std::memory_order_release);}
        if((player||enemyHold)&&saved&&!cached.busy.exchange(true,std::memory_order_acquire)){
            std::memcpy(cached.d.data(),scratch.pre,saved*4ull);cached.n=saved;cached.epoch=epoch;cached.rig=rig;
            if((!continuing&&mix!=Mix::Hold)||!cached.atMs||cached.pick[0]!=pick.sequence||cached.revision!=stream)cached.atMs=nowMs;
            cached.revision=stream;cached.look=faceLook;cached.receivedUs=receiptUs;
            cached.pick[0]=pick.sequence;cached.pick[1]=pick.action;cached.spawner=pick.spawner;
            cached.actor=copyAddress;cached.binding=binding;cached.skeleton=skel;cached.hierarchy=hier;
            cached.clock=rootClock;cached.clockReadAt=clockReadAt;cached.blend=blend;cached.rootTime=displayTime;
            cached.busy.store(false,std::memory_order_release);}
        return buffer+4ull*(cursor+1);
    };
    const auto commit=[&](std::uint32_t* words,std::uint32_t count,const Pick& pick,bool held)->std::uintptr_t{
        if((player||enemyHold)&&!held)std::memcpy(replacePre(),words,count*4ull);
        const auto resolved=resolve(words,count,held,pick.sequence,enemyHold&&!held);
        const auto result=resolved?submit(words,resolved,pick,held?0:count):0;
        if(held&&observed)observed->Retry(resolved!=0,result!=0);
        return result;
    };
    // r57 Twelve Weeks hold-last-good (anim-hooks.cpp, ND's underrun rule): when the newest list cannot be drawn, re-draw the
    // last cleanly drawn one for at most PlayerHoldMs (their kAnimStaleMs) instead of a one-frame switch to the copy's own
    // animation; older than that, the copy's own CreateAnimCmds runs.
    const auto fail=[&](HoldReason why)->std::uintptr_t{
        holdEvidence.reason=why;
        if(observed)observed->gap=static_cast<unsigned char>(why);
        if(guardedTwin&&ib::active)ib::active->holdReason=unsigned(why);
        if(layerTrace){layerTrace->result.fallback=true;layerTrace->result.fallbacks|=standalone::human_layers::NativeRetry;}
        pf::Set(pf::FailCalled);if(revoked)pf::Set(pf::Revoked);
        if(revoked||(!enemyHold&&(!player||!playerHoldLastGood.load(std::memory_order_relaxed)))){
            Note(slot,false);return refused(revoked?continuity::Revoked:continuity::NoHold);}
        if(cached.busy.exchange(true,std::memory_order_acquire)){Note(slot,false);return refused(continuity::CacheBusy);}
        const bool sameCopy=player
            ? cached.Matches(copyAddress,skel,hier,binding,stream)&&cached.rig==BodyRig(skel,hier)&&cached.look==faceLook
            : sameCache()&&(!cached.rig||!RigDiffers(cached.rig,BodyRig(skel,hier)));
        const auto holdMs=enemy&&epoch?HumanVisualGraceMs:PlayerHoldMs;
        const bool sameTimeline=!cached.clock.timeline||((!rootClock.timeline||rootClock.timeline==cached.clock.timeline)&&cached.clock.Presented(nowUs));
        // Queue reads obey the script's fresh-input floor. A cached pose
        // retained through a relocation must not bypass it on a clock gap.
        const bool allowed=!relocated||(permitted&&!pinned&&
            (carriedHuman||(ticket.gate&&ob::AfterFloor(cached.pick[0],ticket.gate->Floor(ticket.lease))))&&
            !receiptExpired(cached.receivedUs));
        const bool fresh=allowed&&sameCopy&&cached.epoch==epoch&&nowMs>=cached.atMs&&
            (pinned||(sameTimeline&&nowMs-cached.atMs<=holdMs));
        if(auto* d=pf::draw;d&&cached.atMs&&nowMs>=cached.atMs)
            d->e[3]=static_cast<std::uint8_t>((std::min<std::uint64_t>)(255,(nowMs-cached.atMs)/10));
        const bool any=cached.n!=0,expired=any&&nowMs>=cached.atMs&&nowMs-cached.atMs>holdMs;
        std::uint32_t count=0;Pick pick{};HeldBlend blend{};
        if(observed&&!fresh)observed->check=!any?continuity::NoCache:
            cached.revision!=stream?continuity::CacheStream:!sameCopy?continuity::CacheBody:
            cached.epoch!=epoch?continuity::CacheEpoch:nowMs<cached.atMs?continuity::ClockOrder:
            !sameTimeline?continuity::Timeline:continuity::Expired;
        if(fresh){
            count=cached.n;std::memcpy(out,cached.d.data(),count*4ull);pick={cached.pick[0],cached.pick[1],cached.spawner,true};
            rig=cached.rig;rich=player||static_cast<bool>(rig);blend=cached.blend;displayTime=cached.rootTime;receiptUs=cached.receivedUs;
            if(cached.clock.timeline)rootClock=cached.clock;
        }
        cached.busy.store(false,std::memory_order_release);
        if(!fresh){
            if(player){if(any)++playerHoldExpired;pf::Set(pf::FailExpired);}
            else if(enemy&&expired){++gap.expired;pf::Set(pf::FailExpired);}
            Note(slot,false);return 0;
        }
        if(enemyHold||(player&&replaceNative)){
            hold=true; // a redraw cannot renew the original capture or acknowledge a new action
            nr_pose_snap::Access access;
            if(blend.older.sequence&&access.Lock(slot,copyAddress,skel,hier,binding,nr_pose_snap::stats[player?0:epoch?2:1],snapshotLook)&&access.node->revision==blend.revision){
                const int older=access.Find(blend.older),newer=blend.newer.sequence?access.Find(blend.newer):-1;
                if(older>=0&&(!blend.newer.sequence||newer>=0)){
                    std::uint32_t pose[20]{MakeCmd(nr_census::OpHeader,2),2};
                    unsigned used=2;
                    if(newer>=0)used+=nr_pose_snap::Blend(pose+used,access.node->pose[older],access.node->pose[newer],blend.alpha);
                    else used+=nr_pose_snap::Ref(pose+used,0x21,0,access.node->pose[older]);
                    pose[used++]=MakeCmd(nr_census::OpTerm,2);pose[used++]=0;
                    const auto drawn=submit(pose,used,pick,0,{},access.node);
                    if(drawn){if(player)++playerHeldLastGood;else{++gap.heldBlend;++gap.held;}pf::Set(pf::FailDrewLastGood);}else Note(slot,false);
                    if(!drawn)refused(continuity::HeldSubmit);
                    else if(observed&&layerTrace&&newer>=0){
                        auto& evidence=layerTrace->result;
                        evidence.sequence=blend.older.sequence;evidence.after=blend.newer.sequence;evidence.alpha=blend.alpha;
                    }
                    return drawn;
                }
            }
        }
        const auto answer=commit(out,count,pick,true);
        if(answer){
            if(player){++playerHeldLastGood;pf::Set(pf::FailDrewLastGood);}
            else{++gap.held;pf::Set(pf::FailDrewLastGood);}
        }else Note(slot,false);
        return answer;
    };
    if(hold){pf::Set(pf::Hold);pf::Path(pf::HoldDraw);return fail(holdEvidence.reason);}
    if(player&&ownerTime&&r.next){const auto anchor=r.e[(r.next-1)%r.e.size()].t;
        T=anchor+static_cast<std::int32_t>(static_cast<std::uint32_t>(ownerTime)-static_cast<std::uint32_t>(anchor));pf::Set(pf::OwnerTimeUsed);}
    std::array<Meta,InfectedRing> m{};int newest=-1,before=-1,after=-1,older=-1;
    const auto queueSize=static_cast<unsigned>(r.e.size());
    const bool delayedInfected=guardedTwin&&matchedTime&&enemyHold&&!pinned;
    const unsigned history=delayedInfected?queueSize:Ring;
    for(unsigned back=0;back<history;++back){
        const unsigned i=(r.next-1-back)%queueSize;
        const auto g=r.e[i].gen.load(std::memory_order_acquire);if(!g||(g&1))continue;
        // Keep receiving during a paired move. Only samples from this side of the last hard handoff may resume the body.
        if(enemy&&r.e[i].stream!=stream)continue;
        if(ticket.gate&&!ob::AfterFloor(r.e[i].sequence,ticket.gate->Floor(ticket.lease)))continue;
        m[i]={g,r.e[i].n,r.e[i].t};std::atomic_thread_fence(std::memory_order_acquire);
        if(r.e[i].gen.load(std::memory_order_acquire)!=g||!m[i].n){m[i]={};continue;}
        if(newest<0||m[i].t>m[newest].t)newest=static_cast<int>(i);
        if(m[i].t<=T&&(before<0||m[i].t>m[before].t))before=static_cast<int>(i);
        if(m[i].t>T&&(after<0||m[i].t<m[after].t))after=static_cast<int>(i);}
    if(auto* d=pf::draw){ // r61: the playback time and the lists it saw, as offsets from it
        d->a=T;int oldest=-1;std::uint8_t kept=0;
        for(unsigned i=0;i<queueSize;++i)if(m[i].n){++kept;if(oldest<0||m[i].t<m[oldest].t)oldest=static_cast<int>(i);}
        const int pick[4]={newest,before,after,oldest};
        for(unsigned k=0;k<4;++k)d->c[k]=pick[k]<0?INT32_MIN:pf::Clamp32(m[pick[k]].t-T);
        d->d[0]=before<0?0:r.e[before].sequence;d->d[1]=after<0?0:r.e[after].sequence;d->e[0]=kept;
    }
    if(guardedTwin){
        holdEvidence.target=static_cast<unsigned>(T);
        if(before>=0)holdEvidence.before=r.e[before].sequence;
        if(after>=0)holdEvidence.after=r.e[after].sequence;
    }
    if(before>=0)receiptUs=r.e[before].arrivalUs;
    if(layerTrace&&before>=0)layerTrace->result.requested=r.e[before].sequence;
    if(canine){
        if(before<0||!receiptUs||receiptUs>nowUs||nowUs-receiptUs>dog::FrameAgeUs||
           T-m[before].t>dog::FrameAgeUs||!CopyEntry(r.e[before],m[before],a))return 0;
        ++dog::selected;
        const auto& entry=r.e[before];
        displayTime=m[before].t;
        return commit(a,m[before].n,{entry.sequence,entry.action,r.spawner,false},false);
    }
    if(newest<0){++counters.empty;pf::Path(pf::Empty);return fail(HoldReason::Empty);}
    const auto ageTime=rootClock.first?(std::max)(T,rootClock.Target(nowUs)):T;
    if((rootClock.first&&before<0)||(epoch&&(before<0||ageTime-m[before].t>human::MaxHoldUs))){++counters.stale;pf::Path(pf::Stale);return fail(before<0?HoldReason::NoEarlier:HoldReason::Stale);}
    if(before>=0)for(unsigned i=0;i<queueSize;++i)if(m[i].n&&m[i].t<m[before].t&&(older<0||m[i].t>m[older].t))older=static_cast<int>(i);
    int chosen=before;
    sourceEvidence=before>=0?m[before].t:0;
    displayTime=T;
    // Evaluate the owner's already running clip at a later phase using this PC's stock visual evaluator.
    // No attack, AI or health callback is dispatched. Authentic endpoints stay available for the next bracket.
    const bool gapClock=delayedInfected && projectedRoot && rootClock.first;
    if((!matchedTime||gapClock)&&replaceNative&&(player||enemyHold)&&before>=0&&after<0&&older>=0&&r.e[before].action==r.e[older].action){
        auto visualTime=(gapClock||rootClock.timeline)?T:ageTime;
        if(player&&clockFn&&ownerTime){if(const auto readGap=playerGapTime.load(std::memory_order_acquire)){
            const auto projected=readGap(copyAddress);
            if(projected>=ownerTime&&projected-ownerTime<=static_cast<std::uint64_t>(ExtrapolateUs))
                visualTime=T+static_cast<std::int64_t>(projected-ownerTime);
        }}
        const auto late=visualTime-m[before].t,span=m[before].t-m[older].t;
        const auto received=r.e[before].receivedUs;
        if(late>0&&received&&nowUs>=received&&nowUs-received>250000){pf::Path(pf::Stale);return fail(before<0?HoldReason::NoEarlier:HoldReason::Stale);}
        if(late>0&&CopyEntry(r.e[older],m[older],a)&&CopyEntry(r.e[before],m[before],b)){
            nr_pose_snap::Access gapPose;
            const bool canBlend=gapPose.Lock(slot,copyAddress,skel,hier,binding,nr_pose_snap::stats[player?0:epoch?2:1],snapshotLook);
            const auto horizon=canBlend?late:(std::min<std::int64_t>)(late,33333);
            const auto step=AdvanceGapClips(a,m[older].n,b,m[before].n,span,horizon,out);
            if(step){
                phaseBase=b;continuing=true;displayTime=sourceEvidence+step;
                // The display-only fallback must hold the projected clip at its cap.
                // The receive queue continues to contain only authenticated phases.
                std::memcpy(replacePre(),gapClock?out:b,m[before].n*sizeof(*b));
                const auto length=resolve(out,m[before].n,false,r.e[before].sequence,gapClock);
                if(length){
                    const Pick pick{r.e[before].sequence,r.e[before].action,r.spawner,false};
                    if(auto drawn=submit(out,length,pick,m[before].n,{},gapPose.node)){pf::Path(pf::Extrapolated);return drawn;}
                }
                continuing=false;phaseBase=nullptr;displayTime=T;
            }
        }
    }
    // The root clock can reach the newest packet before the next one arrives. Capture that endpoint
    // once as well, so the next bracket starts warm and waiting frames only restore the finished pose.
    if(player&&replaceNative&&before>=0&&after<0){
        auto& counts=nr_pose_snap::stats[0];nr_pose_snap::Access access;
        if(access.Open(slot,copyAddress,skel,hier,binding,revision,T,counts,snapshotLook)){
            const auto& entry=r.e[before];const auto size=m[before].n;
            const nr_pose_snap::Key key{m[before].t,entry.sequence};
            int index=access.Find(key);const bool capture=index<0;
            if(capture){
                const auto* keys=access.node->key;
                index=keys[0].sequence&&(!keys[1].sequence||keys[1].time<keys[0].time)?1:0;
            }
            if(!CopyEntry(entry,m[before],scratch.pre)){pf::Path(pf::Torn);return fail(HoldReason::Torn);}
            unsigned len{};
            if(capture){
                std::memcpy(out,scratch.pre,size*4ull);len=resolve(out,size,false,key.sequence);
                if(len){len-=2;len+=nr_pose_snap::Ref(out+len,0x22,0,access.node->pose[index]);}
            }else{
                out[0]=MakeCmd(nr_census::OpHeader,2);out[1]=1;
                len=2+nr_pose_snap::Ref(out+2,0x21,0,access.node->pose[index]);
            }
            if(len){
                out[len++]=MakeCmd(nr_census::OpTerm,2);out[len++]=0;
                const Pick pick{key.sequence,entry.action,r.spawner,true};
                if(auto drawn=submit(out,len,pick,size,{key,{},0.f,revision},access.node)){
                    access.node->key[index]=key;
                    if(capture)++counts.captures;else ++counts.cachedDraws;++counts.single;
                    pf::Set(pf::SnapshotOpened);pf::Path(pf::SnapSingle);
                    if(auto* d=pf::draw){d->e[1]=static_cast<std::uint8_t>(capture?5:4);d->e[2]=static_cast<std::uint8_t>(capture);}
                    return drawn;
                }
                if(revoked)return fail(HoldReason::Submit);
            }
        }
    }
    // A long outage is not a slow transition. Resume the later sample when the position clock reaches it.
    if(enemyHold&&before>=0&&after>=0&&m[after].t-m[before].t>HoldUs)after=-1;
    if(before>=0&&after>=0){
        if(!CopyEntry(r.e[before],m[before],a)||!CopyEntry(r.e[after],m[after],b)){++counters.torn;pf::Path(pf::Torn);return fail(HoldReason::Torn);}
        const float t=static_cast<float>(T-m[before].t)/static_cast<float>((std::max<std::int64_t>)(1,m[after].t-m[before].t));
        if(auto* d=pf::draw)d->alpha=t;
        // Blend evaluated local poses, even when the host changes its layers or action serial.
        // The shared root clock selects both endpoints; a future action is acknowledged only at its timestamp.
        auto& counts=nr_pose_snap::stats[player?0:epoch?2:1];nr_pose_snap::Access access;
        // A matched infected already has the owner's two endpoints and a verified root clock.
        // Keep the masked pose blend available through TW's ordinary catch-up window.
        const bool ordinaryInfected=matchedTime && guardedTwin && enemyHold && !pinned;
        const auto spanLimit=ordinaryInfected ? standalone::infected_pose_recovery::DiscontinuityUs : nr_pose_snap::MaxSpanUs;
        const bool spanFits=m[after].t-m[before].t<=spanLimit;
        const auto resetsBefore=counts.discontinuities.load(std::memory_order_relaxed);
        const bool opened=spanFits&&access.Open(slot,copyAddress,skel,hier,binding,revision,T,counts,snapshotLook);
        if(spanFits)pf::Set(opened?pf::SnapshotOpened:pf::SnapshotUnavailable);
        using BracketPath=standalone::infected_pose_recovery::BracketPath;
        const auto bracket=[&](BracketPath path,float upperWeight){
            if(ordinaryInfected){holdEvidence.bracket=path;holdEvidence.upperWeight=upperWeight;}
        };
        // An unavailable store used to turn every change of graph shape into a
        // step at the older command. Two cold graphs can also fail the second
        // capture when it needs the native input slots. Preserve those slots.
        const bool coldDependent=ordinaryInfected && opened && access.Find({m[before].t,r.e[before].sequence})<0 &&
            access.Find({m[after].t,r.e[after].sequence})<0 && !IndependentGraph(b,m[after].n);
        if(ordinaryInfected && spanFits && (!opened||coldDependent)){
            const bool same=SameShape(a,m[before].n,b,m[after].n);
            unsigned capacity{};
            if(ReadD(list+8,capacity)&&nativeStart<=capacity){
                const unsigned limit=(std::min)(capacity-nativeStart,static_cast<unsigned>(std::size(scratch.pre)));
                unsigned size{};
                if(!same)size=ComposeBracket(a,m[before].n,b,m[after].n,t,out,limit);
                else if(coldDependent && m[after].n<=limit){
                    size=m[after].n;
                    Lerp(a,b,size,t,out);
                }
                if(size){
                    const Pick pick{r.e[before].sequence,r.e[before].action,r.spawner,true};
                    std::memcpy(replacePre(),out,size*sizeof(*out));
                    const auto resolved=resolve(out,size,false,pick.sequence,true);
                    if(resolved){
                        bracket(same?BracketPath::Commands:BracketPath::LocalPoses,t);
                        sourceEvidence=m[after].t;
                        if(auto drawn=submit(out,resolved,pick,size,{},access.node))return drawn;
                        return fail(HoldReason::Submit);
                    }
                    if(revoked)return fail(HoldReason::Submit);
                }
            }
        }
        if(opened){
            // Twelve Weeks retains the completed previous pose while evaluating one incoming list.
            // A rolling receive window often has two new bracket entries on every single draw.
            int left=before;
            if(player&&replaceNative&&access.Find({m[before].t,r.e[before].sequence})<0){
                int previous=-1;
                for(unsigned i=0;i<queueSize;++i)if(m[i].n&&m[i].t<=T&&m[after].t-m[i].t<=nr_pose_snap::MaxSpanUs
                    &&(previous<0||m[i].t>m[previous].t)&&access.Find({m[i].t,r.e[i].sequence})>=0)previous=static_cast<int>(i);
                if(previous>=0)left=previous;
            }
            const nr_pose_snap::Key keys[]={{m[left].t,r.e[left].sequence},{m[after].t,r.e[after].sequence}};
            const float weight=static_cast<float>(T-keys[0].time)/static_cast<float>(keys[1].time-keys[0].time);
            int store[]={access.Find(keys[0]),access.Find(keys[1])};
            const bool missing[]={store[0]<0,store[1]<0};
            if(auto* d=pf::draw)d->e[1]=static_cast<std::uint8_t>((missing[0]?1:0)|(missing[1]?2:0)
                |(counts.discontinuities.load(std::memory_order_relaxed)!=resetsBefore?16:0));
            if(missing[0])store[0]=store[1]==0?1:0;
            if(missing[1])store[1]=1-store[0];
            unsigned len=2,captured=0;bool ready[2]={!missing[0],!missing[1]};
            out[0]=MakeCmd(nr_census::OpHeader,2);out[1]=2;
            if(player||enemyHold){
                if(left==before)std::memcpy(replacePre(),a,m[left].n*4ull);
                else if(!CopyEntry(r.e[left],m[left],replacePre())){pf::Path(pf::Torn);return fail(HoldReason::Torn);}
            }
            for(unsigned ep=0;ep<2;++ep){
                if(!missing[ep])continue;
                auto* input=ep?b:a;const auto size=ep?m[after].n:m[before].n;
                // Reserve the entire tail before resolving or writing anything into the game's command list.
                if(len+size+16>std::size(out)||(captured&&((player&&replaceNative)||!IndependentGraph(input,size))))break;
                const auto sizeLocal=resolve(input,size,false,keys[ep].sequence,enemyHold&&!ep&&left==before);if(!sizeLocal)break;
                out[1]=(std::max)(out[1],input[1]);
                std::memcpy(out+len,input+2,(sizeLocal-4)*4ull);len+=sizeLocal-4;
                len+=nr_pose_snap::Ref(out+len,0x22,0,access.node->pose[store[ep]]);
                ready[ep]=true;++captured;
            }
            if(ready[0]&&ready[1]){
                len+=nr_pose_snap::Blend(out+len,access.node->pose[store[0]],access.node->pose[store[1]],weight);
            }else if(ready[0]){
                len+=nr_pose_snap::Ref(out+len,0x21,0,access.node->pose[store[0]]);
            }
            if(auto* d=pf::draw){d->e[1]|=static_cast<std::uint8_t>((ready[0]?4:0)|(ready[1]?8:0));d->e[2]=static_cast<std::uint8_t>(captured);}
            // The wider bracket can compose two resolved lists and their masked stores.
            // If this job has no room, retain the original single-list fallback below.
            bool fits=true;
            if(ordinaryInfected){
                std::uint32_t capacity{};
                fits=ReadD(list+8,capacity) && nativeStart<=capacity && len+2<=capacity-nativeStart;
            }
            if(ready[0] && fits){
                out[len++]=MakeCmd(nr_census::OpTerm,2);out[len++]=0;
                Pick pick{r.e[left].sequence,r.e[left].action,r.spawner,true};
                pf::Path(ready[1]?pf::SnapBlend:pf::SnapSingle);
                const HeldBlend blend{keys[0],ready[1]?keys[1]:nr_pose_snap::Key{},weight,revision};
                bracket(ready[1]?BracketPath::Snapshots:BracketPath::SingleSnapshot,ready[1]?weight:0.f);
                displayTime=ready[1]?T:keys[0].time;
                if(ready[1])sourceEvidence=keys[1].time;
                if(auto drawn=submit(out,len,pick,m[left].n,blend,access.node)){
                    if(auto* d=pf::draw){d->alpha=weight;d->c[1]=pf::Clamp32(keys[0].time-T);d->d[0]=pick.sequence;}
                    for(unsigned ep=0;ep<2;++ep)if(missing[ep]&&ready[ep])access.node->key[store[ep]]=keys[ep];
                    counts.captures+=captured;if(!captured)++counts.cachedDraws;
                    if(ready[1])++counts.blends;else ++counts.single;return drawn;
                }
                pf::Path(pf::SnapSubmitFailed);return fail(HoldReason::Submit);
            }
            // A missing local asset may leave an input partially resolved. Re-copy both portable lists for fallback.
            if(auto* d=pf::draw)d->e[1]|=32; // r61: snapshot incomplete, the portable lists are drawn instead
            if(!CopyEntry(r.e[before],m[before],a)||!CopyEntry(r.e[after],m[after],b)){pf::Path(pf::Torn);return fail(HoldReason::Torn);}
        }
        if((!player||r.e[before].action==r.e[after].action)&&SameShape(a,m[before].n,b,m[after].n)){bracket(BracketPath::Commands,t);Lerp(a,b,m[after].n,t,out);
            commands=continuity::Commands::Interpolated;n=m[after].n;++counters.interpolated;pf::Path(pf::Interpolated);}
        else{bracket(BracketPath::EarlierShape,0.f);const bool keepEarlier=!player||r.e[before].action!=r.e[after].action;
            chosen=keepEarlier||t<0.5f?before:after;const auto& pick=m[chosen];displayTime=pick.t;std::memcpy(out,chosen==before?a:b,pick.n*4ull);n=pick.n;++counters.shapeSwitch;pf::Path(pf::ShapeSwitch);}
    }else if(before>=0){
        if(ageTime-m[before].t>HoldUs){
            // A fresh lower list can arrive after the wall clock has outrun the body clock.
            // Blend once from the actual last portable pose. Leave the endpoint for the next
            // bracket so an earlier-shape fallback can draw it without repeating this pose.
            const auto& entry=r.e[before];
            const auto received=entry.receivedUs;
            std::int64_t lastTime{};
            if(delayedInfected&&received&&nowUs>=received&&nowUs-received<=250000&&
               T>=m[before].t&&T-m[before].t<=HoldUs&&CopyEntry(entry,m[before],b)&&
               !cached.busy.exchange(true,std::memory_order_acquire)){
                if(sameCache()&&!cached.blend.older.sequence&&
                   cached.clock.timeline==rootClock.timeline&&cached.rootTime>0&&
                   !receiptExpired(cached.receivedUs)&&
                   cached.pick[0]!=entry.sequence&&cached.pick[1]==entry.action&&
                   SameShape(cached.d.data(),cached.n,b,m[before].n)){
                    lastTime=cached.rootTime;
                    std::memcpy(a,cached.d.data(),cached.n*sizeof(*a));
                }
                cached.busy.store(false,std::memory_order_release);
            }
            const auto span=m[before].t-lastTime;
            if(lastTime&&span>=2&&span<=nr_pose_snap::MaxSpanUs){
                // At most one 60 Hz interval and strictly inside the signed interval.
                const auto step=(std::min<std::int64_t>)(span/2,16667);
                Lerp(a,b,m[before].n,static_cast<float>(step)/static_cast<float>(span),out);
                const auto bytes=m[before].n*sizeof(*out);
                if(std::memcmp(out,a,bytes)&&std::memcmp(out,b,bytes)){
                    displayTime=lastTime+step;
                    const Pick pick{entry.sequence,entry.action,r.spawner,true};
                    const auto drawn=commit(out,m[before].n,pick,false);
                    return drawn?drawn:fail(HoldReason::Commit);
                }
            }
            ++counters.stale;pf::Path(pf::StaleHoldUs);return fail(HoldReason::Stale);
        }
        if(!CopyEntry(r.e[before],m[before],b)){++counters.torn;pf::Path(pf::Torn);return fail(HoldReason::Torn);}n=m[before].n;
        if(!matchedTime&&!(replaceNative&&(player||enemyHold))&&older>=0&&CopyEntry(r.e[older],m[older],a)){
            const auto span=m[before].t-m[older].t,late=(rootClock.first?T:ageTime)-m[before].t;
            if(player&&r.e[older].action==r.e[before].action&&SameShape(a,m[older].n,b,n)){
                Extrapolate(a,b,n,span,late,out);++counters.extrapolated;pf::Path(pf::Extrapolated);
            }else if(ContinuePhases(a,m[older].n,b,n,span,late,out)){
                commands=continuity::Commands::Advanced;
                displayTime=m[before].t+(std::min)(span,(std::min<std::int64_t>)(late,33333));++counters.extrapolated;pf::Path(pf::Extrapolated);}
            else{displayTime=m[before].t;++counters.held;pf::Path(pf::Held);}
        }else{displayTime=m[before].t;std::memcpy(out,b,n*4ull);++counters.held;pf::Path(pf::Held);}
    }else{ // the playback time is before every list kept: the oldest one
        int oldest=-1;for(unsigned i=0;i<queueSize;++i)if(m[i].n&&(oldest<0||m[i].t<m[oldest].t))oldest=static_cast<int>(i);
        if(oldest<0||!CopyEntry(r.e[oldest],m[oldest],out)){++counters.torn;pf::Path(pf::Torn);return fail(HoldReason::Torn);}n=m[oldest].n;chosen=oldest;receiptUs=r.e[oldest].arrivalUs;++counters.early;pf::Path(pf::Early);
    }
    // Keep the human queue read lock through commit so a newer native marker wins.
    if(after>=0&&before>=0&&displayTime>m[before].t)sourceEvidence=m[after].t;
    Pick pick{};if(chosen>=0)pick={r.e[chosen].sequence,r.e[chosen].action,r.spawner,true};
    const auto answer=commit(out,n,pick,false);
    return answer?answer:fail(HoldReason::Commit);
}
inline void Configure(std::uintptr_t gameBase,bool enabled,bool withHumans,unsigned hz){
    standalone::human_clip::Configure(gameBase);
    standalone::human_clip::ConfigureRetarget(gameBase);
    nr_pose_snap::Configure(gameBase);nr_player_assets::Configure(gameBase);game=gameBase;humans.store(withHumans);sendHz.store(hz);on.store(enabled);reason=enabled?"on":"off";
}
// r56: the other player's character's missing clips and per-clip fallback (also in NoReturnPlayerReplay.json).
inline std::string NativeGapJson(unsigned group){
    const auto& s=nativeGaps[group];
    return "{\"advanced\":"+std::to_string(s.advanced.load())+",\"held\":"+std::to_string(s.held.load())+
        ",\"recovered\":"+std::to_string(s.recovered.load())+",\"endClamps\":"+std::to_string(s.clamped.load())+"}";
}
inline std::string PlayerClipsJson(){
    const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
    return "{\"nativeGap\":"+NativeGapJson(0)+",\"missingTablesHeld\":"+n(missingPlayerTablesHeld)+",\"poseSnapshots\":"+nr_pose_snap::Json(0)+",\"fallback\":"+std::string(playerFallback.load()?"true":"false")+",\"clipsMissing\":"+n(playerClipsMissing)
        +",\"faceExact\":"+n(playerFaceExact)+",\"faceRemapped\":"+n(playerFaceRemapped)+",\"faceUnavailable\":"+n(playerFaceMissing)
        +",\"fallbackLists\":"+n(playerFallbackLists)+",\"layersZeroed\":"+n(playerLayersZeroed)+",\"refusedFootPlacement\":"+n(playerRefusedFootPlacement)
        +",\"refusedFinalPose\":"+n(playerRefusedFinalPose)+",\"refusedSlotRange\":"+n(playerRefusedSlotRange)+",\"refusedMissingClip\":"+n(playerRefusedMissingClip)
        // r57: Twelve Weeks order and hold-last-good
        +",\"replaceNative\":"+std::string(playerReplaceNative.load()?"true":"false")+",\"nativeSkipped\":"+n(playerNativeSkipped)
        +",\"scriptedNative\":"+n(playerScriptedNative)+",\"sendEveryList\":"+std::string(playerSendEveryList.load()?"true":"false")
        +",\"holdLastGood\":"+std::string(playerHoldLastGood.load()?"true":"false")+",\"heldLastGood\":"+n(playerHeldLastGood)+",\"holdExpired\":"+n(playerHoldExpired)
        +",\"holdLapsedPermit\":"+n(playerHoldLapsedPermit)+",\"holdReceiveBusy\":"+n(playerHoldReceiveBusy)
        +",\"holdQueueReset\":"+n(playerHoldQueueReset)+",\"holdOwnerClock\":"+n(playerHoldOwnerClock)
        +",\"ownerClockCarried\":"+n(playerOwnerClockCarried)
        +",\"cursorMoved\":"+n(playerCursorMoved)+",\"overlayRemap\":"+std::string(overlayRemap.load()?"true":"false")
        +",\"overlayRemapped\":"+n(overlayRemapped)+",\"overlayFaults\":"+n(overlayFaults)+"}";
}
inline std::string EnemyGapJson(unsigned group){
    const auto& g=enemyGaps[group];const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
    return "{\"nativeGap\":"+NativeGapJson(group+1)+",\"heldDraws\":"+n(g.held)+",\"heldBlends\":"+n(g.heldBlend)+",\"expired\":"+n(g.expired)
        +",\"lapsedPermit\":"+n(g.permit)+",\"clockGap\":"+n(g.clockGap)+",\"clockCarried\":"+n(g.clockCarried)
        +",\"receiveBusy\":"+n(g.receiveBusy)+"}";
}
inline std::string Json(){
    const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};auto& c=counters;unsigned replaying=0;for(const auto& a:active)if(a.load())++replaying;
    return "{\"build\":\"r68\",\"infectedPoses\":"+nr_pose_snap::Json(1)+",\"humanPoses\":"+nr_pose_snap::Json(2)+",\"enemyListsWithMissingLayers\":"+n(enemyFallbackLists)+",\"enemyLayersZeroed\":"+n(enemyLayersZeroed)+",\"reason\":\""+std::string(reason)+"\",\"humans\":"+(humans.load()?"true":"false")+",\"hz\":"+std::to_string(sendHz.load())+",\"replayingNow\":"+std::to_string(replaying)
        +",\"infectedContinuity\":"+EnemyGapJson(0)+",\"humanContinuity\":"+EnemyGapJson(1)
        +",\"humanPlayback\":{\"frames\":"+n(humanFrames)+",\"rigRefused\":"+n(humanRigRefused)+",\"rigSkeleton\":"+n(humanRigSkeleton)+",\"rigHierarchy\":"+n(humanRigHierarchy)+",\"rigJoints\":"+n(humanRigJoints)+",\"nativeSent\":"+n(humanNativeSent)+",\"nativeReceived\":"+n(humanNativeReceived)+",\"missingClip\":"+n(humanMissingClip)+",\"nativeSpanRefused\":"+n(humanNativeSpanRefused)+"}"
        +",\"sender\":{\"published\":"+n(c.published)+",\"featherDowngrades\":"+n(c.featherDowngrades)+",\"tooLong\":"+n(c.tooLong)+",\"records\":"+n(c.txRecords)
        +",\"datagrams\":"+n(c.txDatagrams)+",\"bytes\":"+n(c.txBytes)+",\"tables\":"+n(c.txTables)+",\"encodeFailed\":"+n(c.txEncodeFailed)+",\"sendFailed\":"+n(c.txSendFailed)+"}"
        +",\"receiver\":{\"datagrams\":"+n(c.rxDatagrams)+",\"records\":"+n(c.rxRecords)+",\"stored\":"+n(c.rxStored)+",\"bad\":"+n(c.rxBad)+",\"noTable\":"+n(c.rxNoTable)
        +",\"invalid\":"+n(c.rxInvalid)+",\"old\":"+n(c.rxOld)+",\"noMapping\":"+n(c.rxNoMapping)+",\"noClock\":"+n(c.rxNoClock)+",\"context\":"+n(c.rxContext)+",\"mac\":"+n(c.rxMac)+"}"
        +",\"replay\":{\"frames\":"+n(c.frames)+",\"interpolated\":"+n(c.interpolated)+",\"shapeSwitch\":"+n(c.shapeSwitch)+",\"extrapolated\":"+n(c.extrapolated)
        +",\"held\":"+n(c.held)+",\"early\":"+n(c.early)+",\"stale\":"+n(c.stale)+",\"empty\":"+n(c.empty)+",\"notPermitted\":"+n(c.notPermitted)
        +",\"rigMismatch\":"+n(c.rigMismatch)+",\"clipMissing\":"+n(c.clipMissing)+",\"clipOtherHierarchy\":"+n(c.clipGate)+",\"writeFailed\":"+n(c.writeFailed)
        +",\"torn\":"+n(c.torn)+",\"toReplay\":"+n(c.toReplay)+",\"toNative\":"+n(c.toNative)+",\"permits\":"+n(c.permits)+",\"denies\":"+n(c.denies)+"}"
        +",\"playerCopy\":"+PlayerClipsJson()+",\"missingClips\":"+nr_clip_miss::Json()+"}";
}
}
