#include "commands.hpp"
#include "playback_life.hpp"
#include "enemy_command_trace.hpp"
#include "partner_clip_details.hpp"
#include "health_writes.hpp"
#include <iomanip>
#include "host_motion.hpp"
#include "host_motion_timing_api.hpp"
#include "infected_render_evidence.hpp"
#include "terminal_tracks.hpp"
#include "player_draw_evidence.hpp"
#include "pair_clock.hpp"
#include "pair_alignment.hpp"
#include "local_observation_time.hpp"
#include "players.hpp"
#include "bystander_lease.hpp"
#include <sstream>
#include <winsock2.h>
#include <windows.h>
#include "thrown_stun_owner.hpp"
#include "enemy_death_native.hpp"
#include <algorithm>
#include "runner_trace.hpp"
#include "lib/method6/enemy/player_replay.hpp"
#include "lib/method6/enemy/replay_guards.hpp"

namespace standalone::r97_players {
namespace player=nr_player_replay;
namespace {
std::atomic<Id> lease{},localTicket{},bindingEpoch{},appliedEpoch{},seenAt{},ownerTime{},heldUntil{};
std::atomic<std::uint32_t> boundStart{};
std::atomic<std::uintptr_t> partner{},heldActor{};
std::atomic<bool> installed{};
// The socket worker owns these fields. Encounters use the signed start number as their
// place.start. A hub always has place.start zero, so its visit also uses the last shared start.
Id bootHost{},bootGuest{},streamBoot{};
std::uint32_t sharedStart{},highestSequence{};
bool paired{};
Id Tag(){
    const auto scene=lease.load(std::memory_order_acquire);
    const auto start=boundStart.load(std::memory_order_relaxed);
    if(!paired||!bootHost||!bootGuest||bootHost==bootGuest||!scene||(start&&start!=sharedStart))return 0;
    Id tag=14695981039346656037ULL;
    for(auto field:std::array<Id,4>{bootHost,bootGuest,scene,sharedStart})
        for(unsigned i=0;i<8;++i){tag=(tag^static_cast<std::uint8_t>(field))*1099511628211ULL;field>>=8;}
    return scene==lease.load(std::memory_order_acquire)?(tag?tag:1):0;
}
Id __fastcall Session(){return lease.load(std::memory_order_acquire);}
Id __fastcall BodyClock(std::uintptr_t actor){
    const auto l=lease.load(std::memory_order_acquire),now=GetTickCount64(),at=seenAt.load(std::memory_order_acquire);
    if(!l||!actor||actor!=partner.load()||!at||now<at||now-at>150||Held(actor,now))return 0;
    const auto value=ownerTime.load(std::memory_order_acquire);
    return l==lease.load(std::memory_order_acquire)&&actor==partner.load()?value:0;
}
void BindingChanges(Id now){
    const auto current=bindingEpoch.load(std::memory_order_acquire);
    if(current==appliedEpoch.load(std::memory_order_relaxed))return;
    // A game-side Bind(0,0) may begin and end between network ticks. Retire the old
    // actor epochs on this single owner so old draw and clock proof cannot survive it.
    player::Unbind(player::LocalSlot,player::bound[0]);player::Unbind(player::PeerSlot,player::bound[1]);
    player::resetClock=true;player::clockReady=false;player::lastStoreMs=0;
    player::Refresh(now);
    appliedEpoch.store(current,std::memory_order_release);
}
Id NetworkSession(Id now){
    BindingChanges(now);
    const auto tag=Tag();player::Session(tag,now);
    // r97 humanSequence increments across all scenes and actor epochs in one game process.
    // Preserve its accepted watermark when r97 clears its scene-local clock and clip table.
    if(tag&&streamBoot&&!player::peerBoot){player::peerBoot=streamBoot;player::lastWire=highestSequence;}
    return tag;
}
}
void Install(){
    nr_census::standalonePlayerCreate.store(&CreateFrame,std::memory_order_release);
    nr_census::standaloneFrameRole.store(&FrameRole,std::memory_order_release);
    nr_replay::playerRootTime=&BodyClock;nr_replay::playerGapTime=&BodyClock;player::movementSession=&Session;
    nr_replay::playerSendEveryList=true;nr_replay::playerPublished=r97_roots::FrameEvent();
    player::Configure(true);installed=true;
}
void Pair(Id host,Id guest,bool active,std::uint32_t revision){
    // A transient peer heartbeat gap retains the original r97 grace interval.
    const bool clear=!host&&!guest&&!active;
    paired=active&&host&&guest&&host!=guest;
    if(!paired&&!clear)return;
    const bool newPair=host!=bootHost||guest!=bootGuest;
    if(!clear&&!newPair&&revision==sharedStart)return;
    bootHost=host;bootGuest=guest;sharedStart=revision;
    if(clear||newPair){streamBoot=0;highestSequence=0;}
    bindingEpoch.fetch_add(1,std::memory_order_release);
    if(installed){
        player::Session(0);nr_replay::Deny(player::PeerSlot);
        seenAt=ownerTime=heldUntil=0;
    }
}
void BindFinisherVictim(VictimCreate create){nr_census::finisherVictimCreate.store(create,std::memory_order_release);}
void Bind(std::uintptr_t local,std::uintptr_t peer,Id ticket,Id node,Id sub,std::uint32_t start){
    if(!installed)return;
    const auto scene=local&&peer&&local!=peer&&ticket?Scene(node,sub,start):0;
    const auto previous=lease.load(std::memory_order_acquire);
    const bool boundary=previous!=scene||localTicket.load()!=ticket;
    if(boundary||partner.load()!=peer||player::localActor.load()!=local){
        lease.store(0,std::memory_order_release);seenAt=ownerTime=heldUntil=0;
        if(boundary)bindingEpoch.fetch_add(1,std::memory_order_release);
        localTicket=ticket;boundStart=start;partner=scene?peer:0;
    }
    player::Bind(scene?local:0,scene?peer:0);
    lease.store(scene,std::memory_order_release);
}
void Hold(std::uintptr_t actor,Id until){if(actor&&actor==partner.load()){heldActor=actor;heldUntil=until;}}
bool NonDodgeHeld(std::uintptr_t actor,Id now){return (actor&&actor==heldActor.load()&&now<heldUntil.load())||bystander::Copy(actor);}
bool Held(std::uintptr_t actor,Id now){return NonDodgeHeld(actor,now)||(actor&&actor==dodgeBody.load()&&now<dodgeUntil.load());}
void Refresh(Id now){if(installed){NetworkSession(now);player::Refresh(now);}}
void Clock(std::uintptr_t actor,Id stamp,Id now){
    if(actor&&actor==partner.load()&&lease.load()&&stamp){ownerTime=stamp;seenAt.store(now,std::memory_order_release);}
}
Id Micros(){return nr_replay::NowUs();}
std::uint32_t Body(unsigned op,std::uintptr_t actor,std::uint32_t generation,std::uintptr_t rig,std::uint32_t ticket,std::uint32_t action){
    return installed&&lease.load(std::memory_order_acquire)&&appliedEpoch.load()==bindingEpoch.load()?
        player::Body(op,actor,generation,rig,ticket,action):0;
}
void BindFrameSeats(FrameSeat resolve){
    nr_census::playerSlotActor.store(resolve,std::memory_order_release);
    extern void SetFrameResolver(FrameSeat);
    SetFrameResolver(resolve);
}
// Historical r15/r97 packet fixtures use this adapter directly. The active
// standalone transport only dispatches player state/animation on the join stream.
bool Marker(Span wire){return player::IsDatagram(wire);}
bool Receive(Span wire,Id now,const std::function<bool(Span,Span)>& verify){
    if(!Marker(wire))return false;
    const auto tag=installed?NetworkSession(now):0;
    if(tag&&streamBoot&&Marker(wire)&&wire.size()>=player::HeaderBytes+player::MacBytes&&
       wire.size()<=player::DatagramBytes&&wire[4]==3){
        Id sender{};std::memcpy(&sender,wire.data()+5,sizeof(sender));
        if(sender!=streamBoot){
            ++player::counters.received;
            if(verify(wire.first(wire.size()-player::MacBytes),wire.last(player::MacBytes)))++player::counters.rxRejected;
            else ++player::counters.rxMac;
            return true;
        }
    }
    const bool handled=player::Receive(wire,verify,now,tag!=0,tag);
    if(tag&&player::lastWire&&player::peerBoot){streamBoot=player::peerBoot;highestSequence=player::lastWire;}
    return handled;
}
void Send(const std::function<Mac(Span)>& sign,const std::function<bool(Span)>& tx){
    if(installed)player::Send(sign,tx,NetworkSession(GetTickCount64()));
}
}

#include "enemy_animation_samples.hpp"
#include "animation_refusals.hpp"
#include "infected_playback_trace.hpp"

namespace standalone::r97_commands {
namespace {
constexpr unsigned Count=nr_replay::OwnerPlayerSlot;
namespace ordinary=ordinary_animation;
namespace ib=infected_binding;
struct Roster {
    std::array<ordinary::Slot,128> slots{};
    unsigned count{};
    const char* unavailable{};
};
struct Posted{std::array<Actor,Count> list{};Participant player{};std::uint64_t scope{},at{};unsigned count{};bool host{};Roster roster{};};
SRWLOCK lock=SRWLOCK_INIT;
Posted posted{};
enemy_death::Frames deathFrames;
std::uintptr_t lifeBase{};
struct Mark {std::uint32_t sequence{},captureUs{};std::uint64_t fingerprint{};bool native{};};
enemy_animation_samples::Journal animationSamples;
struct EarlyFrame {Record record{};std::uint64_t ms{},us{};};
struct Current{
    Actor body{};Phase phase{};Participant player{};std::uint64_t sampled{};
    unsigned postedIndex{Count};
    std::uint64_t epoch{},completed{},releasedAt{};
    std::uint64_t traceAt{};bool traceBlocked{};
    std::uint32_t previousBank{},lastForward{},lastReverse{},lastRootUs{};
    std::int64_t lastRootTime{};
    r97_roots::Clock previousPairClock{};
    bool host{},watchingLife{},holdingForDeath{};
    bool recycled{},aheadOfPost{};
    std::uintptr_t permittedInstance{};
    std::uint64_t permittedAdmission{};
    std::array<Mark,32> marks{};
    unsigned markCount{};
    // The network worker owns these signed lists. Revoke discards them with this binding.
    std::vector<EarlyFrame> openingFrames;
    std::int64_t lastDrawTime{};
    std::uint32_t lastDrawSequence{},lastDrawAfter{};
    bool Publishes()const{return host!=bool(phase.key.episode);}
    r97_roots::Key Timeline()const{return phase.key.episode?phase.key:body.key;}
};
struct RootSample{Phase phase{};r97_roots::Pose pose{};std::uint32_t capturedUs{};std::uint64_t at{};bool relative{};};
SRWLOCK rootLock=SRWLOCK_INIT;
RootSample guestRoot{};
SRWLOCK presentationLock=SRWLOCK_INIT;
pair_clock::Presented pairedPlayer{};
pair_alignment::Samples relativeSamples{};
std::atomic<std::uintptr_t> watchedPlayer{};
std::atomic<std::uint64_t> watchRevision{};
std::atomic<std::uint64_t> pairedClocks{},independentClocks{};
std::atomic<std::uint64_t> relativeCaptured{},relativeStored{},relativeClockWaits{},relativeDraws{};
void WatchPlayer(const Phase& phase){
    static Phase last{}; // Only the network worker selects an episode.
    if(last==phase)return;
    AcquireSRWLockExclusive(&presentationLock);
    pairedPlayer={phase,++watchRevision};relativeSamples.Clear();last=phase;
    watchedPlayer.store(phase.player.actor,std::memory_order_release);
    ReleaseSRWLockExclusive(&presentationLock);
}
std::uint64_t LastPlayerDraw(const Phase& phase,std::uint64_t now){
    if(!TryAcquireSRWLockShared(&presentationLock))return 0;
    const auto source=pairedPlayer.Read(phase,now);
    ReleaseSRWLockShared(&presentationLock);return source;
}
bool PairAtPlayer(const Phase& phase,std::uint64_t now,PairDraw& result){
    if(!TryAcquireSRWLockShared(&presentationLock))return false;
    const bool ok=pair_alignment::AtPlayer(pairedPlayer,phase,relativeSamples,now,result);
    ReleaseSRWLockShared(&presentationLock);return ok;
}
struct Receipt {
    std::uint64_t scope{},spawner{},episode{};
    std::uint16_t ordinal{};bool host{};
    Mark first{},after{};float alpha{};bool gap{};
};
struct Ledger {
    std::array<Receipt,64> items{};
    std::array<unsigned,Count*2> last{};
    unsigned next{};
};
SRWLOCK ledgerLock=SRWLOCK_INIT;
std::array<Ledger,3> ledgers{};
std::atomic<std::uint64_t> reverseSent{},reverseStored{},reverseDrawn{},earlyBuffered{},earlyCommitted{},earlyExpired{},earlyPurged{};
struct EarlyWindow {
    Actor actor{};Participant player{};
    std::uint64_t episode{},move{},since{};
    std::array<EarlyFrame,12> frames{};
    unsigned count{};
};
std::array<EarlyWindow,2> waiting{}; // network worker only
SRWLOCK terminalLock=SRWLOCK_INIT;
std::uint64_t terminalScope{},terminalEpisode{};
std::uint64_t ClosedThrough(std::uint64_t scope){
    AcquireSRWLockShared(&terminalLock);
    const auto through=scope==terminalScope?terminalEpisode:0;
    ReleaseSRWLockShared(&terminalLock);return through;
}
void Drop(EarlyWindow& w,bool expired=false){
    if(expired)earlyExpired+=w.count;else earlyPurged+=w.count;
    RejectEpisode(w.actor.key.scope,w.episode);
    w={};
}
std::uint32_t wireSequence{};
void Trace(const Receipt& r,std::uint64_t localId,unsigned stage,const Mark& mark){
    if(!mark.sequence||!runner_trace::Runner(localId))return;
    runner_trace::Push(runner_trace::Kind::CommandList,stage|(r.host?16u:0u)|(std::uint32_t(r.ordinal)<<8),
        r.spawner,r.episode,mark.fingerprint,
        {float(mark.sequence&65535u),float(mark.sequence>>16),float(mark.captureUs&65535u),float(mark.captureUs>>16),
         r.gap?1.f:0.f,r.alpha});
}
bool RecordReceipts(const Current& row){return row.phase.key.episode||row.body.ordinaryTwin||runner_trace::Hot();}
void SampleAnimation(unsigned stage,const Current& row,const Mark& mark){
    const auto& actor=row.body;
    if(!actor.ordinaryTwin||row.phase.key.episode||!actor.room||!actor.peerId||
       mark.native||!enemy_animation_samples::Selected(mark.sequence))return;
    animationSamples.Add({actor.room,actor.key.spawner,row.host?actor.id:actor.peerId,row.host?actor.peerId:actor.id,
        mark.fingerprint,actor.key.occurrence,mark.sequence,mark.captureUs,stage},!actor.human);
}
void Save(unsigned stage,unsigned slot,const Current& row,Mark first,Mark after={},float alpha=0,bool gap=false){
    if(!first.sequence)return;
    if(!row.phase.key.episode){
        SampleAnimation(stage,row,first);
        if(after.sequence!=first.sequence)SampleAnimation(stage,row,after);
        if(!runner_trace::Hot())return;
    }
    const Receipt value{row.body.key.scope,row.body.key.spawner,row.phase.key.episode,row.body.key.occurrence,row.host,first,after,alpha,gap};
    auto& ledger=ledgers[stage-1];
    AcquireSRWLockExclusive(&ledgerLock);
    auto& index=ledger.last[slot*2+(value.episode?1:0)];
    const auto same=[&](const Receipt& r){
        return r.scope==value.scope&&r.spawner==value.spawner&&r.ordinal==value.ordinal&&r.episode==value.episode;
    };
    if(!same(ledger.items[index])){
        const auto found=std::find_if(ledger.items.begin(),ledger.items.end(),same);
        index=found==ledger.items.end()?ledger.next++%static_cast<unsigned>(ledger.items.size()):
            static_cast<unsigned>(found-ledger.items.begin());
    }
    ledger.items[index]=value;
    ReleaseSRWLockExclusive(&ledgerLock);
    Trace(value,row.body.id,stage,first);
    if(after.sequence&&after.sequence!=first.sequence)Trace(value,row.body.id,4,after);
}
std::string Receipts(unsigned index){
    Ledger copy{};
    AcquireSRWLockShared(&ledgerLock);copy=ledgers[index];ReleaseSRWLockShared(&ledgerLock);
    std::ostringstream out;out<<'[';bool comma=false;
    for(const auto& r:copy.items){
        if(!r.first.sequence)continue;
        if(comma)out<<',';comma=true;
        out<<"{\"spawner\":"<<r.spawner<<",\"ordinal\":"<<r.ordinal<<",\"episode\":"<<r.episode
           <<",\"sequence\":"<<r.first.sequence<<",\"captureUs\":"<<r.first.captureUs<<",\"fingerprint\":"<<r.first.fingerprint
           <<",\"afterSequence\":"<<r.after.sequence<<",\"afterFingerprint\":"<<r.after.fingerprint<<'}';
    }
    out<<']';return out.str();
}
struct Visible{
    std::atomic<std::uint64_t> scope{},id{},epoch{},episode{},peer{},completed{},spawner{};
    std::atomic<std::uint32_t> generation{},coreRole{};
    std::atomic<std::uint16_t> occurrence{};
    std::atomic<bool> ordinaryVictim{},ordinaryHuman{},humanAiHandoff{};
};
std::array<Visible,Count> visible{};
std::array<Current,Count> rows{}; // owned only by the network worker
std::array<unsigned,Count> rosterSlots{};
std::uint64_t nextEpoch{};
std::atomic<std::uint64_t> skipNoRoot{},refusedOwner{},stored{},packed{},oversize{};
std::atomic<std::uint64_t> openingHeld{},openingStored{},openingExpired{},openingDiscarded{};
using Refusal=animation_refusals::Reason;
animation_refusals::Journal ordinaryRefusals;
ordinary::Journal ordinaryArrivals;
// Written only on the receive worker. Binding and sequence fences outlive temporary mapping loss.
struct OrdinaryStream {
    unsigned observedLife{};
    bool ambiguousLife{};
    enemy_death::Identity original{};
    std::uintptr_t nativeHandle{};
    std::uint32_t through{};
    bool terminal{};
    void NoteRetired(ordinary::Life state,std::uint64_t now,unsigned sequence)const{
        if(state!=ordinary::Life::Terminal&&state!=ordinary::Life::Removed)return;
        const auto known=original&&nativeHandle&&!ambiguousLife;
        ib::journal.Retired(known?observedLife:0,state==ordinary::Life::Terminal,now,sequence);
    }
    void Fence(std::uint32_t sequence){
        if(!through||static_cast<std::int32_t>(sequence-through)>0)through=sequence;
    }
};
std::map<ordinary::Key,OrdinaryStream> streams;
std::uint64_t streamScope{};
Roster receiveRoster{};
const ordinary::Slot* RosterSlot(ordinary::Key key){
    const auto end=receiveRoster.slots.begin()+receiveRoster.count;
    const auto it=std::find_if(receiveRoster.slots.begin(),end,[&](const auto& slot){
        return slot.spawner==key.first&&slot.ordinal==key.second;
    });
    return it==end?nullptr:&*it;
}
ordinary::State MissingState(ordinary::Key key,const OrdinaryStream& stream){
    using enum ordinary::Life;
    const auto* slot=RosterSlot(key);
    if(stream.terminal)return {Terminal,slot&&slot->state.life==Terminal?slot->state.cause:"previously observed death"};
    if(slot&&(slot->state.life==Local||slot->state.life==Removed))return slot->state;
    if(receiveRoster.unavailable)return {stream.original?Removed:Pending,receiveRoster.unavailable};
    if(slot&&slot->state.life==Pending)return {stream.original?Removed:Pending,slot->state.cause};
    return stream.original?ordinary::State{Removed,"previous binding absent from playback map"}:
                           ordinary::State{Pending,slot?"live member awaiting first playback binding":"awaiting first roster member"};
}
nr_pose_transport::Codec codec;
std::vector<std::uint8_t> scratch;
bool SameIdentity(const Actor& a,const Actor& b){
    return a.key==b.key&&a.actor==b.actor&&a.peerId==b.peerId&&a.id==b.id&&a.look==b.look&&a.generation==b.generation&&
           a.admission==b.admission&&a.dog==b.dog&&a.human==b.human&&a.room==b.room&&a.ordinaryTwin==b.ordinaryTwin&&a.nativeHandle==b.nativeHandle&&a.waitForPeer==b.waitForPeer;
}
bool CanKeep(const Current& row,const Actor& actor){
    return SameIdentity(row.body,actor)&&(!actor.deathEpoch||(!row.host&&!row.phase.key.episode&&!actor.ownedHere&&row.epoch==actor.deathEpoch));
}
void Revoke(unsigned slot,unsigned why){
    if(slot<ib::registrations.size())ib::registrations[slot].binding=0;
    nr_census::publishers[slot].epoch.store(0);
    openingDiscarded+=rows[slot].openingFrames.size();
    visible[slot].epoch.store(0,std::memory_order_release);
    nr_replay::captureBindings[slot].store(0,std::memory_order_release);
    auto& census=nr_census::slots[slot];
    census.at.store(0,std::memory_order_release);census.ac.store(0,std::memory_order_release);
    nr_replay::Deny(slot,why);nr_replay::Note(slot,false);
    nr_replay::twinReceivers[slot].binding.store(0);
    nr_replay::twinReceivers[slot].gate.store(nullptr);
    // Revoke drawing before releasing the appearance check on the retiring body.
    dog::registrations[slot].store({});
    nr_replay::ordinaryTwinActors[slot].store(0,std::memory_order_release);
    nr_replay::humanEpochs[slot].store(0,std::memory_order_release);
    nr_replay::ResetEnemyQueue(slot);nr_replay::ClearHistory(slot,true);
    if(slot<ib::ih::owners.size()&&ib::ih::Active())ib::ih::owners[slot]=0;
    r97_roots::Retire(rows[slot].phase.key);
    if(rows[slot].watchingLife)deathFrames.Clear(slot,GetTickCount64());
    rows[slot]={};
}
}
dog::Rig ReceiverRig(std::uintptr_t actor){
    std::uintptr_t instance{},resource{},hierarchy{};
    if(!actor||!nr_replay::ReadQ(actor+nr_replay::InstanceOffset,instance)||!instance||
       !nr_replay::ReadQ(instance+nr_replay::ResourceOffset,resource)||!resource||
       !nr_replay::ReadQ(resource+nr_replay::SkelHierarchy,hierarchy))return {};
    return dog::Of(nr_replay::BodyRig(resource,hierarchy));
}
unsigned ReceiverSkeleton(std::uintptr_t actor){return nr_replay::ProbeTwinSkeleton(actor).id;}
bool OwnsThrownStunJob(unsigned slot,std::uintptr_t actor,std::uint64_t binding){
    if(slot>=std::size(visible)||!binding)return false;
    const auto& identity=visible[slot];
    const auto& receiver=nr_replay::twinReceivers[slot];
    const auto handle=(identity.ordinaryVictim||identity.ordinaryHuman)&&receiver.binding==binding?receiver.handle.load():0;
    return identity.epoch.load()==binding&&!identity.episode&&(identity.ordinaryVictim||identity.ordinaryHuman)&&
        thrown_stun::guest.Holds({identity.scope,actor,identity.id,identity.generation,handle},ordinary_transition::Frame())&&
        identity.epoch.load()==binding&&!identity.episode;
}
bool Install(std::uintptr_t game){
    if(!nr_census::Install(game,true))return false;
    nr_replay::nativeThrownJob.store(&OwnsThrownStunJob,std::memory_order_release);
    nr_replay::nativeInfectedJob.store(+[](unsigned slot,std::uintptr_t actor,std::uint64_t binding){
        const auto& identity=visible[slot];
        if(identity.epoch.load()==binding&&identity.ordinaryHuman&&!identity.episode){
            const auto owns=host_timing::nativeHumanJob.load(std::memory_order_acquire);
            const bool requireOrdinary=identity.humanAiHandoff.load();
            return (owns?owns(actor,identity.id,identity.generation,requireOrdinary):requireOrdinary)||
                   identity.epoch.load()!=binding;
        }
        const auto check=nativeVictimPose.load(std::memory_order_acquire);
        const auto& v=visible[slot];
        return check&&binding&&v.epoch.load(std::memory_order_acquire)==binding&&v.ordinaryVictim&&!v.episode&&
               check({v.scope,v.spawner,v.occurrence},actor,v.id,v.peer,v.generation,false)&&
               v.epoch.load(std::memory_order_acquire)==binding&&v.ordinaryVictim.load();
    },std::memory_order_release);
    nr_replay::Configure(game,true,true,30);
    nr_replay::enemySendEveryList.store(true,std::memory_order_release);
    nr_replay::enemyPublished.store(r97_roots::FrameEvent(),std::memory_order_release);
    nr_guard::Install(game,true,true);
    r97_players::Install();
    return nr_guard::legArmed&&nr_guard::footArmed&&nr_guard::teleportArmed;
}
void RejectEpisode(std::uint64_t scope,std::uint64_t episode){
    if(!scope||!episode)return;
    AcquireSRWLockExclusive(&terminalLock);
    if(scope>terminalScope){terminalScope=scope;terminalEpisode=episode;}
    else if(scope==terminalScope)terminalEpisode=(std::max)(terminalEpisode,episode);
    ReleaseSRWLockExclusive(&terminalLock);
}
void EnableDeathPresentation(std::uintptr_t base,bool ordinary){
    lifeBase=base;
    ib::image=base;
    nr_replay::ordinaryDraw.store(+[](unsigned i,std::uintptr_t actor,std::uint64_t epoch,std::uint32_t seq,std::int64_t time,bool held,std::int64_t sourceTime,nr_replay::HoldEvidence evidence,const std::uint32_t* words,unsigned count){
        const auto& v=visible[i];
        if(v.epoch.load()==epoch&&(v.ordinaryVictim||v.ordinaryHuman)){
            const auto frame=ordinary_transition::Frame();
            if(seq&&time>0)if(const auto shown=host_timing::drawStamp.load(std::memory_order_relaxed))
                shown(v.scope,v.spawner,v.occurrence,v.id,v.peer,v.generation,frame,static_cast<std::uint32_t>(time));
            if(v.ordinaryHuman)return;
            // Inspect the resolved output slot. A missing or zero-weight terminal
            // layer in the incoming list cannot establish that the guest showed it.
            const auto output=player_draw::OutputLayer(std::span{words,count},[](std::uint64_t asset){
                std::uint64_t symbol{};
                if(!native_join::native::Read(asset+0x18,symbol))return player_draw::Fact::Unknown;
                return terminal_tracks::VictimClip(symbol)?player_draw::Fact::Yes:player_draw::Fact::No;
            },true);
            infected_render::journal.Job({v.scope,v.spawner,v.occurrence},frame,v.id,v.peer,v.generation,
                seq,time,held,sourceTime,evidence,output==player_draw::Fact::Yes);
            ordinary_transition::journal.Job(v.scope,actor,v.id,v.generation,frame,epoch,seq,time,held?"held pose":"host command");
        }
    });
    nr_census::StandaloneEnemyFrame hook=[](unsigned i,std::uintptr_t actor,std::uint64_t epoch,std::uint64_t now,nr_census::EnemyJob event){
        using enum nr_census::EnemyJob;
        if(event==Before||event==BeforeMoved)return deathFrames.UseNative(i,actor,epoch,now,
            [now](const enemy_death::Identity& identity){
                const auto life=enemy_death::retail::Read(lifeBase,identity);
                if(life==enemy_death::Life::Dead)health_writes::journal.Dead(now,identity.guestId,identity.hostId,identity.generation,
                    identity.actor,[](std::uintptr_t at,auto& value){return native_join::native::Read(at,value);});
                return life;
            },event==BeforeMoved);
        const bool observedStock=event==Native||(event==NativeFallback&&nr_replay::twinReceivers[i].Live(actor,epoch));
        if(observedStock&&visible[i].epoch.load()==epoch&&visible[i].ordinaryVictim){
            const auto& v=visible[i];const auto frame=ordinary_transition::Frame();
            infected_render::journal.Job({v.scope,v.spawner,v.occurrence},frame,v.id,v.peer,v.generation,0,0,false);
            ordinary_transition::journal.Job(v.scope,actor,v.id,v.generation,frame,epoch,0,0,"stock job");
        }
        if(event!=NativeFallback)deathFrames.Result(i,actor,epoch,now,event==Native);
        return false;
    };
    nr_census::standaloneEnemyFrame.store(ordinary?hook:nullptr,std::memory_order_release);
}
void SetActors(std::span<const Actor> actors,bool host,std::uint64_t scope,std::uint64_t now,Participant player,
               std::span<const ordinary::Slot> roster,const char* unavailable){
    Posted next{};next.player=player;next.scope=scope;next.at=now;next.host=host;
    next.roster.count=static_cast<unsigned>((std::min)(roster.size(),next.roster.slots.size()));
    std::copy_n(roster.begin(),next.roster.count,next.roster.slots.begin());
    next.roster.unavailable=unavailable;
    next.count=static_cast<unsigned>((std::min)(actors.size(),next.list.size()));
    std::copy_n(actors.begin(),next.count,next.list.begin());
    ordinary_transition::journal.Publish(actors.first(next.count),scope,roster,unavailable,host);
    infected_playback_trace::journal.Bind(actors.first(next.count),host,scope);
    AcquireSRWLockExclusive(&lock);posted=next;ReleaseSRWLockExclusive(&lock);
}
bool LocalHumanOwner(std::uint64_t scope,std::uint64_t spawner,std::uint16_t ordinal,std::uint64_t now,bool* handoff){
    if(handoff)*handoff=false;
    if(!scope||!TryAcquireSRWLockShared(&lock))return false;
    bool local=false;
    if(!posted.host&&posted.scope==scope&&!posted.roster.unavailable&&posted.at&&
       LocalObservationAge(now,posted.at)<350){
        local=HumanWithoutSlot(std::span(posted.roster.slots).first(posted.roster.count),
                               std::span(posted.list).first(posted.count),scope,spawner,ordinal,handoff);
    }
    ReleaseSRWLockShared(&lock);
    return local;
}
unsigned OrdinaryFrameActors(std::uint64_t scope,std::span<Actor> out){
    if(!scope||!TryAcquireSRWLockShared(&lock))return 0;
    unsigned count=0;
    if(posted.scope==scope&&!posted.host&&!posted.roster.unavailable){
        for(unsigned i=0;i<posted.count&&count<out.size();++i){
            const auto& a=posted.list[i];
            if(a.ordinaryTwin&&!a.human&&!a.dog&&!a.ownedHere&&a.room&&a.nativeHandle&&a.admission.Read())out[count++]=a;
        }
    }
    ReleaseSRWLockShared(&lock);return count;
}
std::uint64_t PlayerWatch(std::uintptr_t actor){
    return actor&&watchedPlayer.load(std::memory_order_acquire)==actor?watchRevision.load(std::memory_order_acquire):0;
}
void PresentedPlayerRoot(std::uint64_t watch,std::uintptr_t actor,std::uint32_t generation,std::uint64_t sourceUs,std::uint64_t now,
                         const r97_roots::Pose& actual){
    if(!watch||!actor||watchedPlayer.load(std::memory_order_acquire)!=actor||!TryAcquireSRWLockExclusive(&presentationLock))return;
    pairedPlayer.Record(watch,actor,generation,sourceUs,now,pair_alignment::Applies(pairedPlayer.phase.name)?&actual:nullptr);
    ReleaseSRWLockExclusive(&presentationLock);
}
bool AlignedVictim(const Phase& phase,const r97_roots::Draw& draw,std::uint64_t now,PairDraw& result){
    return PairAtPlayer(phase,now,result)&&pair_alignment::CurrentDraw(draw,phase,result.sourceUs);
}
void NoteAlignedDraw(){++relativeDraws;}
void NotePhaseRoot(const Phase& phase,const r97_roots::Pose& pose,std::uint32_t capturedUs,std::uint64_t now,bool playerRelative){
    if(phase.host||!phase.key.episode||!ValidRoot(pose)||playerRelative!=pair_alignment::Applies(phase.name)||
       (playerRelative&&(!phase.player||!pair_alignment::Valid(pose)))||!TryAcquireSRWLockExclusive(&rootLock))return;
    if(guestRoot.phase==phase&&static_cast<std::int32_t>(capturedUs-guestRoot.capturedUs)<0){ReleaseSRWLockExclusive(&rootLock);return;}
    guestRoot={phase,pose,capturedUs,now,playerRelative};ReleaseSRWLockExclusive(&rootLock);
    if(playerRelative)++relativeCaptured;
    r97_roots::Wake();
}
static bool DrawnAt(unsigned i,r97_roots::Key key,std::uintptr_t actor,std::uint64_t id,std::uint32_t generation,
                    std::uint64_t now,r97_roots::Draw& out){
    const auto& v=visible[i];const auto epoch=v.epoch.load(std::memory_order_acquire);
    if(!epoch||deathFrames.Dead(i,epoch)||v.scope!=key.scope||v.id!=id||v.generation!=generation||v.episode!=key.episode||
       !nr_replay::DrawingEnemy(i,actor,epoch,now))return false;
    const auto& c=nr_census::slots[i];if(c.spawner!=key.spawner||c.occurrence!=key.occurrence)return false;
    auto& p=nr_replay::permission[i];if(!TryAcquireSRWLockShared(&p.displayLock))return false;
    const auto stamp=p.display;ReleaseSRWLockShared(&p.displayLock);
    if(stamp.actor!=actor||stamp.binding!=epoch||stamp.stream!=nr_replay::streamRevision[i].load()||
       !stamp.at||now<stamp.at||now-stamp.at>150||!stamp.time||v.epoch!=epoch)return false;
    out={actor,epoch,stamp.stream,stamp.time,stamp.recovery,stamp.gap,stamp.timeline,stamp.heldPose,stamp.sequence};return true;
}
std::uint64_t DeathBinding(const Actor& body,std::uint64_t now){
    const auto key=enemy_death::OnGuest(body);
    for(unsigned i=0;i<Count;++i){
        r97_roots::Draw shown{};
        if(DrawnAt(i,body.key,body.actor,body.id,body.generation,now,shown)&&deathFrames.DrawingMayContinue(i,key,shown.binding))return shown.binding;
    }
    return 0;
}
void Acknowledge(unsigned i,std::uint64_t now){
    auto& row=rows[i];
    if(row.Publishes()||!row.markCount||!RecordReceipts(row))return;
    r97_roots::Draw draw{};
    if(!DrawnAt(i,row.Timeline(),row.body.actor,row.body.id,row.body.generation,now,draw))return;
    auto& cache=nr_replay::enemyLastGood[i];
    if(cache.busy.exchange(true,std::memory_order_acquire))return;
    const bool committed=cache.n&&cache.actor==draw.actor&&cache.binding==draw.binding&&cache.revision==draw.stream&&
                         cache.rootTime==draw.time;
    const auto chosen=cache.pick[0];const auto blend=cache.blend;
    cache.busy.store(false,std::memory_order_release);
    if(!committed||!chosen)return;
    const bool mixed=blend.revision&&blend.older.sequence&&blend.newer.sequence;
    const auto first=mixed?blend.older.sequence:chosen;
    const auto after=mixed?blend.newer.sequence:0;
    if(row.lastDrawSequence==first&&row.lastDrawAfter==after&&row.lastDrawTime==draw.time)return;
    Mark a{},b{};for(const auto& mark:row.marks){
        if(mark.sequence==first)a=mark;
        if(after&&mark.sequence==after)b=mark;
    }
    if(!a.sequence||(after&&!b.sequence))return;
    if(row.phase.key.episode)++reverseDrawn;
    row.lastDrawSequence=first;row.lastDrawAfter=after;row.lastDrawTime=draw.time;
    if(row.body.human&&row.body.ordinaryTwin&&!row.phase.key.episode&&human_layers::active.load()){
        human_layers::MarkSource({row.body.actor,row.body.key.scope,row.body.generation,a.sequence,a.captureUs});
        if(b.sequence)human_layers::MarkSource({row.body.actor,row.body.key.scope,row.body.generation,b.sequence,b.captureUs});
    }
    Save(3,i,row,a,b,mixed?blend.alpha:0.f,draw.gap);
}
static bool StoreAt(std::uint64_t scope,const Record& r,const Phase& phase,std::uint64_t now,std::uint64_t arrivalMs,
                    std::uint64_t arrivalUs,unsigned* waitingSlot=nullptr,const std::int64_t* anchoredTime=nullptr,
                    ordinary::Decision* decision=nullptr,ib::Event* observation=nullptr);
void RetireWaiting(const Posted& latest,std::uint64_t scope,std::uint64_t now){
    for(auto& w:waiting){
        if(!w.count)continue;
        if(w.actor.key.scope!=scope){Drop(w);continue;}
        if(now<w.since||now-w.since>=EarlyMs){Drop(w,true);continue;}
        if(!latest.host||!latest.count)continue;
        const auto end=latest.list.begin()+latest.count;
        const auto live=std::find_if(latest.list.begin(),end,[&](const Actor& a){return a.key==w.actor.key;});
        if((live!=end&&!SameIdentity(*live,w.actor))||(latest.player&&latest.player!=w.player))Drop(w);
    }
}
void ServiceWaiting(std::uint64_t scope,std::uint64_t now,const Phase& phase){
    for(auto& w:waiting){
        if(!w.count)continue;
        if(w.episode<=ClosedThrough(scope)){Drop(w);continue;}
        const auto live=std::find_if(rows.begin(),rows.end(),[&](const Current& row){return row.host&&row.body.key==w.actor.key;});
        if(live==rows.end()||!live->player)continue;
        if(!SameIdentity(live->body,w.actor)||live->player!=w.player||live->completed>=w.episode){Drop(w);continue;}
        if(!phase.key.episode||phase.key.episode<w.episode)continue;
        if(phase.key.episode!=w.episode||phase.player!=w.player||!phase.Matches(live->body,true)||
           !SameWindow(w.frames[0].record,phase)||live->phase!=phase){Drop(w);continue;}
        for(unsigned i=0;i<w.count;++i){
            const auto& packet=w.frames[i];
            if(StoreAt(scope,packet.record,phase,now,packet.ms,packet.us))++earlyCommitted;
        }
        w={};
    }
}
static void ServiceOpening(unsigned slot,const Phase& phase,std::uint64_t now);
// Only the room socket worker emits these stamps. The old binding owns its retirement.
static void TraceRetirement(unsigned slot,enemy_command_trace::Retirement cause,const Actor* next=nullptr){
    const auto& row=rows[slot];const auto& old=row.body;const auto& room=old.room;
    if(!row.host||old.human||!room)return;
    unsigned fields=0;
    if(next){
        fields=(old.actor!=next->actor?1u:0u)|(old.id!=next->id?2u:0u)|(old.peerId!=next->peerId?4u:0u)|
            (old.look!=next->look?8u:0u)|(old.generation!=next->generation?16u:0u)|
            (old.admission!=next->admission?32u:0u)|(old.human!=next->human?64u:0u)|
            (old.room!=next->room?128u:0u)|(old.ordinaryTwin!=next->ordinaryTwin?256u:0u)|
            (old.nativeHandle!=next->nativeHandle?512u:0u)|(old.waitForPeer!=next->waitForPeer?1024u:0u);
    }
    enemy_command_trace::Stamp stamp{room.hostBoot,room.guestBoot,room.run,room.encounter,old.key.spawner,
        old.key.occurrence,enemy_command_trace::Stage::Retired,nr_replay::NowUs()};
    stamp.binding=row.epoch;stamp.slot=slot;stamp.retirement=cause;stamp.changedFields=fields;
    enemy_command_trace::journal.Record(stamp);
}
// The script may still name the previous allocation. Only follow a guest
// ahead of that post with the same live ordinary lease and signed rig.
static PlaybackLife LifeOf(const Actor& a){return {a.nativeHandle,a.generation,a.id};}
enum class GuestUse {Playback,Packet};
static bool CurrentGuestBody(unsigned slot,const Actor& a,std::uint64_t now,const Phase& phase,GuestUse use=GuestUse::Playback){
    namespace ob=ordinary_binding;
    const auto& row=rows[slot];
    const auto& permit=nr_replay::permission[slot];
    const auto& receiver=nr_replay::twinReceivers[slot];
    const auto& ticket=a.admission;
    const auto word=ticket.Read();
    const auto* member=RosterSlot({a.key.spawner,a.key.occurrence});
    const auto stream=streams.find({a.key.spawner,a.key.occurrence});
    if(!member||receiveRoster.unavailable||member->state.life!=ordinary::Life::Bound||
       (phase.key.episode&&phase.key.scope==a.key.scope&&phase.key.spawner==a.key.spawner&&phase.key.occurrence==a.key.occurrence))return false;
    if(a.human){
        // Human enrollment is the posted epoch. It has no infected admission gate.
        if(!host_timing::humanAllStates.load()||!nr_replay::humans.load()||!LifeOf(a)||LifeOf(a)!=LifeOf(row.body)||
           LifeOf(a)!=PlaybackLife{receiver.handle,receiver.generation,receiver.id}||receiver.look!=a.look||
           nr_replay::humanEpochs[slot]!=row.epoch||
           !visible[slot].ordinaryHuman||visible[slot].epoch!=row.epoch||a.humanAiHandoff!=row.body.humanAiHandoff||
           (stream!=streams.end()&&stream->second.terminal))return false;
        // The first packet supplies the signed rig. Verify the life independently
        // of the queue and draw permit. Only Refresh can reopen playback.
        if(use==GuestUse::Packet)
            return nr_replay::captureBindings[slot]==row.epoch&&
                nr_census::LivePublisher(a.nativeHandle,a.id,a.look,a.generation)==a.actor&&
                enemy_death::retail::ReadBound(lifeBase,a.actor,a.id,a.generation)==enemy_death::Life::Alive&&
                receiver.Live(a.actor,row.epoch);
        if(permit.epoch!=row.epoch)return false;
    }else if(stream==streams.end()||stream->second.terminal||stream->second.ambiguousLife||
       !word||word!=row.permittedAdmission||ob::Gate::State(word)!=ob::Mode::Ready||receiver.Admission()!=ticket)return false;
    if(
       !row.permittedInstance||permit.actor!=row.body.actor||permit.binding!=row.epoch||permit.until<now||
       nr_replay::captureBindings[slot]!=row.epoch||nr_replay::ordinaryTwinActors[slot]!=row.body.actor||
       (row.body.actor!=a.actor&&nr_replay::meleeHandoffs[slot].nativeBinding==row.epoch))return false;

    const auto stun=nr_replay::nativeThrownJob.load(),melee=nr_replay::nativeInfectedJob.load();
    const auto protectedBody=[&](std::uintptr_t body){
        return (stun&&stun(slot,body,row.epoch))||(melee&&melee(slot,body,row.epoch));
    };
    // The human stage lookup resolves live native data. Never send it a retired address.
    // The published handoff above and the stun ledger cover the previous allocation.
    if(row.body.actor!=a.actor&&(protectedBody(a.actor)||(a.human?
       (stun&&stun(slot,row.body.actor,row.epoch)):protectedBody(row.body.actor))))return false;
    if(!TryAcquireSRWLockShared(&nr_replay::humanRxLocks[slot]))return false;
    const auto& q=nr_replay::Queue(slot,a.human);
    const auto rig=q.rig;
    const auto through=q.lastSeq;
    const auto revision=nr_replay::streamRevision[slot].load();
    const bool same=through&&q.spawner==a.key.spawner&&q.occurrence==a.key.occurrence&&(!a.human||q.epoch==row.epoch);
    ReleaseSRWLockShared(&nr_replay::humanRxLocks[slot]);
    std::uintptr_t instance{},base{},hierarchy{},visibleResource{},control{},again{};
    unsigned skin{};
    return same&&rig&&nr_replay::ReadQ(a.actor+nr_replay::InstanceOffset,instance)&&instance==row.permittedInstance&&
        nr_replay::ReadQ(instance+nr_replay::ResourceOffset,base)&&base&&
        nr_replay::ReadQ(base+nr_replay::SkelHierarchy,hierarchy)&&hierarchy&&hierarchy==permit.hierarchy&&
        nr_replay::BodyRig(base,hierarchy)==rig&&nr_replay::ReadQ(instance+0x1b0,visibleResource)&&
        nr_replay::ReadD((visibleResource?visibleResource:base)+0x34,skin)&&skin==rig.skeleton&&
        nr_census::ReadPtr(a.actor+nr_census::AnimControlOffset,control)&&control>=0x10000&&
        (a.dog?dog::Bound(a,false):enemy_death::retail::ReadBound(lifeBase,a.actor,a.id,a.generation)==enemy_death::Life::Alive)&&
        nr_replay::ReadQ(a.actor+nr_replay::InstanceOffset,again)&&again==instance&&
        nr_census::LivePublisher(a.nativeHandle,a.id,a.look,a.generation,control)==a.actor&&
        (a.human||receiver.input==nr_replay::RigInput::Ready)&&receiver.Live(a.actor,row.epoch)&&
        !deathFrames.Dead(slot,row.epoch)&&ticket.Read()==word&&
        nr_replay::streamRevision[slot].load()==revision&&(!a.human||
        (permit.binding==row.epoch&&permit.epoch==row.epoch&&nr_replay::captureBindings[slot]==row.epoch));
}
void Refresh(std::uint64_t scope,std::uint64_t now,const Phase& phase,bool traceHostRetirement){
    using Retirement=enemy_command_trace::Retirement;
    // The standalone keeps aggregate diagnostics. Release completed optional census samples on
    // this single consumer so a full diagnostic ring cannot make the animation thread scan it.
    static std::uint64_t drained{};
    if(now<drained||now-drained>=500){
        for(auto& sample:nr_census::ring){
            int complete=2;sample.state.compare_exchange_strong(complete,0,std::memory_order_acq_rel);
        }
        drained=now;
    }
    Posted latest{};AcquireSRWLockShared(&lock);latest=posted;ReleaseSRWLockShared(&lock);
    if(scope!=streamScope){streams.clear();streamScope=scope;}
    receiveRoster=latest.scope==scope?latest.roster:Roster{};
    const bool expired=!latest.at||!now||LocalObservationAge(now,latest.at)>250;
    if(latest.scope!=scope||expired){
        latest.count=0;receiveRoster.unavailable="playback mapping sample expired";
    }
    for(unsigned j=0;j<receiveRoster.count;++j){
        const auto& s=receiveRoster.slots[j];
        if(s.state.life==ordinary::Life::Terminal)streams[{s.spawner,s.ordinal}].terminal=true;
    }
    WatchPlayer(latest.host&&latest.count&&phase.host&&phase.key.scope==scope&&phase.key.episode&&
                phase.player&&phase.player==latest.player?phase:Phase{});
    // Retire proven replacements or elapsed early lists before the pending signature can select a render slot.
    RetireWaiting(latest,scope,now);
    std::array<bool,Count> followedAhead{};
    std::array<bool,Count> staleHuman{};
    // Only the working copy follows a verified move. The script still owns enrollment.
    for(unsigned j=0;j<latest.count;++j){
        auto& a=latest.list[j];
        if(a.dog||(a.human&&(latest.host||!host_timing::humanAllStates.load()))||!a.ordinaryTwin||!a.room||
           !a.peerId||a.waitForPeer||a.ownedHere||
           a.deathEpoch||!a.nativeHandle||phase.Matches(a,latest.host))continue;
        const auto& previous=rows[rosterSlots[j]].body;
        std::uintptr_t occupant{};
        const bool sample=previous.actor==a.actor;
        if(sample&&nr_census::ReadPtr(a.nativeHandle+8,occupant)&&occupant==a.actor)continue;
        const auto body=nr_census::LivePublisher(a.nativeHandle,a.id,a.look,a.generation);
        const bool ahead=!latest.host&&body!=a.actor;
        staleHuman[j]=a.human&&ahead;
        if(!body||(ahead&&sample&&occupant!=body))continue;
        auto candidate=a;candidate.actor=body;
        const auto follow=[&](Current& row){
            if(row.host!=latest.host||row.phase.key.episode||row.body.ownedHere||row.body.deathEpoch)return false;
            auto moved=row.body;moved.actor=body;
            if(!SameIdentity(moved,candidate))return false;
            if(!latest.host){
                const auto slot=static_cast<unsigned>(&row-rows.data());
                const auto& receiver=nr_replay::twinReceivers[slot];
                const auto ticket=a.admission;
                const bool retained=ahead&&row.aheadOfPost&&row.body.actor==body;
                if(!row.watchingLife||row.recycled||row.holdingForDeath||deathFrames.Dead(slot,row.epoch)||
                   (ticket.gate&&ordinary_binding::Gate::State(ticket.Read())!=ordinary_binding::Mode::Ready)||
                   (!a.human&&!retained&&receiver.input.load()!=nr_replay::RigInput::Ready)||!receiver.Live(body,row.epoch))return false;
                if(ahead&&!CurrentGuestBody(slot,candidate,now,phase)){
                    // A stale post cannot retire this verified body or restore its permission.
                    if(!retained)return false;
                    nr_replay::Deny(slot,1);
                }
                if(a.human&&!retained&&(nr_replay::humanEpochs[slot].load()!=row.epoch||
                   !nr_replay::permission[slot].hierarchy.load()||
                   nr_replay::HierarchyOf(body)!=nr_replay::permission[slot].hierarchy.load()))return false;
                if(row.body.actor!=body){
                    // An authoritative human post can still enroll a protected body.
                    // Only move the cached draw if ordinary playback is verified.
                    if(!a.human||ahead||CurrentGuestBody(slot,candidate,now,phase))
                        nr_replay::FollowReceiver(slot,row.epoch,body,a.human);
                    row.watchingLife=false; // refresh the death observer at the new address
                }
            }
            if(!latest.host&&!a.human){
                const auto index=static_cast<unsigned>(&row-rows.data());
                if(index<ib::registrations.size())ib::registrations[index].actor=body;
            }
            followedAhead[j]=ahead;staleHuman[j]=false;row.body.actor=body;a.actor=body;return true;
        };
        if(latest.host)a.actor=body;
        if(!follow(rows[rosterSlots[j]]))
            for(auto& row:rows)if(follow(row))break;
    }
    for(unsigned i=0;i<Count;++i){
        auto& row=rows[i];if(!row.body.actor)continue;
        if(row.host==latest.host&&row.postedIndex<latest.count&&CanKeep(row,latest.list[row.postedIndex]))continue;
        bool stays=false;
        for(unsigned j=0;j<latest.count;++j)if(CanKeep(row,latest.list[j])&&row.host==latest.host){stays=true;break;}
        if(stays)continue;
        if(row.host&&row.phase.key.episode&&latest.host){
            for(unsigned j=0;j<latest.count;++j){
                if(latest.list[j].key==row.body.key){RejectEpisode(scope,row.phase.key.episode);break;}
            }
        }
        if(traceHostRetirement&&row.host&&!row.body.human){
            const auto end=latest.list.begin()+latest.count;
            const auto it=std::find_if(latest.list.begin(),end,[&](const Actor& a){return a.key==row.body.key;});
            const auto reason=latest.scope!=scope?Retirement::RoomChanged:expired?Retirement::ExpiredRoster:
                !latest.host?Retirement::SeatChanged:it==end?Retirement::MissingActor:
                it->deathEpoch?Retirement::Death:Retirement::IdentityChanged;
            TraceRetirement(i,reason,it==end?nullptr:&*it);
        }
        unsigned reason=latest.scope!=scope?10:expired?11:latest.host?12:13;
        if(reason==13&&ib::ih::Active()&&i<ib::ih::owners.size()&&ib::ih::owners[i])for(const auto& a:std::span(latest.list).first(latest.count))if(a.key==row.body.key){
            const auto& b=row.body;
            reason=a.deathEpoch?14:a.actor!=b.actor?15:a.peerId!=b.peerId?16:a.id!=b.id?17:a.look!=b.look?18:a.generation!=b.generation?19:
                a.admission!=b.admission?20:a.human!=b.human?21:a.room!=b.room?22:a.ordinaryTwin!=b.ordinaryTwin?23:a.nativeHandle!=b.nativeHandle?24:25;break;}
        Revoke(i,reason);
    }
    auto closed=ClosedThrough(scope);
    for(unsigned j=0;j<latest.count;++j){
        const auto& actor=latest.list[j];
        if(!actor.actor||!actor.id||!actor.generation||!actor.key.spawner||actor.key.scope!=scope)continue;
        if(actor.dog&&(!actor.ordinaryTwin||actor.human||actor.ownedHere||actor.waitForPeer||actor.deathEpoch||
           !dog::Bound(actor,latest.host)||(!latest.host&&!actor.admission.Read())))continue;
        unsigned slot=rosterSlots[j];
        if(!rows[slot].body.actor||!SameIdentity(rows[slot].body,actor)){
            unsigned free=Count;slot=Count;
            for(unsigned i=0;i<Count;++i){
                if(rows[i].body.actor&&SameIdentity(rows[i].body,actor)){slot=i;break;}
                if(free==Count&&!rows[i].body.actor)free=i;
            }
            if(slot==Count)slot=free;
            if(slot==Count)continue;
        }
        auto& row=rows[slot];
        if(actor.deathEpoch){
            if(latest.host||!CanKeep(row,actor))continue;
            if(phase.Matches(actor,false)&&phase.player==latest.player){Revoke(slot,26);continue;}
        }
        if(row.host&&row.phase.key.episode&&latest.player&&row.phase.player!=latest.player){
            RejectEpisode(scope,row.phase.key.episode);
            closed=(std::max)(closed,row.phase.key.episode);
        }
        const auto floor=latest.host?(std::max)(row.completed,closed):row.completed;
        const Phase next=phase.key.episode>floor&&phase.Matches(actor,latest.host)&&phase.player&&phase.player==latest.player?phase:Phase{};
        if(row.body.actor&&row.phase!=next){
            const auto completed=(std::max)(row.completed,row.phase.key.episode);
            const auto forward=row.lastForward;
            if(traceHostRetirement)TraceRetirement(slot,Retirement::Phase);
            Revoke(slot,27);
            row.completed=completed;row.lastForward=forward;row.releasedAt=now;
        }
        if(!row.body.actor){
            row.epoch=++nextEpoch;
            const auto gen=nr_replay::bank[slot].gen.load(std::memory_order_acquire);
            row.previousBank=gen+(gen&1u);
            nr_replay::tx[slot]={};
        }
        row.host=latest.host;row.body=actor;row.phase=next;row.player=latest.player;row.sampled=latest.at;row.postedIndex=j;row.aheadOfPost=followedAhead[j];rosterSlots[j]=slot;
        const bool ordinaryGuest=!latest.host&&!next.key.episode&&!actor.ownedHere&&static_cast<bool>(actor.room);
        if(!latest.host&&actor.ordinaryTwin&&!actor.human&&actor.room&&actor.peerId&&!actor.waitForPeer){
            auto& stream=streams[{actor.key.spawner,actor.key.occurrence}];
            auto& first=stream.original;
            if(!first){first=enemy_death::OnGuest(actor);stream.nativeHandle=actor.nativeHandle;}
            row.recycled=first.room!=actor.room||first.hostId!=actor.peerId||first.guestId!=actor.id||
                         first.generation!=actor.generation||stream.nativeHandle!=actor.nativeHandle;
            if(row.recycled)stream.ambiguousLife=true;
            if(ordinaryGuest&&!row.recycled){
                auto& receiver=nr_replay::twinReceivers[slot];
                if(receiver.binding.load()!=row.epoch){
                    ib::Bind(slot,row.epoch,{actor.key.scope,actor.key.spawner,actor.id,actor.nativeHandle,
                        actor.key.occurrence,actor.generation},actor.actor,actor.look);
                    stream.observedLife=ib::registrations[slot].life.load();
                    receiver.lease=actor.admission.lease;receiver.look=actor.look;receiver.gate=actor.admission.gate;
                    receiver.id=actor.id;receiver.generation=actor.generation;receiver.handle=actor.nativeHandle;
                    receiver.input=nr_replay::RigInput::Ready;receiver.binding.store(row.epoch);
                }
            }
        }
        const bool held=actor.deathEpoch!=0;
        if(actor.human&&(human_clip::stockMode.load(std::memory_order_relaxed)||host_timing::humanAllStates.load())){
            auto& receiver=nr_replay::twinReceivers[slot];
            if(ordinaryGuest&&actor.ordinaryTwin&&!actor.waitForPeer&&!held){
                receiver.id=actor.id;receiver.generation=actor.generation;
                receiver.handle=actor.nativeHandle;receiver.look=actor.look;
                receiver.binding.store(row.epoch,std::memory_order_release);
            }else receiver.binding.store(0,std::memory_order_release);
        }
        if(ordinaryGuest&&!actor.dog&&(!row.watchingLife||row.holdingForDeath!=held))deathFrames.Bind(slot,enemy_death::OnGuest(actor),row.epoch,held,now);
        else if(!ordinaryGuest&&row.watchingLife)deathFrames.Clear(slot,now);
        row.watchingLife=ordinaryGuest&&!actor.dog;row.holdingForDeath=held;
        auto& identity=visible[slot];identity.scope=scope;identity.id=actor.id;identity.generation=actor.generation;identity.episode=next.key.episode;
        identity.peer=actor.peerId;identity.completed=row.completed;
        identity.spawner=actor.key.spawner;identity.occurrence=actor.key.occurrence;
        identity.humanAiHandoff=actor.humanAiHandoff;
        identity.ordinaryHuman=ordinaryGuest&&actor.human&&actor.ordinaryTwin&&!actor.waitForPeer&&!held&&!next.key.episode;
        identity.ordinaryVictim=ordinaryGuest&&actor.ordinaryTwin&&!actor.human&&!actor.dog;
        identity.coreRole=!actor.dog&&actor.ordinaryTwin&&actor.room&&!actor.human&&!actor.ownedHere&&!held&&!next.key.episode?(row.host?1u:2u):0u;
        identity.epoch.store(row.epoch,std::memory_order_release);
        const auto humanEpoch=actor.human?row.epoch:0;
        nr_replay::humanEpochs[slot].store(humanEpoch,std::memory_order_release);
        nr_replay::ordinaryTwinActors[slot].store(actor.ordinaryTwin&&!next.key.episode?actor.actor:0,std::memory_order_release);
        dog::registrations[slot].store({row.epoch,actor.dog,dog::Get(actor.dog).life.rig,
            actor.key.scope,actor.nativeHandle,actor.generation});
        nr_replay::captureBindings[slot].store(row.epoch,std::memory_order_release);
        const bool followHost=row.host&&row.Publishes()&&(actor.dog||identity.coreRole==1)&&!actor.waitForPeer&&actor.nativeHandle&&actor.peerId;
        nr_census::BindPublisher(slot,followHost?row.epoch:0,actor.nativeHandle,actor.id,actor.look,actor.generation);
        if(staleHuman[j]){
            // An unverified destination grants nothing. Do not walk the old controller or rig.
            nr_replay::Deny(slot,1);
            continue;
        }
        nr_census::Note(slot,row.Publishes()?1:0,actor.actor,actor.key.spawner,actor.key.occurrence,actor.human,now,humanEpoch,actor.generation);
        if(!row.openingFrames.empty())ServiceOpening(slot,phase,now);
        if(row.Publishes()||(!row.host&&actor.ownedHere)||(ordinaryGuest&&row.recycled)||
           (!next.key.episode&&actor.waitForPeer)){nr_replay::Deny(slot,actor.waitForPeer?2:row.recycled?3:actor.ownedHere?4:5);continue;}
        if(row.aheadOfPost&&nr_replay::permission[slot].binding!=row.epoch)continue;
        r97_roots::Clock clock{};
        if(!r97_roots::Timing(row.Timeline(),clock)){
            if(!actor.admission.Holding())nr_replay::Deny(slot,6);
            continue;
        }
        if(row.host&&next.key.episode&&pair_alignment::Applies(next.name)){
            PairDraw formation{};
            if(!PairAtPlayer(next,now,formation)||
               !pair_alignment::SelectClock(clock,formation.sourceUs,static_cast<std::int64_t>(r97_players::Micros()))){
                ++relativeClockWaits;nr_replay::Deny(slot,7);continue;
            }
            ++pairedClocks;
        }else if(row.host&&next.key.episode){
            const auto shown=LastPlayerDraw(next,now);
            if(pair_clock::Follow(clock,row.previousPairClock,shown,static_cast<std::int64_t>(r97_players::Micros())))++pairedClocks;
            else ++independentClocks;
        }
        row.permittedAdmission=ordinaryGuest&&!actor.human?actor.admission.Read():0;
        row.permittedInstance=nr_replay::Permit(slot,actor.actor,clock.offset,actor.human,now,humanEpoch,{clock.first,clock.last,clock.offset,clock.timeline,&r97_roots::Presented},row.epoch,
            +[](unsigned i,unsigned step,unsigned gen){
                const auto& r=rows[i];const auto& a=r.body;const auto owner=ib::ih::owners[i].load();
                if(!owner||(owner>>32)!=r.epoch||r.host||!a.nativeHandle||ib::journal.At(unsigned(owner)).key.handle!=a.nativeHandle)return;
                const auto frame=ordinary_transition::Frame();const auto life=unsigned(owner);
                const auto* member=RosterSlot({a.key.spawner,a.key.occurrence});
                const unsigned state=receiveRoster.unavailable?7:member?1+unsigned(member->state.life):6;
                std::uintptr_t target{};const bool ok=nr_replay::ReadQ(a.nativeHandle+8,target);
                const auto mode=ordinary_binding::Gate::State(a.admission.Read());
                ib::HierarchyRow(life,r.epoch,frame,a.actor,target,gen,step|(ok?16u:0u)|(state<<5)|
                    (unsigned(mode)<<8)|(unsigned(nr_replay::twinReceivers[i].input.load())<<10)|
                    (unsigned(LocalObservationAge(GetTickCount64(),r.sampled))<<12));
                if(frame)ib::followHierarchy[life][(frame+1)&1]=frame+1;
            });
        if(actor.human&&!row.aheadOfPost&&row.permittedInstance&&nr_replay::humanCarryThroughUs[slot]==UINT64_MAX)
            nr_replay::humanCarryThroughUs[slot]=nr_replay::NowUs();
        Acknowledge(slot,now);
    }
    ServiceWaiting(scope,now,phase);
}
bool Take(unsigned i,std::uint64_t scope,std::uint64_t nowUs,Record& r,const Phase* current,const enemy_death::Room* transportRoom){
    if(i>=Count)return false;auto& row=rows[i];const auto& actor=row.body;
    if(!actor.actor||actor.key.scope!=scope)return false;
    using Gate=enemy_command_trace::Gate;
    const auto snapshot=[&](Gate gate){
        const auto& room=transportRoom?*transportRoom:actor.room;
        enemy_command_trace::journal.Record({room.hostBoot,room.guestBoot,room.run,room.encounter,
                actor.key.spawner,actor.key.occurrence,enemy_command_trace::Stage::Poll,nowUs,0,0,0,row.epoch,
                nr_replay::bank[i].gen.load(std::memory_order_acquire),nr_replay::tx[i].gen,gate,
                nr_replay::originalJobs[i].load(std::memory_order_relaxed),nr_replay::originalDecision[i].load(std::memory_order_relaxed),i,row.previousBank});
    };
    const auto blocked=[&](Gate gate){
        if(row.host&&!actor.human&&(!row.traceAt||nowUs-row.traceAt>=33000)){
            snapshot(gate);row.traceAt=nowUs;row.traceBlocked=true;
        }
        return false;
    };
    if(!row.Publishes()||(actor.dog&&!dog::Bound(actor,true)))return blocked(Gate::Ownership);
    if(!row.phase.key.episode&&actor.waitForPeer)return blocked(Gate::PairPending);
    if(current){
        const auto floor=row.host&&current->key.episode?(std::max)(row.completed,ClosedThrough(scope)):row.completed;
        const bool active=current->key.episode>floor&&current->Matches(actor,row.host)&&current->player&&current->player==row.player;
        if((active?*current:Phase{})!=row.phase)return blocked(Gate::PhaseChanged);
    }
    RootSample root{};
    if(row.phase.key.episode){
        AcquireSRWLockShared(&rootLock);root=guestRoot;ReleaseSRWLockShared(&rootLock);
        const auto now=GetTickCount64();
        if(root.phase!=row.phase||!root.at||now<root.at||now-root.at>150)return false;
    }
    const auto generation=nr_replay::bank[i].gen.load(std::memory_order_acquire);
    if(generation&1u)return blocked(Gate::BankWriting);
    if(generation==row.previousBank)return blocked(Gate::NoPublication);
    const auto consumed=nr_replay::tx[i].gen;
    nr_replay::Decoded encoded;
    if(!nr_replay::NextPayload(i,actor.key.spawner,actor.key.occurrence,nowUs,r.payload,r.sequence,r.captureUs,actor.human?row.epoch:0,row.epoch,actor.ordinaryTwin&&!row.phase.key.episode,&encoded))
        return blocked(generation==consumed?Gate::NoPublication:Gate::Payload);
    if(actor.dog&&(r.payload.empty()||r.payload.front()!=nr_replay::human::Frame||!encoded.rig||
       dog::Of(encoded.rig)!=ReceiverRig(actor.actor)||!r.captureUs||std::uint32_t(nowUs-r.captureUs)>host_motion::FreshUs))
        return blocked(Gate::Payload);
    constexpr std::size_t maxPayload=1100;
    if(r.payload.size()>maxPayload&&r.payload.front()==nr_replay::human::Frame){
        auto result=codec.Pack(r.payload,nr_player_replay::MaxPlayerPayload);
        if(!result.empty()&&result.size()<=maxPayload){r.payload.swap(result);++packed;}
        else if(actor.dog)return blocked(Gate::Oversize);
        else{r.payload.assign(1,nr_replay::human::Native);nr_replay::tx[i].sinceChange=0;++nr_replay::humanNativeSent;}
    }
    if(r.payload.empty()||r.payload.size()>maxPayload){++oversize;return blocked(Gate::Oversize);}
    if(row.phase.key.episode&&!CloseTimestamps(r.captureUs,root.capturedUs))return false;
    if(root.relative&&!pair_alignment::NearFrame(r.captureUs,root.capturedUs))return false;
    r.spawner=actor.key.spawner;r.ordinal=actor.key.occurrence;r.completed=row.completed;
    r.episode=row.phase.key.episode;r.name=row.phase.name;r.hostId=row.phase.hostId;r.guestId=row.phase.guestId;
    r.rootUs=root.capturedUs;r.root=root.pose;r.playerRelative=root.relative;
    if(++wireSequence==0)++wireSequence;
    r.sequence=wireSequence;
    if(row.host&&!actor.human&&(row.traceBlocked||!row.traceAt))snapshot(Gate::Ready);
    row.traceAt=nowUs;row.traceBlocked=false;
    if(actor.human&&actor.ordinaryTwin&&!r.episode&&standalone::human_layers::active.load())
        standalone::human_layers::MarkSource({actor.actor,scope,actor.generation,r.sequence,r.captureUs});
    const bool marker=r.payload.size()==1;
    limb_record::Wire({scope,r.spawner,actor.id,r.ordinal,actor.generation,limb_record::Stage::Encoded,
        r.sequence,r.captureUs,unsigned(marker),1,marker?0u:encoded.rig.skeleton,marker?0u:encoded.rig.hierarchy,
        0,marker?0u:encoded.count},encoded.words);
    return true;
}
std::uint64_t SenderBinding(unsigned slot,std::uint64_t scope,const enemy_death::Room& room,const Phase& phase){
    if(slot>=Count)return 0;
    const auto& row=rows[slot];const auto& actor=row.body;
    if(!row.host||row.phase.key.episode||!actor.actor||actor.key.scope!=scope||!actor.room||
       actor.room.hostBoot!=room.hostBoot||actor.room.guestBoot!=room.guestBoot||
       actor.room.run!=room.run||actor.room.encounter!=room.encounter||
       !actor.ordinaryTwin||actor.human||!actor.peerId||actor.waitForPeer||actor.deathEpoch)return 0;
    if(phase.key.episode>row.completed&&phase.Matches(actor,true)&&phase.player&&phase.player==row.player)return 0;
    return row.epoch;
}
void RefreshSendTable(unsigned slot){
    if(slot<Count)nr_replay::tx[slot].sinceTable=nr_replay::TableRefreshInterval;
}
void Sent(const Record& r){
    if(!r.episode&&dog::Recipe(r.spawner))++dog::sent;
    if(!r.episode&&!runner_trace::Hot()&&!enemy_animation_samples::Selected(r.sequence))return;
    for(unsigned i=0;i<Count;++i){
        const auto& row=rows[i];
        if(!row.body.actor||!row.Publishes()||row.body.key.spawner!=r.spawner||
           row.body.key.occurrence!=r.ordinal||row.phase.key.episode!=r.episode)continue;
        Save(1,i,row,{r.sequence,r.captureUs,Fingerprint(r.payload),r.payload.size()==1&&r.payload.front()==nr_replay::human::Native});
        if(r.episode)++reverseSent;
        return;
    }
}
static bool CanWaitForRoot(const Current& row,unsigned slot,std::uint64_t now){
    return !row.host&&!row.phase.key.episode&&!row.body.ownedHere&&row.body.ordinaryTwin&&row.body.room&&row.body.peerId&&
        !row.holdingForDeath&&!deathFrames.Dead(slot,row.epoch)&&row.sampled&&now&&LocalObservationAge(now,row.sampled)<=250;
}
// Opening retries have their own disposition. The first pass is finalized
// by ReceiveAuthenticated after the opening buffer accepts or refuses it.
struct ReceiptObservation {
    ib::Event local{};
    ib::Event& event;
    ib::Scope trace;
    const OrdinaryStream* stream{};
    const Record& packet;
    ReceiptObservation(ib::Event* outer,const Record& r):event(outer?*outer:local),trace(&event),packet(r){}
    ~ReceiptObservation(){
        if(!event.life||!stream)return;
        const auto error=GetLastError();
        // A suppressed receipt never reached the transport decoder. Inspect
        // its independent envelope only for a possible address change.
        if(!event.sender&&event.failed){
            std::span<const std::uint8_t> view=packet.payload;
            static nr_pose_transport::Codec observer;
            static std::vector<std::uint8_t> scratchView;
            if(nr_player_replay::Expand(view,observer,scratchView)){
                auto size=view.size();const auto* data=view.data();nr_replay::human::Rig rig{};
                if(size&&data[0]==nr_replay::human::Frame&&nr_replay::human::Unwrap(data,size,rig))event.sender=rig.skeleton;
            }
        }
        if(event.result==ib::Stored)ib::journal.At(event.life).sender=event.sender;
        if(&event==&local)ib::Commit(event);
        SetLastError(error);
    }
    void Refused(Refusal why){
        if(event.life)event.Stamp();
        switch(why){
        case Refusal::Sequence:event.result=ib::Duplicate;break;
        case Refusal::Mismatch:case Refusal::Unreadable:
            event.Fail(ib::Rig);event.result=ib::RigRefusal;break;
        case Refusal::Decoder:if(event.result!=ib::Table)event.result=ib::Decode;break;
        case Refusal::Completion:event.result=ib::Clock;break;
        case Refusal::Payload:case Refusal::Unwrap:event.result=ib::Payload;break;
        default:break;
        }
    }
};
static bool StoreAt(std::uint64_t scope,const Record& r,const Phase& phase,std::uint64_t now,std::uint64_t arrivalMs,
                    std::uint64_t arrivalUs,unsigned* waitingSlot,const std::int64_t* anchoredTime,ordinary::Decision* decision,ib::Event* observation){
    ReceiptObservation receipt(observation,r);
    const Actor* bound=nullptr;
    const ordinary::Key key{r.spawner,r.ordinal};
    std::span<const std::uint8_t> payload=r.payload;
    bool expansionAttempted=false,expanded=false;
    std::uint32_t receiverSkeleton{};
    bool receiverRead=false;
    const auto refuse=[&](Refusal reason,const char* detail){
        if(dog::Recipe(r.spawner))++dog::refused;
        receipt.Refused(reason);
        if(!detail)detail="replay decoder refused input";
        if(decision)decision->detail=detail;
        const auto rejected=[&]{
            limb_record::Wire({scope,r.spawner,bound?bound->id:0,r.ordinal,bound?bound->generation:0,
                limb_record::Stage::Rejected,r.sequence,r.captureUs,
                std::string_view(detail)=="missing clip table"?10u:unsigned(reason)+1,2});
            return false;
        };
        if(!waitingSlot)return rejected(); // Only first-pass ordinary arrivals contributed to these counters in r200.
        auto view=payload;
        // A refusal before normal decoding can still carry a compressed sender rig. Use independent
        // worker-owned scratch so evidence cannot change the transport codec's counters or any accepted list.
        if(decision&&decision->suppressed){
            if(view.empty()||view.front()!=nr_replay::human::Frame)view={};
        }else if(!expansionAttempted){
            static nr_pose_transport::Codec diagnosticsCodec;
            static std::vector<std::uint8_t> diagnosticsScratch;
            if(!nr_player_replay::Expand(view,diagnosticsCodec,diagnosticsScratch))view={};
        }else if(!expanded)view={};
        std::uint32_t senderSkeleton{};
        if(view.size()>=5&&view.front()==nr_replay::human::Frame)
            senderSkeleton=nr_pose_transport::Get32(view.data()+1);
        ib::Scope diagnosticOnly(nullptr);
        if(bound&&!receiverRead&&!(decision&&decision->suppressed))receiverSkeleton=nr_replay::TwinSkeleton(bound->actor);
        animation_refusals::Sample sample{};
        sample.tick=now;sample.scope=scope;sample.spawner=r.spawner;sample.occurrence=r.ordinal;sample.sequence=r.sequence;
        if(bound){sample.actor=bound->id;sample.generation=bound->generation;}
        sample.senderSkeleton=senderSkeleton;sample.receiverSkeleton=receiverSkeleton;
        if(!r.payload.empty())sample.packetTag=r.payload.front();
        if(!view.empty())sample.innerTag=view.front();
        sample.detail=detail;
        ordinaryRefusals.Add(reason,sample,bound!=nullptr);
        if(!r.episode)infected_render::journal.Refused({scope,r.spawner,r.ordinal},ordinary_transition::Frame(),static_cast<unsigned>(reason));
        if(!r.episode)if(const auto note=standalone::host_motion::refused.load(std::memory_order_relaxed))
            note(scope,r.spawner,r.ordinal,sample.actor,sample.generation,senderSkeleton,receiverSkeleton);
        return rejected();
    };
    if(!pair_alignment::ValidRecord(r))return false;
    if(dog::Recipe(r.spawner)&&!anchoredTime)++dog::received;
    for(unsigned i=0;i<Count;++i){
        auto& row=rows[i];const auto& registered=row.body;
        if(!registered.actor||registered.key!=r97_roots::Key{scope,r.spawner,r.ordinal})continue;
        if(dog::Recipe(r.spawner)&&(r.episode||!r.captureUs||!dog::Bound(registered,false)))
            return refuse(Refusal::Ownership,"dog pair expired");
        // A packet can arrive between the handle update and the next roster pass.
        // A verified packet can fill the queue even while a stale post keeps drawing closed.
        Actor moved{};
        std::uintptr_t occupant{};
        if(!r.episode&&!row.host&&(!registered.human||host_timing::humanAllStates.load())&&registered.ordinaryTwin&&registered.room&&
           registered.peerId&&!registered.waitForPeer&&!registered.ownedHere&&!row.phase.key.episode&&
           row.watchingLife&&!row.recycled&&!row.holdingForDeath&&registered.nativeHandle){
            const bool found=nr_census::ReadPtr(registered.nativeHandle+8,occupant)&&occupant;
            const bool pending=registered.human&&row.aheadOfPost&&nr_replay::permission[i].binding!=row.epoch;
            if(occupant!=registered.actor||pending){
                moved=registered;moved.actor=occupant;
                if(!found||!CurrentGuestBody(i,moved,now,phase,GuestUse::Packet)){
                    if(registered.human){++refusedOwner;return refuse(Refusal::Ownership,"unverified human move");}
                    moved.actor=0;
                }
            }
        }
        const auto& a=moved.actor?moved:registered;
        bound=&a;
        if(waitingSlot&&!row.openingFrames.empty())ServiceOpening(i,phase,now);
        if(r.episode&&r.episode<=ClosedThrough(scope))return false;
        const auto approved=phase.key.episode>row.completed&&phase.Matches(a,row.host)&&phase.player&&phase.player==row.player?phase:Phase{};
        OrdinaryStream* stream=nullptr;
        const auto admission=a.admission.Read();
        if(!r.episode){
            ordinary::State state{ordinary::Life::Bound,"current playback binding"};
            if(!a.human&&(a.ordinaryTwin||a.waitForPeer)&&!row.host){
                stream=&streams[key];
                if(a.room&&!a.ownedHere&&!row.phase.key.episode){
                    ib::Begin(receipt.event,i,row.epoch,now);
                    receipt.stream=stream;receipt.event.sequence=r.sequence;
                }
                const auto* roster=RosterSlot(key);
                if(row.holdingForDeath||deathFrames.Dead(i,row.epoch))stream->terminal=true;
                if(stream->terminal)state={ordinary::Life::Terminal,"roster or native death"};
                else if(row.recycled)state={ordinary::Life::Removed,"occurrence bound to a different native identity"};
                else if(a.waitForPeer)state={stream->original?ordinary::Life::Removed:ordinary::Life::Pending,"peer pair or native handle unverified"};
                else if(a.admission.gate&&!admission)state={ordinary::Life::Removed,"producer withdrew ordinary lease"};
                else if(a.admission.gate&&ordinary_binding::Gate::State(admission)==ordinary_binding::Mode::Unresolved)
                    state={ordinary::Life::Pending,roster?roster->state.cause:"family or rig unreadable twice"};
                else if(roster&&roster->state.life!=ordinary::Life::Bound)state=roster->state;
                else if(row.aheadOfPost&&nr_replay::permission[i].binding!=row.epoch)
                    state={ordinary::Life::Pending,"permission ended before script confirmed the moved body"};
                else if(a.room&&!nr_replay::twinReceivers[i].Live(a.actor,row.epoch)&&!row.phase.key.episode&&!a.ownedHere)
                    state={ordinary::Life::Removed,"native handle, ID or generation no longer verifies"};
            }
            if(state.life==ordinary::Life::Bound&&a.waitForPeer)state={ordinary::Life::Pending,"peer pair or native handle unverified"};
            if(state.life==ordinary::Life::Bound&&(row.Publishes()||row.phase.key.episode||approved.key.episode||a.ownedHere))
                state={ordinary::Life::Local,"local move owns this actor"};
            // A failed live check also yields Removed. It already has the
            // precise failing field and is not a roster retirement.
            if(stream&&!receipt.event.failed&&(state.life==ordinary::Life::Terminal||state.life==ordinary::Life::Removed)){
                if(decision)stream->NoteRetired(state.life,now,r.sequence);
                receipt.event.life=0;
            }
            if(decision)decision->state=state;
            if(state.life!=ordinary::Life::Bound){
                if(stream)stream->Fence(r.sequence);
                if(decision)decision->suppressed=true;
                ++refusedOwner;return refuse(Refusal::Ownership,state.cause);
            }
        }
        if(row.Publishes()||row.phase!=approved||(!row.host&&(a.ownedHere||deathFrames.Dead(i,row.epoch)))){++refusedOwner;return refuse(Refusal::Ownership,"receiver has no playback ownership");}
        const auto timeline=row.Timeline();
        auto& high=r.episode?row.lastReverse:row.lastForward;
        if(!r.sequence||(high&&static_cast<std::int32_t>(r.sequence-high)<=0)||
           (stream&&stream->through&&static_cast<std::int32_t>(r.sequence-stream->through)<=0))
            return refuse(Refusal::Sequence,"sequence behind receive watermark");
        expansionAttempted=true;
        expanded=nr_player_replay::Expand(payload,codec,scratch);
        if(!expanded)return refuse(Refusal::Payload,"transport expansion failed");
        if(a.ordinaryTwin&&!r.episode&&(payload.empty()||(payload.front()!=nr_replay::human::Frame&&payload.front()!=nr_replay::human::Native)))
            return refuse(Refusal::Payload,"ordinary packet tag rejected");
        if(a.dog&&payload.front()!=nr_replay::human::Frame)return refuse(Refusal::Payload,"dog needs a rig-tagged frame");
        if(a.ordinaryTwin&&!a.human&&!r.episode&&payload.front()==nr_replay::human::Frame){
            const auto* data=payload.data();auto size=payload.size();
            nr_replay::human::Rig sender{};
            if(!nr_replay::human::Unwrap(data,size,sender))return refuse(Refusal::Unwrap,"invalid rig envelope");
            auto probe=nr_replay::ProbeTwinSkeleton(a.actor);
            if(!probe.id&&admission){
                ib::Retry retry;
                if(nr_replay::twinReceivers[i].Live(a.actor,row.epoch)&&a.admission.Read()==admission){
                    probe=nr_replay::ProbeTwinSkeleton(a.actor);
                    retry.Finish(probe.id!=0);
                }
            }
            receiverSkeleton=probe.id;receiverRead=true;
            receipt.event.sender=sender.skeleton;receipt.event.visible=probe.id;
            if(!receiverSkeleton){
                if(stream){
                    stream->Fence(r.sequence);nr_replay::twinReceivers[i].Wait();
                    if(admission&&a.admission.Read()==admission)a.admission.gate->Publish(true);
                }
                return refuse(Refusal::Unreadable,probe.failure);
            }
            if(sender.skeleton!=receiverSkeleton||(a.dog&&(!sender||dog::Of(sender)!=ReceiverRig(a.actor)))){
                if(stream){stream->Fence(r.sequence);nr_replay::twinReceivers[i].input=nr_replay::RigInput::Different;}
                return refuse(Refusal::Mismatch,"sender and receiver body skeleton differ");
            }
        }
        std::int64_t rootTime{},time{};
        if(r.episode){
            if(!row.host||!SameWindow(r,approved)||!CloseTimestamps(r.rootUs,r.captureUs)||!ValidRoot(r.root))return false;
            const auto elapsed=static_cast<std::int32_t>(r.rootUs-row.lastRootUs);
            if(row.lastRootTime&&(elapsed<0||elapsed>2000000))return false;
            rootTime=row.lastRootTime?row.lastRootTime+elapsed:static_cast<std::int64_t>(r.rootUs)+(1LL<<32);
            time=rootTime+static_cast<std::int32_t>(r.captureUs-r.rootUs);
        }else if(row.host||approved.key.episode){
            return false;
        }else if(r.completed<row.completed){
            // A peer that never received a short action can resume once its ordinary root clock
            // independently places this packet after our local release. Old in-flight lists cannot pass.
            r97_roots::Clock clock{};std::int64_t sample{};
            if(!row.releasedAt||now<row.releasedAt||now-row.releasedAt<500||
               !r97_roots::Timing(timeline,clock)||!r97_roots::Unwrap(timeline,r.captureUs,sample))return refuse(Refusal::Completion,"release clock unavailable");
            const auto wallUs=static_cast<std::int64_t>(nr_replay::NowUs());
            if(sample<wallUs+clock.offset-static_cast<std::int64_t>(now-row.releasedAt)*1000+150000)return refuse(Refusal::Completion,"frame predates release");
        }
        if(!r.episode){
            if(anchoredTime)time=*anchoredTime;
            else if(!r97_roots::Unwrap(timeline,r.captureUs,time)){
                ++skipNoRoot;
                if(decision)decision->detail="ordinary root clock unavailable";
                receipt.event.result=ib::Clock;
                if(waitingSlot&&!high&&r.completed==row.completed&&CanWaitForRoot(row,i,now)){
                    const auto* data=payload.data();auto length=payload.size();nr_replay::human::Rig rig{};
                    if(nr_replay::human::Unwrap(data,length,rig))*waitingSlot=i;
                }
                return false;
            }
        }
        const char* storeRefusal=nullptr;
        nr_replay::Decoded decoded;
        if(nr_replay::Store(i,a.key.spawner,a.key.occurrence,r.sequence,time,payload.data(),payload.size(),a.human?row.epoch:0,0,waitingSlot?&storeRefusal:nullptr,
                            !r.episode?arrivalUs:0,&decoded)){
            if(r.episode){
                // Queue and clock use the same unwrap convention. A rejected list cannot move
                // the clock or consume the next root sequence before a valid retransmission.
                const bool clockAccepted=r.playerRelative?
                    r97_roots::PushClock(timeline,r.sequence,r.rootUs,arrivalMs,arrivalUs):
                    r97_roots::Push(timeline,r.sequence,r.rootUs,r.root,arrivalMs,arrivalUs);
                if(!clockAccepted)return false;
                if(r.playerRelative){
                    AcquireSRWLockExclusive(&presentationLock);
                    if(pairedPlayer.phase==approved){relativeSamples.Push(r.rootUs,r.root);++relativeStored;}
                    ReleaseSRWLockExclusive(&presentationLock);
                }
                row.lastRootTime=rootTime;row.lastRootUs=r.rootUs;
            }
            high=r.sequence;
            if(a.human&&a.ordinaryTwin&&!r.episode&&human_layers::active.load())
                human_layers::MarkSource({a.actor,a.key.scope,a.generation,r.sequence,r.captureUs});
            if(stream){
                stream->Fence(r.sequence);
                if(a.admission.gate&&!a.admission.gate->Fresh(admission,r.sequence))
                    return refuse(Refusal::Ownership,"producer lease changed during store");
                nr_replay::twinReceivers[i].input=nr_replay::RigInput::Ready;
            }
            if(a.dog)++dog::stored;
            if(!a.dog&&(stream||(host_timing::humanEnabled.load()&&a.human&&a.ordinaryTwin&&!r.episode))&&!payload.empty()&&payload.front()==nr_replay::human::Frame)
                if(const auto save=host_timing::storeStamp.load(std::memory_order_relaxed))
                    save(scope,r.spawner,r.ordinal,a.id,a.peerId,a.generation,row.epoch,nr_replay::streamRevision[i].load(),r.captureUs);
            if(RecordReceipts(row)){
                const Mark mark{r.sequence,r.captureUs,Fingerprint(r.payload),r.payload.size()==1&&r.payload.front()==nr_replay::human::Native};
                if(!r.episode&&!a.human&&!a.dog)infected_render::journal.Stored({scope,r.spawner,r.ordinal},ordinary_transition::Frame(),
                    a.id,a.peerId,a.generation,{r.sequence,r.captureUs,mark.fingerprint});
                row.marks[row.markCount++%row.marks.size()]=mark;
                Save(2,i,row,mark);
            }
            if(r.episode)++reverseStored;
            if(receipt.event.life)receipt.event.Stamp();
            receipt.event.result=ib::Stored;
            ++stored;
            limb_record::Wire({scope,r.spawner,a.id,r.ordinal,a.generation,limb_record::Stage::Decoded,
                r.sequence,r.captureUs,unsigned(payload.size()==1),2,decoded.rig.skeleton,decoded.rig.hierarchy,
                0,decoded.count},decoded.words);
            return true;
        }
        return refuse(Refusal::Decoder,storeRefusal);
    }
    if(!r.episode){
        auto& stream=streams[key];
        stream.Fence(r.sequence);
        if(decision){decision->state=MissingState(key,stream);decision->suppressed=true;}
        if(decision)stream.NoteRetired(decision->state.life,now,r.sequence);
    }
    return refuse(Refusal::Binding,"no current slot for occurrence");
}
bool Store(std::uint64_t scope,const Record& r,const Phase& phase){
    const auto now=GetTickCount64();return StoreAt(scope,r,phase,now,now,nr_replay::NowUs());
}
static constexpr std::uint64_t OpeningMs=150;
static constexpr unsigned OpeningCapacity=8;
static void ServiceOpening(unsigned slot,const Phase& phase,std::uint64_t now){
    auto& row=rows[slot];
    auto& frames=row.openingFrames;
    if(!CanWaitForRoot(row,slot,now)||phase.Matches(row.body,false)){
        openingDiscarded+=frames.size();frames.clear();return;
    }
    openingExpired+=std::erase_if(frames,[now](const EarlyFrame& f){return now<f.ms||now-f.ms>=OpeningMs;});
    r97_roots::Clock clock{};
    if(frames.empty()||!r97_roots::Timing(row.body.key,clock)||!clock.timeline)return;
    while(!frames.empty()){
        const auto& f=frames.front();std::int64_t time{};
        if(!r97_roots::Unwrap(row.body.key,f.record.captureUs,time))return;
        // Use the first observed root history of this binding. The wall clocks on the two PCs need not agree.
        if(time>=clock.first-std::int64_t(OpeningMs*1000)&&time<=clock.last+std::int64_t(OpeningMs*1000)&&
           StoreAt(row.body.key.scope,f.record,phase,now,f.ms,f.us,nullptr,&time))++openingStored;
        else ++openingDiscarded;
        frames.erase(frames.begin());
    }
}
static Arrival HoldOpening(unsigned slot,const Record& r,std::uint64_t now,std::uint64_t us){
    auto& frames=rows[slot].openingFrames;
    if(!frames.capacity())frames.reserve(OpeningCapacity);
    const auto before=[](const EarlyFrame& f,std::uint32_t seq){return static_cast<std::int32_t>(f.record.sequence-seq)<0;};
    auto pos=std::lower_bound(frames.begin(),frames.end(),r.sequence,before);
    if(pos!=frames.end()&&pos->record.sequence==r.sequence)return Arrival::Refused;
    const bool native=r.payload.size()==1&&r.payload.front()==nr_replay::human::Native;
    if(native){
        openingDiscarded+=static_cast<unsigned>(pos-frames.begin());
        pos=frames.erase(frames.begin(),pos);
    }
    else if(std::any_of(pos,frames.end(),[](const EarlyFrame& f){
        return f.record.payload.size()==1&&f.record.payload.front()==nr_replay::human::Native;
    }))return Arrival::Refused;
    if(frames.size()==OpeningCapacity)return Arrival::Refused;
    frames.insert(pos,{r,now,us});++openingHeld;return Arrival::Buffered;
}
static Arrival ReceiveAt(std::uint64_t scope,const Record& r,const Phase& phase,std::uint64_t now,std::uint64_t us){
    if(!r.episode){
        if(scope!=streamScope){streams.clear();receiveRoster={};streamScope=scope;}
        ordinary::Decision decision{};
        auto arrival=Arrival::Refused;
        ib::Event observation{};
        if(pair_alignment::ValidRecord(r)&&r.spawner&&r.sequence&&r.ordinal<128&&!r.payload.empty()&&r.payload.size()<=1100){
            unsigned slot=Count;
            if(StoreAt(scope,r,phase,now,now,us,&slot,nullptr,&decision,&observation)){
                arrival=Arrival::Stored;decision.detail="stored";
            }else if(slot<Count){
                arrival=HoldOpening(slot,r,now,us);
                observation.result=arrival==Arrival::Buffered?ib::Deferred:ib::Opening;
                decision.detail=arrival==Arrival::Buffered?"deferred until first root":"opening buffer refused";
            }
        }
        const auto outcome=arrival==Arrival::Stored?ordinary::Outcome::Stored:arrival==Arrival::Buffered?
            ordinary::Outcome::Deferred:decision.suppressed?ordinary::Outcome::Suppressed:ordinary::Outcome::Refused;
        infected_render::journal.Arrived({scope,r.spawner,r.ordinal},ordinary_transition::Frame(),decision.detail?decision.detail:"refused");
        ordinaryArrivals.Note(scope,{r.spawner,r.ordinal},{now,r.sequence},decision,outcome);
        if(observation.life)ib::Commit(observation);
        return arrival;
    }
    if(!pair_alignment::ValidRecord(r))return Arrival::Refused;
    if(!r.name||!r.hostId||!r.guestId||!r.spawner||r.ordinal>=128||r.completed>=r.episode||!r.sequence||
       r.payload.empty()||r.payload.size()>1100||!CloseTimestamps(r.rootUs,r.captureUs)||!ValidRoot(r.root)||
       r.episode<=ClosedThrough(scope))return Arrival::Refused;
    const auto key=r97_roots::Key{scope,r.spawner,r.ordinal};
    const auto i=std::find_if(rows.begin(),rows.end(),[&](const Current& row){return row.host&&row.body.key==key;});
    if(i==rows.end()||!i->sampled||!now||LocalObservationAge(now,i->sampled)>250||!i->player||
       i->body.id!=r.hostId||i->body.peerId!=r.guestId||r.episode<=i->completed)return Arrival::Refused;
    if(phase.key.episode>=r.episode&&(!SameWindow(r,phase)||!phase.Matches(i->body,true)||i->player!=phase.player))return Arrival::Refused;
    if(i->phase.key.episode==r.episode){
        return i->phase==phase&&StoreAt(scope,r,phase,now,now,us)?Arrival::Stored:Arrival::Refused;
    }
    if(i->phase.key.episode>r.episode)return Arrival::Refused;
    EarlyWindow* target=nullptr;
    for(auto& w:waiting){
        if(w.count&&w.actor.key.scope!=scope)Drop(w);
        if(w.count&&(now<w.since||now-w.since>=EarlyMs))Drop(w,true);
        if(w.count&&w.episode==r.episode){
            if(!SameIdentity(w.actor,i->body)||w.player!=i->player||w.move!=r.name){Drop(w);return Arrival::Refused;}
            target=&w;break;
        }
        if(!w.count&&!target)target=&w;
    }
    if(!target||r.episode<=ClosedThrough(scope))return Arrival::Refused;
    auto& w=*target;
    if(!w.count){w.actor=i->body;w.player=i->player;w.episode=r.episode;w.move=r.name;w.since=now;}
    // The first table-bearing list and the newest available pose survive a full window.
    unsigned pos=0;
    while(pos<w.count&&static_cast<std::int32_t>(r.sequence-w.frames[pos].record.sequence)>0)++pos;
    if(pos<w.count&&w.frames[pos].record.sequence==r.sequence)return Arrival::Refused;
    if(w.count==w.frames.size()){
        if(pos<w.count)return Arrival::Refused;
        --w.count;--pos;
    }
    for(unsigned n=w.count;n>pos;--n)w.frames[n]=std::move(w.frames[n-1]);
    w.frames[pos]={r,now,us};++w.count;++earlyBuffered;
    return Arrival::Buffered;
}
Arrival ReceiveAuthenticated(std::uint64_t scope,const Record& r,const Phase& phase,std::uint64_t now){
    const auto result=ReceiveAt(scope,r,phase,now,nr_replay::NowUs());
    limb_record::Wire({scope,r.spawner,0,r.ordinal,0,limb_record::Stage::Received,r.sequence,r.captureUs,0,2});
    return result;
}
bool Drawn(r97_roots::Key key,std::uintptr_t actor,std::uint64_t id,std::uint32_t generation,std::uint64_t now,r97_roots::Draw& out){
    for(unsigned i=0;i<Count;++i)if(DrawnAt(i,key,actor,id,generation,now,out))return true;
    return false;
}
std::uint64_t StoredLists(){return stored.load();}
InfectedPoseWindow InfectedPoseFor(std::uint64_t scope,std::uintptr_t actor,std::uint64_t id,std::uint64_t peer,
                                   std::uint32_t generation,bool publisher,std::uint64_t now){
    if(!actor||!id||!peer||!scope||!generation)return {};
    for(unsigned i=0;i<Count;++i){
        if(nr_replay::ordinaryTwinActors[i].load(std::memory_order_acquire)!=actor)continue;
        const auto& v=visible[i];
        const auto binding=v.epoch.load(std::memory_order_acquire);
        const auto role=publisher?1u:2u;
        if(!binding||v.coreRole!=role||v.scope!=scope||v.id!=id||v.peer!=peer||v.generation!=generation||v.episode)return {};
        nr_infected_pose::Issue issue{};
        const auto stream=publisher?0:nr_replay::streamRevision[i].load(std::memory_order_acquire);
        if(!nr_infected_pose::Read(i,actor,binding,publisher,stream,now,issue))return {};
        if(!publisher&&(deathFrames.Dead(i,binding)||nr_replay::twinReceivers[i].Admission().Holding()))return {};
        const auto completed=v.completed.load();
        if(v.epoch.load(std::memory_order_acquire)==binding&&v.coreRole==role&&nr_replay::ordinaryTwinActors[i].load()==actor&&
           (publisher||nr_replay::streamRevision[i].load(std::memory_order_acquire)==stream))
        {
            const auto& handoff=nr_replay::meleeHandoffs[i];
            const auto ended=!publisher&&handoff.releasedBinding.load(std::memory_order_acquire)==binding?handoff.releasedAt.load():0;
            return {binding,completed,issue.skeleton,issue.jobHierarchy,issue.sourceUs,ended};
        }
    }
    return {};
}
std::string Status(){
    const auto playback=r97_roots::PlaybackCounts();
    return "{\"hook\":"+std::string(nr_census::armed?"true":"false")+",\"publishedLists\":"+std::to_string(nr_replay::counters.published.load())+
        ",\"dogPresentation\":"+dog::Json()+",\"infectedPoseJobs\":{\"sourceHierarchyJobs\":"+std::to_string(nr_infected_pose::sourceJobs.load())+",\"guestHierarchyFallbackJobs\":"+std::to_string(nr_infected_pose::guestJobs.load())+
        ",\"candidateName\":"+std::to_string(nr_infected_pose::nameRefusals.load())+",\"candidateSource\":"+std::to_string(nr_infected_pose::sourceRefusals.load())+
        ",\"candidateData\":"+std::to_string(nr_infected_pose::dataRefusals.load())+",\"candidateHierarchy\":"+std::to_string(nr_infected_pose::hierarchyRefusals.load())+"}"+
        ",\"humanClipLookup\":"+human_clip::journal.Json()+",\"infectedClipResolver\":"+nr_infected_clips::resolverJournal.Json()+
        ",\"deathPresentation\":"+enemy_death::journal.Json()+",\"ordinaryEnemyClockDraws\":"+std::to_string(playback[0])+",\"ordinaryEnemyNewestHolds\":"+std::to_string(playback[1])+
        ",\"ordinaryTwinNativeJobs\":"+std::to_string(nr_replay::twinNativeJobs.load())+",\"ordinaryTwinUnknownSourceLists\":"+std::to_string(nr_replay::twinUnknownSource.load())+
        ",\"ordinaryTwinLayerClips\":"+std::to_string(nr_replay::twinLayerClips.load())+",\"ordinaryTwinUnresolvedClips\":"+std::to_string(nr_replay::twinUnresolvedClips.load())+
        ",\"snapshotExportsObservedInfected\":"+std::to_string(nr_census::enemySnapshotExports[0].load())+
        ",\"snapshotExportsObservedHuman\":"+std::to_string(nr_census::enemySnapshotExports[1].load())+
        ",\"enemyMissingClipDetails\":"+nr_clip_miss::Json(static_cast<int>(nr_clip_miss::Kind::Enemy),12)+",\"infectedClipBanks\":"+nr_infected_clips::banks.Json()+
        ",\"infectedHeldPoseRootAdvances\":"+std::to_string(r97_roots::HeldInfectedAdvances())+",\"storedLists\":"+std::to_string(stored)+",\"allNativeDraws\":"+std::to_string(nr_replay::counters.frames.load())+
        ",\"allBlendedNativeDraws\":"+std::to_string(nr_replay::counters.interpolated.load())+",\"waitingForRoot\":"+std::to_string(skipNoRoot)+
        ",\"playerCommandsSent\":"+std::to_string(nr_player_replay::counters.sent.load())+
        ",\"playerCommandsReceived\":"+std::to_string(nr_player_replay::counters.received.load())+
        ",\"playerWrongContext\":"+std::to_string(nr_player_replay::counters.rxRejected.load())+
        ",\"playerUnbound\":"+std::to_string(nr_player_replay::counters.rxUnbound.load())+
        ",\"playerCommandsStored\":"+std::to_string(nr_player_replay::counters.stored.load())+
        ",\"playerBodyPresentations\":"+std::to_string(nr_player_replay::presentations.load())+
        ",\"playerFacialClipLookups\":{\"exact\":"+std::to_string(nr_replay::playerFaceExact.load())+
        ",\"remapped\":"+std::to_string(nr_replay::playerFaceRemapped.load())+
        ",\"unavailable\":"+std::to_string(nr_replay::playerFaceMissing.load())+"}"+
        ",\"openingAnimationHeld\":"+std::to_string(openingHeld)+",\"openingAnimationStored\":"+std::to_string(openingStored)+
        ",\"openingAnimationExpired\":"+std::to_string(openingExpired)+",\"openingAnimationDiscarded\":"+std::to_string(openingDiscarded)+
        ",\"infectedBinding\":"+ib::journal.Json()+
        ",\"ordinaryAnimationRefusals\":"+ordinaryRefusals.Json()+",\"ordinaryAnimationArrivals\":"+ordinaryArrivals.Json()+
        ",\"localMoveOwnsActor\":"+std::to_string(refusedOwner)+",\"packedHumanLists\":"+std::to_string(packed)+",\"oversize\":"+std::to_string(oversize)+
        ",\"reverseVictimSent\":"+std::to_string(reverseSent.load())+",\"reverseVictimStored\":"+std::to_string(reverseStored.load())+
        ",\"pairedAttackerClockSamples\":"+std::to_string(pairedClocks.load())+
        ",\"pairedIndependentClockSamples\":"+std::to_string(independentClocks.load())+
        ",\"relativeVictimRootsCaptured\":"+std::to_string(relativeCaptured.load())+",\"relativeVictimRootsStored\":"+std::to_string(relativeStored.load())+
        ",\"relativeVictimClockWaits\":"+std::to_string(relativeClockWaits.load())+",\"relativeVictimRootsDrawn\":"+std::to_string(relativeDraws.load())+
        ",\"reverseVictimDrawn\":"+std::to_string(reverseDrawn.load())+",\"sourceReceipts\":"+Receipts(0)+
        ",\"earlyVictimBuffered\":"+std::to_string(earlyBuffered.load())+",\"earlyVictimCommitted\":"+std::to_string(earlyCommitted.load())+
        ",\"earlyVictimExpired\":"+std::to_string(earlyExpired.load())+",\"earlyVictimPurged\":"+std::to_string(earlyPurged.load())+
        ",\"ordinaryAnimationSamples\":"+animationSamples.Json()+",\"storeReceipts\":"+Receipts(1)+",\"drawReceipts\":"+Receipts(2)+"}";
}
}

std::string standalone::partner_packages::Monitor::Json(){
    auto s=Snapshot();
    std::ostringstream out;
    out<<"{\"enabled\":"<<enabled.load()<<",\"ticket\":"<<s.ticket<<",\"lost\":"<<Lost()<<",\"packages\":[";
    for(unsigned i=0;i<s.bankCount;++i){
        const auto& b=s.banks[i];if(i)out<<',';
        out<<"{\"name\":\""<<b.package.name<<"\",\"kib\":"<<b.package.kib<<",\"firstMissingTick\":"<<b.firstMiss
           <<",\"requestTick\":"<<b.requested<<",\"requestResult\":"<<b.result<<",\"loadedTick\":"<<b.resident
           <<",\"loadMs\":"<<(b.resident&&b.requested&&b.result==1?std::to_string(b.resident-b.requested):"null")
           <<",\"alreadyResident\":"<<b.alreadyResident<<",\"retained\":"<<b.retained
           <<",\"heldBefore\":"<<b.held[0]<<",\"heldAfter\":"<<b.held[1]
           <<",\"emptyBefore\":"<<b.empty[0]<<",\"emptyAfter\":"<<b.empty[1]<<'}';
    }
    out<<"],\"clips\":[";
    for(unsigned i=0;i<s.clipCount;++i){
        const auto& c=s.clips[i];if(i)out<<',';
        out<<"{\"clip\":\""<<std::hex<<c.name<<"\",\"source\":\""<<c.source<<"\",\"receiver\":\""<<c.receiver<<std::dec
           <<"\",\"package\":\""<<(c.package.name?c.package.name:"")<<"\",\"firstMissingTick\":"<<c.firstMissing
           <<",\"firstResolvedTick\":"<<c.firstResolved<<",\"contributingDraws\":"<<c.draws<<'}';
    }
    out<<"]}";return out.str();
}

std::string standalone::partner_clips::Status(){
    const auto rows=journal.Snapshot();
    std::ostringstream out;
    out<<"{\"layerPackages\":"<<partner_packages::monitor.Json()<<",\"PartnerClipResolve\":"<<resolve.load()<<",\"dropped\":"<<journal.dropped.load()<<",\"freshPlayback\":{";
    for(unsigned i=0;i<replayOutcomes.size();++i){
        const auto& r=replayOutcomes[i];
        if(i)out<<',';
        out<<'"'<<FreshNames[i]<<"\":{\"held\":"<<r.held.load()<<",\"published\":"<<r.published.load()
           <<",\"fallback\":"<<r.fallback.load()<<'}';
    }
    out<<"},\"clips\":[";
    for(std::size_t i=0;i<rows.size();++i){
        const auto& r=rows[i];const auto& k=r.key;
        const auto package=nr_clip_miss::PackageOf(k.clip,k.source);
        if(i)out<<',';
        out<<"{\"clip\":\""<<std::hex<<std::setfill('0')<<std::setw(16)<<k.clip<<"\",\"sourceSkeleton\":\""
           <<std::setw(8)<<k.source<<"\",\"receiverSkeleton\":\""<<std::setw(8)<<k.receiver
           <<"\",\"ownerMove\":\""<<std::setw(16)<<k.move<<"\",\"ownerAction\":"<<std::dec<<k.action
           <<",\"route\":\""<<(k.route==Route::Other?"other":k.route==Route::Role?"role":k.route==Route::Face?"face":"body")
           <<"\",\"package\":\""<<nr_clip_miss::PackageName(package)<<"\",\"count\":"<<r.count
           <<",\"lastLookup\":\""<<k.lookup<<"\",\"lastOwnerRig\":\""<<std::hex<<std::setw(8)<<k.ownerRig<<"\""<<std::dec
           <<",\"firstTick\":"<<r.first<<",\"lastTick\":"<<r.last<<",\"heldDraws\":"<<r.held<<",\"recoveredDraws\":"<<r.recovered
           <<",\"publishedWithMissingLayer\":"<<r.published<<",\"overlayBaseCopied\":"<<r.overlayCopied
           <<",\"freshLookupDraws\":"<<r.freshSearches<<",\"tablesSearched\":"<<r.tablesSearched
           <<",\"otherTableTypes\":"<<r.otherTableTypes<<",\"returnedCandidates\":"<<r.returnedCandidates
           <<",\"blockedFreshInput\":"<<r.freshBlockers<<",\"optionalModifierSkipped\":"<<r.modifierSkipped<<",\"requiredOutputMissing\":"<<r.baseRequired<<",\"foldedInputs\":"<<r.folded<<'}';
    }
    out<<"]}";return out.str();
}
