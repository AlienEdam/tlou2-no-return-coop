#pragma once
#ifdef NR_NATIVE_COMBAT_R1
#include "practice.hpp"
#endif
#include "segmented_wire.hpp"
#include "command_probe.hpp"
#include "hub_anims.hpp"
#include "interaction_probe.hpp"
#include "player_actions.hpp"
#include "melee_align.hpp"
#include "combat_observer.hpp"
#include "enemy_actions.hpp"
#include <intrin.h>
#ifdef NR_NATIVE_COMBAT_R1
#include "death_ledger.hpp"
#include <immintrin.h>
#endif
#include "appearance_native.hpp"
#include "segment_permissions.hpp"
#include "pose_pacing.hpp"
#include "segment_modifiers.hpp"
#include "segment_playback.hpp"
#include "motion_synth.hpp"
#include "human_stream.hpp" // r39
#include "anim_census.hpp" // r43 observe-only AnimCmdList census
#include "replay_guards.hpp" // r47 replay puppet guards (leg IK / foot plant while drawing P1's list; teleports counted)
#include "player_replay.hpp" // r52 native player animation replay (both players' AnimCmdLists)
#include "melee_journal.hpp" // r52 crash-safe melee journal
#include "../../recipe_bridge.hpp"

namespace nr_enemy::segmented {
namespace an=nr_appearance::native;
namespace m6=nr::fullpose::motion;
static_assert(nr_census::Slots==Slots+2&&nr_census::PlayerSlotFirst==Slots&&nr_replay::Slots==nr_census::Slots,
    "r43 census slots follow the sync slots; r52 adds the two player slots after them");
using Producer=void(__fastcall*)(void*,void*);
inline std::uint64_t Fnv(const unsigned char* p,std::size_t n){std::uint64_t h=0xcbf29ce484222325ULL;for(std::size_t i=0;i<n;++i)h=(h^p[i])*0x100000001b3ULL;return h;}
using CopyOut=std::uint64_t(__fastcall*)(void*,void*,void*,unsigned,unsigned);
inline nr_recipe_bridge::Before recipeBefore{};
inline nr_recipe_bridge::After recipeAfter{};
#ifdef NR_SEGMENTED_FIXTURE_CLOCK
inline Clock fixtureClock=100000;
inline Clock CallbackClock(){return fixtureClock;}
#else
inline Clock CallbackClock(){return GetTickCount64();}
#endif
inline std::uint64_t PublishClockUs(){
#ifdef NR_SEGMENTED_FIXTURE_CLOCK
    return fixtureClock*1000;
#else
    static const auto frequency=[](){LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return static_cast<std::uint64_t>(f.QuadPart);}();
    LARGE_INTEGER c{};QueryPerformanceCounter(&c);const auto ticks=static_cast<std::uint64_t>(c.QuadPart);
    return (ticks/frequency)*1000000+(ticks%frequency)*1000000/frequency;
#endif
}
inline bool Infected(std::uintptr_t actor){std::uintptr_t v{};return an::ready&&an::Read(actor,v)&&v==an::game+an::RunnerVtable;}
struct Mapping {
    nr_appearance::Key key{};nr_appearance::Appearance appearance{};std::uint64_t epoch{};bool host{};
    bool human{}; // r39: stream-only mapping from the enemy book (appearance = local actor id only; no bones, no commands)
    human::Identity humanActor{}; // local identity, never serialized
    std::uintptr_t humanHandle{};
    bool SameHumanLifetime(const Mapping& next)const{
        if(human!=next.human)return false;
        if(!human)return true;
        if(humanActor.id!=next.humanActor.id||humanActor.generation!=next.humanActor.generation)return false;
        if(humanHandle&&next.humanHandle)return humanHandle==next.humanHandle;
        return humanActor.actor==next.humanActor.actor;
    }
};
struct Binding {
    an::Snapshot actor{};std::uintptr_t instance{},resource{},hierarchy{},locals{},models{};
};
struct Job {std::uintptr_t rows{},locals{};unsigned first{},count{},segment{};};
struct Release {SRWLOCK* lock{};void Unlock(){if(lock){ReleaseSRWLockExclusive(lock);lock=nullptr;}}~Release(){Unlock();}};
// QPC timings are recorded only for a matching actor. No allocations or log I/O
// run in animation callbacks. Native time is separate from our own work.
inline std::uint64_t Counter(){LARGE_INTEGER t{};QueryPerformanceCounter(&t);return static_cast<std::uint64_t>(t.QuadPart);}
struct Timing {
    std::atomic<std::uint64_t> calls{},ticks{},maximum{};
    void Add(std::uint64_t started){const auto elapsed=Counter()-started;++calls;ticks+=elapsed;auto old=maximum.load();while(old<elapsed&&!maximum.compare_exchange_weak(old,elapsed)){} }
    std::string Json()const{LARGE_INTEGER f{};QueryPerformanceFrequency(&f);const auto scale=1000000.0/static_cast<double>(f.QuadPart);
        return "{\"calls\":"+std::to_string(calls.load())+",\"totalUs\":"+std::to_string(static_cast<double>(ticks.load())*scale)+",\"maxUs\":"+std::to_string(static_cast<double>(maximum.load())*scale)+"}";}
};
inline bool Write(std::uintptr_t at,const void* data,std::size_t bytes){
    __try{std::memcpy(reinterpret_cast<void*>(at),data,bytes);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline int CompareRows(std::uintptr_t at,const Row* expected,unsigned count){
    // Compare all three matrix rows AND the native four-lane scale vector.
    // This runs within the same copy-out invocation, never on retained scratch.
    __try{const auto* actual=reinterpret_cast<const Row*>(at);
        for(unsigned i=0;i<count;++i)if(std::memcmp(actual[i].data(),expected[i].data(),16*sizeof(float)))return 1;
        return 0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
inline bool Writable(std::uintptr_t at,std::size_t size){
    if(at<0x10000||!size||at>UINTPTR_MAX-size)return false;const auto end=at+size;
    while(at<end){MEMORY_BASIC_INFORMATION info{};if(!VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof(info)))return false;
        const auto p=info.Protect&0xff;
        if(info.State!=MEM_COMMIT||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS))||(p!=PAGE_READWRITE&&p!=PAGE_WRITECOPY))return false;
        const auto next=reinterpret_cast<std::uintptr_t>(info.BaseAddress)+info.RegionSize;if(next<=at)return false;at=next;}
    return true;
}
inline bool Live(const Binding& b,const Mapping& m){
    an::SourceCheck check{};std::uintptr_t instance{},resource{},locals{},models{};
    return b.actor.id==m.appearance.actorId&&b.actor.look.look==m.appearance.look.look&&an::SourceLive(b.actor,check)&&check.resolved==b.actor.actor&&
        an::Read(b.actor.actor+0x1c0,instance)&&instance==b.instance&&an::Read(instance+0x28,resource)&&resource==b.resource&&
        an::Read(instance+0xe0,locals)&&locals==b.locals&&an::Read(instance+0xf0,models)&&models==b.models;
}
inline bool Bind(std::uintptr_t actor,const Mapping& m,Binding& b){
    if(b.actor.actor==actor&&Live(b,m))return true;
    Binding next;
    if(!an::Actor(actor,next.actor)||next.actor.id!=m.appearance.actorId)return false;
    next.actor.look=m.appearance.look;
    if(!an::Read(actor+0x1c0,next.instance)||!an::Read(next.instance+0x28,next.resource)||!an::Read(next.resource+0x50,next.hierarchy)||
        !an::Read(next.instance+0xe0,next.locals)||!an::Read(next.instance+0xf0,next.models)||next.locals<0x10000||next.models<0x10000||
        an::Rig(actor)!=m.appearance.geometry||!Live(next,m))return false;
    b=next;return true;
}
inline bool Plan(const Binding& b,const Mapping& m,std::uintptr_t ctx,std::uintptr_t source,unsigned segment,unsigned flags,Job& out){
    const auto& g=m.appearance.geometry;
    if(!source||!Layout(g)||segment>=g.segments||!(flags&8)||!Live(b,m))return false;
    std::uintptr_t resource{},table{},entries{},lo{},mo{},header{},models{},locals{};
    std::uint32_t offset{},done{};std::uint16_t first{},length{},animated{},jobFirst{},jobCount{};
    if(!an::Read(ctx+0x10,resource)||resource!=b.resource||!an::Read(resource+0x50,table)||table!=b.hierarchy||
       !an::Read(ctx+0x40,entries)||!an::Read(entries,lo)||!an::Read(entries+8,mo)||
       !((lo==b.locals&&lo)||(mo==b.models&&mo))||!an::Read(ctx+0xc8,done)||(done&(1u<<segment))||
       !an::Read(table+0x2c,offset)||!offset||offset>0x1000000||
       !an::Read(table+offset+32ULL*segment,first)||!an::Read(table+offset+32ULL*segment+0x10,length)||
       !an::Read(table+offset+32ULL*segment+0x12,animated)||g.layout[segment]!=std::array<std::uint16_t,3>{first,length,animated}||
       !an::Read(source+0x38,header)||!an::Read(header,jobFirst)||!an::Read(header+0x10,jobCount)||first<jobFirst)return false;
    const unsigned start=first-jobFirst;
    if(start>=jobCount||length>jobCount-start||!an::Read(source+0x58,models)||models<0x10000||
       (segment==0&&(!an::Read(source+0x50,locals)||locals<0x10000)))return false;
    out={models+64ULL*(start+1),locals,first,length,segment};return true;
}
using ReadRoot=pose::NativePose*(__fastcall*)(void*,pose::NativePose*);
using WriteRoot=void(__fastcall*)(void*,const pose::NativePose*);
inline ReadRoot readRoot{};inline WriteRoot writeRoot{};
inline bool ReadActualRoot(std::uintptr_t actor,pose::NativePose& p){
    if(!readRoot)return false;
    __try{return readRoot(reinterpret_cast<void*>(actor+0x100),&p)==&p;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool Root(std::uintptr_t actor,pose::NativePose& p){return ReadActualRoot(actor,p)&&pose::Finite(p);}
inline thread_local bool applyingRoot{};
inline bool SetRootSeh(std::uintptr_t actor,const pose::NativePose& p){
    __try{writeRoot(reinterpret_cast<void*>(actor),&p);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool SetRoot(std::uintptr_t actor,const pose::NativePose& p){
    if(!writeRoot)return false;
    const bool previous=applyingRoot;applyingRoot=true;const bool ok=SetRootSeh(actor,p);applyingRoot=previous;return ok;
}
#ifdef NR_NATIVE_COMBAT_R1
#include "terminal_pose.inl"
#endif
// r44 enemy AnimCmdList replay datagram: "NEAR" v1, context, datagram sequence, record count, then per record spawner u64,
// occurrence u16, list sequence u32, P1 capture time u32 us, payload length u16, payload (anim_replay_core.hpp); MAC 32.
inline constexpr std::size_t ReplayHeaderBytes=4+1+56+4+1,ReplayRecordBytes=20;
inline bool IsReplayDatagram(std::span<const std::uint8_t> w){return w.size()>=4&&w[0]=='N'&&w[1]=='E'&&w[2]=='A'&&w[3]=='R';}
inline void PutReplayHeader(pose::Out& o,const nr_appearance::Context& c,std::uint32_t datagram){
    o.Put('N',1);o.Put('E',1);o.Put('A',1);o.Put('R',1);o.Put(1,1);const auto& s=c.scene;
    o.Put(c.hostBoot,8);o.Put(c.joinBoot,8);o.Put(c.run,4);o.Put(c.encounter,4);o.Put(s.world,8);o.Put(s.node,8);o.Put(s.subnode,8);o.Put(s.seed,4);o.Put(s.mode,4);
    o.Put(datagram,4);o.Put(0,1);
}
inline bool ReadReplayHeader(pose::In& in,nr_appearance::Context& c,std::uint32_t& datagram,unsigned& count){
    if(in.Get(1)!='N'||in.Get(1)!='E'||in.Get(1)!='A'||in.Get(1)!='R'||in.Get(1)!=1)return false;auto& s=c.scene;
    c.hostBoot=in.Get(8);c.joinBoot=in.Get(8);c.run=static_cast<std::uint32_t>(in.Get(4));c.encounter=static_cast<std::uint32_t>(in.Get(4));
    s.world=in.Get(8);s.node=in.Get(8);s.subnode=in.Get(8);s.seed=static_cast<std::uint32_t>(in.Get(4));s.mode=static_cast<std::uint32_t>(in.Get(4));
    datagram=static_cast<std::uint32_t>(in.Get(4));count=static_cast<unsigned>(in.Get(1));return in.ok&&count>0;
}
class Sync {
    struct Cycle {
        std::uintptr_t context{};std::uint64_t serial{};Clock began{},received{},lastPart{};
        unsigned mask{};bool ready{},published{},baseApplied{};Frame frame{};unsigned inFlight{};
        std::array<Clock,MaxSegments> parts{};
    };
    struct Entry {
        SRWLOCK lock=SRWLOCK_INIT;std::uint64_t epoch{};Binding binding{};PermissionCache permissions{};
        // Atomic hints only reject unrelated jobs. A hit is revalidated under
        // the entry lock, including generation, epoch and current buffers.
        std::atomic<std::uintptr_t> localHint{},modelHint{};
        std::uint32_t rootedSequence{};std::uint64_t rootedCycle{};
        Frame published{},incoming{},target{};
        std::array<Cycle,2> cycles{};
        Clock publishedAt{},incomingAt{},targetAt{},lastAppliedAt{};
        std::uint64_t cycleSerial{},publishedSerial{};
        std::uint32_t sentSequence{};
        PublishPacer pacer{};playback::Timeline playback{};
        // Method6 r4: host = latest own producer values; client = state of the last root-only frame.
        SRWLOCK motionLock=SRWLOCK_INIT;m6::State ownerMotion{},stateMotion{};Clock ownerMotionAt{},stateMotionAt{};std::uintptr_t stateActor{};
        synth::Calib calib{}; // r38 client: the desired-direction basis this copy's locomotion frames proved (motionLock)
        // r8: host target root for this copy, re-applied after the copy's own native movement.
        pose::NativePose targetRoot{};Clock targetRootAt{};std::uintptr_t targetActor{};std::uint64_t targetEpoch{},stateEpoch{},ownerMotionEpoch{},hostRootEpoch{};
        // r9: host side (root sampled after native movement; mode with hysteresis) and client stream.
        pose::NativePose hostRoot{},placedRoot{};std::uint64_t hostRootUs{};std::uint32_t hostSeq{};Clock freshSince{};bool locoMode{};std::atomic<bool> hostLocomotion{};
        std::int16_t hostClearance{ground::Unknown},targetClearance{ground::Unknown}; // motionLock, same capture as its root
        SRWLOCK streamLock=SRWLOCK_INIT;Stream stream{};std::uint64_t streamEpoch{};std::atomic<Clock> streamDrivenAt{};std::atomic<bool> streamLocomotion{};
        Clock humanListAt{};std::uint64_t humanListRevision{}; // streamLock, only accepted host frames
        std::atomic<std::uintptr_t> streamActor{}; // r39: the actor the stream last drove (binding for human copies)
        // r68: the mover kept this copy on P1's stream in a local window (HoldFollow / attack permit), or P2 owned it (own
        // interaction or grab). RefreshReplay counts both as driven (r67 play: 6 handback gaps of 140-340 ms after P2's melee).
        std::atomic<Clock> moverFollowAt{},ownedAt{};std::atomic<std::uint64_t> followEpoch{};
        // r68: the infected copy's address the mover last saw (the engine moves copies in memory: same id at +0xc0).
        std::atomic<std::uintptr_t> moverActor{};std::atomic<std::uint64_t> moverEpoch{};std::atomic<Clock> moverSeenAt{};
        nr_combat_capture::ActorRef infectedRef{};std::uint64_t infectedRefEpoch{}; // motionLock
        nr_replay::Permission::Display placed{};GapRootBlend gapRoot{};Clock finalRecordAt{}; // motionLock, like placedRoot
        // r68 per-frame state stream (host, network thread): this copy's last sent root capture and its send time.
        std::uint64_t sentRootUs{},stateSlotSentUs{};
    };
    struct Pending {Mapping mapping{};std::vector<std::uint8_t> bytes;std::uint32_t sequence{};unsigned index{};Clock started{};};
    // r26 host: conform target for an original (P2's view of it at P2's move), applied by the mover path below.
#pragma warning(push)
#pragma warning(disable:4324) // NativePose is 16-byte aligned; the padding is intended
    struct ConformTarget {SRWLOCK lock=SRWLOCK_INIT;pose::NativePose from{},target{};Clock start{},holdUntil{};std::uintptr_t actor{};bool active{},haveFrom{};};
#pragma warning(pop)
    std::array<ConformTarget,Slots> conform_{};
    void ApplyConform(unsigned slot,std::uintptr_t actor){
        namespace al=interaction::align;auto& c=conform_[slot];
        if(!TryAcquireSRWLockExclusive(&c.lock))return;
        if(c.active&&!c.haveFrom){pose::NativePose cur{};
            if(!Root(actor,cur)){c.active=false;++conformNoRoot;}
            else{const std::array<float,3> a{cur.position[0],cur.position[1],cur.position[2]},b{c.target.position[0],c.target.position[1],c.target.position[2]};
                const auto k=al::Classify(a,b);
                if(k==al::ConformCase::Near){c.active=false;++conformNear;}
                else if(k==al::ConformCase::Far){c.active=false;++conformFar;}
                else{c.from=cur;c.haveFrom=true;c.actor=actor;const auto mm=static_cast<std::uint64_t>(std::hypot(b[0]-a[0],b[2]-a[2])*1000.f);
                    std::uint64_t seen=conformMaxMm.load();while(mm>seen&&!conformMaxMm.compare_exchange_weak(seen,mm)){}conformSumMm+=mm;}}}
        if(c.active&&c.haveFrom){
            if(c.actor!=actor){c.active=false;++conformLost;}
            else{const float w=al::ConformWeight(CallbackClock(),c.start);
                rootGuard_=true;const bool ok=SetRoot(actor,pose::BlendPose(c.from,c.target,w));rootGuard_=false;
                // r28: after the blend the target is held until holdUntil (r27: the zombie was back 4-6 m away 0.2 s later).
                if(!ok){c.active=false;++conformFailed;}else{++conformWrites;if(w>=1.f){const auto t=CallbackClock();if(t>=c.holdUntil){c.active=false;++conformApplied;}else ++conformHeld;}}}}
        ReleaseSRWLockExclusive(&c.lock);
    }
    SRWLOCK mapLock_=SRWLOCK_INIT;std::array<Mapping,Slots> maps_{};Clock mappedAt_{};std::uint64_t nextEpoch_{};
    std::array<std::uint64_t,Slots> nativeDeathEpoch_{};
    std::array<Entry,Slots> entries_{};std::array<Pending,Slots> pending_{};
    std::atomic<bool> enabled_{};std::atomic<Clock> networkAt_{},lastFreshNetworkAt_{};std::atomic<std::uint32_t> sequence_{};
    std::atomic<unsigned> mappedCount_{};unsigned cursor_{};Clock budgetAt_{};std::uint64_t credit_{};
    struct NetState {std::uint64_t epoch{};transport::State frames{};Header ack{};};
    std::array<NetState,Slots> net_{};transport::Codec codec_;std::vector<std::uint8_t> unpacked_;
    nr_pose_transport::Codec humanPacking_;std::vector<std::uint8_t> humanUnpacked_;
    playback::Prepared prepared_{};
    NetState& Net(unsigned i,const Mapping& m){auto& n=net_[i];if(n.epoch!=m.epoch){n.frames.Reset();n.ack={};n.epoch=m.epoch;}return n;}
    Assembler assembler_;Frame decoded_{},encoding_{};nr_appearance::Context receiveContext_{};
    static inline CopyOut original_{};
    bool CurrentMap(unsigned index,const Mapping& m,Clock now,Clock maxAge){
        AcquireSRWLockShared(&mapLock_);
        const bool valid=index<Slots&&maps_[index].epoch==m.epoch&&nativeDeathEpoch_[index]!=m.epoch&&maps_[index].key==m.key&&mappedAt_&&now>=mappedAt_&&now-mappedAt_<=maxAge;
        ReleaseSRWLockShared(&mapLock_);
        if(!valid)return false;
        AcquireSRWLockShared(&an::mutex);
        const bool context=an::matches.Current()==m.key.context&&an::matches.Host()==m.host;
        ReleaseSRWLockShared(&an::mutex);return context;
    }
    bool Current(unsigned index,const Mapping& m,Clock now){
        const auto at=networkAt_.load();return enabled_&&at&&now>=at&&now-at<=750&&CurrentMap(index,m,now,750);
    }
    static constexpr Clock HumanVisualGraceMs=nr_replay::HumanVisualGraceMs;
    bool HumanVisualMap(unsigned i,const Mapping& m,Clock now){
        const auto at=lastFreshNetworkAt_.load();
        return enabled_&&m.human&&!m.host&&at&&now>=at&&now-at<=HumanVisualGraceMs
            &&nr_replay::permission[i].binding.load()==m.epoch&&CurrentMap(i,m,now,HumanVisualGraceMs);
    }
    bool HasHumanVisualStream(Entry& e,const Mapping& m,unsigned i,Clock now){
        if(!m.human||m.host||nr_replay::permission[i].binding.load()!=m.epoch)return false;
        AcquireSRWLockShared(&e.streamLock);
        const bool recent=e.streamEpoch==m.epoch&&e.humanListRevision==nr_replay::streamRevision[i].load()
            &&e.humanListAt&&now>=e.humanListAt&&now-e.humanListAt<=HumanVisualGraceMs&&e.stream.FreshCapture(now,HumanVisualGraceMs);
        ReleaseSRWLockShared(&e.streamLock);return recent;
    }
    Mapping At(unsigned index){AcquireSRWLockShared(&mapLock_);auto m=maps_[index];ReleaseSRWLockShared(&mapLock_);return m;}
    static void Ensure(Entry& e,const Mapping& m){
        if(e.epoch==m.epoch)return;e.epoch=m.epoch;e.localHint=0;e.modelHint=0;e.binding={};e.permissions.Reset();e.rootedSequence=0;e.rootedCycle=0;
        for(auto& c:e.cycles){c.context=0;c.serial=0;c.mask=0;c.ready=c.published=false;}
        e.publishedAt=e.incomingAt=e.targetAt=e.lastAppliedAt=0;e.cycleSerial=e.publishedSerial=0;e.pacer={};e.playback.Reset();
        e.published.sequence=e.incoming.sequence=e.target.sequence=e.sentSequence=0;
        AcquireSRWLockExclusive(&e.motionLock);e.ownerMotion={};e.stateMotion={};e.ownerMotionAt=e.stateMotionAt=0;e.stateActor=0;e.targetRoot={};e.targetRootAt=0;e.targetActor=0;e.calib={};e.hostClearance=e.targetClearance=ground::Unknown;ReleaseSRWLockExclusive(&e.motionLock);
        e.streamActor.store(0,std::memory_order_relaxed); // r39
    }
    static Cycle* FindCycle(Entry& e,std::uintptr_t context){
        for(auto& c:e.cycles)if(c.context==context&&c.serial)return &c;return nullptr;
    }
    Cycle& BeginCycle(Entry& e,std::uintptr_t context,const Mapping& m,Clock now){
        auto* c=FindCycle(e,context);
        if(!c)c=e.cycles[0].serial<=e.cycles[1].serial?&e.cycles[0]:&e.cycles[1];
        if(m.host){PublishReady(e,m,now);if(c->serial)Publish(e,*c,m,now,true);}
        c->context=context;c->serial=++e.cycleSerial;c->began=now;c->mask=0;c->ready=c->published=c->baseApplied=false;c->parts={};c->inFlight=0;c->lastPart=0;return *c;
    }
    void Publish(Entry& e,Cycle& c,const Mapping& m,Clock now,bool closing=false){
        if(m.host&&e.hostLocomotion.load(std::memory_order_relaxed))return; // r9: locomotion travels in the state stream
        if(m.host&&commandsOn_)return; // r11: actions travel as commands; skeleton frames only with EnemyCommands=0
        // Collect optional jobs too. A complete required mask does not mean the
        // animation cycle has ended. Wait for a quiet worker snapshot, or retire
        // the context before it is reused. Never read scratch on the worker.
        if(c.inFlight||(!closing&&(!c.lastPart||now<c.lastPart||now-c.lastPart<2)))return;
        if(c.published||c.serial<=e.publishedSerial||now<c.began||now-c.began>150||
            (c.mask&Required(m.appearance.geometry))!=Required(m.appearance.geometry))return;
        bool stateFresh{};{AcquireSRWLockShared(&e.motionLock);const auto at=e.ownerMotionAt;
            stateFresh=(e.ownerMotion.flags&m6::Present)&&at&&now>=at&&now-at<=StateFreshMs;ReleaseSRWLockShared(&e.motionLock);}
        const auto interval=(LegacyStateFrames&&stateFresh)?StateIntervalUs:(std::max)(50000ULL,1000000ULL*(std::max)(1u,mappedCount_.load())/80);
        auto pacing=e.pacer;if(!pacing.Ready(PublishClockUs(),interval))return;
        auto& f=c.frame;f.mask=0;
        for(unsigned s=0;s<f.geometry.segments;++s)if((c.mask&(1u<<s))&&now>=c.parts[s]&&now-c.parts[s]<=PartHoldMs){
            f.mask|=static_cast<std::uint16_t>(1u<<s);f.ages[s]=static_cast<std::uint16_t>(now-c.parts[s]);}
        f.key=m.key;f.archetype=m.appearance.archetype;f.look=m.appearance.look.look;f.sequence=sequence_.load()+1;
        {m6::State st{};Clock at{};AcquireSRWLockShared(&e.motionLock);st=e.ownerMotion;at=e.ownerMotionAt;ReleaseSRWLockShared(&e.motionLock);
            const bool fresh=(st.flags&m6::Present)&&at&&now>=at&&now-at<=StateFreshMs;
            if(LegacyStateFrames&&fresh){f.stateOnly=true;f.motion=st;f.motion.ageMs=static_cast<std::uint16_t>(now-at);f.mask=0;f.ages={};}
            else {f.stateOnly=false;f.motion={};}}
        if(!Valid(f)){++invalid;return;}
        if(f.stateOnly)++stateFramesPublished;else ++fullFramesPublished;
        e.pacer=pacing;
        f.sequence=++sequence_;e.published=f;e.publishedAt=now;e.publishedSerial=c.serial;c.published=true;++captured;++publishedMasks[f.mask&255];
    }
    void PublishReady(Entry& e,const Mapping& m,Clock now){
        // Prefer the newest completed context when both are ready; publishing
        // the older slot first would consume the send interval unnecessarily.
        const unsigned newest=e.cycles[0].serial>e.cycles[1].serial?0u:1u;
        for(unsigned i:{newest,newest^1u})if(e.cycles[i].serial)Publish(e,e.cycles[i],m,now);
    }
    void Capture(Entry& e,Cycle& c,const Mapping& m,const Job& job,Clock now){
        auto& f=c.frame;f.geometry=m.appearance.geometry;
        if(job.segment==0){
            if(!Root(e.binding.actor.actor,f.root)||!an::Read(job.locals,f.locals.data(),f.geometry.core*sizeof(pose::LocalJoint))){++invalid;return;}
            LARGE_INTEGER counter{},frequency{};QueryPerformanceCounter(&counter);QueryPerformanceFrequency(&frequency);
            f.capturedUs=static_cast<std::uint32_t>((counter.QuadPart/frequency.QuadPart)*1000000+(counter.QuadPart%frequency.QuadPart)*1000000/frequency.QuadPart);
        }
        if(!an::Read(job.rows,f.rows.data()+job.first,job.count*sizeof(Row))){++invalid;return;}
        if(c.published)++lateSegments;
        c.parts[job.segment]=now;c.lastPart=now;c.mask|=1u<<job.segment;++captures[job.segment];
    }
    void Select(Entry& e,Cycle& c,const Mapping& m,Clock now){
        if(e.incoming.sequence&&e.incoming.sequence!=e.target.sequence){
            e.target=e.incoming;e.targetAt=e.incomingAt;
        }
        if(!e.target.sequence||e.target.key!=m.key||now<e.targetAt||now-e.targetAt>HoldMs){++stale;return;}
        // One presentation time for root, locals and every segment in this cycle.
        const auto blended=e.playback.interpolated,held=e.playback.held,boundaries=e.playback.boundaries;
        c.ready=e.playback.Evaluate(now,c.frame,c.received,PublishClockUs());
        playbackInterpolated+=e.playback.interpolated-blended;playbackHeld+=e.playback.held-held;playbackBoundaries+=e.playback.boundaries-boundaries;
        if(c.ready){++playbackEvaluations;playbackBufferMs=e.playback.bufferMs;}
    }
    bool Apply(Entry& e,Cycle& c,const Mapping& m,const Job& job,Clock now){
        if(!m.host&&StreamLocomotion(e,now)){if(job.segment==0)++streamLocoSkips;return false;}
        const auto& f=c.frame;
        if(!c.ready||now<c.began||now-c.began>150||now<c.received||now-c.received>HoldMs||(job.segment!=0&&(!c.baseApplied||f.sequence!=e.rootedSequence))||
            f.key!=m.key||f.geometry!=m.appearance.geometry||
            now-c.received+f.ages[job.segment]>HoldMs)return false;
        // Several rendered poses can share a wire sequence during interpolation.
        // A late optional job must still belong to the body cycle we applied.
        if(f.stateOnly){
            // Method6 r4: root only; native rows, locals and local modifiers stay. Returns false so
            // no modifier scope or row verification runs, but the copy counts as driven.
            if(job.segment!=0)return false;
            pose::NativePose actual;const auto begun=Counter();
            if(!ReadActualRoot(e.binding.actor.actor,actual)){rootTiming.Add(begun);++invalid;return false;}
            ++rootReads;
            const bool same=pose::Finite(actual)&&actual.position==f.root.position&&actual.rotation==f.root.rotation;
            if(!same){pose::NativePose write=f.root;
                if(pose::Finite(actual)){const float x=actual.position[0]-f.root.position[0],y=actual.position[1]-f.root.position[1],z=actual.position[2]-f.root.position[2];
                    const float d2=x*x+y*y+z*z;const auto mm=static_cast<std::uint64_t>((std::min)(1000000.0f,std::sqrt(d2)*1000.0f));
                    ++stateRootErrorBuckets[mm<1?0:mm<10?1:mm<50?2:mm<200?3:mm<1000?4:5];
                    if(d2<StateSoftRadius*StateSoftRadius){write=pose::BlendPose(actual,f.root,StateRootGain);++stateSoftRoots;}else ++stateHardRoots;}
                if(!SetRoot(e.binding.actor.actor,write)){rootTiming.Add(begun);++invalid;return false;}++rootCorrections;}
            else ++rootUnchanged;
            rootTiming.Add(begun);e.rootedSequence=f.sequence;e.rootedCycle=c.serial;e.lastAppliedAt=now;c.baseApplied=true;
            AcquireSRWLockExclusive(&e.motionLock);e.stateMotion=f.motion;e.stateMotionAt=now;e.stateActor=e.binding.actor.actor;e.stateEpoch=m.epoch;
                e.targetRoot=f.root;e.targetRootAt=now;e.targetActor=e.binding.actor.actor;e.targetEpoch=m.epoch;ReleaseSRWLockExclusive(&e.motionLock);
            ++stateApplied;return false;
        }
        if(job.segment&&c.serial!=e.rootedCycle){++playbackSupersededJobs;return false;}
        if(!(f.mask&(1u<<job.segment))){++missingSegments[job.segment];return false;}
        std::uint64_t hits{};
        const auto query=[&](std::uintptr_t at,PermissionCache::Region& r){const auto started=Counter();
            const bool ok=nr_pose_permissions::enemies.Resolve(at,r,now);permissionTiming.Add(started);++permissionQueries;return ok;};
        const bool rowsWritable=e.permissions.Check(job.rows,job.count*sizeof(Row),now,query,hits);
        const bool localsWritable=job.segment!=0||e.permissions.Check(job.locals,f.geometry.core*sizeof(pose::LocalJoint),now,query,hits);
        const bool writable=rowsWritable&&localsWritable;
        permissionHits+=hits;if(!writable){++permissionDeferred;return false;}
        if(job.segment==0){
            pose::NativePose actual;const auto begun=Counter();
            if(!ReadActualRoot(e.binding.actor.actor,actual)){rootTiming.Add(begun);++invalid;return false;}
            ++rootReads;
            if(pose::Finite(actual)){
                const float x=actual.position[0]-f.root.position[0],y=actual.position[1]-f.root.position[1],z=actual.position[2]-f.root.position[2];
                const auto mm=static_cast<std::uint64_t>((std::min)(1000000.0f,std::sqrt(x*x+y*y+z*z)*1000.0f));
                rootErrorMm+=mm;auto old=maxRootErrorMm.load();while(old<mm&&!maxRootErrorMm.compare_exchange_weak(old,mm)){}
                ++rootErrorBuckets[mm<1?0:mm<10?1:mm<50?2:mm<200?3:4];
            }
            const bool same=pose::Finite(actual)&&actual.position==f.root.position&&actual.rotation==f.root.rotation;
            if(!same){
                if(!SetRoot(e.binding.actor.actor,f.root)){rootTiming.Add(begun);++invalid;return false;}
                ++rootCorrections;if(e.rootedSequence==f.sequence)++heldRootCorrections;
            }else ++rootUnchanged;
            rootTiming.Add(begun);e.rootedSequence=f.sequence;e.rootedCycle=c.serial;
        }
        const auto started=Counter();
        const bool ok=Write(job.rows,f.rows.data()+job.first,job.count*sizeof(Row))&&
            (job.segment!=0||Write(job.locals,f.locals.data(),f.geometry.core*sizeof(pose::LocalJoint)));
        applyTiming.Add(started);if(!ok){e.permissions.Reset();nr_pose_permissions::enemies.Invalidate();++invalid;return false;}
        if(job.segment==0){e.lastAppliedAt=now;c.baseApplied=true;
            {pose::NativePose sr{};m6::State sm{};bool loco{};if(EvaluateStream(e,m.epoch,PublishClockUs(),sr,sm,loco)&&SetRoot(e.binding.actor.actor,sr))++streamActionRoots;}
            AcquireSRWLockExclusive(&e.motionLock);e.stateMotion={};e.stateMotionAt=0;e.stateActor=0;
                e.targetRoot=f.root;e.targetRootAt=now;e.targetActor=e.binding.actor.actor;e.targetEpoch=m.epoch;ReleaseSRWLockExclusive(&e.motionLock);++fullApplied;}
        ++writes[job.segment];return true;
    }
public:
#ifdef NR_NATIVE_COMBAT_R1
    void NativeBulletDeath(const nr_death::Shot& shot){
        if(!shot.key||!nr_combat_capture::Resolve(shot.actor))return;
        AcquireSRWLockExclusive(&mapLock_);
        for(unsigned i=0;i<Slots;++i){
            const auto& m=maps_[i];const auto& c=m.key.context;
            if(!m.key||m.host!=shot.link.host||c.hostBoot!=shot.link.hostBoot||c.joinBoot!=shot.link.joinBoot||
               c.run!=shot.key.run||c.encounter!=shot.key.encounter||m.key.spawner!=shot.key.spawner||
               m.key.occurrence!=shot.key.occurrence||m.appearance.actorId!=shot.actor.identity.id)continue;
            if(m.human&&(m.humanActor.generation!=shot.actor.identity.generation||(m.humanHandle&&m.humanHandle!=shot.actor.entry)))continue;
            nativeDeathEpoch_[i]=m.epoch;if(!m.host)nr_replay::Deny(i);break;
        }
        ReleaseSRWLockExclusive(&mapLock_);
    }
#endif
    std::atomic<std::uint64_t> captured{},invalid{},unbound{},contention{},stale{},sent{},bytesSent{},sendFailed{},received{},badWire{},badMac{},badLink{},completeFrames{},dropped{};
    std::array<std::atomic<std::uint64_t>,MaxSegments> captures{},writes{};
    std::atomic<std::uint64_t> playbackEvaluations{},playbackInterpolated{},playbackHeld{},playbackBoundaries{},playbackSupersededJobs{},ackSent{},ackRejected{};std::atomic<unsigned> playbackBufferMs{};
    Timing playbackTiming,preparePoseTiming;
    Timing rootTiming,applyTiming,nativeTiming,captureTiming,receiveTiming,prepareTiming,decodeTiming,permissionTiming,encodeTiming,verifyTiming;
    std::atomic<std::uint64_t> rowReadbacks{},rowChanges{},rowUnreadable{};
    std::array<std::atomic<std::uint64_t>,MaxSegments> changedRowsBySegment{};
    std::atomic<std::uint64_t> permissionQueries{},permissionHits{},lateSegments{},permissionDeferred{},rootReads{},rootCorrections{},heldRootCorrections{},rootUnchanged{},noMapping{},mappingStale{},contextRejected{};
    std::array<std::atomic<std::uint64_t>,MaxSegments> missingSegments{};
    std::atomic<std::uint64_t> rootErrorMm{},maxRootErrorMm{};
    std::array<std::atomic<std::uint64_t>,5> rootErrorBuckets{};
    std::array<std::atomic<std::uint64_t>,256> publishedMasks{};
    std::atomic<std::uint64_t> unrelatedJobs{},matchedJobs{},cycleRejected{};
    bool Enabled()const{return enabled_;}
    // ---- Method6 r9 state stream.
    static constexpr std::uint64_t StateStreamUs=33333;static constexpr Clock LocoEnterMs=150;
    static constexpr bool LegacyStateFrames=false; // r4-r8 state-only segment frames, replaced by the stream
    std::uint64_t stateSentUs_{};std::uint32_t stateDatagramSeq_{};
    std::atomic<std::uint64_t> stateDatagramsSent{},stateBytesSent{},stateRecordsSent{},stateLocoRecords{},stateActionRecords{};
    std::atomic<std::uint64_t> stateDatagramsReceived{},stateBad{},stateRejected{},stateSamples{},stateOld{},stateUnmapped{};
    std::atomic<std::uint64_t> streamOverrides{},streamStale{},streamActionRoots{},streamLocoSkips{},hostRootSamples{};
    std::atomic<unsigned> streamBufferMs{};std::atomic<std::uint64_t> repeatedRootCaptures{},hostAnimationRootSamples{};
    // diagnostics kit: playback phase of every stream evaluation (0 none, 1 early, 2 interpolating, 3 holding the newest = late
    // packet, 4 stale), late-packet freezes started, playback-delay steps of >= 5 ms at once; per copy for the timeline; and
    // the root our last correction wrote (the timeline x/y/z is sampled before it).
    std::array<std::atomic<std::uint64_t>,5> streamPhase_{};
    std::atomic<std::uint64_t> streamLateStarts{},streamDelaySteps{},streamDelayStepUs{},streamDelayStepMaxUs{};
    std::array<std::atomic<std::uint8_t>,Slots> lastPhase_{};std::array<std::atomic<std::uint32_t>,Slots> playDelayMs_{};
    struct Shown {std::atomic<float> x{},y{},z{};std::atomic<Clock> at{};};std::array<Shown,Slots> shown_{};
    void NotePhase(const Entry& e,std::uint8_t phase){
        if(phase>4)return;++streamPhase_[phase];const auto slot=static_cast<std::size_t>(&e-entries_.data());if(slot>=Slots)return;
        const auto prev=lastPhase_[slot].exchange(phase,std::memory_order_relaxed);if(phase>=3&&prev<3)++streamLateStarts;
    }
    void NoteDelay(unsigned slot,bool had,std::int64_t before,std::int64_t after){
        if(slot<Slots)playDelayMs_[slot].store(static_cast<std::uint32_t>((after<0?-after:0)/1000),std::memory_order_relaxed);
        if(!had)return;const auto d=static_cast<std::uint64_t>(after>before?after-before:before-after);if(d<5000)return;
        ++streamDelaySteps;streamDelayStepUs+=d;auto old=streamDelayStepMaxUs.load(std::memory_order_relaxed);
        while(d>old&&!streamDelayStepMaxUs.compare_exchange_weak(old,d,std::memory_order_relaxed)){}
    }
    void NoteShown(unsigned slot,const pose::NativePose& p,Clock now){
        if(slot>=Slots)return;auto& s=shown_[slot];s.x.store(p.position[0],std::memory_order_relaxed);s.y.store(p.position[1],std::memory_order_relaxed);
        s.z.store(p.position[2],std::memory_order_relaxed);s.at.store(now,std::memory_order_release);
    }
    bool EvaluateStream(Entry& e,std::uint64_t epoch,std::uint64_t nowUs,pose::NativePose& root,m6::State& motion,bool& locomotion,std::int16_t* clearance=nullptr,bool* hadSamples=nullptr){
        AcquireSRWLockShared(&e.streamLock);
        const bool current=e.streamEpoch==epoch;
        const bool ok=current&&e.stream.Evaluate(nowUs,root,motion,locomotion,clearance);
        const auto phase=current?e.stream.PhaseAt(nowUs):std::uint8_t{};
        ReleaseSRWLockShared(&e.streamLock);if(hadSamples)*hadSamples=phase!=0;NotePhase(e,phase);
        return ok&&pose::Finite(root);
    }
    bool StreamLocomotion(const Entry& e,Clock now)const{
        const auto at=e.streamDrivenAt.load(std::memory_order_relaxed);
        return at&&now>=at&&now-at<=200&&e.streamLocomotion.load(std::memory_order_relaxed);
    }
    template<class Mac,class Transmit> void SendState(Clock now,Mac& mac,Transmit& transmit){
        // r68 EnemySendEveryFrame (Twelve Weeks sends one packet per frame): each new infected root goes at once, from the
        // Join loop's idle wait too (r9-r67: one 33 ms gate for all copies, from the 20 ms loop). R69 includes human enemies;
        // an unchanged root is repeated every 33 ms (its motion mode may change).
        const bool every=nr_replay::enemySendEveryList.load(std::memory_order_relaxed);
        const auto nowUs=PublishClockUs();
        if(!every){if(stateSentUs_&&nowUs>=stateSentUs_&&nowUs-stateSentUs_<StateStreamUs)return;stateSentUs_=nowUs;}
        std::array<StateRecord,StateMaxRecords> records{};unsigned n{};nr_appearance::Context context{};bool have{};
        const auto flush=[&]{
            if(!n)return;StateHeader h{context,++stateDatagramSeq_,static_cast<std::uint8_t>(n)};
            auto bytes=EncodeState(h,std::span<const StateRecord>(records.data(),n));n=0;if(bytes.empty()){++stateBad;return;}
            const auto signature=mac(std::span<const std::uint8_t>(bytes));bytes.insert(bytes.end(),signature.begin(),signature.end());
            if(transmit(std::span<const std::uint8_t>(bytes))){++stateDatagramsSent;stateBytesSent+=bytes.size();}else ++sendFailed;
        };
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||!m.host||!Current(i,m,now))continue;auto& e=entries_[i];
            if(have&&m.key.context!=context)flush();context=m.key.context;have=true;
            pose::NativePose rootPose{};std::uint64_t rootUs{};std::int16_t clearance{};m6::State st{};Clock motionAt{};
            AcquireSRWLockShared(&e.motionLock);rootPose=e.hostRoot;clearance=e.hostClearance;rootUs=e.hostRootEpoch==m.epoch?e.hostRootUs:0;st=e.ownerMotion;motionAt=e.ownerMotionEpoch==m.epoch?e.ownerMotionAt:0;ReleaseSRWLockShared(&e.motionLock);
            if(!rootUs||nowUs<rootUs||nowUs-rootUs>250000||!pose::Finite(rootPose))continue;
            if(every){const bool recent=e.stateSlotSentUs&&nowUs>=e.stateSlotSentUs&&nowUs-e.stateSlotSentUs<StateStreamUs;
                if(recent&&rootUs==e.sentRootUs)continue;
                e.stateSlotSentUs=nowUs;e.sentRootUs=rootUs;}
            const bool fresh=(st.flags&m6::Present)&&motionAt&&now>=motionAt&&now-motionAt<=StateFreshMs;
            if(fresh){if(!e.freshSince)e.freshSince=now;if(!e.locoMode&&now-e.freshSince>=LocoEnterMs)e.locoMode=true;}
            else {e.freshSince=0;e.locoMode=false;}
            e.hostLocomotion.store(e.locoMode,std::memory_order_relaxed);
            auto& r=records[n];r={};r.spawner=m.key.spawner;r.occurrence=m.key.occurrence;r.sequence=++e.hostSeq;
            r.capturedUs=static_cast<std::uint32_t>(rootUs);r.root=rootPose;if(m.human)r.clearance=clearance;
            if(e.locoMode&&fresh){r.motion=st;r.motion.ageMs=static_cast<std::uint16_t>((std::min)(now-motionAt,Clock{65535}));
                r.flags=static_cast<std::uint8_t>(StateLocomotion|((st.flags&m6::FacingValid)?StateFacing:0));++stateLocoRecords;}
            else ++stateActionRecords;
            ++n;++stateRecordsSent;if(n==StateMaxRecords)flush();
        }
        flush();
    }
    template<class Verify> bool ReceiveState(std::span<const std::uint8_t> wire,const nr_appearance::Context& context,bool allowed,Verify&& verify,Clock now,bool host){
        if(!IsStateDatagram(wire))return false;++stateDatagramsReceived;
        if(wire.size()<StateHeaderBytes+MacBytes){++stateBad;return true;}
        if(!verify(wire.first(wire.size()-MacBytes),wire.last(MacBytes))){++badMac;return true;}
        StateHeader h{};std::array<StateRecord,StateMaxRecords> records{};unsigned n{};
        if(!DecodeState(wire.first(wire.size()-MacBytes),h,records,n)){++stateBad;return true;}
        if(!enabled_||!allowed||host||h.context!=context){++stateRejected;return true;}
        const auto nowUs=PublishClockUs();
        for(unsigned r=0;r<n;++r){bool found=false;
            for(unsigned i=0;i<Slots;++i){const auto m=At(i);
                if(!m.key||m.host||m.key.context!=context||m.key.spawner!=records[r].spawner||m.key.occurrence!=records[r].occurrence)continue;
                found=true;if(!Current(i,m,now)&&!HumanVisualMap(i,m,now))break;auto& e=entries_[i];
                AcquireSRWLockExclusive(&e.streamLock);
                if(e.streamEpoch!=m.epoch){
                    e.stream=Stream{};e.streamEpoch=m.epoch;e.humanListAt=0;
                    if(!m.human)nr_replay::ResetEnemyQueue(i);
                }
                {const bool had=e.stream.Count()>1;const auto before=e.stream.PlayOffsetUs(); // diagnostics kit: playback-delay steps
                const auto repeats=e.stream.repeatedCaptures,resets=e.stream.resets;
                const bool pushed=e.stream.Push(records[r],now,nowUs);
                if(pushed){
                    if(e.stream.resets!=resets){nr_replay::ClearHistory(i,m.human);}
                    if(e.stream.repeatedCaptures!=repeats)++repeatedRootCaptures;++stateSamples;streamBufferMs=e.stream.BufferMs();NoteDelay(i,had,before,e.stream.PlayOffsetUs());}else ++stateOld;
                if(nr_player_frames::EnemiesOn()){ // r67: path 0 stored / 1 refused; a = newest sample time, d1 = ms the playback time trails the newest sample (r67 wrote the clock offset to d0)
                    const auto clock=e.stream.PlaybackClock();
                    nr_player_frames::Event(nr_player_frames::EnemyState,pushed?0:1,static_cast<std::uint16_t>((e.stream.resets!=resets?1:0)|(e.stream.repeatedCaptures!=repeats?2:0)),
                        clock.last,nr_player_frames::EnemyId(i,m.human,m.key.spawner),static_cast<std::int32_t>(e.stream.BufferMs()),static_cast<std::int32_t>(e.stream.Count()),
                        static_cast<std::int32_t>(m.key.occurrence),0,0,static_cast<std::uint32_t>((std::max)(std::int64_t{0},clock.last-clock.Target(nowUs))/1000));}} // r68: d1
                ReleaseSRWLockExclusive(&e.streamLock);break;}
            if(!found)++stateUnmapped;}
        return true;
    }
    std::string StreamJson()const{
        const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
        return "{\"datagramsSent\":"+n(stateDatagramsSent)+",\"bytesSent\":"+n(stateBytesSent)+",\"recordsSent\":"+n(stateRecordsSent)
            +",\"locoRecords\":"+n(stateLocoRecords)+",\"actionRecords\":"+n(stateActionRecords)+",\"hostRootSamples\":"+n(hostRootSamples)
            +",\"datagramsReceived\":"+n(stateDatagramsReceived)+",\"bad\":"+n(stateBad)+",\"rejected\":"+n(stateRejected)+",\"samples\":"+n(stateSamples)
            +",\"old\":"+n(stateOld)+",\"unmapped\":"+n(stateUnmapped)+",\"overrides\":"+n(streamOverrides)+",\"stale\":"+n(streamStale)
            +",\"repeatedRootCaptures\":"+n(repeatedRootCaptures)+",\"hostAnimationRootSamples\":"+n(hostAnimationRootSamples)+",\"actionRoots\":"+n(streamActionRoots)+",\"locoSkips\":"+n(streamLocoSkips)+",\"bufferMs\":"+std::to_string(streamBufferMs.load())
            +",\"phases\":["+n(streamPhase_[0])+","+n(streamPhase_[1])+","+n(streamPhase_[2])+","+n(streamPhase_[3])+","+n(streamPhase_[4])+"]"
            +",\"lateStarts\":"+n(streamLateStarts)+",\"delaySteps\":"+n(streamDelaySteps)+",\"delayStepMsTotal\":"+std::to_string(streamDelayStepUs.load()/1000)
            +",\"delayStepMaxMs\":"+std::to_string(streamDelayStepMaxUs.load()/1000) // diagnostics kit
            +",\"r68\":{\"everyFrame\":"+(nr_replay::enemySendEveryList.load()?"true":"false")+",\"fastPasses\":"+n(fastPasses)+",\"fastSends\":"+n(fastSends)
            +",\"fastReceived\":"+n(fastReceived)+",\"copyMoves\":"+n(copyMoves)+",\"moveGraceSkips\":"+n(moveGraceSkips)+"}"
            +",\"r79\":{\"peerAttacksSeen\":"+n(peerAttacksSeen)+",\"peerAttackHandbacks\":"+n(peerAttackHandbacks)+",\"interactionYields\":"+n(interactionYields)+"}"
            +",\"r83\":{\"localMeleeOwnership\":"+(localMeleeOwnership.load()?"true":"false")+",\"punchesStreamed\":"+n(punchesStreamed)
            +",\"pairedOwned\":"+n(pairedOwned)+"}"
            +",\"r85\":{\"dodgeResolvesHits\":"+(dodgeResolvesHits.load()?"true":"false")+",\"dodgesSeen\":"+n(dodgesSeen)
            +",\"dodgeHostApplied\":"+n(dodgeHostApplied)+",\"dodgeSwingCancels\":"+n(dodgeSwingCancels)+",\"dodgeCancelFailed\":"+n(dodgeCancelFailed)+"}"
            +",\"r87\":{\"dodgeVictimRule\":"+(dodgeVictimRule.load()?"true":"false")+",\"dodgeChains\":"+n(dodgeChainsSeen)+",\"dodgedHits\":"+n(dodgedHits)
            +",\"dodgeTooLate\":"+n(dodgeTooLate)+",\"dodgeOver\":"+n(dodgeOver)+",\"dodgeNoSwing\":"+n(dodgeNoSwing)+"}"
            +",\"r88\":{\"dodgeTwelveWeeksLate\":"+(dodgeTwelveWeeksLate.load()?"true":"false")+",\"copySwingDamage\":"+(copySwingDamage.load()?"true":"false")
            +",\"copySwingHostApplied\":"+n(copySwingHostApplied)+"}"
            +",\"r89\":{\"chainCopyAttacks\":"+(chainCopyAttacks.load()?"true":"false")+"}}";
    }
    // Method6 r4 enemy state receiver.
    static constexpr Clock StateFreshMs=100,StateApplyMs=250;
    // r5: 30 Hz state frames; soft root pull within 1 m, hard snap beyond.
    static constexpr std::uint64_t StateIntervalUs=33333;static constexpr float StateSoftRadius=0.0f,StateRootGain=0.35f; // r6: soft pull disabled (r5 copies trailed)
    std::atomic<std::uint64_t> stateSoftRoots{},stateHardRoots{};std::array<std::atomic<std::uint64_t>,6> stateRootErrorBuckets{};
    static inline Producer producerOriginal_{};
    std::atomic<std::uint64_t> stateFramesPublished{},fullFramesPublished{},stateApplied{},fullApplied{};
    std::atomic<std::uint64_t> producerCalls{},producerUnmatched{},hostStateStored{},hostStateInvalid{},injected{},injectedMoving{},injectNoState{},injectStale{},injectFault{},keysApplied{};
    static bool ReadInputSeh(std::uintptr_t object,std::uintptr_t input,std::uintptr_t& actor,std::array<std::uint8_t,m6::InputBytes>& bytes){
        __try{actor=*reinterpret_cast<const std::uintptr_t*>(object+8);if(actor<0x10000)return false;
            std::memcpy(bytes.data(),reinterpret_cast<const void*>(input),bytes.size());return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    static bool WriteInputSeh(std::uintptr_t input,const m6::State& s){
        __try{auto* p=reinterpret_cast<std::uint8_t*>(input);m6::ToInput(s,p);if(s.motionSet&&s.context)m6::KeysToInput(s,p);return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    void ProducerAfter(std::uintptr_t object,std::uintptr_t input){
        if(!enabled_||object<0x10000||input<0x10000)return;
        ++producerCalls;
        std::uintptr_t actor{};std::array<std::uint8_t,m6::InputBytes> bytes{};
        if(!ReadInputSeh(object,input,actor,bytes))return;
        const auto who=IdentifyHuman(actor);const bool isHuman=static_cast<bool>(who);
        if(!isHuman&&!Infected(actor))return;
        std::uint64_t id{};if(!an::Read(actor+0xc0,id)){++producerUnmatched;return;}
        const auto now=CallbackClock();
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.appearance.actorId!=id||m.humanActor!=who)continue;auto& e=entries_[i];
            if(isHuman&&!EnsureHuman(i,m))return;
            if(isHuman&&!m.host&&ReplayOwnedHere(i,now))return;
            if(m.host){
                const auto st=m6::FromInput(bytes.data());if(!m6::Valid(st)){++hostStateInvalid;return;}
                AcquireSRWLockExclusive(&e.motionLock);e.ownerMotion=st;e.ownerMotionAt=now;e.ownerMotionEpoch=m.epoch;ReleaseSRWLockExclusive(&e.motionLock);++hostStateStored;if(isHuman)++humanCounters_.hostInputs;return;
            }
            m6::State st{};Clock at{};std::uintptr_t bound{};
            AcquireSRWLockShared(&e.motionLock);st=e.stateMotion;at=e.stateEpoch==m.epoch?e.stateMotionAt:0;bound=e.stateEpoch==m.epoch?e.stateActor:0;ReleaseSRWLockShared(&e.motionLock);
            if(!(st.flags&m6::Present)||bound!=actor){++injectNoState;if(isHuman)++humanCounters_.injectNoState;return;}
            if(!at||now<at||now-at>StateApplyMs){++injectStale;if(isHuman)++humanCounters_.injectStale;return;}
            std::uint64_t set{};std::memcpy(&set,bytes.data()+m6::SetAt,8);
            if(!WriteInputSeh(input,st)){++injectFault;return;}
            ++injected;if(isHuman)++humanCounters_.injected;if(set!=st.motionSet&&st.motionSet)++keysApplied;
            const auto& d=st.desired;if(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]>1e-6f)++injectedMoving;
            return;
        }
        ++producerUnmatched;if(isHuman){++humanCounters_.unmapped;humans_.Note(who,now);}
    }
    static void __fastcall ProducerHook(void* object,void* input);
    // r7 observe-only: who moves infected actors. Object setters 0x1dc93c0/0x1dc9470/0x1dc9420 write
    // actor+0x100 and tail-jump to vtable+0x240; for the infected vtable that slot is the shared empty
    // stub 0x309810, so _ReturnAddress() inside it is the setter's caller. Nothing is changed.
    static constexpr std::uintptr_t LocationStubRva=0x309810;static constexpr std::uint64_t LocationStubFnv40=0x10e8802374857943ULL;
    using LocationUpdated=void(__fastcall*)(void*);
    static inline LocationUpdated locationOriginal_{};
    struct MoverStat {std::uint32_t caller{};std::uint64_t copyCalls{},hostCalls{};};
    SRWLOCK moverLock_=SRWLOCK_INIT;std::array<MoverStat,32> movers_{};std::uint64_t moverOverflow_{};
    std::atomic<std::uint64_t> moverOwnWrites{},moverExternal{},moverUnmapped{},moverBusy{};
    std::atomic<std::uint64_t> moverOverrides{},moverOverrideFailed{},moverNotDriven{};
    static constexpr Clock MoverHoldMs=200;static inline thread_local bool rootGuard_{};
    std::uintptr_t ownBase_{},ownEnd_{};
    // r48: every stream root write goes through Follow. A copy that starts following again (no stream root written for
    // RejoinGapMs: after a P2-owned fight / grab / attack, or a stale stream) RejoinMinM-RejoinMaxM off P1's root closes the gap
    // by an offset and facing that decay over RejoinMs (smoothstep), instead of the r14 per-frame blend that closed ~3 m in
    // ~125 ms (r47 play 1: a 3.0 m jump in one timeline sample). Farther than RejoinMaxM it is placed at once (a glide that
    // long would look worse than the jump).
    struct Rejoin {Clock start{},durationMs{};std::array<float,3> offset{};std::array<float,4> from{0,0,0,1};};
    struct FollowState {
        SRWLOCK lock=SRWLOCK_INIT;std::atomic<Clock> last{};std::uintptr_t actor{};std::uint64_t epoch{};Rejoin rejoin{};
    };
    std::array<FollowState,Slots> follow_{};std::atomic<std::uint64_t> initialRootPlacements{};
    std::atomic<std::uint64_t> rejoins{},rejoinsSkipped{},rejoinsSnapped{},holdFollows{},holdFollowFailed{},holdFollowStale{};
    std::atomic<std::uint32_t> rejoinMaxMm{};
    pose::NativePose Follow(unsigned slot,std::uintptr_t actor,const pose::NativePose& target,Clock now,std::uint64_t epoch,bool fresh=true){
        auto& state=follow_[slot];const auto seen=state.last.load(std::memory_order_relaxed);
        pose::NativePose cur{};const bool observed=fresh&&seen&&now>seen&&now-seen>RejoinGapMs&&Root(actor,cur);
        AcquireSRWLockExclusive(&state.lock);const Release release{&state.lock};
        auto& r=state.rejoin;const auto last=state.last.load(std::memory_order_relaxed);
        const auto noteRoot=[&](std::uint8_t path,float metres,Clock durationMs){ // r67: 1 placed, 2 glide, 3 too far (snapped), 4 too near
            if(!nr_player_frames::EnemiesOn())return;const auto m=At(slot);
            nr_player_frames::Event(nr_player_frames::EnemyRoot,path,static_cast<std::uint16_t>(state.actor!=actor&&state.actor?1:0),
                static_cast<std::int64_t>(metres*1000.f),nr_player_frames::EnemyId(slot,m.human,m.key.spawner),static_cast<std::int32_t>(durationMs),static_cast<std::int32_t>(m.key.occurrence));};
        if(state.epoch!=epoch||state.actor!=actor||!last){
            if(!fresh)return target;
            noteRoot(1,0.f,0);
            state.epoch=epoch;state.actor=actor;state.last.store(now,std::memory_order_relaxed);r={};
            ++initialRootPlacements;return target;
        }
        if(now<last)return target;
        if(!fresh)now=last; // repeat the last visible position and leave the gap visible to the next actual stream sample
        state.last.store(now,std::memory_order_relaxed);
        if(now-last>RejoinGapMs){
            r={};
            if(observed){
                const float dx=cur.position[0]-target.position[0],dy=cur.position[1]-target.position[1],dz=cur.position[2]-target.position[2];
                const float d=std::sqrt(dx*dx+dy*dy+dz*dz);
                if(!(d>RejoinMinM)){++rejoinsSkipped;noteRoot(4,d,0);}
                else if(!(d<=RejoinMaxM)){++rejoinsSnapped;noteRoot(3,d,0);}
                else{r.start=now;r.durationMs=RejoinMs(d);r.offset={dx,dy,dz};r.from=cur.rotation;++rejoins;NoteBlendGap(slot,cur,target);noteRoot(2,d,r.durationMs);
                    const auto mm=static_cast<std::uint32_t>(d*1000.f);auto old=rejoinMaxMm.load(std::memory_order_relaxed);
                    while(mm>old&&!rejoinMaxMm.compare_exchange_weak(old,mm,std::memory_order_relaxed)){}}}}
        if(!r.start)return target;
        if(now<r.start||now-r.start>=r.durationMs){r={};return target;}
        const float left=RejoinLeft(now-r.start,r.durationMs);
        pose::NativePose out=target;for(unsigned j=0;j<3;++j)out.position[j]+=r.offset[j]*left;
        out.rotation=pose::Nlerp(r.from,target.rotation,1.f-left);
        return out;
    }
    // r48 (replaces the r46 4 m safety net): in a local hold P2 does not own (a P1 action mirrored on the copy, HoldCopy) the root
    // follows P1's stream as when driven; since r46 the copy draws P1's AnimCmdList on ~99 % of those frames, so pose and root
    // are both P1's. r47 play 1: the hold left the root to the clip's own root motion and copies drifted 2-4 m during attack
    // tells on P1 (~20 % of hold samples > 1 m, p90 ~2 m). The stream target is kept as when driven (timeline tx/tz, fallback).
    void ReapplyTargetRoot(unsigned slot,std::uintptr_t actor,Entry& e,Clock now,const Mapping& m,bool showingHost){
        pose::NativePose target{};std::int16_t clearance{};Clock at{};
        AcquireSRWLockShared(&e.motionLock);
        if(e.targetEpoch==m.epoch&&e.targetActor==actor){target=e.targetRoot;at=e.targetRootAt;clearance=e.targetClearance;}
        ReleaseSRWLockShared(&e.motionLock);
        if(!at||now<at||!pose::Finite(target)){++moverNotDriven;return;}
        const auto age=now-at;
        if(age>MoverHoldMs&&(!showingHost||age>nr_replay::PlayerHoldMs||!Current(slot,m,now))){++moverNotDriven;return;}
        auto out=Follow(slot,actor,target,now,m.epoch,!showingHost);
        if(m.human)PlaceOnGround(slot,actor,out,clearance,m.epoch,now);
        rootGuard_=true;const bool ok=SetRoot(actor,out);rootGuard_=false;
        if(ok){++moverOverrides;NoteShown(slot,out,now);}else ++moverOverrideFailed;
        // The timestamp belongs to the last actual stream target. Redrawing it cannot extend its lifetime.
    }
    void HoldFollow(unsigned slot,std::uintptr_t actor,Entry& e,Clock now,const Mapping& m){
        pose::NativePose sr{};m6::State sm{};bool loco{};
        std::int16_t clearance{};
        if(!EvaluateStream(e,m.epoch,PublishClockUs(),sr,sm,loco,&clearance)){
            ++holdFollowStale;
            if(nr_replay::DrawingEnemy(slot,actor,m.epoch,now))ReapplyTargetRoot(slot,actor,e,now,m,true);
            return;
        }
        auto out=Follow(slot,actor,sr,now,m.epoch);
        if(m.human)PlaceOnGround(slot,actor,out,clearance,m.epoch,now);
        rootGuard_=true;const bool ok=SetRoot(actor,out);rootGuard_=false;
        if(!ok){++holdFollowFailed;return;}
        ++holdFollows;NoteShown(slot,out,now);AcquireSRWLockExclusive(&e.motionLock);e.targetClearance=clearance;e.targetRoot=sr;e.targetRootAt=now;e.targetActor=actor;e.targetEpoch=m.epoch;ReleaseSRWLockExclusive(&e.motionLock);
    }
    bool StoreHostRoot(unsigned slot,const Mapping& m,std::uintptr_t actor,bool animation){
        auto& e=entries_[slot];const auto us=PublishClockUs();
        if(animation){
            AcquireSRWLockShared(&e.motionLock);
            const bool recent=e.hostRootEpoch==m.epoch&&e.hostRootUs&&us>=e.hostRootUs&&us-e.hostRootUs<StateStreamUs;
            ReleaseSRWLockShared(&e.motionLock);if(recent)return false;
        }
        pose::NativePose root{};if(!Root(actor,root))return false;
        ground::Point floor{};const auto clearance=m.human&&Projection(actor,floor)?ground::Measure(root.position,floor):ground::Unknown;
        if(At(slot).epoch!=m.epoch)return false;
        AcquireSRWLockExclusive(&e.motionLock);
        const bool newer=e.hostRootEpoch!=m.epoch||us>e.hostRootUs;
        if(newer){e.hostRoot=root;e.hostRootUs=us;e.hostClearance=clearance;e.hostRootEpoch=m.epoch;}
        ReleaseSRWLockExclusive(&e.motionLock);if(!newer)return false;
        ++hostRootSamples;if(animation)++hostAnimationRootSamples;
        if(m.human){++humanCounters_.hostRoots;if(ground::Valid(clearance))++groundSamples_;}
        return true;
    }
    // Called from the existing host animation callback. A stationary enemy may keep playing clips without a mover write.
    void ObserveAnimationRoot(std::uintptr_t actor,std::uint64_t spawner,std::uint16_t occurrence){
        if(!enabled_||!actor)return;
        std::uint64_t id{};if(!an::Read(actor+0xc0,id)||!id)return;
        const auto now=CallbackClock();
        for(unsigned i=0;i<Slots;++i){
            const auto m=At(i);
            if(!m.host||!m.key||m.appearance.actorId!=id||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            if(!Current(i,m,now)||(m.human?IdentifyHuman(actor)!=m.humanActor:!Infected(actor)))return;
            StoreHostRoot(i,m,actor,true);return;
        }
    }
    // Old mover callbacks can still name the same ID after the game retargets its handle.
    bool CurrentInfectedMover(Entry& e,const Mapping& m,std::uintptr_t actor){
        const auto ref=nr_combat_capture::Ref(actor);
        AcquireSRWLockExclusive(&e.motionLock);const Release release{&e.motionLock};
        if(e.infectedRefEpoch!=m.epoch){e.infectedRefEpoch=m.epoch;e.infectedRef={};}
        if(e.infectedRef.entry)return ref.entry==e.infectedRef.entry&&ref.identity==e.infectedRef.identity;
        if(!ref.entry)return false;
        e.infectedRef=ref;return true;
    }
    std::atomic<std::uint64_t> finalRoots{},finalRootWrites{},finalRootMisses{},finalRootErrorMm{},staleMoverAliases{};
    bool ReadGapRoot(unsigned slot,Entry& e,const nr_replay::Permission::Display& stamp,Clock now,pose::NativePose& out,
                     m6::State& motion,bool& locomotion,std::int16_t* clearance=nullptr){
        AcquireSRWLockShared(&e.streamLock);
        const bool allowTravel=now>=attackUntil_[slot].load(std::memory_order_relaxed);
        const bool got=e.streamEpoch==stamp.binding&&e.stream.EvaluateVisualAt(stamp.time,out,motion,locomotion,clearance,allowTravel);
        ReleaseSRWLockShared(&e.streamLock);
        if(!got||!pose::Finite(out))return false;
        AcquireSRWLockExclusive(&e.motionLock);
        e.gapRoot.Apply(stamp.actor,stamp.binding,stamp.stream,now,stamp.recovery,out);
        ReleaseSRWLockExclusive(&e.motionLock);return true;
    }
    bool GapMoverRoot(unsigned slot,Entry& e,const Mapping& mapping,std::uintptr_t actor,Clock now,
                      pose::NativePose& out,m6::State& motion,bool& locomotion,std::int16_t& clearance){
        auto& p=nr_replay::permission[slot];
        if(!nr_replay::DrawingEnemy(slot,actor,mapping.epoch,now)||!TryAcquireSRWLockShared(&p.displayLock))return false;
        const auto stamp=p.display;ReleaseSRWLockShared(&p.displayLock);
        if(!stamp.gap||stamp.actor!=actor||stamp.binding!=mapping.epoch||now<stamp.at||now-stamp.at>100||
           stamp.stream!=nr_replay::streamRevision[slot].load(std::memory_order_acquire))return false;
        return ReadGapRoot(slot,e,stamp,now,out,motion,locomotion,&clearance)&&p.actor.load()==actor&&p.binding.load()==mapping.epoch&&
               nr_replay::streamRevision[slot].load()==stamp.stream&&!ReplayOwnedHere(slot,now);
    }
    void PresentInfectedRoot(std::uintptr_t actor,const nr_combat_capture::ActorRef& ref,std::uint64_t spawner,std::uint16_t occurrence){
        if(!enabled_||!Infected(actor)||!ref.entry||nr_combat_capture::Resolve(ref)!=actor)return;
#ifdef NR_NATIVE_COMBAT_R1
        if(terminal::armed){terminal::Guard guard;if(terminal::Find(spawner,occurrence))return;}
#endif
        const auto now=CallbackClock();
        for(unsigned i=0;i<Slots;++i){
            if(nr_replay::permission[i].actor.load(std::memory_order_relaxed)!=actor)continue;
            const auto m=At(i);
            if(!m.key||m.host||m.human||m.appearance.actorId!=ref.identity.id||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            if(!Current(i,m,now)||ReplayOwnedHere(i,now)||!nr_replay::DrawingEnemy(i,actor,m.epoch,now))return;
            auto& p=nr_replay::permission[i];
            if(!TryAcquireSRWLockShared(&p.displayLock))return;
            const auto stamp=p.display;ReleaseSRWLockShared(&p.displayLock);
            if(stamp.actor!=actor||stamp.binding!=m.epoch||stamp.stream!=nr_replay::streamRevision[i].load()||
                !stamp.at||now<stamp.at||now-stamp.at>150||!stamp.time)return;
            auto& e=entries_[i];pose::NativePose target{};m6::State motion{};bool loco{};
            AcquireSRWLockShared(&e.motionLock);
            const bool valid=e.infectedRefEpoch==m.epoch&&e.infectedRef.entry==ref.entry&&e.infectedRef.identity==ref.identity;
            const bool cached=valid&&!stamp.gap&&!e.placed.gap&&e.placed.binding==m.epoch&&e.placed.stream==stamp.stream&&e.placed.time==stamp.time;
            if(cached)target=e.placedRoot;ReleaseSRWLockShared(&e.motionLock);
            if(!valid)return;
            if(!cached){
                bool got{};
                if(stamp.gap)got=ReadGapRoot(i,e,stamp,now,target,motion,loco);
                else{
                    AcquireSRWLockShared(&e.streamLock);
                    got=e.streamEpoch==m.epoch&&e.stream.EvaluateAt(stamp.time,target,motion,loco);
                    ReleaseSRWLockShared(&e.streamLock);
                }
                if(!got||!pose::Finite(target)){++finalRootMisses;return;}
                target=Follow(i,actor,target,now,m.epoch);
            }
            pose::NativePose actual{};
            if(ReplayOwnedHere(i,now)||p.binding.load()!=m.epoch||stamp.stream!=nr_replay::streamRevision[i].load()
                ||nr_combat_capture::Resolve(ref)!=actor||!Root(actor,actual))return;
            if(target.position!=actual.position||target.rotation!=actual.rotation){
                if(!SetRoot(actor,target)||!Root(actor,actual)){++finalRootMisses;return;}
                ++finalRootWrites;
            }
            AcquireSRWLockExclusive(&e.motionLock);
            const bool record=nr_player_frames::EnemiesOn()&&(e.placed.binding!=stamp.binding||!e.finalRecordAt||now>=e.finalRecordAt+100);
            if(record)e.finalRecordAt=now;e.placed=stamp;e.placedRoot=target;ReleaseSRWLockExclusive(&e.motionLock);
            const float dx=actual.position[0]-target.position[0],dy=actual.position[1]-target.position[1],dz=actual.position[2]-target.position[2];
            const auto mm=static_cast<std::uint32_t>((std::min)(1000000.f,1000.f*std::sqrt(dx*dx+dy*dy+dz*dz)));
            ++finalRoots;finalRootErrorMm+=mm;NoteShown(i,actual,now);
            if(record)nr_player_frames::Event(nr_player_frames::EnemyRoot,6,0,stamp.time,
                nr_player_frames::EnemyId(i,false,spawner),static_cast<std::int32_t>(mm),static_cast<std::int32_t>(occurrence));
            return;
        }
    }
    // r68 (r67 play: the practice runner's actor address changed 27 times in 32 s; each time the mover matched the same id
    // at +0xc0 for the same mapping): an infected copy the engine moved in memory keeps its Follow state (r67: an immediate
    // placement), its replay permission, pose snapshots and last good list; each is re-keyed from the old address (r65: players).
    std::atomic<std::uint64_t> copyMoves{},moveGraceSkips{},fastPasses{},fastSends{},fastReceived{};
    void FollowMovedCopy(unsigned slot,std::uintptr_t actor,Entry& e,const Mapping& m,Clock now){
        const auto from=e.moverActor.exchange(actor,std::memory_order_acq_rel);
        const bool same=e.moverEpoch.exchange(m.epoch,std::memory_order_acq_rel)==m.epoch;e.moverSeenAt.store(now,std::memory_order_relaxed);
        if(!same||!from||from==actor)return;
        ++copyMoves;
        {auto& f=follow_[slot];AcquireSRWLockExclusive(&f.lock);if(f.epoch==m.epoch&&f.actor==from)f.actor=actor;ReleaseSRWLockExclusive(&f.lock);}
        AcquireSRWLockExclusive(&e.motionLock);
        if(e.targetActor==from)e.targetActor=actor;
        if(e.stateActor==from)e.stateActor=actor;
        ReleaseSRWLockExclusive(&e.motionLock);
        auto expected=from;e.streamActor.compare_exchange_strong(expected,actor,std::memory_order_relaxed);
        nr_census::MoveEnemy(slot,from,actor);
        if(nr_player_frames::EnemiesOn()) // EnemyRoot path 5 = moved in memory, flag 1 = actor changed
            nr_player_frames::Event(nr_player_frames::EnemyRoot,5,1,0,nr_player_frames::EnemyId(slot,m.human,m.key.spawner),0,static_cast<std::int32_t>(m.key.occurrence));
    }
    static void NoteFollow(Entry& e,std::uint64_t epoch,Clock now,bool owned){
        e.followEpoch.store(epoch,std::memory_order_relaxed);(owned?e.ownedAt:e.moverFollowAt).store(now,std::memory_order_relaxed);}
    void LocationAfter(std::uintptr_t actor,std::uintptr_t caller){
        if(!enabled_)return;const auto who=IdentifyHuman(actor);const bool isHuman=static_cast<bool>(who);
        if(!isHuman&&!Infected(actor))return;
        if(rootGuard_||applyingRoot){++moverOwnWrites;return;}
        if(ownBase_&&caller>=ownBase_&&caller<ownEnd_){++moverOwnWrites;return;}
        std::uint64_t id{};if(!an::Read(actor+0xc0,id)){++moverUnmapped;return;}
        int role=-1;unsigned slotIndex=Slots;Mapping matched{};
        for(unsigned i=0;i<Slots;++i){
            auto m=At(i);if(!m.key||m.appearance.actorId!=id)continue;
            if(m.humanActor!=who){
                if(!m.human||!isHuman||!m.humanHandle||who.generation!=m.humanActor.generation||
                   nr_combat_capture::Ref(actor).entry!=m.humanHandle)continue;
                AcquireSRWLockExclusive(&mapLock_);
                const bool current=maps_[i].epoch==m.epoch&&maps_[i].humanActor==m.humanActor;
                if(current){maps_[i].humanActor=who;m=maps_[i];}
                ReleaseSRWLockExclusive(&mapLock_);
                if(!current)continue;
                humans_.Note(who,CallbackClock());
            }
            role=m.host?1:0;slotIndex=i;matched=m;break;
        }
        if(role<0){++moverUnmapped;if(isHuman)humans_.Note(who,CallbackClock());return;}
        if(!role&&!isHuman&&!CurrentInfectedMover(entries_[slotIndex],matched,actor)){++staleMoverAliases;return;}
        if(isHuman){const auto now=CallbackClock();if(!Current(slotIndex,matched,now)||!EnsureHuman(slotIndex,matched))return;
            RefreshLayers(slotIndex,role,actor,now,true);
            if(role==0){
                FollowMovedCopy(slotIndex,actor,entries_[slotIndex],matched,now);
                if(ReplayOwnedHere(slotIndex,now)){NoteFollow(entries_[slotIndex],matched.epoch,now,true);nr_replay::Deny(slotIndex);return;}
            }
            nr_census::Note(slotIndex,role,actor,matched.key.spawner,matched.key.occurrence,true,now,matched.epoch,who.generation);}
        else if(slotIndex<Slots){const auto probeNow=CallbackClock();RefreshLayers(slotIndex,role,actor,probeNow);FollowSamples(slotIndex,actor,probeNow);
            {const auto cm=At(slotIndex);nr_census::Note(slotIndex,role,actor,cm.key.spawner,cm.key.occurrence,false,probeNow);} // r43
            if(role==0&&commandsOn_){const auto cm=At(slotIndex);if(cm.key&&!cm.host)ApplyCommands(slotIndex,cm,probeNow);}}
        if(slotIndex<Slots&&!isHuman)SampleRoot(slotIndex,actor); // r42 timeline (every 100 ms per copy/original)
        bool streamed=false;
        if(role==1&&slotIndex<Slots){
            ApplyConform(slotIndex,actor); // Sample the resulting position after a local interaction conforms.
            StoreHostRoot(slotIndex,matched,actor,false);
        }
        if(role==0&&slotIndex<Slots){auto& e=entries_[slotIndex];pose::NativePose sr{};m6::State sm{};bool loco{};std::int16_t clearance{};
            bool hadSamples{};const auto lnow=CallbackClock();const auto until=localUntil_[slotIndex].load(std::memory_order_relaxed);
            if(!isHuman)FollowMovedCopy(slotIndex,actor,e,matched,lnow); // r68
            if(ReplayOwnedHere(slotIndex,lnow)){
                ++localHolds;streamed=true;nr_replay::Deny(slotIndex);NoteFollow(e,matched.epoch,lnow,true); // r68
            }else if(LocalActive(until,lnow)){
                ++localHolds;streamed=true;NoteFollow(e,matched.epoch,lnow,false); // r68: P1's stream still drives it
                const bool attacking=lnow<attackUntil_[slotIndex].load(std::memory_order_relaxed);
                // Keep native contact active under the host pose. A native-only lunge still needs its own root.
                if(attacking)ReplayPermit(slotIndex,actor,e,isHuman,lnow,matched.epoch);
                if(!attacking||nr_replay::DrawingEnemy(slotIndex,actor,matched.epoch,lnow))
                    HoldFollow(slotIndex,actor,e,lnow,matched);
            }
            else if(GapMoverRoot(slotIndex,e,matched,actor,lnow,sr,sm,loco,clearance)||
                    EvaluateStream(e,matched.epoch,PublishClockUs(),sr,sm,loco,&clearance,&hadSamples)){
                auto joined=Follow(slotIndex,actor,sr,lnow,matched.epoch); // r48: rejoin by a decaying offset (r14-r47: LocalBlend per-frame blend)
                if(joined.position!=sr.position)++localBlends;
                if(isHuman)PlaceOnGround(slotIndex,actor,joined,clearance,matched.epoch,lnow);
                rootGuard_=true;const bool ok=SetRoot(actor,joined);rootGuard_=false;if(ok)++streamOverrides;else ++moverOverrideFailed;
                if(ok)NoteShown(slotIndex,joined,lnow); // diagnostics kit
                if(ok)ReplayPermit(slotIndex,actor,e,isHuman,lnow,matched.epoch);
                if(isHuman){if(ok)++humanCounters_.overrides;else{++humanCounters_.overrideFailed;return;}}
                if(ok)MeterSlide(slotIndex,sr,loco); // r28
                const auto now=CallbackClock();e.streamDrivenAt.store(now,std::memory_order_relaxed);e.streamLocomotion.store(loco,std::memory_order_relaxed);
                e.streamActor.store(actor,std::memory_order_relaxed); // r39
                // r38: on action frames a copy not playing a clip gets walking input along its measured root velocity, in the basis its
                // own locomotion frames proved (motion_synth.hpp); r37: 32 of 41 slide samples were copies standing while moved.
                const float yaw=synth::YawOf(sr.rotation);const auto spawner=At(slotIndex).key.spawner;m6::State made{};int synthed=0;
                bool learnt=false;synth::Calib learntCalib{};float vx{},vz{};
                AcquireSRWLockExclusive(&e.motionLock);
                const bool haveV=e.targetEpoch==matched.epoch&&e.targetActor==actor&&e.targetRootAt&&now>e.targetRootAt&&now-e.targetRootAt<=100;
                if(haveV){const float dt=static_cast<float>(now-e.targetRootAt)*.001f;vx=(sr.position[0]-e.targetRoot.position[0])/dt;vz=(sr.position[2]-e.targetRoot.position[2])/dt;}
                if(loco){e.stateMotion=sm;e.stateMotionAt=now;e.stateActor=actor;if(haveV&&e.calib.Learn(sm,vx,vz,yaw,now)){learnt=true;learntCalib=e.calib;}}
                else if(haveV&&e.calib.Make(vx,vz,yaw,now,made)){synthed=1;e.stateMotion=made;e.stateMotionAt=now;e.stateActor=actor;}
                else {e.stateMotion={};e.stateMotionAt=0;e.stateActor=0;}
                e.targetClearance=clearance;e.targetRoot=sr;e.targetRootAt=now;e.targetActor=actor;e.targetEpoch=e.stateEpoch=matched.epoch;ReleaseSRWLockExclusive(&e.motionLock);streamed=true;
                if(learnt){++motionVotes;LearnSpecies(spawner,learntCalib,isHuman);}
                if(!loco&&!synthed&&haveV)synthed=SpeciesMake(spawner,vx,vz,yaw,made,isHuman); // r42: 2 spawner, 3 any copy this session
                if(synthed>=2){
                    AcquireSRWLockExclusive(&e.motionLock);e.stateMotion=made;e.stateMotionAt=now;e.stateActor=actor;e.stateEpoch=matched.epoch;ReleaseSRWLockExclusive(&e.motionLock);}
                if(synthed==1)++motionSynth;else if(synthed==2)++motionSynthSpecies;else if(synthed==3)++motionSynthGlobal;if(synthed&&isHuman)++humanCounters_.synth;
            }else if(hadSamples){++streamStale;if(isHuman)++humanCounters_.stale;}}
        if(!streamed&&role==0&&slotIndex<Slots){
            // r8: a driven copy may not move itself. Re-apply the latest host target root right after
            // the native write, so its locator, velocity history and animator inputs follow the host.
            const auto now=CallbackClock();
            ReapplyTargetRoot(slotIndex,actor,entries_[slotIndex],now,matched,nr_replay::DrawingEnemy(slotIndex,actor,matched.epoch,now));
        }
        const auto rva=caller>=an::game&&caller-an::game<0x10000000?static_cast<std::uint32_t>(caller-an::game):0u;
        if(!rva){++moverExternal;return;}
        if(!TryAcquireSRWLockExclusive(&moverLock_)){++moverBusy;return;}
        MoverStat* slot{};for(auto& s:movers_)if((s.copyCalls||s.hostCalls)&&s.caller==rva){slot=&s;break;}
        if(!slot)for(auto& s:movers_)if(!s.copyCalls&&!s.hostCalls){s.caller=rva;slot=&s;break;}
        if(slot){if(role)++slot->hostCalls;else ++slot->copyCalls;}else ++moverOverflow_;
        ReleaseSRWLockExclusive(&moverLock_);
    }
    std::string MoverJson()const{
        auto* self=const_cast<Sync*>(this);std::array<MoverStat,32> m{};std::uint64_t overflow{};
        AcquireSRWLockShared(&self->moverLock_);m=movers_;overflow=moverOverflow_;ReleaseSRWLockShared(&self->moverLock_);
        std::string out="{\"overrides\":"+std::to_string(moverOverrides.load())+",\"overrideFailed\":"+std::to_string(moverOverrideFailed.load())
            +",\"notDriven\":"+std::to_string(moverNotDriven.load())+",\"ownWrites\":"+std::to_string(moverOwnWrites.load())+",\"external\":"+std::to_string(moverExternal.load())
            +",\"unmapped\":"+std::to_string(moverUnmapped.load())+",\"busy\":"+std::to_string(moverBusy.load())+",\"overflow\":"+std::to_string(overflow)+",\"callers\":[";
        bool first=true;char b[16]{};
        for(const auto& s:m)if(s.copyCalls||s.hostCalls){if(!first)out+=',';first=false;std::snprintf(b,sizeof b,"0x%x",s.caller);
            out+="{\"caller\":\""+std::string(b)+"\",\"copy\":"+std::to_string(s.copyCalls)+",\"host\":"+std::to_string(s.hostCalls)+"}";}
        return out+"]}";
    }
    static void __fastcall LocationHook(void* actor);
    // ---- r10 observe-only (stage B0): state-layer requests of synced infected, on both PCs.
    // Hooks call the original first and only read afterwards; nothing in the game is changed.
    using Request4=void*(__fastcall*)(void*,void*,std::uint64_t,void*);
    using Request5=void*(__fastcall*)(void*,void*,std::uint64_t,void*,void*);
    static inline Request4 fadeOriginal_{},transitionOriginal_{};static inline Request5 resolvedOriginal_{};
    static constexpr unsigned LayersPerSlot=8;static constexpr Clock LayerRefreshMs=250,FollowMs=50;
    struct SlotLayers {std::array<std::atomic<std::uintptr_t>,LayersPerSlot> layer{};std::array<std::atomic<std::uint64_t>,LayersPerSlot> sid{};std::atomic<std::uintptr_t> actor{};std::atomic<int> role{-1};std::atomic<Clock> at{};};
    std::array<SlotLayers,Slots> layers_{};
    std::array<SlotLayers,Slots> humanLayers_{}; // r39: human slots, read only by HumanRequest (never by commands/refusals)
    SRWLOCK humanProbeLock_=SRWLOCK_INIT;probe::Table humanProbe_{}; // r39: human requests, counted only
    SRWLOCK probeLock_=SRWLOCK_INIT;probe::Table probe_{};std::atomic<unsigned> pendingFollow_{};
    std::atomic<std::uint64_t> requestsHost{},requestsCopy{},requestsOther{},requestOtherThread{},layerRefreshes{},layerReadFailed{},followed{},followFailed{};
    std::atomic<std::uint32_t> requestThread_{};bool fadeHooked_{},transitionHooked_{},resolvedHooked_{};
    static bool LooksPointer(std::uint64_t v){
        if(v<0x10000||v>0x7fffffffffffULL)return false;MEMORY_BASIC_INFORMATION mbi{};
        if(!VirtualQuery(reinterpret_cast<const void*>(v),&mbi,sizeof mbi))return false;
        return mbi.State==MEM_COMMIT&&!(mbi.Protect&(PAGE_NOACCESS|PAGE_GUARD));
    }
    // r39: forHuman fills the observe-only human registry (humanLayers_/humanProbe_) instead of layers_/probe_.
    void RefreshLayers(unsigned slot,int role,std::uintptr_t actor,Clock now,bool forHuman=false){
        auto& s=forHuman?humanLayers_[slot]:layers_[slot];const auto at=s.at.load(std::memory_order_relaxed);
        if(s.actor.load(std::memory_order_relaxed)==actor&&s.role.load(std::memory_order_relaxed)==role&&at&&now>=at&&now-at<LayerRefreshMs)return;
        std::array<std::uintptr_t,LayersPerSlot> found{};std::array<std::uint64_t,LayersPerSlot> foundSid{};unsigned n{};
        struct Seen {std::uint64_t sid;std::uint8_t cls,enabled;};std::array<Seen,16> seen{};unsigned seenN{};
        std::uintptr_t container{},records{};std::uint32_t count{};
        if(an::Read(actor+probe::Container,container)&&container&&an::Read(container+probe::RegistryCount,count)&&an::Read(container+probe::Registry,records)&&records){
            for(std::uint32_t i=0;i<(std::min)(count,16u);++i){
                const auto r=records+i*probe::RegistryStride;std::uint64_t sid{};std::uintptr_t layer{};std::uint8_t enabled{};std::uint32_t cls{};
                if(!an::Read(r,sid)||!an::Read(r+8,layer)||!layer||!an::Read(r+0x14,enabled)||!an::Read(layer+8,cls))continue;
                seen[seenN++]={sid,static_cast<std::uint8_t>(cls),enabled};
                if(cls==2&&n<LayersPerSlot){foundSid[n]=sid;found[n++]=layer;}
            }
        }else ++layerReadFailed;
        for(unsigned i=0;i<LayersPerSlot;++i){s.sid[i].store(i<n?foundSid[i]:0,std::memory_order_relaxed);s.layer[i].store(i<n?found[i]:0,std::memory_order_relaxed);}
        s.role.store(role,std::memory_order_relaxed);s.actor.store(actor,std::memory_order_release);s.at.store(now,std::memory_order_relaxed);++layerRefreshes;
        if(seenN){auto& lock=forHuman?humanProbeLock_:probeLock_;auto& table=forHuman?humanProbe_:probe_;AcquireSRWLockExclusive(&lock);
            for(unsigned i=0;i<seenN;++i)table.NoteLayer(static_cast<std::uint8_t>(role),seen[i].sid,seen[i].cls,seen[i].enabled);
            ReleaseSRWLockExclusive(&lock);}
    }
    int FindLayer(std::uintptr_t layer,unsigned& slot)const{
        for(unsigned i=0;i<Slots;++i){const auto& s=layers_[i];if(!s.actor.load(std::memory_order_acquire))continue;
            for(const auto& l:s.layer)if(l.load(std::memory_order_relaxed)==layer){slot=i;return s.role.load(std::memory_order_relaxed);}}
        return -1;
    }
    void RequestAfter(std::uint8_t kind,std::uintptr_t layer,std::uint64_t sid,std::uintptr_t params,std::uintptr_t out,std::uintptr_t caller){
        if(!enabled_||!layer)return;
        unsigned slot=Slots;const int role=FindLayer(layer,slot);
        if(role<0||slot>=Slots){if(humansOn_&&HumanRequest(kind,layer,sid,params,caller))return; // r39: counted, never changed
            ++requestsOther;
            // r25 passive player-action recorder: a request on either player's character is counted (never changed).
            std::uint64_t playerLayer{};const int player=players::recorder.book.Find(layer,playerLayer);
            if(player>=0){const auto rva=caller>=an::game&&caller-an::game<0x10000000?static_cast<std::uint32_t>(caller-an::game):0u;const bool loco=LocoCaller(rva);
                std::array<std::uint8_t,players::ParamBytes> pb{};const bool haveParams=!loco&&params&&an::Read(params,pb.data(),pb.size()); // r29
                players::recorder.book.Request(static_cast<unsigned>(player),kind,rva,playerLayer,sid,CallbackClock(),
                    players::Position(players::recorder.book.Actor(static_cast<unsigned>(player))),loco,haveParams?pb.data():nullptr,loco?0:layer);
                if(!loco)hub::sender.Track(static_cast<unsigned>(player),sid,layer,playerLayer,haveParams?pb.data():nullptr,CallbackClock());} // r33, r35 base layer
            return;}
        // The slot must still map the same actor (a freed layer could be reused by another character).
        const auto actor=layers_[slot].actor.load(std::memory_order_acquire);std::uint64_t id{};const auto m=At(slot);
        if(!m.key||!an::Read(actor+0xc0,id)||m.appearance.actorId!=id){++requestsOther;return;}
#ifdef NR_NATIVE_COMBAT_R1
        if(nr_practice::state.inRoom && id==nr_practice::state.actorId &&
           (sid==hub::ZombieHitReactionState || sid==hub::HitReactionState || sid==hub::CoverHitReaction)){
            ++nr_practice::state.reactionRequests;nr_practice::state.reactionAt=GetTickCount64();nr_practice::state.reactionLayer=layer;
        }
#endif
        if(role)++requestsHost;else ++requestsCopy;
        {const auto crva=caller>=an::game&&caller-an::game<0x10000000?static_cast<std::uint32_t>(caller-an::game):0u; // r29 controller-state log
            if(ControllerCaller(crva)){enemy_actions::Entry ea{};ea.at=CallbackClock();ea.spawner=m.key.spawner;ea.occurrence=m.key.occurrence;ea.role=static_cast<std::uint8_t>(role);
                ea.kind=kind;ea.caller=crva;an::Read(layer+probe::LayerSid,ea.layer);ea.sid=sid;
                if(params&&an::Read(params,ea.params.data(),ea.params.size())){ea.hasParams=true;enemy_actions::Log::Scrub(ea.params);}ea.layerPtr=layer;enemy_actions::log.Push(ea);}}
        std::uint64_t baseSid{};const bool base=an::Read(layer+probe::LayerSid,baseSid)&&baseSid==hub::BaseLayer; // r41
        if(!role&&base)copyRequests_[slot].fetch_add(1,std::memory_order_relaxed); // r41: a mirrored clip's start shows here
        if(role==1){const auto frva=caller>=an::game&&caller-an::game<0x10000000?static_cast<std::uint32_t>(caller-an::game):0u;
            const bool follow=base&&!LocoCaller(frva); // r41 zombie clip follow: every non-locomotion base-layer request
            std::array<std::uint8_t,0x50> fb{};const bool fp=(hub::ZombieMirrorState(sid)||follow)&&params&&an::Read(params,fb.data(),fb.size()); // r34, r35 every request
            const auto zombieAt=fp?players::Position(actor):std::array<float,3>{}; // r46: its frame must be near this zombie
            hub::zombies.Track(m.key.spawner,static_cast<std::uint16_t>(m.key.occurrence),sid,layer,fp?fb.data():nullptr,CallbackClock(),follow,&zombieAt);}
        const auto thread=static_cast<std::uint32_t>(GetCurrentThreadId());std::uint32_t first{};
        if(!requestThread_.compare_exchange_strong(first,thread)&&first!=thread)++requestOtherThread;
        std::uint64_t layerSid{};an::Read(layer+probe::LayerSid,layerSid);
        const auto rva=caller>=an::game&&caller-an::game<0x10000000?static_cast<std::uint32_t>(caller-an::game):0u;
        const auto now=CallbackClock();
        if(role==1&&commandsOn_&&(kind==probe::KindFade||kind==probe::KindTransition)){
            std::uint32_t count{},outId{},recId{};bool queued=false;std::uintptr_t rec{};
            if(an::Read(layer+probe::RequestCount,count)&&count>=1&&count<=5){rec=layer+(count-1)*probe::RecordStride;
                queued=an::Read(rec+probe::RecordId,recId)&&an::Read(out,outId)&&recId==outId;}
            std::array<std::uint8_t,probe::ParamsBytes> bytes{};const bool have=params&&an::Read(params,bytes.data(),bytes.size());if(have)ClearPadding(bytes);
            if(ControllerCaller(rva))++commandsController; // r17: melee/AnimAction states are not replayable
            else if(!queued||(params&&!have)||(kind==probe::KindFade&&!have)||!layerSid||!sid)++commandsNotQueued; // never queue a record EncodeCommands would refuse
            else if(have&&!PortableParams(bytes.data(),[](std::uint64_t v){return LooksPointer(v);}))++commandsPointer;
            else QueueHost(slot,m,kind==probe::KindFade?CommandFade:CommandTransition,
                static_cast<std::uint8_t>((have?CommandHasParams:0)|(LocoCaller(rva)?CommandLoco:0)),layerSid,sid,bytes);
        }
        AcquireSRWLockExclusive(&probeLock_);
        probe_.Count(static_cast<std::uint8_t>(role),kind,rva,layerSid,sid);
        if(auto* s=probe_.Take(static_cast<std::uint8_t>(role))){
            s->kind=kind;s->caller=rva;s->slot=slot;s->thread=thread;s->layer=layerSid;s->sid=sid;s->at=now;s->layerPtr=layer;
            std::uint32_t count{},outId{},recId{};std::uintptr_t rec{};
            if(an::Read(layer+probe::RequestCount,count)&&count>=1&&count<=5){rec=layer+(count-1)*probe::RecordStride;
                s->queued=an::Read(rec+probe::RecordId,recId)&&an::Read(out,outId)&&recId==outId&&an::Read(rec+probe::RecordSid,s->queuedSid);}
            std::array<std::uint8_t,probe::ParamsBytes> bytes{};
            const bool read=params?an::Read(params,bytes.data(),bytes.size()):(s->queued&&an::Read(rec+probe::RecordParams,bytes.data(),bytes.size()));
            if(read){s->p=probe::Summarize(bytes.data(),[](std::uint64_t v){return LooksPointer(v);});s->params=true;}
            pendingFollow_.store(1,std::memory_order_relaxed);
        }
        ReleaseSRWLockExclusive(&probeLock_);
    }
    void FollowSamples(unsigned slot,std::uintptr_t actor,Clock now){
        if(!pendingFollow_.load(std::memory_order_relaxed)||!TryAcquireSRWLockExclusive(&probeLock_))return;
        unsigned left{};
        probe_.ForPending([&](probe::Sample& s){
            if(s.slot!=slot||now<s.at+FollowMs){++left;return;}
            s.followed=true;bool current=layers_[slot].actor.load(std::memory_order_relaxed)==actor;bool listed=false;
            for(const auto& l:layers_[slot].layer)if(l.load(std::memory_order_relaxed)==s.layerPtr)listed=true;
            std::uintptr_t tracks{},track{},instances{};std::uint16_t n{};
            if(!current||!listed||!an::Read(s.layerPtr+probe::Tracks,tracks)||!tracks||!an::Read(tracks,track)||!track
               ||!an::Read(track,instances)||!instances||!an::Read(track+0x12,n)){++followFailed;return;}
            s.instances=n;
            for(unsigned i=0;i<(std::min<unsigned>)(n,4);++i){std::uintptr_t inst{};
                if(an::Read(instances+8ull*i,inst)&&inst){an::Read(inst+probe::InstanceSid,s.instanceSid[i]);an::Read(inst+probe::InstanceFade,s.fade[i]);an::Read(inst+probe::InstancePhase,s.phase[i]);}}
            ++followed;
        });
        pendingFollow_.store(left,std::memory_order_relaxed);
        ReleaseSRWLockExclusive(&probeLock_);
    }
    std::string CommandJson()const{
        auto* self=const_cast<Sync*>(this);std::string body;
        AcquireSRWLockShared(&self->probeLock_);body=probe_.Json();ReleaseSRWLockShared(&self->probeLock_);
        auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};auto b=[](bool v){return std::string(v?"true":"false");};
        return "{\"hooks\":{\"fade\":"+b(fadeHooked_)+",\"transition\":"+b(transitionHooked_)+",\"resolved\":"+b(resolvedHooked_)+"},\"host\":"+n(requestsHost)
            +",\"copy\":"+n(requestsCopy)+",\"other\":"+n(requestsOther)+",\"otherThread\":"+n(requestOtherThread)+",\"layerRefreshes\":"+n(layerRefreshes)
            +",\"layerReadFailed\":"+n(layerReadFailed)+",\"followed\":"+n(followed)+",\"followFailed\":"+n(followFailed)+","+body+"}";
    }
    // ---- r16 interaction events (client -> host: P2's paired melee moves).
    struct InteractionOut {InteractionRecord r{};std::uint8_t sends{};};
    SRWLOCK interactionLock_=SRWLOCK_INIT;std::array<InteractionOut,16> interactionOut_{};unsigned outHead_{},outCount_{};
    std::uint32_t interactionSeq_{},interactionDatagramSeq_{};std::uint64_t interactionSentUs_{};
    std::array<InteractionRecord,16> interactionIn_{};unsigned inCount_{};CommandWindow interactionWindow_{};nr_appearance::Context interactionContext_{};
    std::atomic<std::uint64_t> interactionsQueued{},interactionsOverflow{},interactionDatagramsSent{},interactionRecordsSent{},interactionBad{},
        interactionDatagramsReceived{},interactionsAccepted{},interactionsRepeated{},interactionsRejected{},interactionsInboxFull{};
    // r26 host: move this original to P2's view of it (world position, yaw facing P2's character) over ConformBlendMs.
    bool Conform(std::uint64_t spawner,std::uint16_t occurrence,const interaction::align::Frame& f,Clock now){
        if(!enabled_)return false;
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||!m.host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            auto& c=conform_[i];const auto q=interaction::align::QuatOf(f.yaw);
            AcquireSRWLockExclusive(&c.lock);c.target={{f.pos[0],f.pos[1],f.pos[2],1.f},{q[0],q[1],q[2],q[3]}};c.start=now;c.holdUntil=now+interaction::align::ConformHoldMs;c.active=true;c.haveFrom=false;c.actor=0;
            ReleaseSRWLockExclusive(&c.lock);++conformQueued;return true;}
        ++conformNoSlot;return false;
    }
    // r27 client: a copy's actor, whether P1's stream drove it in the last 250 ms, and whether it is locally owned.
    struct CopyView {std::uintptr_t actor{};bool driven{},local{};};
    CopyView Copy(std::uint64_t spawner,std::uint16_t occurrence,Clock now,bool observeHumans=false){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            CopyView v{layers_[i].actor.load(std::memory_order_acquire)};const auto at=entries_[i].streamDrivenAt.load(std::memory_order_relaxed);
            if(m.human&&observeHumans){
                if(!Current(i,m,now)||IdentifyHuman(m.humanActor.actor)!=m.humanActor)return {};
                v.actor=m.humanActor.actor;v.local=ReplayOwnedHere(i,now);
                v.driven=Driving(v.actor,m.humanActor.id,m.humanActor.generation,now);return v;
            }
            v.driven=at&&now>=at&&now-at<=250;v.local=LocalActive(localUntil_[i].load(std::memory_order_relaxed),now);return v;}
        return {};
    }
    // Practice checks the same stream target the mapped P2 runner actually follows.
    bool RecentCopyRoot(std::uint64_t spawner,std::uint16_t occurrence,std::uintptr_t actor,Clock now,pose::NativePose& root){
        if(!actor)return false;
        for(unsigned i=0;i<Slots;++i){
            const auto m=At(i);
            if(!m.key||m.host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            if(!Current(i,m,now)||ReplayOwnedHere(i,now))return false;
            auto& e=entries_[i];
            if(!TryAcquireSRWLockShared(&e.streamLock))return false;
            const bool freshCapture=e.streamEpoch==m.epoch&&e.stream.FreshCapture(now,250);
            ReleaseSRWLockShared(&e.streamLock);
            if(!freshCapture)return false;
            if(!TryAcquireSRWLockShared(&e.motionLock))return false;
            const auto driven=e.streamDrivenAt.load(std::memory_order_relaxed);
            const bool fresh=driven&&now>=driven&&now-driven<=250&&e.targetRootAt&&now>=e.targetRootAt
                &&now-e.targetRootAt<=250&&e.targetActor==actor&&e.streamActor==actor&&e.targetEpoch==m.epoch;
            if(fresh)root=e.targetRoot;
            ReleaseSRWLockShared(&e.motionLock);
            return fresh&&Current(i,m,now);
        }
        return false;
    }
    // r26 host: the original's actor as last seen by the animation hooks (recorder; the identity lookup failed for most).
    std::uintptr_t HostActor(std::uint64_t spawner,std::uint16_t occurrence){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(m.key&&m.host&&m.key.spawner==spawner&&m.key.occurrence==occurrence)return layers_[i].actor.load(std::memory_order_acquire);}
        return 0;
    }
    std::atomic<std::uint64_t> conformHeld{},ownStreamed{},interactionMarks{};
    // r28 client: P2 fights this copy now (keeps the copy's own reactions local, see Refuse).
    // r83 (r79 play: P1's militia meleed P2 four times during P2's punches; three of its attack moves fell inside P2-owned
    // windows, so P2 saw its own reaction instead of the attack): an ordinary blow leaves the copy on P1's animation and root.
    // P1 replays the blow on its enemy and plays the reaction there. Paired finishers (SyncMove) and grabs still play locally,
    // matched to this player. LocalMeleeOwnership=1 (P2): r79's local ownership for every blow.
    std::atomic<bool> localMeleeOwnership{false};std::atomic<std::uint64_t> punchesStreamed{},pairedOwned{};
    void MarkInteraction(std::uint64_t spawner,std::uint16_t occurrence,Clock now,bool paired=false){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            if(!paired&&!localMeleeOwnership.load(std::memory_order_relaxed)){++punchesStreamed;return;}
            // r79: right after P1's enemy hit this player, P2's own melee leaves the copy on P1's stream (a confirmed grab still pairs)
            const auto y=yieldUntil_[i].load(std::memory_order_relaxed),g=grabUntil_[i].load(std::memory_order_relaxed);
            if(y&&now<y&&!(g&&now<g)){++interactionYields;return;}
            interactUntil_[i].store(now+InteractionMs,std::memory_order_relaxed);localUntil_[i].store(now+LocalActionMs,std::memory_order_relaxed);
            if(paired)++pairedOwned;nr_replay::Deny(i);++interactionMarks;return;}
    }
    // r79 (r77 play: P2 owned a militia copy's visuals for 12.1 s of its own melee while P1's enemy, not staggered, shot P2 five
    // times unseen): a hit from that enemy on this player hands the copy back to P1's stream at once, and P2's melee does not
    // take it back for PeerAttackYieldMs. A confirmed grab keeps its paired struggle. PeerAttackHandback=0: off.
    static constexpr Clock PeerAttackYieldMs=1500;
    std::array<std::atomic<Clock>,Slots> yieldUntil_{};std::atomic<bool> peerAttackHandback{true};
    std::atomic<std::uint64_t> peerAttackHandbacks{},peerAttacksSeen{},interactionYields{};
    void PeerAttacked(std::uint64_t spawner,std::uint16_t occurrence,Clock now){
        if(!peerAttackHandback.load(std::memory_order_relaxed))return;
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            ++peerAttacksSeen;yieldUntil_[i].store(now+PeerAttackYieldMs,std::memory_order_relaxed);
            const auto g=grabUntil_[i].load(std::memory_order_relaxed);if(g&&now<g)return;
            bool released=false;
            const auto u=interactUntil_[i].load(std::memory_order_relaxed);if(u&&now<u){interactUntil_[i].store(now,std::memory_order_relaxed);released=true;}
            const auto l=localUntil_[i].load(std::memory_order_relaxed);if(l&&now<l){localUntil_[i].store(now,std::memory_order_relaxed);released=true;}
            if(released){++peerAttackHandbacks;nr_journal::Line("peer_attack_handback","\"spawner\":\"0x%llx\",\"occ\":%u",
                static_cast<unsigned long long>(spawner),unsigned(occurrence));}
            return;}
    }
    std::atomic<std::uint64_t> conformQueued{},conformNoSlot{},conformNear{},conformFar{},conformNoRoot{},conformLost{},conformFailed{},conformWrites{},conformApplied{},conformMaxMm{},conformSumMm{};
    std::string ConformJson()const{const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
        return "{\"queued\":"+n(conformQueued)+",\"noSlot\":"+n(conformNoSlot)+",\"near\":"+n(conformNear)+",\"far\":"+n(conformFar)+",\"noRoot\":"+n(conformNoRoot)
            +",\"lost\":"+n(conformLost)+",\"failed\":"+n(conformFailed)+",\"writes\":"+n(conformWrites)+",\"applied\":"+n(conformApplied)+",\"held\":"+n(conformHeld)+",\"ownStreamed\":"+n(ownStreamed)+",\"interactionMarks\":"+n(interactionMarks)+",\"copyHolds\":"+n(copyHolds)+",\"copyHoldReleases\":"+n(copyHoldReleases)+",\"grabMarks\":"+n(grabMarks)+",\"offGuardHooked\":"+std::string(offGuardHooked_?"true":"false")+",\"offGuardCalls\":"+n(offGuardCalls)+",\"offGuardTrue\":"+n(offGuardTrue)+",\"offGuardRefused\":"+n(offGuardRefused)+",\"attackMarks\":"+n(attackMarks)+",\"meleeClipHooked\":"+std::string(meleeClipHooked_?"true":"false")+",\"meleeClipCalls\":"+n(meleeClipCalls)+",\"peerGrabRefused\":"+n(peerGrabRefused)+",\"timelineLines\":"+n(timelineLines)+",\"timelineDropped\":"+n(timelineDropped)+",\"maxMm\":"+n(conformMaxMm)+",\"sumMm\":"+n(conformSumMm)+"}";}
    void QueueInteraction(std::uint8_t kind,std::uint64_t name,std::uint64_t spawner,std::uint16_t occurrence,std::uint64_t reason=0){
        if(!commandsOn_)return;AcquireSRWLockExclusive(&interactionLock_);
        if(outCount_==interactionOut_.size()){outHead_=(outHead_+1)%interactionOut_.size();--outCount_;++interactionsOverflow;}
        auto& o=interactionOut_[(outHead_+outCount_)%interactionOut_.size()];o={};++outCount_;
        o.r={kind,++interactionSeq_,name,spawner,occurrence,reason};
#ifdef NR_NATIVE_COMBAT_R1
        const auto moveToken=o.r.sequence;
#endif
        ReleaseSRWLockExclusive(&interactionLock_);++interactionsQueued;
#ifdef NR_NATIVE_COMBAT_R1
        if((kind==InteractionMeleeStart||kind==InteractionMeleeChange)&&interaction::frames::SyncMove(name))nr_death::ledger.Move(spawner,occurrence,moveToken,false,GetTickCount64());
#endif
    }
    template<class Mac,class Transmit> void SendInteractions(Clock,Mac& mac,Transmit& transmit){
        if(!commandsOn_)return;const auto nowUs=PublishClockUs();
        std::array<InteractionRecord,16> due{};unsigned n{};
        AcquireSRWLockExclusive(&interactionLock_);
        bool fresh=false;for(unsigned k=0;k<outCount_;++k)if(!interactionOut_[(outHead_+k)%interactionOut_.size()].sends)fresh=true;
        if(outCount_&&(fresh||(interactionSentUs_&&nowUs>=interactionSentUs_&&nowUs-interactionSentUs_>=CommandResendUs))){
            for(unsigned k=0;k<outCount_;++k){auto& o=interactionOut_[(outHead_+k)%interactionOut_.size()];due[n++]=o.r;++o.sends;}
            interactionSentUs_=nowUs;while(outCount_&&interactionOut_[outHead_].sends>=CommandSends){outHead_=(outHead_+1)%interactionOut_.size();--outCount_;}
        }
        ReleaseSRWLockExclusive(&interactionLock_);
        if(!n)return;
        AcquireSRWLockShared(&an::mutex);const auto context=an::matches.Current();ReleaseSRWLockShared(&an::mutex);if(!context)return;
        for(unsigned at=0;at<n;at+=InteractionMaxRecords){const auto count=(std::min)(n-at,InteractionMaxRecords);
            StateHeader h{context,++interactionDatagramSeq_,static_cast<std::uint8_t>(count)};
            auto bytes=EncodeInteractions(h,std::span<const InteractionRecord>(due.data()+at,count));if(bytes.empty()){++interactionBad;continue;}
            const auto signature=mac(std::span<const std::uint8_t>(bytes));bytes.insert(bytes.end(),signature.begin(),signature.end());
            if(transmit(std::span<const std::uint8_t>(bytes))){++interactionDatagramsSent;interactionRecordsSent+=count;}else ++sendFailed;}
    }
    template<class Verify> bool ReceiveInteractions(std::span<const std::uint8_t> wire,const nr_appearance::Context& context,bool allowed,Verify&& verify,Clock,bool host){
        if(!IsInteractionDatagram(wire))return false;++interactionDatagramsReceived;
        if(wire.size()<InteractionHeaderBytes+MacBytes){++interactionBad;return true;}
        if(!verify(wire.first(wire.size()-MacBytes),wire.last(MacBytes))){++badMac;return true;}
        StateHeader h{};std::array<InteractionRecord,InteractionMaxRecords> records{};unsigned n{};
        if(!DecodeInteractions(wire.first(wire.size()-MacBytes),h,records,n)){++interactionBad;return true;}
        if(!enabled_||!commandsOn_||!allowed||h.context!=context){++interactionsRejected;return true;}
        for(unsigned i=0;i<n;++i){const bool fromClient=records[i].kind==InteractionMeleeStart||records[i].kind==InteractionMeleeChange
                ||records[i].kind==InteractionEnemyGrab; // r32: r31 rejected every grab record here
            if(fromClient!=host){++interactionsRejected;return true;}}
        AcquireSRWLockExclusive(&interactionLock_);
        if(!(interactionContext_==context)){interactionContext_=context;interactionWindow_.Reset();inCount_=0;}
        for(unsigned i=0;i<n;++i){if(!interactionWindow_.Accept(records[i].sequence)){++interactionsRepeated;continue;}
            if(inCount_==interactionIn_.size()){++interactionsInboxFull;continue;}interactionIn_[inCount_++]=records[i];++interactionsAccepted;}
        ReleaseSRWLockExclusive(&interactionLock_);return true;
    }
    template<class F> void DrainInteractions(F&& f){
        std::array<InteractionRecord,16> got{};unsigned n{};
        AcquireSRWLockExclusive(&interactionLock_);n=inCount_;for(unsigned i=0;i<n;++i)got[i]=interactionIn_[i];inCount_=0;ReleaseSRWLockExclusive(&interactionLock_);
        for(unsigned i=0;i<n;++i)f(got[i]);
    }
    std::string InteractionWireJson()const{
        auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
        return "{\"queued\":"+n(interactionsQueued)+",\"overflow\":"+n(interactionsOverflow)+",\"datagramsSent\":"+n(interactionDatagramsSent)+",\"recordsSent\":"+n(interactionRecordsSent)
            +",\"bad\":"+n(interactionBad)+",\"datagramsReceived\":"+n(interactionDatagramsReceived)+",\"accepted\":"+n(interactionsAccepted)+",\"repeated\":"+n(interactionsRepeated)
            +",\"rejected\":"+n(interactionsRejected)+",\"inboxFull\":"+n(interactionsInboxFull)+"}";
    }
    // ---- r11 enemy action commands.
    static constexpr std::uintptr_t InvalidRequestRva=0x3767e88; // default StateChangeRequest id (0x1604a20, PlayPerformance)
    static constexpr std::uint64_t CommandResendUs=33333;static constexpr Clock CommandExpireMs=500,DrivenMs=250;
    bool commandsOn_{true};static inline thread_local bool replaying_{};
    struct HostCommand {CommandRecord r{};std::uint8_t sends{};};
    struct HostQueue {std::array<HostCommand,16> ring{};unsigned head{},count{};std::uint32_t seq{};std::uint64_t epoch{},sentUs{};};
    struct ClientCommand {CommandRecord r{};Clock arrived{};};
    struct ClientQueue {std::array<ClientCommand,16> ring{};unsigned head{},count{};std::uint64_t epoch{};CommandWindow window{};};
    struct Replay {SRWLOCK lock=SRWLOCK_INIT;ReplayPolicy policy{};PredictedEcho echo{},applied{};std::uint64_t epoch{};};
    // ---- r14 local actions and per-copy event timeline (diagnostic).
    enum : std::uint8_t {EvOwnLocal=1,EvOwnDuplicate=2,EvOwnLocoRefused=3,EvHostAction=4,EvHostLoco=5,EvHostSkippedLocal=6,EvHostHit=7,EvHostHitEcho=8,EvOwnHit=9,EvHostLocoDropped=10};
    struct Event {Clock at{};std::uint8_t slot{},type{};std::uint64_t sid{};};
    std::array<Event,192> timeline_{};unsigned timelineNext_{};std::array<std::atomic<Clock>,Slots> localUntil_{},interactUntil_{},grabUntil_{},attackUntil_{}; // r41 attackUntil_
    std::atomic<std::uint64_t> localOwn{},localHolds{},localBlends{},localSkips{},refusedDuplicate{},timelineBusy{};
    std::atomic<std::uint64_t> motionVotes{},motionSynth{},motionSynthSpecies{},motionSynthGlobal{}; // r38, r42 global
    // r38: a copy with no proven basis yet borrows the latest one of its spawner (same zombie type), e.g. right after spawning.
    SRWLOCK speciesLock_=SRWLOCK_INIT;struct Species {std::uint64_t spawner{};synth::Calib calib{};};std::array<Species,8> species_{};unsigned speciesNext_{};
    // r42: and the latest proven basis of any copy of the same kind this session ([0] infected, [1] human), with no age limit.
    std::array<synth::Calib,2> globalCalib_{};
    void LearnSpecies(std::uint64_t spawner,const synth::Calib& c,bool human=false){
        if(!spawner||c.Chosen()==synth::None)return;AcquireSRWLockExclusive(&speciesLock_);Species* s=nullptr;
        for(auto& x:species_)if(x.spawner==spawner){s=&x;break;}if(!s)s=&species_[speciesNext_++%species_.size()];
        s->spawner=spawner;s->calib=c;globalCalib_[human?1:0]=c;ReleaseSRWLockExclusive(&speciesLock_);}
    int SpeciesMake(std::uint64_t spawner,float vx,float vz,float yaw,m6::State& out,bool human=false){
        if(!spawner)return 0;synth::Calib c{},g{};bool found=false;AcquireSRWLockShared(&speciesLock_);
        for(const auto& x:species_)if(x.spawner==spawner){c=x.calib;found=true;break;}g=globalCalib_[human?1:0];ReleaseSRWLockShared(&speciesLock_);
        if(found&&c.MakeAnyAge(vx,vz,yaw,out))return 2;
        return g.MakeAnyAge(vx,vz,yaw,out)?3:0;}
    void Log(unsigned slot,std::uint8_t type,std::uint64_t sid,Clock now){
        if(!TryAcquireSRWLockExclusive(&probeLock_)){++timelineBusy;return;}
        timeline_[timelineNext_++%timeline_.size()]={now,static_cast<std::uint8_t>(slot),type,sid};ReleaseSRWLockExclusive(&probeLock_);
    }
    std::string TimelineJson()const{
        auto* self=const_cast<Sync*>(this);std::array<Event,192> t{};unsigned next{};
        AcquireSRWLockShared(&self->probeLock_);t=timeline_;next=timelineNext_;ReleaseSRWLockShared(&self->probeLock_);
        std::string o="[";bool first=true;const unsigned count=(std::min<unsigned>)(next,static_cast<unsigned>(t.size()));
        for(unsigned i=0;i<count;++i){const auto& e=t[(next-count+i)%t.size()];if(!first)o+=',';first=false;
            o+="["+std::to_string(e.at)+","+std::to_string(e.slot)+","+std::to_string(e.type)+",\""+probe::Table::Hex(e.sid)+"\"]";}
        return o+"]";
    }

    SRWLOCK commandLock_=SRWLOCK_INIT;std::array<HostQueue,Slots> hostCommands_{};std::array<ClientQueue,Slots> clientCommands_{};
    std::array<std::atomic<unsigned>,Slots> clientPending_{};std::array<Replay,Slots> replay_{};std::uint32_t commandDatagramSeq_{};
    std::atomic<std::uint64_t> commandsController{};
    std::atomic<std::uint64_t> commandsQueued{},commandsNotQueued{},commandsPointer{},commandsOverflow{},commandDatagramsSent{},commandRecordsSent{},commandBytesSent{},commandBad{};
    std::atomic<std::uint64_t> commandDatagramsReceived{},commandRejected{},commandUnmapped{},commandsAccepted{},commandsRepeated{},commandsExpired{},commandsNoLayer{},
        commandsActionApplied{},commandsLocoApplied{},commandsLocoDropped{},commandFaults{},commandsUnsent{},refusedAction{},refusedLoco{},replayTimeouts{},refusedUnlogged{},predictedOwn{},predictedSkips{},hitApplied{};
    void SetCommands(bool on){commandsOn_=on;}
    // ---- r39 human enemies on the stream (human_stream.hpp). INI HumanStream (default 1; both PCs must match; 0 = r38:
    // humans walk-followed and overwritten with full skeleton frames).
    void SetHumans(bool on){humansWanted_=on;}
    bool HumansOn()const{return humansOn_;}
    bool humansWanted_{true},humansOn_{},piratesOn_{};human::Registry humans_{};human::Counters humanCounters_{};
    std::atomic<std::uint64_t> bookHumans_{},pirateMappings_{};
    bool groundLayout_{};
    std::atomic<std::uint64_t> groundSamples_{},groundPlaced_{},groundAdjusted_{},groundUnavailable_{},groundOnReplay_{};
    std::atomic<std::uint64_t> feetMeasured_{},feetAbove30cm_{},feetBelowFloor_{},feetUnavailable_{};
    bool Projection(std::uintptr_t actor,ground::Point& point)const{
        return groundLayout_&&an::Read(actor+human::GroundPointOffset,point);
    }
    void PlaceOnGround(unsigned slot,std::uintptr_t actor,pose::NativePose& out,std::int16_t clearance,std::uint64_t epoch,Clock now){
        if(nr_replay::DrawingHuman(slot,epoch,now)){++groundOnReplay_;return;}
        ground::Point projection{};const auto hostY=out.position[1];
        if(!ground::Valid(clearance)||!Projection(actor,projection)||!ground::Place(out.position,projection,clearance)){
            ++groundUnavailable_;return;
        }
        ++groundPlaced_;if(std::fabs(out.position[1]-hostY)>.02f)++groundAdjusted_;
    }
    human::Identity IdentifyHuman(std::uintptr_t actor)const{
        if(!humansOn_||!an::ready)return {};
        return human::Identify(an::game,actor,piratesOn_,[](auto at,auto& value){return an::Read(at,value);});
    }
    // The script thread already resolved this living, hostile, paired enemy for combat authority.
    // Refresh its exact identity even while the NPC stands still or its mover never calls us.
    void NoteBookHuman(std::uintptr_t actor,std::uint64_t id,std::uint32_t generation,Clock now){
        const auto who=IdentifyHuman(actor);
        if(who&&who.id==id&&who.generation==generation){humans_.Note(who,now);++bookHumans_;}
    }
    bool EnsureHuman(unsigned slot,const Mapping& m){
        auto& e=entries_[slot];
        if(!TryAcquireSRWLockExclusive(&e.lock))return false;
        const Release release{&e.lock};
        if(At(slot).epoch!=m.epoch)return false;
        if(e.epoch==m.epoch)return true;
        Ensure(e,m);
        e.streamDrivenAt.store(0,std::memory_order_relaxed);
        AcquireSRWLockExclusive(&e.streamLock);
        if(e.streamEpoch!=m.epoch){e.stream=Stream{};e.streamEpoch=m.epoch;}
        ReleaseSRWLockExclusive(&e.streamLock);
        ++humanCounters_.ensured;
        return true;
    }
    // A state-layer request on a mapped human's layer: counted per (role, kind, caller, layer, state) with a few parameter
    // samples. The request itself is never refused, replayed or sent (stage B for humans needs this table first).
    bool HumanRequest(std::uint8_t kind,std::uintptr_t layer,std::uint64_t sid,std::uintptr_t params,std::uintptr_t caller){
        unsigned slot=Slots;int role=-1;
        for(unsigned i=0;i<Slots&&role<0;++i){const auto& s=humanLayers_[i];if(!s.actor.load(std::memory_order_acquire))continue;
            for(const auto& l:s.layer)if(l.load(std::memory_order_relaxed)==layer){slot=i;role=s.role.load(std::memory_order_relaxed);break;}}
        if(role<0||slot>=Slots)return false;
        const auto actor=humanLayers_[slot].actor.load(std::memory_order_acquire);std::uint64_t id{};const auto m=At(slot);
        if(!m.key||!m.human||!an::Read(actor+0xc0,id)||m.appearance.actorId!=id||IdentifyHuman(actor)!=m.humanActor)return false;
        std::uint64_t layerSid{};an::Read(layer+probe::LayerSid,layerSid);
        const auto rva=caller>=an::game&&caller-an::game<0x10000000?static_cast<std::uint32_t>(caller-an::game):0u;
        ++humanCounters_.requests;
        if(!TryAcquireSRWLockExclusive(&humanProbeLock_)){++humanCounters_.requestsBusy;return true;}
        humanProbe_.Count(static_cast<std::uint8_t>(role),kind,rva,layerSid,sid);
        if(auto* s=humanProbe_.Take(static_cast<std::uint8_t>(role))){
            s->kind=kind;s->caller=rva;s->slot=slot;s->thread=static_cast<std::uint32_t>(GetCurrentThreadId());s->layer=layerSid;s->sid=sid;
            s->at=CallbackClock();s->layerPtr=layer;s->followed=true;
            std::array<std::uint8_t,probe::ParamsBytes> bytes{};
            if(params&&an::Read(params,bytes.data(),bytes.size())){s->p=probe::Summarize(bytes.data(),[](std::uint64_t v){return LooksPointer(v);});s->params=true;}}
        ReleaseSRWLockExclusive(&humanProbeLock_);return true;
    }
    std::string HumanJson()const{
        auto* self=const_cast<Sync*>(this);std::string body;
        AcquireSRWLockShared(&self->humanProbeLock_);body=humanProbe_.Json();ReleaseSRWLockShared(&self->humanProbeLock_);
        return std::string("{\"on\":")+(humansOn_?"true":"false")+",\"wanted\":"+(humansWanted_?"true":"false")
            +",\"pirateLayout\":"+(piratesOn_?"true":"false")+",\"bookObservations\":"+std::to_string(bookHumans_.load())+",\"pirateMappings\":"+std::to_string(pirateMappings_.load())
            +",\"groundLayout\":"+std::string(groundLayout_?"true":"false")+",\"hostGroundSamples\":"+std::to_string(groundSamples_.load())
            +",\"nativeGroundPlacements\":"+std::to_string(groundPlaced_.load())+",\"groundAdjustmentsOver2cm\":"+std::to_string(groundAdjusted_.load())
            +",\"groundUnavailable\":"+std::to_string(groundUnavailable_.load())+",\"groundOnReplay\":"+std::to_string(groundOnReplay_.load())
            +",\"feetMeasured\":"+std::to_string(feetMeasured_.load())+",\"feetAbove30cm\":"+std::to_string(feetAbove30cm_.load())
            +",\"feetBelowFloor5cm\":"+std::to_string(feetBelowFloor_.load())+",\"feetUnavailable\":"+std::to_string(feetUnavailable_.load())
            +",\"awareStealthRefused\":"+std::to_string(humanAwareRefused_.load())+",\"frontalStealthRefused\":"+std::to_string(humanFrontRefused_.load())
            +",\"registry\":{\"notes\":"+std::to_string(humans_.notes.load())+",\"inserted\":"+std::to_string(humans_.inserted.load())
            +",\"busy\":"+std::to_string(humans_.busy.load())+"},"+humanCounters_.Json()+",\"commands\":{"+body+"}}";
    }
    std::uintptr_t LayerFor(unsigned slot,std::uint64_t sid)const{
        const auto& s=layers_[slot];for(unsigned i=0;i<LayersPerSlot;++i)if(s.layer[i].load(std::memory_order_relaxed)&&s.sid[i].load(std::memory_order_relaxed)==sid)return s.layer[i].load(std::memory_order_relaxed);
        return 0;
    }
    // r28 client: slide meter. A stream-driven copy whose P1 zombie is not in locomotion (an action the copy may not be
    // playing) and whose root moves faster than 1.2 m/s accumulates slide time and distance; TakeSlide reads and clears.
    struct SlideMeter {float x{},z{};Clock at{};};std::array<SlideMeter,Slots> slidePrev_{};
    std::array<std::atomic<std::uint32_t>,Slots> slideMs_{},slideMm_{};
    void MeterSlide(unsigned slot,const pose::NativePose& p,bool loco){
        if(slot>=Slots)return;auto& m=slidePrev_[slot];const auto now=CallbackClock();
        if(m.at&&now>m.at&&now-m.at<=100&&!loco){const float d=std::hypot(p.position[0]-m.x,p.position[2]-m.z);const auto dt=static_cast<std::uint32_t>(now-m.at);
            if(std::isfinite(d)&&d<5.f&&d*1000.f>1.2f*static_cast<float>(dt)){slideMs_[slot]+=dt;slideMm_[slot]+=static_cast<std::uint32_t>(d*1000.f);}}
        m={p.position[0],p.position[2],now};
    }
    bool TakeSlide(std::uint64_t spawner,std::uint16_t occurrence,std::uint32_t& ms,std::uint32_t& mm){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            ms=slideMs_[i].exchange(0);mm=slideMm_[i].exchange(0);return true;}
        return false;
    }
    // r28 client: this PC's player is in a move with this copy as its target (set from the interaction poll).
    static constexpr Clock InteractionMs=1500;
    bool Interacting(unsigned slot,Clock now)const{const auto until=interactUntil_[slot].load(std::memory_order_relaxed);return until&&now<until;}
    // r31 client: this PC's player is held in a grab by this copy (the client owns that grab; see LandHits and Intercept).
    void MarkGrab(std::uint64_t spawner,std::uint16_t occurrence,Clock now){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            grabUntil_[i].store(now+InteractionMs,std::memory_order_relaxed);++grabMarks;break;}
        MarkInteraction(spawner,occurrence,now,true); // the copy plays the struggle locally, paired with this player
    }
    // A mirrored action stays active in the native controller. The mover selects the root that belongs to the visible pose.
    std::array<std::atomic<Clock>,Slots> replayHold_{};std::atomic<std::uint64_t> copyHolds{},copyHoldReleases{};
    void HoldCopy(std::uint64_t spawner,std::uint16_t occurrence,Clock now,Clock ms){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            const Clock until=now+ms;const auto current=localUntil_[i].load(std::memory_order_relaxed);if(!current||current<until)localUntil_[i].store(until,std::memory_order_relaxed);
            if(replayHold_[i].load(std::memory_order_relaxed)<until)replayHold_[i].store(until,std::memory_order_relaxed);++copyHolds;return;}
    }
    // The copy's replayed move ended: back to the stream shortly, unless P2 fights it (that keeps its own window).
    void ReleaseCopyHold(std::uint64_t spawner,std::uint16_t occurrence,Clock now){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            const auto held=replayHold_[i].load(std::memory_order_relaxed);if(!held||now>=held||Interacting(i,now))return;
            const Clock soon=now+120;if(localUntil_[i].load(std::memory_order_relaxed)>soon)localUntil_[i].store(soon,std::memory_order_relaxed);
            replayHold_[i].store(0,std::memory_order_relaxed);++copyHoldReleases;return;}
    }
    unsigned LayersOf(std::uint64_t spawner,std::uint16_t occurrence,bool host,std::uintptr_t* out,unsigned max){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host!=host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            unsigned n{};for(const auto& l:layers_[i].layer){if(n>=max)break;const auto v=l.load(std::memory_order_relaxed);if(v)out[n++]=v;}return n;}
        return 0;
    }
    bool GrabOwned(std::uint64_t spawner,std::uint16_t occurrence,Clock now){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(m.key&&!m.host&&m.key.spawner==spawner&&m.key.occurrence==occurrence){const auto u=grabUntil_[i].load(std::memory_order_relaxed);return u&&now<u;}}
        return false;
    }
    std::atomic<std::uint64_t> grabMarks{};
    // A locally started swipe owns contact with P2 through this deadline. LandHits skips the host's duplicate hit,
    // and the host clip can still drive the visible runner throughout the swipe.
    void MarkAttack(std::uint64_t spawner,std::uint16_t occurrence,Clock until){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            if(attackUntil_[i].load(std::memory_order_relaxed)<until)attackUntil_[i].store(until,std::memory_order_relaxed);++attackMarks;return;}
    }
    bool AttackOwned(std::uint64_t spawner,std::uint16_t occurrence,Clock now){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(m.key&&!m.host&&m.key.spawner==spawner&&m.key.occurrence==occurrence){const auto u=attackUntil_[i].load(std::memory_order_relaxed);return u&&now<u;}}
        return false;
    }
    std::atomic<std::uint64_t> attackMarks{};
    void EndAttack(std::uint64_t spawner,std::uint16_t occurrence,Clock now){ // r85: this player's dodge ends the copy's local contact
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            if(attackUntil_[i].load(std::memory_order_relaxed)>now)attackUntil_[i].store(now,std::memory_order_relaxed);return;}
    }
    // r85 (r83 play: P2's contextual dodge of a runner swing; P1's runner missed and moved on, but P2's copy kept the swing P2
    // had started locally and hit P2 74 ms later): while this PC's player is in a dodge or dodge counter (+ DodgeGraceMs), its
    // copies' local contact is refused and P1's hits apply (P1 replays the dodge on its own copy of this player and resolves it).
    static constexpr Clock DodgeGraceMs=400;
    std::atomic<Clock> dodgeUntil_{},dodgeStartedAt_{};std::atomic<bool> dodgeResolvesHits{true}; // DodgeResolvesHits (P2)
    std::atomic<std::uint64_t> dodgesSeen{},dodgeHostApplied{},dodgeSwingCancels{},dodgeCancelFailed{};
    void NoteLocalDodge(bool dodging,bool started,Clock now){
        if(!dodging)return;dodgeUntil_.store(now+DodgeGraceMs,std::memory_order_relaxed);
        if(started){dodgeStartedAt_.store(now,std::memory_order_relaxed);++dodgesSeen;}
    }
    bool LocalDodging(Clock now)const{
        if(!dodgeResolvesHits.load(std::memory_order_relaxed))return false;const auto u=dodgeUntil_.load(std::memory_order_relaxed);return u&&now<u;
    }
    Clock DodgeStartedAt()const{return dodgeStartedAt_.load(std::memory_order_relaxed);}
    // r87 (r86 duo test: 7 of the 8 hits P2 took came through dodgeHostApplied; P1's copy of P2 gets the evade press 70-180 ms
    // late and dodged for 10 of P2's 26 dodge moves): the victim decides, as in Twelve Weeks (tools/ext/melee_dodge.c). Each
    // dodge chain (a dodge move after none) keeps its press and the last poll its dodge clip ran (counters excluded). A host
    // melee blow whose contact here (received - age) is within DodgeIframeMs of the press, or while that dodge clip still ran,
    // is dropped, unless the press was TOO LATE: (contact - press) - 2 x DodgeOneWayGuessMs < DodgeTooLateLeadMs.
    static constexpr Clock DodgeIframeMs=260,DodgeTooLateLeadMs=120,DodgeOneWayGuessMs=10,DodgePollSlackMs=40,DodgeSwingRecentMs=1600,DodgeOverReportMs=2000;
    enum class DodgeVerdict:std::uint8_t{None,Dodged,TooLate,Over};
    struct DodgeChain{Clock press{},running{};};
    std::array<DodgeChain,8> dodgeChains_{};unsigned dodgeChainNext_{};SRWLOCK dodgeLock_=SRWLOCK_INIT;
    std::atomic<bool> dodgeVictimRule{true}; // DodgeVictimRule (P2)
    // r88 (r87 play: 3 of the 5 hits P2 took came while its dodge played, pressed 118 ms and 36 ms before P1's contact and 2 ms
    // after; Twelve Weeks' lead rule protects a human attacker's screen in PvP, here the attacker is P1's AI): a dodge counts when
    // the poll saw it no later than DodgeSeenMs after the contact estimate (the blow shows here ~25 ms after it, playback, and
    // the 40 ms poll sees a press late). DodgeTwelveWeeksLate=1 brings back r87's lead rule.
    static constexpr Clock DodgeSeenMs=50,DodgeLateReportMs=300;
    std::atomic<bool> dodgeTwelveWeeksLate{false}; // DodgeTwelveWeeksLate (P2)
    std::atomic<std::uint64_t> dodgeChainsSeen{},dodgedHits{},dodgeTooLate{},dodgeOver{},dodgeNoSwing{};
    // r88 (r87 play: P2's copy's own swing landed a hit with no P1 contact at that time): one ruler for enemy swings, as in Twelve
    // Weeks (the attacker's PC registers contact): a copy's local contact never damages this player (router.copySwingDamage) and
    // P1's hit for that attack is applied (with the victim ruling) instead of skipped. CopySwingDamage=1 brings back r87.
    std::atomic<bool> copySwingDamage{false}; // CopySwingDamage (P2)
    std::atomic<bool> chainCopyAttacks{true}; // r89 ChainCopyAttacks (P2): the receive step chains P1's next attack (0 = r88)
    std::atomic<std::uint64_t> copySwingHostApplied{};
    // pressed: the first dodge move after none; running: a dodge move (not a counter) is active at this poll.
    void NoteDodgeChain(bool pressed,bool running,Clock now){
        if(!pressed&&!running)return;AcquireSRWLockExclusive(&dodgeLock_);
        if(pressed){dodgeChains_[dodgeChainNext_++%dodgeChains_.size()]={now,running?now:Clock{}};++dodgeChainsSeen;}
        else{auto& c=dodgeChains_[(dodgeChainNext_+dodgeChains_.size()-1)%dodgeChains_.size()];if(c.press&&now>=c.press)c.running=now;}
        ReleaseSRWLockExclusive(&dodgeLock_);
    }
    DodgeVerdict RuleDodge(Clock contact){
        const bool lead=dodgeTwelveWeeksLate.load(std::memory_order_relaxed);const Clock latest=lead?contact:contact+DodgeSeenMs;
        DodgeChain c{},late{};AcquireSRWLockShared(&dodgeLock_);
        for(const auto& d:dodgeChains_){if(d.press&&d.press<=latest&&d.press>c.press)c=d;
            if(d.press>latest&&d.press-latest<=DodgeLateReportMs&&(!late.press||d.press<late.press))late=d;}
        ReleaseSRWLockShared(&dodgeLock_);
        if(!lead){ // r88: pressed before the blow showed here
            if(c.press&&c.press>=contact)return DodgeVerdict::Dodged;
            const DodgeVerdict missed=late.press?DodgeVerdict::TooLate:DodgeVerdict::None;
            if(!c.press||contact-c.press>DodgeOverReportMs)return missed;
            const Clock since=contact-c.press;
            if(since<=DodgeIframeMs||(c.running&&contact<=c.running+DodgePollSlackMs))return DodgeVerdict::Dodged;
            return late.press?DodgeVerdict::TooLate:DodgeVerdict::Over;}
        if(!c.press||contact-c.press>DodgeOverReportMs)return DodgeVerdict::None;
        const Clock since=contact-c.press;
        if(!(since<=DodgeIframeMs||(c.running&&contact<=c.running+DodgePollSlackMs)))return DodgeVerdict::Over;
        if(since<DodgeTooLateLeadMs+2*DodgeOneWayGuessMs)return DodgeVerdict::TooLate;
        return DodgeVerdict::Dodged;
    }
    // One host blow: true = this player's dodge drops it. lastSwing: when P1 last sent a melee move of that enemy (0 = never); it
    // must be within DodgeSwingRecentMs before the contact or later (a combo's next move may have replaced it), so bullets land.
    bool DropDodged(Clock contact,Clock lastSwing){
        if(!dodgeVictimRule.load(std::memory_order_relaxed)||!contact)return false;
        const auto verdict=RuleDodge(contact);if(verdict==DodgeVerdict::None)return false;
        if(verdict==DodgeVerdict::TooLate){++dodgeTooLate;return false;}
        if(verdict==DodgeVerdict::Over){++dodgeOver;return false;}
        if(!lastSwing||lastSwing+DodgeSwingRecentMs<contact){++dodgeNoSwing;return false;}
        ++dodgedHits;return true;
    }
    // r42 unstick: at most every 600 ms per copy; stuck = its newest base clip is not movement (hub::CopyStuck).
    std::array<std::atomic<Clock>,Slots> unstickAt_{};std::atomic<std::uint64_t> commandsUnstick{};
    __declspec(noinline) bool Stuck(unsigned slot,Clock now){
        const auto last=unstickAt_[slot].load(std::memory_order_relaxed);if(last&&now>=last&&now-last<600)return false;
        const auto layer=LayerFor(slot,hub::BaseLayer);if(!layer)return false;probe::Top t{};if(!probe::ReadTop(layer,t,probe::SehRead))return false;
        std::uint64_t newest{};for(unsigned i=0;i<(t.count<4?t.count:4u);++i)if(t.sid[i]&&t.fade[i]>hub::MinFade){newest=t.sid[i];break;}
        if(!hub::CopyStuck(newest))return false;unstickAt_[slot].store(now,std::memory_order_relaxed);return true;
    }
    // r42 continuous follow: every mapped original's base layer goes to the zombie sender every 100 ms (status thread).
    Clock feedAt_{};
    __declspec(noinline) void FeedSender(Clock now){
        if(!enabled_||(feedAt_&&now>=feedAt_&&now-feedAt_<hub::BeatMs))return;feedAt_=now;
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||!m.host||m.human)continue;
            const auto layer=LayerFor(i,hub::BaseLayer);if(layer)hub::zombies.Seen(m.key.spawner,static_cast<std::uint16_t>(m.key.occurrence),layer,now);}
    }
    // r42 10 Hz zombie timeline (NoReturnZombieTimeline.jsonl): per mapped original (P1) and copy (P2) its newest base clip,
    // root and what drives it, so every moment (not only slides) can be compared between the PCs. Roots are sampled on the
    // game thread (SampleRoot, the native root read); the status thread builds the lines and runtime.cpp writes them.
    static constexpr Clock TimelineMs=100;struct RootSample {float x{},y{},z{};Clock at{};};
    std::array<RootSample,Slots> rootSample_{};SRWLOCK sampleLock_=SRWLOCK_INIT;std::array<std::atomic<std::uint32_t>,Slots> blendGapMm_{};
    std::string timeline_r42_;Clock timelineAt_{};std::atomic<std::uint64_t> timelineLines{},timelineDropped{};
    __declspec(noinline) void SampleRoot(unsigned slot,std::uintptr_t actor){
        const auto now=CallbackClock();Clock at{};if(!TryAcquireSRWLockShared(&sampleLock_))return;at=rootSample_[slot].at;ReleaseSRWLockShared(&sampleLock_);
        if(at&&now>=at&&now-at<TimelineMs)return;pose::NativePose p{};if(!Root(actor,p))return;
        if(!TryAcquireSRWLockExclusive(&sampleLock_))return;rootSample_[slot]={p.position[0],p.position[1],p.position[2],now};ReleaseSRWLockExclusive(&sampleLock_);
    }
    __declspec(noinline) void NoteBlendGap(unsigned slot,const pose::NativePose& cur,const pose::NativePose& target){
        const float d=std::hypot(target.position[0]-cur.position[0],target.position[2]-cur.position[2]);if(!std::isfinite(d))return;
        const auto mm=static_cast<std::uint32_t>((std::min)(d,100.f)*1000.f);auto& b=blendGapMm_[slot];auto old=b.load(std::memory_order_relaxed);
        while(mm>old&&!b.compare_exchange_weak(old,mm,std::memory_order_relaxed)){}
    }
    __declspec(noinline) void SampleTimeline(Clock now){
        if(!enabled_||(timelineAt_&&now>=timelineAt_&&now-timelineAt_<TimelineMs))return;timelineAt_=now;
        const auto on=[&](Clock until){return until&&now<until;};char b[512]{};
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.human)continue;
            const auto layer=LayerFor(i,hub::BaseLayer);std::uint64_t c1{},c2{};float p1{},f1{};
            if(layer){probe::Top t{};if(probe::ReadTop(layer,t,probe::SehRead))for(unsigned k=0;k<(t.count<4?t.count:4u);++k)if(t.sid[k]&&t.fade[k]>hub::MinFade){
                if(!c1){c1=t.sid[k];p1=std::isfinite(t.phase[k])?t.phase[k]:0.f;f1=t.fade[k];}else if(!c2){c2=t.sid[k];break;}}}
            RootSample r{};AcquireSRWLockShared(&sampleLock_);r=rootSample_[i];ReleaseSRWLockShared(&sampleLock_);
            const bool rootFresh=r.at&&now>=r.at&&now-r.at<=300;auto& e=entries_[i];
            Clock motionAt{},stateAt{};pose::NativePose target{};Clock targetAt{};AcquireSRWLockShared(&e.motionLock);motionAt=e.ownerMotionAt;stateAt=e.stateMotionAt;
            target=e.targetRoot;targetAt=e.targetRootAt;ReleaseSRWLockShared(&e.motionLock);
            int n=0;
            if(m.host){
                n=std::snprintf(b,sizeof b,"{\"t\":%llu,\"r\":1,\"sp\":\"0x%llx\",\"o\":%u,\"c\":\"0x%llx\",\"p\":%.2f,\"f\":%.2f,\"c2\":\"0x%llx\",\"lm\":%d,\"mi\":%d",
                    static_cast<unsigned long long>(now),static_cast<unsigned long long>(m.key.spawner),static_cast<unsigned>(m.key.occurrence),static_cast<unsigned long long>(c1),
                    static_cast<double>(p1),static_cast<double>(f1),static_cast<unsigned long long>(c2),e.hostLocomotion.load(std::memory_order_relaxed)?1:0,
                    motionAt&&now>=motionAt&&now-motionAt<=150?1:0);
            }else{
                const auto driven=e.streamDrivenAt.load(std::memory_order_relaxed);const bool tFresh=targetAt&&now>=targetAt&&now-targetAt<=300;
                n=std::snprintf(b,sizeof b,"{\"t\":%llu,\"r\":0,\"sp\":\"0x%llx\",\"o\":%u,\"c\":\"0x%llx\",\"p\":%.2f,\"f\":%.2f,\"c2\":\"0x%llx\",\"lm\":%d,\"mi\":%d,"
                    "\"dr\":%d,\"h\":%d,\"rh\":%d,\"a\":%d,\"i\":%d,\"g\":%d,\"bg\":%u",
                    static_cast<unsigned long long>(now),static_cast<unsigned long long>(m.key.spawner),static_cast<unsigned>(m.key.occurrence),static_cast<unsigned long long>(c1),
                    static_cast<double>(p1),static_cast<double>(f1),static_cast<unsigned long long>(c2),e.streamLocomotion.load(std::memory_order_relaxed)?1:0,
                    stateAt&&now>=stateAt&&now-stateAt<=150?1:0,driven&&now>=driven&&now-driven<=DrivenMs?1:0,on(localUntil_[i].load(std::memory_order_relaxed))?1:0,
                    on(replayHold_[i].load(std::memory_order_relaxed))?1:0,on(attackUntil_[i].load(std::memory_order_relaxed))?1:0,on(interactUntil_[i].load(std::memory_order_relaxed))?1:0,
                    on(grabUntil_[i].load(std::memory_order_relaxed))?1:0,blendGapMm_[i].exchange(0,std::memory_order_relaxed));
                if(n>0&&tFresh&&n<static_cast<int>(sizeof b)-64)n+=std::snprintf(b+n,sizeof b-n,",\"tx\":%.2f,\"tz\":%.2f",static_cast<double>(target.position[0]),static_cast<double>(target.position[2]));
                if(n>0&&n<static_cast<int>(sizeof b)-64)n+=std::snprintf(b+n,sizeof b-n,",\"rp\":%d",nr_replay::Drawing(i,now)?1:0); // r45: drawing P1's list (r46: in the last 150 ms)
                if(n>0&&n<static_cast<int>(sizeof b)-120){ // diagnostics kit: stream phase, playback delay, and the root our last correction wrote
                    n+=std::snprintf(b+n,sizeof b-n,",\"st\":%u,\"pd\":%u",static_cast<unsigned>(lastPhase_[i].load(std::memory_order_relaxed)),
                        static_cast<unsigned>(playDelayMs_[i].load(std::memory_order_relaxed)));
                    const auto& s=shown_[i];const auto sat=s.at.load(std::memory_order_acquire);
                    if(sat&&now>=sat&&now-sat<=150&&n<static_cast<int>(sizeof b)-120)n+=std::snprintf(b+n,sizeof b-n,",\"sx\":%.2f,\"sy\":%.2f,\"sz\":%.2f",
                        static_cast<double>(s.x.load(std::memory_order_relaxed)),static_cast<double>(s.y.load(std::memory_order_relaxed)),static_cast<double>(s.z.load(std::memory_order_relaxed)));}
            }
            if(n<=0||n>=static_cast<int>(sizeof b)-64)continue;
            if(rootFresh)n+=std::snprintf(b+n,sizeof b-n,",\"x\":%.2f,\"y\":%.2f,\"z\":%.2f",static_cast<double>(r.x),static_cast<double>(r.y),static_cast<double>(r.z));
            if(n>=static_cast<int>(sizeof b)-3)continue;b[n++]='}';b[n++]='\n';b[n]=0;
            if(timeline_r42_.size()>4*1024*1024){++timelineDropped;continue;}timeline_r42_.append(b,static_cast<std::size_t>(n));++timelineLines;
        }
    }
    __declspec(noinline) std::string TakeTimeline(){std::string out;out.swap(timeline_r42_);return out;}
    // r41: requests on each copy's base layer (animate_ makes its request synchronously, so a mirrored clip's start is proven).
    std::array<std::atomic<std::uint64_t>,Slots> copyRequests_{};
    const std::atomic<std::uint64_t>* CopyRequestCounter(std::uint64_t spawner,std::uint16_t occurrence){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(m.key&&!m.host&&m.key.spawner==spawner&&m.key.occurrence==occurrence)return &copyRequests_[i];}
        return nullptr;
    }
    // r41 grab guard: the other player's character here (set by the manager) and the melee has-clip check (hub::MeleeClipRva).
    std::atomic<std::uintptr_t> peerActor{};std::atomic<std::uint64_t> meleeClipCalls{},peerGrabRefused{};bool meleeClipHooked_{};
    using MeleeClip=std::uint8_t(__fastcall*)(void*,std::uint64_t,void*,std::uint8_t);inline static MeleeClip meleeClipOriginal_{};
    static std::uint8_t __fastcall MeleeClipHook(void* character,std::uint64_t sid,void* action,std::uint8_t attacker);
    // r32: stealth grabs/kills only on zombies unaware of both players (user rule). P1 polls each original (in combat, or
    // aware of P1 or of P2's character) and sends it to P2; both PCs set it per slot. The infected off-guard test
    // (vtable+0x1740 = 0x4d27c0, what npc-melee-off-guard-stealth? calls) then answers "not off guard" for such a zombie.
    std::array<std::atomic<std::uint8_t>,Slots> enemyAware_{};
    std::array<std::atomic<std::uint64_t>,Slots> humanAwareEpoch_{};
    std::atomic<std::uint64_t> humanAwareRefused_{},humanFrontRefused_{};
    void SetAware(std::uint64_t spawner,std::uint16_t occurrence,bool aware){
        AcquireSRWLockShared(&mapLock_);
        for(unsigned i=0;i<Slots;++i){
            const auto& m=maps_[i];if(!m.key||m.key.spawner!=spawner||m.key.occurrence!=occurrence)continue;
            if(m.human)humanAwareEpoch_[i].store(aware?m.epoch:0,std::memory_order_release);
            else enemyAware_[i].store(aware?1:0,std::memory_order_relaxed);
        }
        ReleaseSRWLockShared(&mapLock_);
    }
    bool RefuseOffGuard(std::uintptr_t actor,std::uintptr_t target,std::uintptr_t localSlot){
        if(!actor)return false;
        const auto who=IdentifyHuman(actor);
        if(!who){
            for(unsigned i=0;i<Slots;++i)if(layers_[i].actor.load(std::memory_order_relaxed)==actor)return enemyAware_[i].load(std::memory_order_relaxed)!=0;
            return false;
        }
        // The native reads the second argument's actor locator and handle. Only change a
        // positive result for this PC's actual player approaching its controlled human copy.
        const auto body=nr_combat_capture::Body(target);std::uintptr_t handle{},resolved{};
        if(!body||nr_combat_capture::Handle(localSlot)!=body||!an::Read(localSlot,handle)
            ||!an::Read(handle+8,resolved)||resolved!=target)return false;
        const auto now=CallbackClock();
        for(unsigned i=0;i<Slots;++i){
            const auto m=At(i);if(!m.key||m.host||m.humanActor!=who)continue;
            if(!Current(i,m,now))return false;
            if(humanAwareEpoch_[i].load(std::memory_order_acquire)==m.epoch){++humanAwareRefused_;return true;}
            pose::NativePose npc{},player{};interaction::align::Frame defender{},attacker{};
            if(!Root(actor,npc)||!Root(target,player)||!interaction::align::YawOf(npc.rotation,defender.yaw))return false;
            std::copy_n(npc.position.begin(),3,defender.pos.begin());std::copy_n(player.position.begin(),3,attacker.pos.begin());
            if(interaction::align::InFrontForStealth(defender,attacker)){++humanFrontRefused_;return true;}
            return false;
        }
        return false;
    }
    std::atomic<std::uint64_t> offGuardCalls{},offGuardTrue{},offGuardRefused{};bool offGuardHooked_{};
    using OffGuard=std::uint8_t(__fastcall*)(void*,void*);inline static OffGuard offGuardOriginal_{};
    static std::uint8_t __fastcall OffGuardHook(void* npc,void* target);
    // r34: animate_ body (0x187d0f0, shared by animate_ and wait-animate_): the settings this PC's scripts pass for its player.
    using AnimateBody=std::uint64_t*(__fastcall*)(std::uint64_t*,std::uint32_t,const std::uint64_t*,void*,std::uint8_t,std::uint64_t*);
    inline static AnimateBody animateBodyOriginal_{};
    static std::uint64_t* __fastcall AnimateBodyHook(std::uint64_t* out,std::uint32_t argc,const std::uint64_t* args,void* context,std::uint8_t flag,std::uint64_t* extra);
    bool InteractingKey(std::uint64_t spawner,std::uint16_t occurrence,Clock now){
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(m.key&&!m.host&&m.key.spawner==spawner&&m.key.occurrence==occurrence)return Interacting(i,now);}
        return false;
    }
    bool Driven(unsigned slot,Clock now)const{const auto at=entries_[slot].streamDrivenAt.load(std::memory_order_relaxed);return at&&now>=at&&now-at<=DrivenMs;}
    void QueueHost(unsigned slot,const Mapping& m,std::uint8_t kind,std::uint8_t flags,std::uint64_t layer,std::uint64_t sid,const std::array<std::uint8_t,probe::ParamsBytes>& params){
        AcquireSRWLockExclusive(&commandLock_);auto& q=hostCommands_[slot];
        if(q.epoch!=m.epoch){q={};q.epoch=m.epoch;}
        if(q.count==q.ring.size()){q.head=(q.head+1)%q.ring.size();--q.count;++commandsOverflow;}
        auto& c=q.ring[(q.head+q.count)%q.ring.size()];c={};++q.count;
        c.r.spawner=m.key.spawner;c.r.occurrence=m.key.occurrence;c.r.sequence=++q.seq;c.r.capturedUs=static_cast<std::uint32_t>(PublishClockUs());
        c.r.kind=kind;c.r.flags=flags;c.r.layer=layer;c.r.sid=sid;if(flags&CommandHasParams)c.r.params=params;
        ReleaseSRWLockExclusive(&commandLock_);++commandsQueued;
    }
    template<class Mac,class Transmit> void SendCommands(Clock now,Mac& mac,Transmit& transmit){
        if(!commandsOn_)return;const auto nowUs=PublishClockUs();
        std::array<CommandRecord,CommandMaxRecords> records{};unsigned n{};nr_appearance::Context context{};bool have{};
        const auto flush=[&]{
            if(!n)return;StateHeader h{context,++commandDatagramSeq_,static_cast<std::uint8_t>(n)};
            auto bytes=EncodeCommands(h,std::span<const CommandRecord>(records.data(),n));const auto sent=n;n=0;if(bytes.empty()){++commandBad;return;}
            const auto signature=mac(std::span<const std::uint8_t>(bytes));bytes.insert(bytes.end(),signature.begin(),signature.end());
            if(transmit(std::span<const std::uint8_t>(bytes))){++commandDatagramsSent;commandRecordsSent+=sent;commandBytesSent+=bytes.size();}else ++sendFailed;
        };
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||!m.host)continue;
            if(!Current(i,m,now)){AcquireSRWLockExclusive(&commandLock_);auto& q=hostCommands_[i];if(q.count){commandsUnsent+=q.count;q.count=0;}ReleaseSRWLockExclusive(&commandLock_);continue;}
            // Every pending command of this enemy, in order, so a later command never overtakes an earlier one.
            std::array<CommandRecord,16> out{};unsigned k{};
            AcquireSRWLockExclusive(&commandLock_);auto& q=hostCommands_[i];
            bool due=false;for(unsigned j=0;j<q.count;++j)if(!q.ring[(q.head+j)%q.ring.size()].sends)due=true;
            if(q.count&&!due&&q.sentUs&&nowUs>=q.sentUs&&nowUs-q.sentUs>=CommandResendUs)due=true;
            if(due&&q.epoch==m.epoch){
                for(unsigned j=0;j<q.count;++j){auto& c=q.ring[(q.head+j)%q.ring.size()];out[k++]=c.r;++c.sends;}
                q.sentUs=nowUs;while(q.count&&q.ring[q.head].sends>=CommandSends){q.head=(q.head+1)%q.ring.size();--q.count;}
            }
            ReleaseSRWLockExclusive(&commandLock_);
            if(!k)continue;
            if(have&&m.key.context!=context)flush();context=m.key.context;have=true;
            for(unsigned j=0;j<k;++j){records[n++]=out[j];if(n==CommandMaxRecords)flush();}
        }
        flush();
    }
    template<class Verify> bool ReceiveCommands(std::span<const std::uint8_t> wire,const nr_appearance::Context& context,bool allowed,Verify&& verify,Clock now,bool host){
        if(!IsCommandDatagram(wire))return false;++commandDatagramsReceived;
        if(wire.size()<CommandHeaderBytes+MacBytes){++commandBad;return true;}
        if(!verify(wire.first(wire.size()-MacBytes),wire.last(MacBytes))){++badMac;return true;}
        StateHeader h{};std::array<CommandRecord,CommandMaxRecords> records{};unsigned n{};
        if(!DecodeCommands(wire.first(wire.size()-MacBytes),h,records,n)){++commandBad;return true;}
        if(!enabled_||!commandsOn_||!allowed||host||h.context!=context){++commandRejected;return true;}
        for(unsigned r=0;r<n;++r){bool found=false;
            for(unsigned i=0;i<Slots;++i){const auto m=At(i);
                if(!m.key||m.host||m.key.context!=context||m.key.spawner!=records[r].spawner||m.key.occurrence!=records[r].occurrence)continue;
                found=true;if(!Current(i,m,now))break;
                AcquireSRWLockExclusive(&commandLock_);auto& q=clientCommands_[i];
                if(q.epoch!=m.epoch){q={};q.epoch=m.epoch;}
                if(!q.window.Accept(records[r].sequence))++commandsRepeated;
                else{if(q.count==q.ring.size()){q.head=(q.head+1)%q.ring.size();--q.count;++commandsExpired;}
                    q.ring[(q.head+q.count)%q.ring.size()]={records[r],now};++q.count;++commandsAccepted;clientPending_[i].store(q.count,std::memory_order_relaxed);}
                ReleaseSRWLockExclusive(&commandLock_);break;}
            if(!found)++commandUnmapped;}
        return true;
    }
    static bool CallFadeSeh(Request4 f,void* layer,void* out,std::uint64_t sid,void* params){__try{f(layer,out,sid,params);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
    void ApplyCommands(unsigned slot,const Mapping& m,Clock now){
        auto& rp=replay_[slot];
        AcquireSRWLockExclusive(&rp.lock);if(rp.epoch!=m.epoch){rp.policy={};rp.echo={};rp.applied={};rp.epoch=m.epoch;localUntil_[slot].store(0,std::memory_order_relaxed);}
        if(rp.policy.Expire(StreamLocomotion(entries_[slot],now),now))++replayTimeouts;ReleaseSRWLockExclusive(&rp.lock);
        // One command at a time (small stack: this runs inside the game's worker jobs).
        for(unsigned guard=0;guard<16&&clientPending_[slot].load(std::memory_order_relaxed);++guard){
            if(!TryAcquireSRWLockExclusive(&commandLock_))return;
            auto& q=clientCommands_[slot];ClientCommand c{};bool have=false;
            if(q.count&&q.epoch==m.epoch){c=q.ring[q.head];q.head=(q.head+1)%q.ring.size();--q.count;have=true;}else q.count=0;
            clientPending_[slot].store(q.count,std::memory_order_relaxed);ReleaseSRWLockExclusive(&commandLock_);
            if(!have)return;
            if(now<c.arrived||now-c.arrived>CommandExpireMs){++commandsExpired;continue;}
            const bool loco=(c.r.flags&CommandLoco)!=0;
            const auto layer=LayerFor(slot,c.r.layer);if(!layer){++commandsNoLayer;continue;}
            // r13: the hit layer bypasses the replay policy (it never changes the base layer's state).
            const bool predicted=c.r.layer==PredictLayerSid;
            if(predicted){AcquireSRWLockShared(&rp.lock);const bool echo=rp.echo.Echo(c.r.sid,now);ReleaseSRWLockShared(&rp.lock);if(echo){++predictedSkips;Log(slot,EvHostHitEcho,c.r.sid,now);continue;}}
            else if(LocalActive(localUntil_[slot].load(std::memory_order_relaxed),now)){++localSkips;Log(slot,EvHostSkippedLocal,c.r.sid,now);continue;}
            else{AcquireSRWLockExclusive(&rp.lock);bool admit=rp.policy.Admit(loco,now);if(admit&&!loco)rp.applied.Note(c.r.sid,now);ReleaseSRWLockExclusive(&rp.lock);
                // r42 unstick: P1's zombie asks for a locomotion state while this free copy still shows a non-movement clip (an end
                // pose, its own spawn jump-down): that request is applied (r41: copies stood in such poses while P1's stream moved them).
                if(!admit&&loco&&Stuck(slot,now)){admit=true;++commandsUnstick;}
                if(!admit){++commandsLocoDropped;Log(slot,EvHostLocoDropped,c.r.sid,now);continue;}}
            alignas(16) std::array<std::uint8_t,probe::ParamsBytes> params=c.r.params;std::uint64_t id{};
            replaying_=true;
            const bool ok=c.r.kind==CommandFade?CallFadeSeh(fadeOriginal_,reinterpret_cast<void*>(layer),&id,c.r.sid,params.data())
                :CallFadeSeh(transitionOriginal_,reinterpret_cast<void*>(layer),&id,c.r.sid,(c.r.flags&CommandHasParams)?params.data():nullptr);
            replaying_=false;
            if(!ok)++commandFaults;else if(loco){++commandsLocoApplied;Log(slot,EvHostLoco,c.r.sid,now);}else if(predicted){++hitApplied;Log(slot,EvHostHit,c.r.sid,now);}
            else{++commandsActionApplied;Log(slot,EvHostAction,c.r.sid,now);}
        }
    }
    // The copy's own request while host-driven: refused per ReplayPolicy (writes the default id).
    // r35 host: P2's character shows P2's own hits and grabs (beats from P2's PC). This PC's zombies' hit reactions on it, and
    // their melee pairing with it while they attack P2 (or P2 is held), are refused like a copy's (r34: hit reactions here kept
    // P2's character from ever playing its struggle, and P2 was shown hit where P2's PC had no hit).
    bool RefusePeer(std::uintptr_t layer,void* out,std::uint64_t sid){
        if(!hub::HitState(sid))return false;
        std::uint64_t playerLayer{};if(players::recorder.book.Find(layer,playerLayer)!=1||playerLayer!=hub::BaseLayer)return false;
        const auto now=CallbackClock();
        const int why=hub::PeerRefusal(sid,now,hub::owner.defendUntil.load(std::memory_order_relaxed),hub::owner.attackUntil.load(std::memory_order_relaxed),
            hub::holdGrab.load(std::memory_order_relaxed));
        if(!why){++hub::log.peerMeleeKept;nr_journal::Line("peer_kept","\"layer\":\"0x%llx\",\"sid\":\"0x%016llx\",\"now\":%llu",
            static_cast<unsigned long long>(layer),static_cast<unsigned long long>(sid),static_cast<unsigned long long>(now));return false;}
        std::uint32_t defaultId{};if(!an::Read(an::game+InvalidRequestRva,defaultId))return false;
        *static_cast<std::uint32_t*>(out)=defaultId;if(why==1)++hub::log.peerHitRefused;else ++hub::log.peerMeleeRefused;
        hub::notes.Add({now,hub::NoteRefused,hub::KindPlayer,0,sid,static_cast<std::uint64_t>(why),{},0,0});
        nr_journal::Line("peer_refused","\"layer\":\"0x%llx\",\"sid\":\"0x%016llx\",\"why\":%d,\"now\":%llu",
            static_cast<unsigned long long>(layer),static_cast<unsigned long long>(sid),why,static_cast<unsigned long long>(now)); // r52
        return true;
    }
    bool Refuse(std::uintptr_t layer,std::uintptr_t caller,void* out,std::uint8_t kind,std::uint64_t sid){
        if(out&&hub::owner.on.load(std::memory_order_relaxed)&&RefusePeer(layer,out,sid))return true; // r35 host, r36 both PCs (the other player's character)
        if(!commandsOn_||!enabled_||replaying_||!out)return false;
        unsigned slot=Slots;if(FindLayer(layer,slot)!=0||slot>=Slots)return false;
        const auto now=CallbackClock();
        const auto actor=layers_[slot].actor.load(std::memory_order_acquire);std::uint64_t id{};const auto m=At(slot);
        if(!m.key||m.host||!an::Read(actor+0xc0,id)||m.appearance.actorId!=id)return false;
        const auto rva=caller>=an::game&&caller-an::game<0x10000000?static_cast<std::uint32_t>(caller-an::game):0u;const bool loco=LocoCaller(rva);
        std::uint64_t layerSid{};an::Read(layer+probe::LayerSid,layerSid);
        auto& rp=replay_[slot];
        if(layerSid==PredictLayerSid){ // r13: the copy's own hit reaction plays at once; remember it to skip the host's echo
            AcquireSRWLockExclusive(&rp.lock);if(rp.epoch!=m.epoch){rp.policy={};rp.echo={};rp.applied={};rp.epoch=m.epoch;}rp.echo.Note(sid,now);ReleaseSRWLockExclusive(&rp.lock);
            ++predictedOwn;Log(slot,EvOwnHit,sid,now);return false;}
        bool refuse=false;
        if(!loco){
            // r14: the copy's own base-layer action is a P2 interaction or its death; play it here unless the
            // host's command for the same state was just applied (same event, already playing).
            AcquireSRWLockExclusive(&rp.lock);if(rp.epoch!=m.epoch){rp.policy={};rp.echo={};rp.applied={};rp.epoch=m.epoch;}
            refuse=rp.applied.EchoWithin(sid,now,DuplicateMs);if(!refuse)rp.policy.active=false;ReleaseSRWLockExclusive(&rp.lock);
            // r28: the copy's own action goes local only while this PC's player fights this copy (MarkInteraction); its own
            // attacks and struggles keep P1's root (r27: copies ran their attacks locally and drifted 2-6 m from P1's zombie).
            if(!refuse){
                if(Interacting(slot,now)){localUntil_[slot].store(now+LocalActionMs,std::memory_order_relaxed);++localOwn;Log(slot,EvOwnLocal,sid,now);}
                else ++ownStreamed;
                return false;}
            ++refusedDuplicate;Log(slot,EvOwnDuplicate,sid,now);
        }else{
            if(LocalActive(localUntil_[slot].load(std::memory_order_relaxed),now)||!Driven(slot,now))return false;
            AcquireSRWLockShared(&rp.lock);refuse=rp.epoch==m.epoch&&rp.policy.RefuseOwn(true);ReleaseSRWLockShared(&rp.lock);
            if(!refuse)return false;Log(slot,EvOwnLocoRefused,sid,now);
        }
        std::uint32_t defaultId{};if(!an::Read(an::game+InvalidRequestRva,defaultId))return false;
        *static_cast<std::uint32_t*>(out)=defaultId;if(loco)++refusedLoco;else ++refusedAction;
        // r12: which code the copy keeps retrying (role "refused" in method6.commands.table).
        if(TryAcquireSRWLockExclusive(&probeLock_)){probe_.Count(probe::RoleRefused,kind,rva,layerSid,sid);ReleaseSRWLockExclusive(&probeLock_);}else ++refusedUnlogged;
        return true;
    }
    std::string CommandStatsJson()const{
        auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
        return std::string("{\"on\":")+(commandsOn_?"true":"false")+",\"queued\":"+n(commandsQueued)+",\"notQueued\":"+n(commandsNotQueued)+",\"controller\":"+n(commandsController)+",\"pointer\":"+n(commandsPointer)
            +",\"overflow\":"+n(commandsOverflow)+",\"unsent\":"+n(commandsUnsent)+",\"datagramsSent\":"+n(commandDatagramsSent)+",\"recordsSent\":"+n(commandRecordsSent)
            +",\"bytesSent\":"+n(commandBytesSent)+",\"bad\":"+n(commandBad)+",\"datagramsReceived\":"+n(commandDatagramsReceived)+",\"rejected\":"+n(commandRejected)
            +",\"unmapped\":"+n(commandUnmapped)+",\"accepted\":"+n(commandsAccepted)+",\"repeated\":"+n(commandsRepeated)+",\"expired\":"+n(commandsExpired)
            +",\"noLayer\":"+n(commandsNoLayer)+",\"actionApplied\":"+n(commandsActionApplied)+",\"locoApplied\":"+n(commandsLocoApplied)+",\"locoDropped\":"+n(commandsLocoDropped)+",\"unstick\":"+n(commandsUnstick)
            +",\"faults\":"+n(commandFaults)+",\"refusedAction\":"+n(refusedAction)+",\"refusedLoco\":"+n(refusedLoco)+",\"replayTimeouts\":"+n(replayTimeouts)+",\"refusedUnlogged\":"+n(refusedUnlogged)+",\"predictedOwn\":"+n(predictedOwn)+",\"predictedSkips\":"+n(predictedSkips)+",\"hitApplied\":"+n(hitApplied)+",\"localOwn\":"+n(localOwn)+",\"localHolds\":"+n(localHolds)+",\"holdFollows\":"+n(holdFollows)+",\"holdFollowFailed\":"+n(holdFollowFailed)+",\"holdFollowStale\":"+n(holdFollowStale)+",\"rejoins\":"+n(rejoins)+",\"initialRootPlacements\":"+n(initialRootPlacements)+",\"rejoinsSkipped\":"+n(rejoinsSkipped)+",\"rejoinsSnapped\":"+n(rejoinsSnapped)+",\"rejoinMaxMm\":"+std::to_string(rejoinMaxMm.load())+",\"localBlends\":"+n(localBlends)+",\"motionVotes\":"+n(motionVotes)+",\"motionSynth\":"+n(motionSynth)+",\"motionSynthSpecies\":"+n(motionSynthSpecies)+",\"motionSynthGlobal\":"+n(motionSynthGlobal)
            +",\"localSkips\":"+n(localSkips)+",\"refusedDuplicate\":"+n(refusedDuplicate)+",\"timelineBusy\":"+n(timelineBusy)+",\"timeline\":"+TimelineJson()+"}";
    }
    static void* __fastcall FadeHook(void* layer,void* out,std::uint64_t sid,void* params);
    static void* __fastcall TransitionHook(void* layer,void* out,std::uint64_t sid,void* params);
    static void* __fastcall ResolvedHook(void* layer,void* out,std::uint64_t sid,void* params,void* extra);
    // Called on the script thread. A mapping alone never disables walking:
    // an exact, current actor must actually have received a recent base pose.
    bool Driving(std::uintptr_t actor,std::uint64_t id,unsigned generation,Clock now){
        if(!enabled_)return false;
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host||m.appearance.actorId!=id)continue;
            auto& e=entries_[i];AcquireSRWLockShared(&e.lock);
            const bool bound=m.human?(e.streamActor.load(std::memory_order_relaxed)==actor&&m.humanActor.generation==generation&&IdentifyHuman(actor)==m.humanActor)
                :(e.binding.actor.actor==actor&&e.binding.actor.generation==generation);
            const bool yes=e.epoch==m.epoch&&bound&&
                ((e.lastAppliedAt&&now>=e.lastAppliedAt&&now-e.lastAppliedAt<=200&&e.targetAt&&now>=e.targetAt&&now-e.targetAt<=HoldMs)||
                 (e.streamDrivenAt.load(std::memory_order_relaxed)&&now>=e.streamDrivenAt.load(std::memory_order_relaxed)&&now-e.streamDrivenAt.load(std::memory_order_relaxed)<=200));
            ReleaseSRWLockShared(&e.lock);return yes&&Current(i,m,now);
        }return false;
    }
    bool Handles(std::uintptr_t actor){
        if(!enabled_)return false;const auto who=IdentifyHuman(actor);
        std::uint64_t id{};if((!who&&!Infected(actor))||!an::Read(actor+0xc0,id))return false;
        unsigned slot=Slots;Mapping m{};
        AcquireSRWLockShared(&mapLock_);
        for(unsigned i=0;i<Slots;++i)if(maps_[i].key&&maps_[i].appearance.actorId==id&&maps_[i].humanActor==who){slot=i;m=maps_[i];break;}
        ReleaseSRWLockShared(&mapLock_);
        if(slot==Slots||!who)return slot!=Slots;
        const auto now=CallbackClock();
        if(!m.host&&nr_replay::DrawingHuman(slot,m.epoch,now)&&(Current(slot,m,now)||HumanVisualMap(slot,m,now))
            &&HasHumanVisualStream(entries_[slot],m,slot,now))return true;
        if(!Current(slot,m,now))return false;
        if(!m.host)return ReplayOwnedHere(slot,now)||Driving(actor,id,who.generation,now);
        auto& e=entries_[slot];const auto nowUs=PublishClockUs();
        AcquireSRWLockShared(&e.motionLock);
        const bool sampled=e.hostRootEpoch==m.epoch&&e.hostRootUs&&nowUs>=e.hostRootUs&&nowUs-e.hostRootUs<=250000;
        ReleaseSRWLockShared(&e.motionLock);return sampled;
    }
    void TestEnable(bool humans=false,bool pirates=false){enabled_=true;humansOn_=humans;piratesOn_=pirates;groundLayout_=humans;}
    // SendPoses calls this on both peers' network workers, including P2 which
    // does not send enemy poses. Never service requests in animation callbacks.
    void Network(Clock now,bool fresh){if(fresh)lastFreshNetworkAt_=now;networkAt_=fresh?now:0;nr_pose_permissions::enemies.Pump(now);}
    // Script thread: only measured appearance matches that also have the
    // existing enemy authority mapping are eligible. Epochs change on removal,
    // relocation, role change or encounter/session replacement.
    std::atomic<std::uint64_t> layoutRefused{}; // r77
    template<class Each> void Map(Each&& each){
        std::array<Mapping,Slots> next{};unsigned count{};
        AcquireSRWLockShared(&an::mutex);const auto context=an::matches.Current();const bool host=an::matches.Host();
        each([&](std::uint64_t id,std::uint64_t spawner,std::uint16_t occurrence){
            if(count==Slots||!context)return;const unsigned before=count;
            for(unsigned i=0;i<an::matches.Size();++i){const auto& s=*an::matches.At(i);
                const auto& a=host?s.source:s.actual;
                if(s.key.context==context&&s.key.spawner==spawner&&s.key.occurrence==occurrence&&s.outcome==nr_appearance::Outcome::Applied&&
                    a.actorId==id&&a.body==nr_appearance::BodyInfected&&nr_appearance::Supported(a.archetype)){
                    // r77: clickers and shamblers pair too; a measured rig outside the stream's layout limits stays unmapped (counted)
                    if(!Layout(a.geometry)){++layoutRefused;break;}
                    next[count++]={s.key,a,0,host};break;
                }
            }
            if(count==before&&humansOn_){
                auto who=humans_.Known(id,CallbackClock());
                const nr_appearance::Key key{context,spawner,occurrence};
                if(!key)return;
                auto humanHandleEntry=who?nr_combat_capture::Ref(who.actor).entry:0;
                if(!humanHandleEntry){
                    // The book may still name an old address after the game retargets its handle.
                    // Resolve the previous handle only while this exact book key, role and generation still match.
                    for(unsigned slot=0;slot<Slots;++slot){
                        const auto old=At(slot);
                        if(!old.human||old.key!=key||old.host!=host||old.humanActor.id!=id||!old.humanHandle||
                           (who&&who.generation!=old.humanActor.generation))continue;
                        const auto live=nr_combat_capture::Resolve({old.humanHandle,{id,old.humanActor.generation}});
                        who=IdentifyHuman(live);
                        if(who)humanHandleEntry=old.humanHandle;
                        break;
                    }
                }
                if(who&&IdentifyHuman(who.actor)==who){
                    nr_appearance::Appearance a{};a.actorId=id;next[count++]={key,a,0,host,true,who,humanHandleEntry};}}
        });
        ReleaseSRWLockShared(&an::mutex);
        AcquireSRWLockExclusive(&mapLock_);
        // Keep stable slots even when the enemy book's iteration order changes.
        std::array<Mapping,Slots> mapped{};
        for(unsigned i=0;i<count;++i){unsigned slot=Slots;
            for(unsigned j=0;j<Slots;++j)if(maps_[j].key==next[i].key&&maps_[j].appearance==next[i].appearance&&maps_[j].host==host&&maps_[j].SameHumanLifetime(next[i])){slot=j;break;}
            if(slot<Slots){next[i].epoch=maps_[slot].epoch;mapped[slot]=next[i];}
        }
        for(unsigned i=0;i<count;++i)if(!next[i].epoch)for(unsigned j=0;j<Slots;++j)if(!mapped[j].key){next[i].epoch=++nextEpoch_;mapped[j]=next[i];
            if(next[i].human){++humanCounters_.mappings;std::uintptr_t vt{};
                if(an::Read(next[i].humanActor.actor,vt)&&vt==an::game+human::PirateVtableRva)++pirateMappings_;}break;}
        // r39: a human slot keeps no infected layer registry from an earlier occupant (Copy/AwareActor/LayerFor read layers_).
        unsigned humans{};for(unsigned j=0;j<Slots;++j)if(mapped[j].human){++humans;auto& l=layers_[j];
            if(maps_[j].epoch!=mapped[j].epoch&&l.actor.load(std::memory_order_relaxed)){l.actor.store(0,std::memory_order_release);for(auto& x:l.layer)x.store(0,std::memory_order_relaxed);
                for(auto& x:l.sid)x.store(0,std::memory_order_relaxed);l.role.store(-1,std::memory_order_relaxed);l.at.store(0,std::memory_order_relaxed);}}
        humanCounters_.mapped=humans;
        for(unsigned j=0;j<Slots;++j){
            const auto epoch=mapped[j].human?mapped[j].epoch:0;
            const bool humanChanged=(maps_[j].human||mapped[j].human)&&nr_replay::humanEpochs[j].exchange(epoch,std::memory_order_acq_rel)!=epoch;
            if(humanChanged||maps_[j].epoch!=mapped[j].epoch){
                nr_replay::Deny(j);nr_replay::Note(j,false);
                interactUntil_[j].store(0);grabUntil_[j].store(0);attackUntil_[j].store(0);localUntil_[j].store(0);replayHold_[j].store(0);
            }
        }
        maps_=mapped;mappedAt_=CallbackClock();mappedCount_=count;ReleaseSRWLockExclusive(&mapLock_);
    }
    void ObserveActor(std::uintptr_t actor,std::uint64_t id){
        if(!enabled_)return;
        if(!Infected(actor)){const auto who=IdentifyHuman(actor);if(who&&who.id==id)for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(m.key&&m.humanActor==who){EnsureHuman(i,m);break;}}
            return;} // r39
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.appearance.actorId!=id)continue;
            auto& e=entries_[i];if(!TryAcquireSRWLockExclusive(&e.lock)){++contention;return;}const Release release{&e.lock};Ensure(e,m);
            const auto previous=e.binding;
            if(!Bind(actor,m,e.binding)){e.permissions.Reset();e.localHint=0;e.modelHint=0;++unbound;}
            else {if(previous.actor.actor!=e.binding.actor.actor||previous.actor.generation!=e.binding.actor.generation||
                previous.instance!=e.binding.instance||previous.resource!=e.binding.resource||previous.locals!=e.binding.locals||previous.models!=e.binding.models)e.permissions.Reset();
                e.localHint.store(e.binding.locals,std::memory_order_release);e.modelHint.store(e.binding.models,std::memory_order_release);}return;
        }
    }
    std::uint64_t Invoke(CopyOut original,void* ctx,void* a2,void* source,unsigned segment,unsigned flags){
        // Every invocation, including passthrough and reentrant jobs, masks an
        // outer scope. Activate only after this exact replica write succeeds.
        modifiers::Scope modifierScope;
        nr_recipe_bridge::Receipt recipeReceipt{};
        if(recipeBefore&&recipeAfter&&recipeBefore(nr_recipe_bridge::Version,ctx,source,segment,flags,&recipeReceipt)){
            modifierScope.Activate(reinterpret_cast<std::uintptr_t>(source),segment);
            const auto answer=original(ctx,a2,source,segment,flags);const auto error=GetLastError();
            recipeAfter(nr_recipe_bridge::Version,&recipeReceipt);SetLastError(error);return answer;
        }
        if(!enabled_||!source||segment>=MaxSegments||!(flags&8))return original(ctx,a2,source,segment,flags);
        std::uintptr_t entries{},lo{},mo{};const auto c=reinterpret_cast<std::uintptr_t>(ctx);
        if(!an::Read(c+0x40,entries)||!an::Read(entries,lo)||!an::Read(entries+8,mo))return original(ctx,a2,source,segment,flags);
#ifdef NR_NATIVE_COMBAT_R1
        std::uint64_t terminalAnswer{};if(terminal::Job(original,ctx,a2,source,segment,flags,lo,mo,terminalAnswer))return terminalAnswer;
#endif
        for(unsigned i=0;i<Slots;++i){auto& e=entries_[i];
            if(!((lo&&lo==e.localHint.load(std::memory_order_acquire))||(mo&&mo==e.modelHint.load(std::memory_order_acquire))))continue;
            const auto preparation=Counter();const auto m=At(i);if(!m.key)continue;++matchedJobs;
            if(!TryAcquireSRWLockExclusive(&e.lock)){++contention;return original(ctx,a2,source,segment,flags);}Release release{&e.lock};
            if(e.epoch!=m.epoch||!e.binding.actor.actor||!((lo==e.binding.locals&&lo)||(mo==e.binding.models&&mo)))continue;
            const auto now=CallbackClock();Job job;
            if(!Current(i,m,now)||!Plan(e.binding,m,c,reinterpret_cast<std::uintptr_t>(source),segment,flags,job)){
                release.Unlock();return original(ctx,a2,source,segment,flags);
            }
            const auto before=GetLastError();
            auto* cycle=segment==0?&BeginCycle(e,c,m,now):FindCycle(e,c);
            bool applied=false;
            if(cycle){if(!m.host){if(segment==0){const auto start=Counter();Select(e,*cycle,m,now);playbackTiming.Add(start);}applied=Apply(e,*cycle,m,job,now);
                if(applied)modifierScope.Activate(reinterpret_cast<std::uintptr_t>(source),segment);}}
            else ++cycleRejected;
            const auto invocationCycle=cycle?cycle->serial:0;
            if(m.host&&cycle)++cycle->inFlight;
            // Never hold an entry lock across the native copy-out callback.
            release.Unlock();prepareTiming.Add(preparation);SetLastError(before);const auto started=Counter();
            const auto answer=original(ctx,a2,source,segment,flags);const auto after=GetLastError();nativeTiming.Add(started);
            // Scratch pointers remain local to this invocation. Revalidate the
            // mapping and buffers after the native callback before reading.
            if(m.host&&TryAcquireSRWLockExclusive(&e.lock)){
                const Release captureRelease{&e.lock};const auto capturedAt=Counter();
                auto* completed=FindCycle(e,c);
                if(completed&&completed->serial==invocationCycle&&e.epoch==m.epoch&&Current(i,m,CallbackClock())&&Live(e.binding,m))
                    {if(completed->inFlight)--completed->inFlight;Capture(e,*completed,m,job,CallbackClock());}
                captureTiming.Add(capturedAt);
            }
            if(!m.host&&applied&&TryAcquireSRWLockExclusive(&e.lock)){
                const Release verifyRelease{&e.lock};const auto startedVerify=Counter();
                const auto* completed=FindCycle(e,c);
                if(completed&&completed->serial==invocationCycle&&e.epoch==m.epoch&&Current(i,m,CallbackClock())&&Live(e.binding,m)){
                    const auto comparison=CompareRows(job.rows,completed->frame.rows.data()+job.first,job.count);
                    if(comparison<0)++rowUnreadable;
                    else {++rowReadbacks;if(comparison){++rowChanges;++changedRowsBySegment[segment];}}
                }
                verifyTiming.Add(startedVerify);
            }
            SetLastError(after);return answer;
        }
        ++unrelatedJobs;return original(ctx,a2,source,segment,flags);
    }
    static std::uint64_t __fastcall Hook(void*,void*,void*,unsigned,unsigned);
    bool Install(bool wanted){
        if(const auto online=GetModuleHandleW(L"NoReturnOnline.asi")){
            recipeBefore=reinterpret_cast<nr_recipe_bridge::Before>(GetProcAddress(online,"NoReturnRecipeBeforePublication"));
            recipeAfter=reinterpret_cast<nr_recipe_bridge::After>(GetProcAddress(online,"NoReturnRecipeAfterPublication"));
        }
        if(!wanted&&!(recipeBefore&&recipeAfter))return true;
        std::array<unsigned char,96> code{};if(!an::Read(an::game+0x1699bd0,code.data(),code.size())||an::Hash(code.data(),code.size())!=0x2ee98b21d70a7495ULL)return false;
        if(MH_CreateHook(reinterpret_cast<void*>(an::game+0x1699bd0),reinterpret_cast<void*>(&Hook),reinterpret_cast<void**>(&original_))!=MH_OK)return false;
        if(!modifiers::Install(an::game)){MH_RemoveHook(reinterpret_cast<void*>(an::game+0x1699bd0));return false;}
        if(wanted){std::array<unsigned char,40> head{};
            if(!an::Read(an::game+NpcProducerRva,head.data(),head.size())||Fnv(head.data(),head.size())!=NpcProducerFnv40||
               MH_CreateHook(reinterpret_cast<void*>(an::game+NpcProducerRva),reinterpret_cast<void*>(&ProducerHook),reinterpret_cast<void**>(&producerOriginal_))!=MH_OK){
                MH_RemoveHook(reinterpret_cast<void*>(an::game+0x1699bd0));return false;}
            // r7 observer: optional; a mismatch only skips it.
            std::array<unsigned char,40> stub{};
            if(an::Read(an::game+LocationStubRva,stub.data(),stub.size())&&Fnv(stub.data(),stub.size())==LocationStubFnv40)
                MH_CreateHook(reinterpret_cast<void*>(an::game+LocationStubRva),reinterpret_cast<void*>(&LocationHook),reinterpret_cast<void**>(&locationOriginal_));
            HMODULE self{};if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&LocationHook),&self)&&self){
                const auto base=reinterpret_cast<std::uintptr_t>(self);const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
                const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);ownBase_=base;ownEnd_=base+nt->OptionalHeader.SizeOfImage;}
            // r10 stage-B0 observer: optional; a pin mismatch only skips that hook.
            auto optional=[](std::uintptr_t rva,std::uint64_t pin,void* detour,void** original){std::array<unsigned char,40> h{};
                return an::Read(an::game+rva,h.data(),h.size())&&Fnv(h.data(),h.size())==pin&&MH_CreateHook(reinterpret_cast<void*>(an::game+rva),detour,original)==MH_OK;};
            fadeHooked_=optional(probe::FadeRva,probe::FadeFnv40,reinterpret_cast<void*>(&FadeHook),reinterpret_cast<void**>(&fadeOriginal_));
            transitionHooked_=optional(probe::TransitionRva,probe::TransitionFnv40,reinterpret_cast<void*>(&TransitionHook),reinterpret_cast<void**>(&transitionOriginal_));
            resolvedHooked_=optional(probe::ResolvedRva,probe::ResolvedFnv40,reinterpret_cast<void*>(&ResolvedHook),reinterpret_cast<void**>(&resolvedOriginal_));
            // r32: infected off-guard test (optional; a pin mismatch only leaves stealth as the game decides it).
            offGuardHooked_=optional(0x4d27c0,0x9aba3586a46c8a06ULL,reinterpret_cast<void*>(&OffGuardHook),reinterpret_cast<void**>(&offGuardOriginal_));
            // r41 grab guard (optional; a pin mismatch leaves grabs as the game decides them).
            meleeClipHooked_=optional(hub::MeleeClipRva,hub::MeleeClipPin,reinterpret_cast<void*>(&MeleeClipHook),reinterpret_cast<void**>(&meleeClipOriginal_));
            hub::log.bodyHooked=optional(hub::BodyRva,hub::BodyPin,reinterpret_cast<void*>(&AnimateBodyHook),reinterpret_cast<void**>(&animateBodyOriginal_));} // r34
        readRoot=reinterpret_cast<ReadRoot>(an::game+0x133db30);writeRoot=reinterpret_cast<WriteRoot>(an::game+0x1dc93c0);
        humansOn_=wanted&&humansWanted_&&locationOriginal_!=nullptr&&human::VtableLooksRight(an::game,[](std::uintptr_t a,std::uintptr_t& v){return an::Read(a,v);}); // r39
        groundLayout_=humansOn_&&human::GroundLayout(an::game,[](auto at,auto& value){return an::Read(at,value);});
        piratesOn_=humansOn_&&human::PirateLayout(an::game,[](auto at,auto& value){return an::Read(at,value);});
        enabled_=wanted;return true;
    }
    template<class Mac,class Transmit> void Send(Clock now,Mac&& mac,Transmit&& transmit){
        if(!enabled_||!networkAt_)return;
        SendState(now,mac,transmit);SendCommands(now,mac,transmit);SendInteractions(now,mac,transmit);
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host||!Current(i,m,now))continue;
            auto& n=Net(i,m);if(!n.ack.sequence)continue;pose::Out out;PutHeader(out,n.ack);
            const auto signature=mac(std::span<const std::uint8_t>(out.bytes));out.bytes.insert(out.bytes.end(),signature.begin(),signature.end());
            if(transmit(std::span<const std::uint8_t>(out.bytes))){++ackSent;n.ack={};}else ++sendFailed;
        }
        const auto elapsed=budgetAt_&&now>=budgetAt_?(std::min)(now-budgetAt_,1000ULL):0;budgetAt_=now;
        credit_=(std::min)(credit_+elapsed*1572864/1000,38400ULL);
        unsigned idle{},packets{};
        while(packets<32&&credit_>=DatagramBytes&&idle<Slots){
            const unsigned i=cursor_++%Slots;const auto m=At(i);auto& p=pending_[i];
            if(!m.key||!m.host||!Current(i,m,now)){p.bytes.clear();++idle;continue;}
            if(p.mapping.epoch!=m.epoch||(p.started&&now-p.started>400)){if(!p.bytes.empty())++dropped;p.bytes.clear();}
            if(p.bytes.empty()){
                bool capturedFrame=false;
                auto& e=entries_[i];if(!TryAcquireSRWLockExclusive(&e.lock)){++idle;continue;}
                if(e.epoch==m.epoch)PublishReady(e,m,now);
                if(e.epoch==m.epoch&&e.published.sequence&&e.published.sequence!=e.sentSequence&&now>=e.publishedAt&&now-e.publishedAt<500){
                    encoding_=e.published;p.sequence=e.published.sequence;e.sentSequence=p.sequence;p.mapping=m;p.index=0;p.started=now;capturedFrame=true;
                }
                ReleaseSRWLockExclusive(&e.lock);
                if(capturedFrame){const auto started=Counter();p.bytes=codec_.Pack(Net(i,m).frames,p.sequence,Encode(encoding_),MaxDecodedBytes,now);encodeTiming.Add(started);}
            }
            if(p.bytes.empty()){++idle;continue;}idle=0;
            Header h{m.key,p.sequence,static_cast<std::uint32_t>(p.bytes.size()),0,static_cast<std::uint8_t>(p.index),static_cast<std::uint8_t>((p.bytes.size()+ChunkBytes-1)/ChunkBytes)};
            const auto at=p.index*ChunkBytes;h.chunk=static_cast<std::uint16_t>((std::min)(static_cast<std::size_t>(ChunkBytes),p.bytes.size()-at));
            pose::Out out;out.bytes.reserve(DatagramBytes);PutHeader(out,h);out.bytes.insert(out.bytes.end(),p.bytes.begin()+at,p.bytes.begin()+at+h.chunk);
            const auto signature=mac(std::span<const std::uint8_t>(out.bytes));out.bytes.insert(out.bytes.end(),signature.begin(),signature.end());
            ++packets;if(!transmit(std::span<const std::uint8_t>(out.bytes))){++sendFailed;break;}
            credit_-=out.bytes.size();++sent;bytesSent+=out.bytes.size();
            if(++p.index==h.count)p.bytes.clear();
        }
        SendReplay(now,mac,transmit); // r44 enemy AnimCmdList replay (own rate, own datagrams)
    }
    // r68 EnemySendEveryFrame: the Join loop's idle wait, just after P1's infected published their animation lists this frame.
    template<class Mac,class Transmit> void SendFast(Clock now,Mac&& mac,Transmit&& transmit){
        if(!enabled_||!networkAt_)return;++fastPasses;
        const auto before=stateDatagramsSent.load(std::memory_order_relaxed)+nr_replay::counters.txDatagrams.load(std::memory_order_relaxed);
        SendState(now,mac,transmit);SendReplay(now,mac,transmit);
        if(stateDatagramsSent.load(std::memory_order_relaxed)+nr_replay::counters.txDatagrams.load(std::memory_order_relaxed)!=before)++fastSends;
    }
    // ---- r44 enemy AnimCmdList replay (anim_replay.hpp)
    std::uint32_t replayDatagramSeq_{};
    template<class Mac,class Transmit> void SendReplay(Clock now,Mac& mac,Transmit& transmit){
        if(!nr_replay::on.load(std::memory_order_relaxed))return;
        const auto nowUs=PublishClockUs();pose::Out o;unsigned count=0;std::size_t countAt=0;nr_appearance::Context context{};
        std::vector<std::uint8_t> payload;payload.reserve(1024);
        const auto flush=[&]{
            if(!count)return;o.bytes[countAt]=static_cast<std::uint8_t>(count);
            const auto signature=mac(std::span<const std::uint8_t>(o.bytes));o.bytes.insert(o.bytes.end(),signature.begin(),signature.end());
            if(transmit(std::span<const std::uint8_t>(o.bytes))){++nr_replay::counters.txDatagrams;nr_replay::counters.txBytes+=o.bytes.size();}else ++nr_replay::counters.txSendFailed;
            o.bytes.clear();count=0;};
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||!m.host||!Current(i,m,now))continue;
            if(m.human&&!nr_replay::humans.load(std::memory_order_relaxed))continue;
            std::uint32_t seq{},us{};if(!nr_replay::NextPayload(i,m.key.spawner,m.key.occurrence,nowUs,payload,seq,us,m.human?m.epoch:0))continue;
            if(!payload.empty()&&payload.front()==nr_replay::human::Frame&&ReplayHeaderBytes+ReplayRecordBytes+payload.size()+MacBytes>DatagramBytes){
                auto packed=humanPacking_.Pack(payload,nr_player_replay::MaxPlayerPayload);
                if(!packed.empty()&&ReplayHeaderBytes+ReplayRecordBytes+packed.size()+MacBytes<=DatagramBytes){payload.swap(packed);}
                else{payload.assign(1,nr_replay::human::Native);nr_replay::tx[i].sinceChange=0;++nr_replay::humanNativeSent;++nr_replay::counters.tooLong;}}
            const auto record=ReplayRecordBytes+payload.size();
            if(ReplayHeaderBytes+record+MacBytes>DatagramBytes){++nr_replay::counters.tooLong;continue;}
            if(count&&(m.key.context!=context||o.bytes.size()+record+MacBytes>DatagramBytes||count==255))flush();
            if(!count){context=m.key.context;PutReplayHeader(o,context,++replayDatagramSeq_);countAt=o.bytes.size()-1;}
            o.Put(m.key.spawner,8);o.Put(m.key.occurrence,2);o.Put(seq,4);o.Put(us,4);o.Put(payload.size(),2);
            o.bytes.insert(o.bytes.end(),payload.begin(),payload.end());++count;}
        flush();
    }
    template<class Verify> bool ReceiveReplay(std::span<const std::uint8_t> wire,const nr_appearance::Context& context,bool allowed,Verify&& verify,Clock now,bool host){
        if(!IsReplayDatagram(wire))return false;++nr_replay::counters.rxDatagrams;
        if(wire.size()<ReplayHeaderBytes+MacBytes||wire.size()>DatagramBytes){++nr_replay::counters.rxBad;return true;}
        if(!verify(wire.first(wire.size()-MacBytes),wire.last(MacBytes))){++nr_replay::counters.rxMac;return true;}
        if(!enabled_||!allowed||host||!nr_replay::on.load(std::memory_order_relaxed)){++nr_replay::counters.rxContext;return true;}
        pose::In in{wire.first(wire.size()-MacBytes)};nr_appearance::Context c{};std::uint32_t datagram{};unsigned count{};
        if(!ReadReplayHeader(in,c,datagram,count)){++nr_replay::counters.rxBad;return true;}
        if(c!=context){++nr_replay::counters.rxContext;return true;}
        for(unsigned r=0;r<count;++r){
            const auto spawner=in.Get(8);const auto occurrence=static_cast<std::uint16_t>(in.Get(2));const auto seq=static_cast<std::uint32_t>(in.Get(4));
            const auto us=static_cast<std::uint32_t>(in.Get(4));const auto length=static_cast<std::size_t>(in.Get(2));
            if(!in.ok||length>in.bytes.size()-in.at){++nr_replay::counters.rxBad;return true;}
            const auto* payload=in.bytes.data()+in.at;in.at+=length;++nr_replay::counters.rxRecords;
            const nr_appearance::Key key{c,spawner,occurrence};unsigned index=Slots;std::uint64_t mappingEpoch{},humanEpoch{};
            for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(m.key==key&&!m.host){
                if((Current(i,m,now)||HumanVisualMap(i,m,now))&&(!m.human||nr_replay::humans.load(std::memory_order_relaxed))){index=i;mappingEpoch=m.epoch;humanEpoch=m.human?m.epoch:0;}break;}}
            // r67 recorder: path 0 stored, 1 refused by the store, 2 no mapping, 3 no stream clock, 4 undecodable; a = list time
            const auto note=[&](std::uint8_t path,std::int64_t t){if(nr_player_frames::EnemiesOn())nr_player_frames::Event(nr_player_frames::EnemyRx,path,0,t,
                nr_player_frames::EnemyId(index<Slots?index:0xff,humanEpoch!=0,spawner),static_cast<std::int32_t>(seq),static_cast<std::int32_t>(length),static_cast<std::int32_t>(occurrence));};
            if(index==Slots){++nr_replay::counters.rxNoMapping;note(2,0);continue;}
            auto& e=entries_[index];std::int64_t t{};AcquireSRWLockShared(&e.streamLock);const bool clock=e.streamEpoch==mappingEpoch&&e.stream.Unwrap(us,t);ReleaseSRWLockShared(&e.streamLock);
            if(!clock){++nr_replay::counters.rxNoClock;note(3,0);continue;}
            std::span<const std::uint8_t> decoded(payload,length);
            if(!nr_player_replay::Expand(decoded,humanPacking_,humanUnpacked_)){++nr_replay::counters.rxInvalid;note(4,t);continue;}
            const bool stored=nr_replay::Store(index,spawner,occurrence,seq,t,decoded.data(),decoded.size(),humanEpoch);
            if(stored&&humanEpoch){
                AcquireSRWLockExclusive(&e.streamLock);
                if(e.streamEpoch==humanEpoch){
                    e.humanListAt=!decoded.empty()&&decoded.front()==nr_replay::human::Frame?now:0;
                    e.humanListRevision=nr_replay::streamRevision[index].load();
                }
                ReleaseSRWLockExclusive(&e.streamLock);
            }
            note(stored?0:1,t);}
        if(in.at!=in.bytes.size())++nr_replay::counters.rxBad;
        return true;
    }
    // P2's own interactions and confirmed grabs take visual control. The ordinary attack timer belongs to hit detection.
    bool ReplayOwnedHere(unsigned slot,Clock now)const{
        const auto on=[&](const std::atomic<Clock>& a){const auto u=a.load(std::memory_order_relaxed);return u&&now<u;};
        return on(interactUntil_[slot])||on(grabUntil_[slot]);
    }
    // Both the mover and RefreshReplay may permit the host list while P2 evaluates an ordinary attack locally.
    bool ReplayPermit(unsigned slot,std::uintptr_t actor,Entry& e,bool human,Clock now,std::uint64_t epoch=0){ // r68: true = permitted
        if(!nr_replay::on.load(std::memory_order_relaxed))return false;
        if(ReplayOwnedHere(slot,now)){nr_replay::Deny(slot);return false;}
        RootClock clock{};AcquireSRWLockShared(&e.streamLock);
        const bool current=e.streamEpoch==epoch;
        if(current)clock=e.stream.PlaybackClock();
        ReleaseSRWLockShared(&e.streamLock);
        if(!current){nr_replay::Deny(slot);return false;}
        // A late root can use this binding's last good pose until its bounded hold expires.
        if(!clock.Presented(PublishClockUs()))return false;
        nr_replay::Permit(slot,actor,clock.offset,human,now,human?epoch:0,clock,epoch);
        if(ReplayOwnedHere(slot,now)){nr_replay::Deny(slot);return false;}
        return true;
    }
    // r45, Join loop (~20 ms): permission no longer depends on mover calls (r44 play 1: replay drew ~20 % of copy frames).
    // A mapped copy that P1's stream drove in the last 2 s (or that mirrors a P1 action now), still the same live actor, and
    // not owned here keeps its permission; its census slot stays fresh too.
    // r68: a local window the mover kept on P1's stream counts as driven, and so does ReleaseGraceMs after P2 owned the copy
    // (r67: the not-driven deny after P2's melee bumped the stream revision and skipped P1's lists for 140-340 ms); an
    // infected copy whose mover ran in the last MoveGraceMs is not denied for its old address (moved in memory, r67: 3 denies).
    static constexpr Clock ReplayDrivenMs=2000,ReleaseGraceMs=500,MoveGraceMs=250;
    // r67 recorder: replay permission changes per enemy copy (1 permit, 2 deny) with why (flags: 1 not current, 2 no actor,
    // 4 not driven by the stream, 8 wrong id or removed, 16 wrong human; r68: 32 P2 owns it).
    std::array<std::uint8_t,Slots> permitState_{};
    void NotePermit(unsigned i,const Mapping& m,std::uint8_t state,std::uint16_t why){
        if(permitState_[i]==state)return;permitState_[i]=state;
        if(nr_player_frames::EnemiesOn())nr_player_frames::Event(nr_player_frames::EnemyPermit,state,why,0,nr_player_frames::EnemyId(i,m.human,m.key.spawner),
            static_cast<std::int32_t>(m.key.occurrence));
    }
    void RefreshReplay(Clock now){
        if(!nr_replay::on.load(std::memory_order_relaxed))return;
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(!m.key||m.host){permitState_[i]=0;continue;}
            if(ReplayOwnedHere(i,now)){nr_replay::Deny(i);NotePermit(i,m,2,32);continue;}
            auto& e=entries_[i];
            const bool current=Current(i,m,now);
            const bool visual=(current||HumanVisualMap(i,m,now))&&HasHumanVisualStream(e,m,i,now);
            if(!current&&!visual){nr_replay::Deny(i);NotePermit(i,m,2,1);continue;}
            auto actor=layers_[i].actor.load(std::memory_order_acquire);if(!actor)actor=e.streamActor.load(std::memory_order_relaxed);
            if(visual)actor=m.humanHandle?nr_combat_capture::Resolve({m.humanHandle,{m.humanActor.id,m.humanActor.generation}}):m.humanActor.actor;
            if(!m.human){
                AcquireSRWLockShared(&e.motionLock);
                const auto ref=e.infectedRefEpoch==m.epoch?e.infectedRef:nr_combat_capture::ActorRef{};
                ReleaseSRWLockShared(&e.motionLock);
                if(ref.entry){
                    const auto live=nr_combat_capture::Resolve(ref);
                    if(!live){
                        const auto seen=e.moverSeenAt.load();
                        if(seen&&now>=seen&&now-seen<=MoveGraceMs){++moveGraceSkips;continue;}
                        nr_replay::Deny(i);NotePermit(i,m,2,8);continue;
                    }
                    actor=live;
                }
            }
            auto drivenAt=e.streamDrivenAt.load(std::memory_order_relaxed);
            const bool moverKept=e.followEpoch.load(std::memory_order_relaxed)==m.epoch; // r68
            if(moverKept){const auto f=e.moverFollowAt.load(std::memory_order_relaxed);if(f>drivenAt&&f<=now)drivenAt=f;}
            const auto owned=moverKept?e.ownedAt.load(std::memory_order_relaxed):0;const bool released=owned&&now>=owned&&now-owned<=ReleaseGraceMs;
            const auto hold=replayHold_[i].load(std::memory_order_relaxed);const bool mirroring=hold&&now<hold;
            if(!actor||(!visual&&!mirroring&&!released&&(!drivenAt||now<drivenAt||now-drivenAt>ReplayDrivenMs))){nr_replay::Deny(i);NotePermit(i,m,2,actor?4:2);continue;}
            std::uint64_t id{};unsigned char flags{};
            if(!an::Read(actor+0xc0,id)||id!=m.appearance.actorId||!an::Read(actor+0xc,flags)||(flags&1)){
                const auto seen=e.moverSeenAt.load(std::memory_order_relaxed);
                if((!m.human||(m.humanHandle&&nr_combat_capture::Resolve({m.humanHandle,{m.humanActor.id,m.humanActor.generation}})))&&e.moverEpoch.load(std::memory_order_relaxed)==m.epoch&&seen&&now>=seen&&now-seen<=MoveGraceMs){++moveGraceSkips;continue;}
                nr_replay::Deny(i);NotePermit(i,m,2,8);continue;}
            if(m.human&&IdentifyHuman(actor)!=m.humanActor){nr_replay::Deny(i);NotePermit(i,m,2,16);continue;}
            if(ReplayPermit(i,actor,e,m.human,now,m.epoch))NotePermit(i,m,1,0); // r67 noted a permit the clock refused
            else if(ReplayOwnedHere(i,now))NotePermit(i,m,2,32);
            nr_census::Note(i,0,actor,m.key.spawner,m.key.occurrence,m.human,now,m.human?m.epoch:0,m.humanActor.generation);}
    }
    template<class Verify> bool Receive(std::span<const std::uint8_t> wire,const nr_appearance::Context& context,bool allowed,Verify&& verify,Clock now,bool host=false){
        if(!IsDatagram(wire))return false;++received;Header h;
        if(!ReadHeader(wire,h)){++badWire;return true;}
        if(!verify(wire.first(wire.size()-MacBytes),wire.last(MacBytes))){++badMac;return true;}
        if(!enabled_||!allowed||h.key.context!=context||h.ack!=host){++contextRejected;++badLink;return true;}
        if(receiveContext_!=context){assembler_.Reset();receiveContext_=context;}
        unsigned index=Slots;Mapping mapping;bool known=false;
        for(unsigned i=0;i<Slots;++i){const auto m=At(i);if(m.key==h.key&&m.host==host){known=true;if(Current(i,m,now)){index=i;mapping=m;}break;}}
        if(index==Slots){if(known)++mappingStale;else ++noMapping;++badLink;return true;}
        auto& network=Net(index,mapping);
        if(h.ack){if(network.frames.Ack(h.sequence,h.total,now))++codec_.acks;else ++ackRejected;return true;}
        const auto bytes=assembler_.Add(h,wire.subspan(HeaderBytes,h.chunk),now);if(bytes.empty())return true;
        const auto started=Counter();decoded_.key=h.key;decoded_.sequence=h.sequence;
        const auto decoded=codec_.Unpack(network.frames,bytes,MaxDecodedBytes,unpacked_)&&Decode(unpacked_,decoded_);decodeTiming.Add(started);
        if(!decoded||decoded_.geometry!=mapping.appearance.geometry||decoded_.look!=mapping.appearance.look.look||decoded_.archetype!=mapping.appearance.archetype){++badWire;return true;}
        const auto prepareStarted=Counter();playback::Prepare(decoded_,prepared_);preparePoseTiming.Add(prepareStarted);
        network.frames.Remember(h.sequence,unpacked_,false);network.ack={h.key,h.sequence,nr_pose_transport::Crc(unpacked_),0,0,0,true};
        auto& e=entries_[index];AcquireSRWLockExclusive(&e.lock);Ensure(e,mapping);
        if(!e.incoming.sequence||decoded_.sequence>e.incoming.sequence){e.incoming=decoded_;e.incomingAt=now;e.playback.Push(prepared_,now,PublishClockUs());++completeFrames;}
        ReleaseSRWLockExclusive(&e.lock);receiveTiming.Add(started);return true;
    }
    std::string Json()const{
        std::string changed;for(const auto& v:changedRowsBySegment){if(!changed.empty())changed+=',';changed+=std::to_string(v.load());}
        std::string rb;for(const auto& v:rootErrorBuckets){if(!rb.empty())rb+=',';rb+=std::to_string(v.load());}
        std::string cs,ws,ms,pm;for(unsigned i=0;i<MaxSegments;++i){if(i){cs+=',';ws+=',';ms+=',';}cs+=std::to_string(captures[i].load());ws+=std::to_string(writes[i].load());ms+=std::to_string(missingSegments[i].load());}
        for(unsigned i=0;i<publishedMasks.size();++i)if(publishedMasks[i]){if(!pm.empty())pm+=',';pm+="\""+std::to_string(i)+"\":"+std::to_string(publishedMasks[i].load());}
        const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
        return "{\"method6\":{\"stateFramesPublished\":"+n(stateFramesPublished)+",\"fullFramesPublished\":"+n(fullFramesPublished)
            +",\"stateApplied\":"+n(stateApplied)+",\"fullApplied\":"+n(fullApplied)+",\"producerCalls\":"+n(producerCalls)
            +",\"producerUnmatched\":"+n(producerUnmatched)+",\"hostStateStored\":"+n(hostStateStored)+",\"hostStateInvalid\":"+n(hostStateInvalid)
            +",\"injected\":"+n(injected)+",\"injectedMoving\":"+n(injectedMoving)+",\"injectNoState\":"+n(injectNoState)
            +",\"injectStale\":"+n(injectStale)+",\"injectFault\":"+n(injectFault)+",\"keysApplied\":"+n(keysApplied)+",\"humans\":"+HumanJson()
            +",\"stream\":"+StreamJson()+",\"movers\":"+MoverJson()+",\"commands\":"+CommandJson()+",\"actions\":"+CommandStatsJson()+",\"interactions\":"+interaction::log.Json()+",\"conform\":"+ConformJson()+",\"enemyActions\":"+enemy_actions::log.Json()+",\"interactionWire\":"+InteractionWireJson()+",\"stateSoftRoots\":"+n(stateSoftRoots)+",\"stateHardRoots\":"+n(stateHardRoots)+",\"stateRootErrorBuckets\":["
            +n(stateRootErrorBuckets[0])+","+n(stateRootErrorBuckets[1])+","+n(stateRootErrorBuckets[2])+","+n(stateRootErrorBuckets[3])+","+n(stateRootErrorBuckets[4])+","+n(stateRootErrorBuckets[5])+"]}"
            +",\"playback\":\"buffered_affine_same_cycle\",\"playbackEvaluations\":"+std::to_string(playbackEvaluations.load())+
            ",\"playbackInterpolated\":"+std::to_string(playbackInterpolated.load())+",\"playbackHeld\":"+std::to_string(playbackHeld.load())+
            ",\"playbackSupersededJobs\":"+std::to_string(playbackSupersededJobs.load())+
            ",\"playbackBoundaries\":"+std::to_string(playbackBoundaries.load())+",\"playbackBufferMs\":"+std::to_string(playbackBufferMs.load())+",\"playbackTiming\":"+playbackTiming.Json()+
            ",\"preparePoseTiming\":"+preparePoseTiming.Json()+",\"ackSent\":"+std::to_string(ackSent.load())+",\"ackRejected\":"+std::to_string(ackRejected.load())+
            ",\"modifierReplay\":"+modifiers::Json()+",\"rowReadbacks\":"+std::to_string(rowReadbacks.load())+
            ",\"rowChanges\":"+std::to_string(rowChanges.load())+",\"rowUnreadable\":"+std::to_string(rowUnreadable.load())+
            ",\"changedRowsBySegment\":["+changed+"],\"verifyTiming\":"+verifyTiming.Json()+
            ",\"publishClock\":\"qpc_us\",\"rootErrorMm\":"+std::to_string(rootErrorMm.load())+",\"maxRootErrorMm\":"+std::to_string(maxRootErrorMm.load())+
            ",\"rootErrorBuckets\":["+rb+"],\"permissionMode\":\"worker_queries\",\"permissionWorker\":"+nr_pose_permissions::enemies.Json()+
            ",\"permissionDeferred\":"+std::to_string(permissionDeferred.load())+",\"rootReads\":"+std::to_string(rootReads.load())+
            ",\"postAnimationRoots\":"+n(finalRoots)+",\"postAnimationWrites\":"+n(finalRootWrites)+",\"postAnimationMisses\":"+n(finalRootMisses)+
            ",\"postAnimationErrorMmTotal\":"+n(finalRootErrorMm)+",\"staleMoverAliases\":"+n(staleMoverAliases)+
            ",\"rootCorrections\":"+std::to_string(rootCorrections.load())+",\"heldRootCorrections\":"+std::to_string(heldRootCorrections.load())+
            ",\"rootUnchanged\":"+std::to_string(rootUnchanged.load())+",\"noMapping\":"+std::to_string(noMapping.load())+
            ",\"mappingStale\":"+std::to_string(mappingStale.load())+",\"contextRejected\":"+std::to_string(contextRejected.load())+
            ",\"assembly\":"+assembler_.Json()+",\"enabled\":"+std::string(enabled_?"true":"false")+",\"mapped\":"+std::to_string(mappedCount_.load())+
            ",\"captured\":"+std::to_string(captured.load())+",\"completeFrames\":"+std::to_string(completeFrames.load())+
            ",\"sentDatagrams\":"+std::to_string(sent.load())+",\"bytesSent\":"+std::to_string(bytesSent.load())+
            ",\"received\":"+std::to_string(received.load())+",\"invalid\":"+std::to_string(invalid.load())+",\"unbound\":"+std::to_string(unbound.load())+
            ",\"contention\":"+std::to_string(contention.load())+",\"stale\":"+std::to_string(stale.load())+
            ",\"badWire\":"+std::to_string(badWire.load())+",\"badMac\":"+std::to_string(badMac.load())+",\"badLink\":"+std::to_string(badLink.load())+
            ",\"dropped\":"+std::to_string(dropped.load())+",\"sendFailed\":"+std::to_string(sendFailed.load())+
            ",\"matchedJobs\":"+std::to_string(matchedJobs.load())+",\"unrelatedJobs\":"+std::to_string(unrelatedJobs.load())+",\"cycleRejected\":"+std::to_string(cycleRejected.load())+
            ",\"timings\":{\"root\":"+rootTiming.Json()+",\"apply\":"+applyTiming.Json()+",\"native\":"+nativeTiming.Json()+",\"capture\":"+captureTiming.Json()+",\"receive\":"+receiveTiming.Json()+",\"prepare\":"+prepareTiming.Json()+",\"decode\":"+decodeTiming.Json()+",\"permissions\":"+permissionTiming.Json()+",\"encode\":"+encodeTiming.Json()+"}"+
            ",\"compression\":"+codec_.Json()+",\"permissionQueries\":"+std::to_string(permissionQueries.load())+",\"permissionHits\":"+std::to_string(permissionHits.load())+
            ",\"lateSegments\":"+std::to_string(lateSegments.load())+",\"missingSegments\":["+ms+"],\"publishedMasks\":{"+pm+"}"+
            ",\"segmentCaptures\":["+cs+"],\"segmentWrites\":["+ws+"]}";
    }
};
inline Sync sync;
inline std::uint64_t __fastcall Sync::Hook(void* ctx,void* a2,void* source,unsigned segment,unsigned flags){return sync.Invoke(original_,ctx,a2,source,segment,flags);}
inline void* __fastcall Sync::FadeHook(void* layer,void* out,std::uint64_t sid,void* params){
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    {bool refused=false;try{refused=sync.Refuse(reinterpret_cast<std::uintptr_t>(layer),caller,out,probe::KindFade,sid);}catch(...){}if(refused)return out;}
    auto* result=fadeOriginal_(layer,out,sid,params);const auto error=GetLastError();
    try{sync.RequestAfter(probe::KindFade,reinterpret_cast<std::uintptr_t>(layer),sid,reinterpret_cast<std::uintptr_t>(params),reinterpret_cast<std::uintptr_t>(out),caller);}catch(...){}
    SetLastError(error);return result;
}
inline void* __fastcall Sync::TransitionHook(void* layer,void* out,std::uint64_t sid,void* params){
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    {bool refused=false;try{refused=sync.Refuse(reinterpret_cast<std::uintptr_t>(layer),caller,out,probe::KindTransition,sid);}catch(...){}if(refused)return out;}
    auto* result=transitionOriginal_(layer,out,sid,params);const auto error=GetLastError();
    try{sync.RequestAfter(probe::KindTransition,reinterpret_cast<std::uintptr_t>(layer),sid,reinterpret_cast<std::uintptr_t>(params),reinterpret_cast<std::uintptr_t>(out),caller);}catch(...){}
    SetLastError(error);return result;
}
inline void* __fastcall Sync::ResolvedHook(void* layer,void* out,std::uint64_t sid,void* params,void* extra){
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    {bool refused=false;try{refused=sync.Refuse(reinterpret_cast<std::uintptr_t>(layer),caller,out,probe::KindResolved,sid);}catch(...){}if(refused)return out;}
    auto* result=resolvedOriginal_(layer,out,sid,params,extra);const auto error=GetLastError();
    try{sync.RequestAfter(probe::KindResolved,reinterpret_cast<std::uintptr_t>(layer),sid,reinterpret_cast<std::uintptr_t>(params),reinterpret_cast<std::uintptr_t>(out),caller);}catch(...){}
    SetLastError(error);return result;
}
inline void ObserveAnimate(std::uint32_t argc,const std::uint64_t* args){__try{hub::capture.Observe(argc,args);}__except(EXCEPTION_EXECUTE_HANDLER){}}
inline std::uint64_t* __fastcall Sync::AnimateBodyHook(std::uint64_t* out,std::uint32_t argc,const std::uint64_t* args,void* context,std::uint8_t flag,std::uint64_t* extra){
    const auto error=GetLastError();ObserveAnimate(argc,args);SetLastError(error);
    return animateBodyOriginal_(out,argc,args,context,flag,extra);
}
inline std::uint8_t __fastcall Sync::MeleeClipHook(void* character,std::uint64_t sid,void* action,std::uint8_t attacker){
    const auto error=GetLastError();bool refuse=false;
    try{++sync.meleeClipCalls;const auto peer=sync.peerActor.load(std::memory_order_relaxed);
        refuse=hub::RefuseGrabDefender(attacker!=0,peer&&reinterpret_cast<std::uintptr_t>(character)==peer,sid);if(refuse)++sync.peerGrabRefused;}catch(...){}
    SetLastError(error);if(refuse)return 0;return meleeClipOriginal_(character,sid,action,attacker);
}
inline std::uint8_t __fastcall Sync::OffGuardHook(void* npc,void* target){
    const auto r=offGuardOriginal_(npc,target);const auto error=GetLastError();
    try{++sync.offGuardCalls;if(r){++sync.offGuardTrue;if(sync.RefuseOffGuard(reinterpret_cast<std::uintptr_t>(npc),reinterpret_cast<std::uintptr_t>(target),an::game+nr_combat_capture::PlayerSlots)){++sync.offGuardRefused;
        nr_journal::Line("off_guard_refused","\"npc\":\"0x%llx\",\"target\":\"0x%llx\"",static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(npc)),
            static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(target)));SetLastError(error);return 0;}}}catch(...){}
    SetLastError(error);return r;
}
inline void __fastcall Sync::LocationHook(void* actor){
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    if(locationOriginal_)locationOriginal_(actor);const auto error=GetLastError();
    try{sync.LocationAfter(reinterpret_cast<std::uintptr_t>(actor),caller);}catch(...){}
    SetLastError(error);
}
inline void __fastcall Sync::ProducerHook(void* object,void* input){
    producerOriginal_(object,input);const auto error=GetLastError();
    try{sync.ProducerAfter(reinterpret_cast<std::uintptr_t>(object),reinterpret_cast<std::uintptr_t>(input));}catch(...){}
    SetLastError(error);
}
}
