#pragma once
#include "playback_options.hpp"
#include "dog_presentation.hpp"
#include "replica_job_handles.hpp"
#include "victim_phase.hpp"
#include "victim_root.hpp"
#include "readable_pages.hpp"
#include "gunshot_draw_tap.hpp"
#include <bit>
#include "lib/enemy/native.hpp"
#include "lib/enemy/pose_wire.hpp"
#include "paired_melee.hpp"
#include "runner_trace.hpp"
#include "bystander_lease.hpp"
#include "attack_root.hpp"
#include "infected_playback_trace.hpp"
#include "enemy_retarget.hpp"
#include "lib/join-run/pins.hpp"
#include "lib/join-run/native_memory.hpp"
#include "third_party/minhook/include/MinHook.h"

namespace standalone::enemy_animation {
namespace p=nr_enemy::pose;
using Clock=std::uint64_t;
constexpr unsigned Slots=32,FramesPerTick=2,BytesPerTick=16*1024;
constexpr Clock FrameLife=350;
struct Map {
    std::uintptr_t actor{};std::uint64_t id{},look{},spawner{},scope{};std::uint32_t generation{};std::uint16_t occurrence{};std::uint64_t peerId{};std::uintptr_t handle{};
    bool operator==(const Map&)const=default;
};
inline Map Mapping(const nr_enemy::Binding& b,const nr_enemy::Key& k,std::uint64_t scope,std::uint64_t peerId=0){
    Map map{b.actor,b.id,b.look,k.spawner,scope,b.generation,k.occurrence,peerId};
    // Keep the handle while the address is known. A relocated old address can become unreadable.
    std::uintptr_t slot{};
    if(b.actor&&native_join::native::Read(b.actor+0x80,slot)&&slot&&
       native_join::native::Resolve({slot,b.generation,0})==b.actor)map.handle=slot;
    return map;
}
inline std::uintptr_t game{};
inline std::atomic<std::uint64_t> cachedLayouts{},rangeChecks{},worldCalls{},worldCallsSaved{};
using RootReader=p::NativePose*(__fastcall*)(void*,p::NativePose*);
inline RootReader readNativeRoot{};
// GetPose looks up the BoundFrame parent before reading its cached transform.
// The table writer at 0x15f9960 takes a 16-bit index. The lookup at 0x15f9989
// uses all 32 bits and was the faulting instruction in every recorded site-53 AV.
// r212: the spans are read through the SEH-guarded reader instead of a page
// query. Same refusal, but no VirtualQuery and no shared page cache per call.
inline bool ParentKeyReadable(std::uint64_t key,std::uintptr_t table){
    const auto index=static_cast<std::uint32_t>(key);
    std::uintptr_t parent{};std::uint32_t generation{};std::array<std::uint8_t,32> head{};
    return index<=UINT16_MAX&&native_join::native::Read(table+sizeof(parent)*index,parent)&&
        (!parent||(native_join::native::Read(parent+0x40,generation)&&
            (generation!=static_cast<std::uint32_t>(key>>32)||native_join::native::ReadBytes(parent,head.data(),head.size()))));
}
inline bool RootParentReadable(std::uintptr_t actor,std::uintptr_t table){
    std::array<std::uint8_t,0x50> frame{};std::uint64_t key{};
    return actor&&native_join::native::ReadBytes(actor+0x100,frame.data(),frame.size())&&
        native_join::native::Read(actor+0x108,key)&&ParentKeyReadable(key,table);
}
inline bool ReadRoot(std::uintptr_t actor,p::NativePose& out){
    if(game&&readNativeRoot==reinterpret_cast<RootReader>(game+native_join::pin::GetPose.rva)&&
       !RootParentReadable(actor,game+0x8f0b080))return false;
    __try{return actor&&readNativeRoot&&readNativeRoot(reinterpret_cast<void*>(actor+0x100),&out)==&out&&p::Finite(out);}
    __except(NR_FREEZE_FILTER(53, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
using GuestRoot=bool(*)(const Map&,const p::NativePose*,Clock,const p::Frame*);
inline GuestRoot presentRoot{};
inline std::atomic<bool> nativeCommands{};
using SampleRoot=void(*)(const Map&,const p::NativePose&,Clock,std::uint32_t);
inline SampleRoot sampleCommandRoot{};
inline void (*sampleAttackRoot)(const Map&,const p::NativePose&,const r97_melee::VisualPhase&,const r97_roots::Pose&,Clock,std::uint32_t){};
inline bool (*localMeleeOwnsRoot)(const Map&,Clock){};
inline void (*localRootShown)(const Map&,Clock){};
struct Slot;
inline bool (*presentDefenseRoot)(Slot&,const Map&,std::uintptr_t,Clock,void*,bool){};
inline bool (*presentedSegments)(const Map&,Clock){};
inline SRWLOCK mapLock=SRWLOCK_INIT;
inline std::array<Map,Slots> mapped{};inline std::atomic<unsigned> count{};
inline std::array<Clock,Slots> presentedAt{};
inline std::atomic<bool> host{};
void SweepReleasedRootViews(Clock now);
inline void MapActors(const std::array<Map,Slots>& next,unsigned size,bool isHost){
    AcquireSRWLockExclusive(&mapLock);
    for(unsigned i=0;i<Slots;++i)if(isHost||i>=size||mapped[i]!=next[i])presentedAt[i]=0;
    static_assert(Slots==replica_jobs::EnemyHandles::Missing);
    for(unsigned i=0;i<Slots;++i)
        replica_jobs::enemies.Set(i,!isHost&&i<size?next[i].handle:0);
    mapped=next;host=isHost;count=size;ReleaseSRWLockExclusive(&mapLock);
    SweepReleasedRootViews(GetTickCount64());
}
inline bool GetMap(unsigned i,Map& m){
    if(i>=count||!TryAcquireSRWLockShared(&mapLock))return false;
    const bool present=i<count && mapped[i].actor!=0;
    if(present)m=mapped[i];
    ReleaseSRWLockShared(&mapLock);return present;
}
inline bool Find(std::uintptr_t actor,std::uint64_t spawner,std::uint16_t ordinal,unsigned& slot,Map& m){
    if(!count.load(std::memory_order_relaxed)||!TryAcquireSRWLockShared(&mapLock))return false;
    bool found=false;
    for(unsigned i=0;i<count;++i){const auto& entry=mapped[i];
        if(actor?entry.actor==actor:(entry.spawner==spawner&&entry.occurrence==ordinal)){
            m=entry;slot=i;found=true;break;
        }
    }
    ReleaseSRWLockShared(&mapLock);return found;
}
struct Layout {
    Map owner{};std::uintptr_t instance{},resource{},hier{},names{},locals{},models{},worlds{},modelMask{},worldMask{};
    p::Rig rig{};
    std::array<std::uint64_t,p::MaxJoints> jointNames{};
    std::array<bool,p::MaxJoints> uniqueNames{};
    unsigned rootIndex{p::MaxJoints};
    Clock checkedAt{};
};
inline unsigned ReadFamily(std::uintptr_t actor,bool& readable){
    std::uintptr_t v{};readable=nr_enemy::Read(actor,v)&&v;if(!readable)return 0;
    if(v==game+0x2b9e658)return 1;
    return (v==game+0x2b9c020||v==game+0x2badd30)?2:0;
}
inline unsigned Family(std::uintptr_t actor){bool readable{};return ReadFamily(actor,readable);}
inline std::uint64_t NamedJoint(unsigned family,std::uint64_t parentName,std::uint64_t name){
    if(!name)return 0;
    auto hash=(14695981039346656037ULL^family)*1099511628211ULL;
    for(const auto n:{parentName,name})for(unsigned i=0;i<8;++i)hash=(hash^static_cast<std::uint8_t>(n>>(8*i)))*1099511628211ULL;
    return hash;
}
inline std::uint64_t JointPath(unsigned family,int parent,std::uint64_t parentPath,std::uint64_t name){
    if(!name||(parent>=0&&!parentPath))return 0;
    return NamedJoint(family,parentPath&~enemy_retarget::RootBit,name)&~enemy_retarget::RootBit;
}
inline void ValidatePaths(Layout& b,const std::array<std::int16_t,p::MaxJoints>& parents){
    for(unsigned i=0;i<b.rig.core;++i){const auto name=b.jointNames[i];
        b.uniqueNames[i]=name&&std::count(b.jointNames.begin(),b.jointNames.begin()+b.rig.core,name)==1&&
            (parents[i]<0||b.uniqueNames[static_cast<unsigned>(parents[i])]);}
    for(unsigned i=0;i<b.rig.core;++i)if(!b.uniqueNames[i])b.jointNames[i]=0;
}
inline bool Writable(std::uintptr_t at,size_t bytes){
    MEMORY_BASIC_INFORMATION info{};
    if(at<0x10000||!bytes||at>UINTPTR_MAX-bytes||!VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof info))return false;
    return info.State==MEM_COMMIT&&!(info.Protect&PAGE_GUARD)&&
        (info.Protect==PAGE_READWRITE||info.Protect==PAGE_WRITECOPY||info.Protect==PAGE_EXECUTE_READWRITE||info.Protect==PAGE_EXECUTE_WRITECOPY)&&
        at+bytes<=reinterpret_cast<std::uintptr_t>(info.BaseAddress)+info.RegionSize;
}
inline bool Bind(const Map& m,Layout& cached,Clock now,bool cachedOnly=false,Clock maxAge=500){
    Layout b;b.owner=m;std::uint64_t id{},look{};std::uint8_t flags{};std::uint32_t generation{},total{},block{},off{},nodes{};
    std::uintptr_t mirror{},namesMirror{};
    const auto family=Family(m.actor);
    if(!family||!nr_enemy::Read(m.actor+0xc,flags)||(flags&1)||!nr_enemy::Read(m.actor+0xc0,id)||id!=m.id||
       !nr_enemy::Read(m.actor+0x94,generation)||generation!=m.generation||!nr_enemy::Read(m.actor+0x180,look)||look!=m.look||
       !nr_enemy::Read(m.actor+0x1c0,b.instance)||!nr_enemy::Read(b.instance+0x28,b.resource)||
       !nr_enemy::Read(b.resource+0x50,b.hier)||!nr_enemy::Read(b.instance+0xd8,mirror)||mirror!=b.hier||
       !nr_enemy::Read(b.resource+0x68,b.names)||!nr_enemy::Read(b.instance+0x138,namesMirror)||namesMirror!=b.names||
       !nr_enemy::Read(b.instance+0xe0,b.locals)||!nr_enemy::Read(b.instance+0xe8,b.worlds)||!nr_enemy::Read(b.instance+0xf0,b.models)||
       !nr_enemy::Read(b.instance+0x80,b.modelMask)||!nr_enemy::Read(b.instance+0xa0,b.worldMask))return false;
    const bool sameRig=cached.owner==m&&cached.instance==b.instance&&cached.resource==b.resource&&cached.hier==b.hier&&cached.names==b.names;
    if(sameRig&&cached.locals==b.locals&&cached.models==b.models&&cached.worlds==b.worlds&&cached.modelMask==b.modelMask&&
       cached.worldMask==b.worldMask&&cached.checkedAt&&now>=cached.checkedAt&&now-cached.checkedAt<maxAge){++cachedLayouts;return true;}
    if(cachedOnly)return false;
    if(sameRig){
        b.rig=cached.rig;b.jointNames=cached.jointNames;b.uniqueNames=cached.uniqueNames;b.rootIndex=cached.rootIndex;
    }else{
        if(!nr_enemy::Read(b.resource+0x34,b.rig.skeleton)||!nr_enemy::Read(b.resource+0x48,total)||!total||total>p::MaxJoints||
           !nr_enemy::Read(b.hier+0x2c,block)||!block||block>=0x1000000||!nr_enemy::Read(b.hier+block+0x10,b.rig.count)||b.rig.count!=total||
           !nr_enemy::Read(b.hier+block+0x12,b.rig.core)||!p::ValidRig(b.rig)||!nr_enemy::Read(b.hier+0x3c,off)||!off||off>=0x1000000||
           !nr_enemy::Read(b.hier+off+0x14,nodes)||!nodes||nodes>=0x1000000)return false;
        std::uint64_t hash=(14695981039346656037ULL^family)*1099511628211ULL;unsigned roots{};
        std::array<std::int16_t,p::MaxJoints> parents{};
        for(unsigned i=0;i<total;++i){
            std::uint64_t name{};std::int32_t parent{};
            if(!nr_enemy::Read(b.names+i*16,name)||!nr_enemy::Read(b.hier+off+nodes+i*16+4,parent)||
               parent< -1||parent>=static_cast<int>(total)||(i<b.rig.core&&parent>=static_cast<int>(i)))return false;
            if(i<b.rig.core){
                const auto parentPath=parent<0?0ULL:b.jointNames[static_cast<unsigned>(parent)];
                b.jointNames[i]=JointPath(family,parent,parentPath,name);
                parents[i]=static_cast<std::int16_t>(parent);
                if(parent<0){b.rootIndex=i;++roots;}}
            for(unsigned k=0;k<8;++k)hash=(hash^static_cast<std::uint8_t>(name>>(8*k)))*1099511628211ULL;
            for(unsigned k=0;k<4;++k)hash=(hash^static_cast<std::uint8_t>(static_cast<std::uint32_t>(parent)>>(8*k)))*1099511628211ULL;
        }
        b.rig.topology=hash;
        if(roots==1&&b.jointNames[b.rootIndex])b.jointNames[b.rootIndex]|=enemy_retarget::RootBit;else b.rootIndex=p::MaxJoints;
        ValidatePaths(b,parents);
    }
    const auto maskSize=((b.rig.count+63u)/64u)*8u;
    const std::array<std::pair<std::uintptr_t,size_t>,6> ranges={{{b.locals,b.rig.core*sizeof(p::LocalJoint)},
        {b.worlds,b.rig.count*sizeof(p::NativePose)},{b.models,b.rig.count*sizeof(p::JointMatrix)},{b.modelMask,maskSize},{b.worldMask,maskSize},{b.instance+0x40,sizeof(victim_root::Matrix)}}};
    for(unsigned i=0;i<ranges.size();++i){const auto [at,n]=ranges[i];if((at&7)||!Writable(at,n))return false;
        for(unsigned j=0;j<i;++j){const auto [other,len]=ranges[j];if(at<other+len&&other<at+n)return false;}}
    ++rangeChecks;b.checkedAt=now;cached=b;return true;
}
inline bool ValidLocals(const p::Frame& f){
    if(!p::ValidRig(f.rig)||!f.rig.topology||!p::Finite(f.body)||!f.hasNames||
       f.active!=decltype(f.active){}||f.modelActive!=decltype(f.modelActive){})return false;
    for(unsigned i=0;i<f.rig.core;++i){const auto& joint=f.local[i];
        if(!p::Unit(joint.rotation))return false;
        for(unsigned k=0;k<3;++k)if(!std::isfinite(joint.scale[k])||std::fabs(joint.scale[k])>16||
            !std::isfinite(joint.position[k])||std::fabs(joint.position[k])>64)return false;
    }
    return true;
}
inline bool ReadLocals(const Layout& b,p::Frame& f){
    __try{std::memcpy(f.local.data(),reinterpret_cast<void*>(b.locals),b.rig.core*sizeof(p::LocalJoint));return true;}
    __except(NR_FREEZE_FILTER(54, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
using JointMap=std::array<std::int16_t,p::MaxJoints>;
inline bool Compatible(const Layout& b,const p::Frame& f,JointMap& indices){
    if(!f.hasNames)return false;
    unsigned matched=p::MapByName(b.jointNames,b.rig.core,f.names,f.rig.core,indices);
    for(unsigned i=0;i<b.rig.core;++i)if(indices[i]>=0){const auto name=b.jointNames[i];
        if(std::count(b.jointNames.begin(),b.jointNames.begin()+b.rig.core,name)!=1||
           std::count(f.names.begin(),f.names.begin()+f.rig.core,name)!=1){indices[i]=-1;--matched;}}
    return matched&&2*matched>=(std::min)(unsigned(b.rig.core),unsigned(f.rig.core));
}
using JointGetter=void*(__fastcall*)(void*,unsigned);
inline JointGetter worldJoint{};
inline std::atomic<std::uint64_t> completeCorePlays{},partialCorePlays{},changedRootOffsets{},changedLimbOffsets{};
inline bool CompleteCore(const Layout& b,const p::Rig& donor,const JointMap& indices){
    if(!b.rig.core||b.rig.core!=donor.core)return false;
    return std::all_of(indices.begin(),indices.begin()+b.rig.core,[](auto i){return i>=0;});
}
inline bool WriteLocals(const Layout& b,const p::Frame& f,const JointMap* indices,enemy_retarget::Motion* motion=nullptr){
    __try{
        if(motion)motion->Start();unsigned changedRoot{},changedLimbs{};
        if(!indices)std::memcpy(reinterpret_cast<void*>(b.locals),f.local.data(),b.rig.core*sizeof(p::LocalJoint));
        else for(unsigned i=0;i<b.rig.core;++i)if((*indices)[i]>=0){
            auto* joint=reinterpret_cast<p::LocalJoint*>(b.locals)+i;
            const auto& donor=f.local[static_cast<unsigned>((*indices)[i])];
            joint->rotation=donor.rotation;
            if(motion){
                const bool root=i==b.rootIndex&&(b.jointNames[i]&enemy_retarget::RootBit);
                auto next=joint->position;
                if(motion->joints[i].Apply(donor.position,next,root)&&!enemy_retarget::Close(enemy_retarget::XYZ(joint->position),enemy_retarget::XYZ(next))){
                    joint->position=next;if(root)++changedRoot;else ++changedLimbs;}
            }
        }
        // Derived matrices and worlds are rebuilt against the guest's own rig
        // and current root. Optional cloth, modifiers and facial locals are native.
        const auto size=((b.rig.count+63u)/64u)*8u;
        std::memset(reinterpret_cast<void*>(b.modelMask),0,size);std::memset(reinterpret_cast<void*>(b.worldMask),0,size);
        // A child materializes its parents. Walk backwards and invoke the retail
        // getter only for worlds not already materialized by a descendant.
        const auto* worlds=reinterpret_cast<const std::uint64_t*>(b.worldMask);unsigned calls{};
        for(unsigned n=b.rig.core;n;--n){const unsigned i=n-1;
            if(!(worlds[i/64]&(1ULL<<(i%64)))){
                worldJoint(reinterpret_cast<void*>(b.instance+0x40),i);++calls;
                if(!(worlds[i/64]&(1ULL<<(i%64))))return false;
            }
        }
        worldCalls+=calls;worldCallsSaved+=b.rig.core-calls;changedRootOffsets+=changedRoot;changedLimbOffsets+=changedLimbs;
        return true;
    }__except(NR_FREEZE_FILTER(55, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
struct Buffer {Map owner{};Clock at{};p::Frame frame{};bool core{},hostDeathPose{};std::uint64_t completed{};std::uint32_t hierarchy{};};
struct Overlay {
    struct Joint {unsigned index{};p::Quat original{},shown{};};
    std::array<Joint,paired_melee::MaxRotations> joints{};unsigned count{};std::uintptr_t instance{},locals{};p::Rig rig{};
};
struct VictimMap {
    p::Rig owner{};unsigned count{};std::array<std::uint64_t,paired_melee::MaxRotations> names{};
    std::array<int,paired_melee::MaxRotations> indices{};
    void Resolve(const Layout& layout,const paired_melee::Sample& sample){
        bool same=owner==layout.rig&&count==sample.count;
        for(unsigned i=0;same&&i<count;++i)same=names[i]==sample.joints[i].name;
        if(same)return;
        owner=layout.rig;count=sample.count;indices.fill(-1);
        for(unsigned k=0;k<count;++k){names[k]=sample.joints[k].name;
            for(unsigned i=1;i<layout.rig.core;++i)if(layout.uniqueNames[i]&&layout.jointNames[i]==names[k]){indices[k]=static_cast<int>(i);break;}}
    }
};
struct RootView {
    std::atomic<std::uintptr_t> actor{};unsigned slot{};
    Map owner{};std::uintptr_t handle{},resource{};
    victim_root::Buffers keys{};
    victim_root::Matrix original{},shown{};
};
struct DefenseRun {
    r97_melee::VisualPhase phase{};
    Clock observed{},ownership{},preparedAt{},traceAt{},authoredAt{};
    std::uint64_t sourceLook{},lookSinceSequence{};
    std::array<float,3> jointShift{};
    player_math::Quaternion jointTurn{0,0,0,1};
    void* preparedJob{};
};
inline constexpr Clock DefenseReleaseMs=120;
inline std::atomic<Clock> defenseReleaseUntil{};
struct Slot {
    DefenseRun defense{};
    RootView rootView{};
    SRWLOCK lock=SRWLOCK_INIT;std::atomic_flag busy=ATOMIC_FLAG_INIT;
    Buffer published{},previousCore{};Layout layout{};Clock sampled{},coreSampled{};Map actor{},sentOwner{};std::uint32_t sent{};
    p::Frame target{};p::Glide glide;
    p::Rig ownRig{},remoteRig{};JointMap indices{};bool compatible{},wholeCore{};
    enemy_retarget::Motion motion{};std::uintptr_t motionInstance{},motionResource{};
    Overlay overlay{};VictimMap victimMap{};Clock victimAt{},victimSampled{},spacingAt{};paired_melee::Local victim{};
};
inline std::array<Slot,Slots> slots{};
inline std::array<r97_melee::PhaseWindow,Slots> hostDefense;
inline void NoteHostDefense(const r97_melee::VisualPhase& phase,Clock now,bool end){
    unsigned i{};Map m{};
    if(!phase.host||!host.load()||!Find(phase.enemyActor,0,0,i,m)||phase.scope!=m.scope||
       phase.spawner!=m.spawner||phase.ordinal!=m.occurrence||phase.hostId!=m.id||phase.guestId!=m.peerId||
       phase.enemyGeneration!=m.generation)return;
    if(end)hostDefense[i].End(phase.scope,phase.episode);
    else hostDefense[i].Observe(phase,now);
}
inline std::atomic<std::uint32_t> nextSequence{};
inline std::atomic<std::uint64_t> captures{},plays{},mappedPlays{},rigMismatches{},invalid{},sentFrames{},receivedFrames{},sentBytes{},framePeakUs{},networkPeakUs{};
inline void Peak(std::atomic<std::uint64_t>& dst,std::uint64_t n){auto v=dst.load();while(v<n&&!dst.compare_exchange_weak(v,n)){}}
inline Clock Micros(){LARGE_INTEGER now{};static const auto hz=[](){LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return f.QuadPart;}();
    QueryPerformanceCounter(&now);return static_cast<Clock>(now.QuadPart/hz)*1000000+static_cast<Clock>((now.QuadPart%hz)*1000000/hz);}
struct Timing {std::atomic<std::uint64_t>& peak;Clock start{Micros()};~Timing(){Peak(peak,Micros()-start);}};
inline std::atomic<std::uint64_t> activeScope{};
inline std::atomic<bool> active{};
inline bool CurrentMap(const Map& m){
    unsigned slot{};Map live{};
    return active.load()&&activeScope.load()==m.scope&&Find(m.actor,0,0,slot,live)&&live==m&&active.load()&&activeScope.load()==m.scope;
}
inline bool StillMapped(const Map& m,std::uintptr_t handle){
    const native_join::native::Handle who{handle,m.generation,0};
    std::uint64_t id{};
    return m.actor&&CurrentMap(m)&&native_join::native::Resolve(who)==m.actor&&
           nr_enemy::Read(m.actor+0xc0,id)&&id==m.id&&native_join::native::Resolve(who)==m.actor;
}
inline bool (*selectionPresentation)(const Map&,const nr_enemy::Binding&){};
inline bool GuestControls(const Map& m,const nr_enemy::Binding& expected={}){
    nr_enemy::Binding b{};std::uint8_t script{},priority{},perception{};
    if(host.load()||!m.actor||native_join::native::Resolve({m.handle,m.generation,0})!=m.actor||!nr_enemy::RawBinding(m.actor,b)||(expected&&b!=expected)||b.id!=m.id||b.generation!=m.generation||
       b.look!=m.look||nr_enemy::lookup.Foreign(b)||!nr_enemy::Read(b.behavior+0x84,script)||
       !nr_enemy::Read(m.actor+0x4560,priority)||!nr_enemy::Read(b.perception+0x38,perception)||!CurrentMap(m))return false;
    if((script&7)==5&&(priority&12)==4&&(perception&1))return true;
    return selectionPresentation&&nr_enemy::Ordinary({b,{},0,script,priority,perception,true})&&selectionPresentation(m,b);
}
inline void Presented(const Map& m,Clock now){
    if(!now||!TryAcquireSRWLockExclusive(&mapLock))return;
    if(active.load()&&!host.load()&&activeScope.load()==m.scope)
        for(unsigned i=0;i<count;++i)if(mapped[i]==m){presentedAt[i]=now;break;}
    ReleaseSRWLockExclusive(&mapLock);
}
inline bool Driving(const nr_enemy::Binding& b,std::uint64_t scope,Clock now){
    if(!b||!active.load()||host.load()||activeScope.load()!=scope||!TryAcquireSRWLockShared(&mapLock))return false;
    bool drove=false;
    for(unsigned i=0;i<count;++i){const auto& m=mapped[i];const auto at=presentedAt[i];
        if(m.scope==scope&&m.actor==b.actor&&m.id==b.id&&m.generation==b.generation&&m.look==b.look){drove=at&&now>=at&&now-at<=FrameLife;break;}
    }
    ReleaseSRWLockShared(&mapLock);return drove;
}
inline void CaptureVictim(Slot& s,const Map& m,std::uintptr_t handle,p::Frame& frame,const paired_melee::Local& local,Clock now){
    if(paired_melee::SameVictim(local,s.victim)&&s.victimSampled&&now>=s.victimSampled&&now-s.victimSampled<paired_melee::Interval)return;
    if(!Bind(m,s.layout,now)||!ReadLocals(s.layout,frame)||!StillMapped(m,handle))return;
    paired_melee::Sample sample;const unsigned coreJoints=s.layout.rig.core;
    if(coreJoints<2)return;
    // Sample across the complete hierarchy. Joint zero stays under native control.
    const unsigned picks=(std::min)(coreJoints-1,paired_melee::MaxRotations);
    for(unsigned n=0;n<picks;++n){const unsigned i=picks>1?1+n*(coreJoints-2)/(picks-1):1;
        const auto name=s.layout.jointNames[i];const auto& rotation=frame.local[i].rotation;
        if(s.layout.uniqueNames[i]&&p::Unit(rotation))
            sample.joints[sample.count++]={name,rotation};}
    paired_melee::channel.Capture(local,m,sample,now);s.victim=local;s.victimSampled=now;
}
inline void RestoreOverlay(Slot& s,const Map& m,std::uintptr_t handle,p::Frame& frame,Clock now){
    auto& old=s.overlay;if(!old.count)return;
    if(!StillMapped(m,handle)||!Bind(m,s.layout,now)||s.layout.instance!=old.instance||s.layout.locals!=old.locals||s.layout.rig!=old.rig){old.count=0;return;}
    if(!ReadLocals(s.layout,frame))return;
    JointMap restore;restore.fill(-1);bool changed=false;
    for(unsigned i=0;i<old.count;++i){const auto& joint=old.joints[i];
        if(frame.local[joint.index].rotation!=joint.shown)continue;
        frame.local[joint.index].rotation=joint.original;restore[joint.index]=static_cast<std::int16_t>(joint.index);changed=true;}
    // Preserve any rotations the game has already advanced on its own.
    if(changed&&StillMapped(m,handle)&&!WriteLocals(s.layout,frame,&restore))return;
    old.count=0;
}
inline bool ShowVictim(Slot& s,const Map& m,std::uintptr_t handle,p::Frame& frame,Clock now){
    paired_melee::Sample sample;
    if(!paired_melee::channel.ForHost(m,now,&sample)||!Bind(m,s.layout,now)||!StillMapped(m,handle)||!ReadLocals(s.layout,frame))return false;
    auto& old=s.overlay;if(old.count)return false;
    JointMap indices;indices.fill(-1);
    s.victimMap.Resolve(s.layout,sample);
    for(unsigned k=0;k<sample.count;++k){if(s.victimMap.indices[k]<0)continue;const auto i=static_cast<unsigned>(s.victimMap.indices[k]);
        old.joints[old.count++]={i,frame.local[i].rotation,sample.joints[k].q};indices[i]=static_cast<std::int16_t>(i);
        frame.local[i].rotation=sample.joints[k].q;}
    if(!old.count||2*old.count<(std::min)(sample.count,unsigned(s.layout.rig.core)-1)||!StillMapped(m,handle)||!paired_melee::channel.ForHost(m,now,nullptr,sample.serial)){
        old.count=0;return false;}
    old.instance=s.layout.instance;old.locals=s.layout.locals;old.rig=s.layout.rig;
    if(!WriteLocals(s.layout,frame,&indices))return false;
    paired_melee::channel.Presented(sample);return true;
}
inline std::atomic<unsigned> pendingRootViews{};
inline std::atomic<std::uint64_t> shownVictimRoots{},restoredVictimRoots{};
inline std::array<std::atomic<std::uint32_t>,256> rootsToRestore{};
inline unsigned RootBucket(std::uintptr_t addr){return static_cast<unsigned>(((addr>>4)^(addr>>12))&255u);}
inline void ClearRootView(RootView& view){
    if(const auto old=view.actor.exchange(0,std::memory_order_release)){
        rootsToRestore[RootBucket(old)].fetch_and(~(1u<<view.slot),std::memory_order_release);
        --pendingRootViews;
    }
}
inline void SweepReleasedRootViews(Clock now){
    static std::atomic<Clock> last{};
    if(!pendingRootViews.load(std::memory_order_relaxed))return;
    auto prior=last.load(std::memory_order_relaxed);if(now>=prior&&now-prior<500)return;
    if(!last.compare_exchange_strong(prior,now,std::memory_order_relaxed))return;
    for(auto& slot:slots){
        auto& v=slot.rootView;
        if(!v.actor.load(std::memory_order_acquire)||slot.busy.test_and_set())continue;
        std::uintptr_t who{};std::uint32_t generation{};std::uint64_t id{};std::uint8_t flags{};
        if(!nr_enemy::Read(v.handle+8,who)||who!=v.actor||!nr_enemy::Read(who+0x94,generation)||generation!=v.owner.generation||
           !nr_enemy::Read(who+0xc0,id)||id!=v.owner.id||!nr_enemy::Read(who+0xc,flags)||(flags&1))ClearRootView(v);
        slot.busy.clear();
    }
}
inline void RestoreRootView(Slot& slot,std::uintptr_t actor,std::uint32_t generation,Clock now){
    auto& view=slot.rootView;
    if(!view.actor.load()||view.actor!=actor)return;
    std::uintptr_t live{},id{};std::uint32_t gen{};
    if(generation!=view.owner.generation||!nr_enemy::Read(view.handle+8,live)||live!=actor||
       !nr_enemy::Read(actor+0x94,gen)||gen!=generation||!nr_enemy::Read(actor+0xc0,id)||id!=view.owner.id){
        ClearRootView(view);return;
    }
    if(!Bind(view.owner,slot.layout,now)){return;}
    const auto& b=slot.layout;
    const victim_root::Buffers buffers{b.instance,b.worldMask,b.rig.count,b.rig.core};
    if(buffers!=view.keys||b.resource!=view.resource){ClearRootView(view);return;}
    victim_root::Matrix actual{};
    if(!nr_enemy::Read(b.instance+0x40,actual))return;
    if(actual!=view.shown){ClearRootView(view);return;}
    const auto current=[&]{std::uintptr_t rig{};return native_join::native::Resolve({view.handle,generation,0})==actor&&
        nr_enemy::Read(actor+0x1c0,rig)&&rig==view.keys.instance;};
    if(victim_root::Replace(view.keys,view.shown,view.original,worldJoint,current)){++restoredVictimRoots;ClearRootView(view);}
}
inline void RestoreBeforeRootJob(void* data){
    if(!pendingRootViews.load(std::memory_order_relaxed)||!data)return;
    const auto at=reinterpret_cast<std::uintptr_t>(data);std::uintptr_t handle{},actor{};std::uint32_t generation{};
    if(!nr_enemy::Read(at+0x1b8,handle)||!nr_enemy::Read(handle+8,actor)||!nr_enemy::Read(at+0x1c0,generation))return;
    auto candidates=rootsToRestore[RootBucket(actor)].load(std::memory_order_acquire);
    while(candidates){
        const auto index=std::countr_zero(candidates);candidates&=candidates-1;
        auto& slot=slots[index];
        if(slot.rootView.actor.load(std::memory_order_acquire)!=actor||slot.busy.test_and_set())continue;
        RestoreRootView(slot,actor,generation,GetTickCount64());slot.busy.clear();
    }
}
inline bool DefenseMatches(const r97_melee::VisualPhase& phase,const Map& m,const r97_commands::Participant& player){
    return !phase.host&&phase.scope==m.scope&&phase.episode&&phase.name&&phase.spawner==m.spawner&&phase.ordinal==m.occurrence&&
        phase.guestId==m.id&&phase.hostId==m.peerId&&phase.enemyActor==m.actor&&phase.enemyGeneration==m.generation&&
        player&&player.actor!=m.actor&&player.id!=m.id&&player.actor==phase.playerActor&&player.id==phase.playerId&&
        player.generation==phase.playerGeneration;
}
inline bool DefensePlayer(const Map& m,const r97_melee::VisualPhase& phase){
    namespace mem=native_join::native;
    const auto seat=mem::Seat(0);const auto player=mem::Resolve(seat);std::uint64_t id{};
    return player&&mem::Read(player+0xc0,id)&&DefenseMatches(phase,m,{id,player,seat.generation})&&
        seat==mem::Seat(0)&&player==mem::Resolve(seat);
}
inline bool CurrentDefense(const Map& m,Clock now,r97_melee::VisualPhase& phase,Clock* observed=nullptr){
    return !host.load()&&r97_melee::defense.MayOwn(m.actor)&&
        r97_melee::defense.TryRead(false,m.scope,now,phase,observed)&&DefensePlayer(m,phase);
}
inline bool DefensePhase(const Slot& s,const Map& m,Clock now,r97_melee::VisualPhase& phase,Clock& observed,bool& carry){
    // An attacking guest owns the victim animation until its signed window ends.
    if(r97_melee::visual.MayOwn(m.actor))return false;
    carry=false;
    if(r97_melee::defense.Any()){
        if(!CurrentDefense(m,now,phase,&observed))return false;
    }else{
        const auto& last=s.defense;
        if(!last.observed||now<last.observed||now-last.observed>DefenseReleaseMs||!DefensePlayer(m,last.phase))return false;
        // Native stage end and command playback resume on different jobs. Continue
        // movement of this same body without renewing the signed action.
        phase=last.phase;observed=last.observed;carry=true;
    }
    if(paired_melee::channel.MayCapture(m.actor)){
        const auto local=paired_melee::channel.Current();
        if(local.Live(now)&&local.actor==m.actor&&local.generation==m.generation){
            if(!local.pair.npcAttacker||!local.episode||local.episode>phase.episode||
               local.version!=phase.scope||local.pair.hostId!=phase.hostId||local.pair.guestId!=phase.guestId||
               local.pair.spawner!=phase.spawner||local.pair.ordinal!=phase.ordinal)return false;
            if(local.episode==phase.episode&&local.pair.move!=phase.name)return false;
            if(carry&&local.episode!=phase.episode)return false;
        }
    }
    return true;
}
inline bool PlaceVictimRoot(Slot& slot,const Map& m,std::uintptr_t handle,const r97_roots::Pose& pose,Clock now,
                            const r97_melee::VisualPhase* defense=nullptr,const r97_roots::Pose* measuredJoint=nullptr,bool carry=false){
    auto& v=slot.rootView;
    if(v.actor.load(std::memory_order_acquire)){
        if(v.actor==m.actor)RestoreRootView(slot,m.actor,m.generation,now);
        else{
            std::uintptr_t previous{};std::uint32_t gen{};
            if(!nr_enemy::Read(v.handle+8,previous)||previous!=v.actor||
               !nr_enemy::Read(previous+0x94,gen)||gen!=v.owner.generation)ClearRootView(v);
        }
        if(v.actor.load())return false;
    }
    if(!StillMapped(m,handle)||!Bind(m,slot.layout,now))return false;
    const auto& b=slot.layout;p::NativePose native{};victim_root::Matrix original{},shown{};
    if((!measuredJoint&&!ReadRoot(m.actor,native))||!nr_enemy::Read(b.instance+0x40,original))return false;
    const auto basis=measuredJoint?*measuredJoint:pair_alignment::FromNative(native.position,native.rotation);
    if(!victim_root::Rebase(original,basis,pose,shown)||!StillMapped(m,handle))return false;
    r97_melee::VisualPhase liveDefense{};Clock observed{};bool release{};
    if(defense&&(!DefensePhase(slot,m,now,liveDefense,observed,release)||*defense!=liveDefense||release!=carry))return false;
    v.owner=m;v.handle=handle;v.resource=b.resource;v.keys={b.instance,b.worldMask,b.rig.count,b.rig.core};
    v.original=original;v.shown=shown;v.slot=static_cast<unsigned>(&slot-slots.data());
    ++pendingRootViews;v.actor.store(m.actor,std::memory_order_release);
    rootsToRestore[RootBucket(m.actor)].fetch_or(1u<<v.slot,std::memory_order_release);
    const auto current=[&]{std::uintptr_t rig{};return native_join::native::Resolve({handle,m.generation,0})==m.actor&&
        nr_enemy::Read(m.actor+0x1c0,rig)&&rig==v.keys.instance;};
    if(!victim_root::Replace(v.keys,original,shown,worldJoint,current)){
        RestoreRootView(slot,m.actor,m.generation,now);return false;
    }
    if(defense)return true;
    ++shownVictimRoots;
    if(runner_trace::Runner(m.id)){
        runner_trace::Push(runner_trace::Kind::Root,32,m.id,m.spawner,m.occurrence,
            {native.position[0],native.position[1],native.position[2],pose.position[0],pose.position[1],pose.position[2],0.f,pose.rotation[3]});
        runner_trace::Push(runner_trace::Kind::Orientation,32,m.id,m.spawner,m.occurrence,
            {native.rotation[0],native.rotation[1],native.rotation[2],native.rotation[3],pose.rotation[0],pose.rotation[1],pose.rotation[2],pose.rotation[3]});
    }
    return true;
}
#include "runner_animation.inl"
inline bool ReadPairPlayer(const r97_commands::Phase& phase,Clock now,r97_roots::Pose& out){
    namespace mem=native_join::native;
    const auto seat=mem::Seat(phase.host?1:0);
    const auto player=mem::Resolve(seat);
    std::uint64_t id{};p::NativePose body{};
    if(!phase.player||player!=phase.player.actor||seat.generation!=phase.player.generation||
       !mem::Read(player+0xc0,id)||id!=phase.player.id||!ReadRoot(player,body)||
       seat!=mem::Seat(phase.host?1:0)||player!=mem::Resolve(seat)||phase!=r97_commands::Visual(phase.host,phase.key.scope,now))return false;
    out=pair_alignment::FromNative(body.position,body.rotation);return true;
}
inline void TracePairSpacing(Slot& slot,const r97_commands::Phase& phase,const r97_roots::Pose& victim,
                             std::uint32_t sourceUs,Clock now,const r97_roots::Pose* measured=nullptr){
    if(!runner_trace::Runner(phase.host?phase.hostId:phase.guestId)||(now>=slot.spacingAt&&now-slot.spacingAt<30))return;
    r97_roots::Pose player{};std::array<float,8> values{};
    if(!measured){if(!ReadPairPlayer(phase,now,player))return;measured=&player;}
    if(!victim_root::Spacing(*measured,victim,values))return;
    if(runner_trace::Push(runner_trace::Kind::PairSpacing,phase.host?1u:0u,phase.key.spawner,phase.key.episode,sourceUs,values))
        slot.spacingAt=now;
}
inline void (*ordinaryPoseBoundary)(void*,unsigned){};
inline bool (*preserveWoundCore)(const Map&,gunshot_draw::CoreWrite){};
#include "infected_core_pose.inl"
inline void Render(void* data,unsigned type,bool before){
    if(before&&type==8)RestoreBeforeRootJob(data);
    if(!active.load(std::memory_order_relaxed)||!data||!count.load(std::memory_order_relaxed))return;
    const bool isHost=host.load(std::memory_order_relaxed);
    if(before?type!=8:type!=0x10)return;
    if(before&&!isHost&&(!nativeCommands.load(std::memory_order_relaxed)||!presentDefenseRoot||
       (!r97_melee::defense.Any()&&GetTickCount64()>defenseReleaseUntil.load(std::memory_order_relaxed))))return;
    const auto at=reinterpret_cast<std::uintptr_t>(data);
    std::uintptr_t handle{},actor{};std::uint32_t generation{};
    if(!nr_enemy::Read(at+0x1b8,handle)||!nr_enemy::Read(at+0x1c0,generation)||!generation||!nr_enemy::Read(handle+8,actor))return;
    Map m;unsigned index{};if(!Find(actor,0,0,index,m)||m.generation!=generation||m.scope!=activeScope.load())return;
    if(bystander::Enemy(actor)||playback_options::Holds(actor,GetTickCount64()))return;
    auto& s=slots[index];if(s.busy.test_and_set())return;
    struct Release {std::atomic_flag& flag;~Release(){flag.clear();}} release{s.busy};
    const Timing timing{framePeakUs};const auto now=GetTickCount64();
    if(s.actor!=m){s.actor=m;s.defense={};s.sampled=s.coreSampled=0;s.target.sequence=0;s.glide.Stop();s.ownRig={};s.remoteRig={};s.compatible=false;s.overlay.count=0;s.victimAt=0;s.victimSampled=0;s.motion={};s.motionInstance=0;s.motionResource=0;}
    static thread_local p::Frame frame;
    if(nativeCommands.load(std::memory_order_relaxed)){
        if(!StillMapped(m,handle))return;
        if(dog::Recipe(m.spawner)){
            if(isHost&&before&&sampleCommandRoot){
                p::NativePose body{};
                if(ReadRoot(actor,body)&&StillMapped(m,handle))
                    sampleCommandRoot(m,body,now,static_cast<std::uint32_t>(Micros()));
            }else if(!isHost&&!before&&presentRoot)presentRoot(m,nullptr,now,nullptr);
            return;
        }
        if(!before){
            const auto observe=r97_commands::evaluatedVictim.load(std::memory_order_acquire);
            if(observe)observe({m.scope,m.spawner,m.occurrence},m.actor,m.id,m.peerId,m.generation,isHost);
        }
        if(isHost){
            if(!before){
                CaptureAnimatedAttack(s,index,m,handle,now);
                CaptureCore(s,m,handle,now,frame);
                if(!r97_melee::visual.MayOwn(m.actor))return;
                const auto phase=r97_commands::Visual(true,m.scope,now);
                const r97_commands::Actor victim{{m.scope,m.spawner,m.occurrence},m.actor,m.id,m.look,m.generation,false,false,m.peerId};
                r97_roots::Draw draw{};r97_roots::Display shown{};
                if(!phase.Matches(victim,true)||!r97_commands::Drawn(phase.key,m.actor,m.id,m.generation,now,draw))return;
                if(pair_alignment::Applies(phase.name)){
                    r97_commands::PairDraw formation{};
                    r97_roots::Pose actualPlayer{};
                    if(r97_commands::AlignedVictim(phase,draw,now,formation)&&ReadPairPlayer(phase,now,actualPlayer)&&
                       pair_alignment::SamePlayerPose(formation.player,actualPlayer)&&
                       PlaceVictimRoot(s,m,handle,formation.victim,now)){
                        r97_commands::NoteAlignedDraw();
                        TracePairSpacing(s,phase,formation.victim,static_cast<std::uint32_t>(formation.sourceUs),now);
                    }
                }else if(r97_roots::AtDraw(phase.key,draw,now,shown)&&phase==r97_commands::Visual(true,m.scope,now)&&
                          PlaceVictimRoot(s,m,handle,shown.pose,now))
                    TracePairSpacing(s,phase,shown.pose,static_cast<std::uint32_t>(draw.time),now);
                return;
            }
            if(!sampleCommandRoot)return;
            p::NativePose body{};
            if(ReadRoot(actor,body)&&StillMapped(m,handle)){
                s.sampled=now;sampleCommandRoot(m,body,now,static_cast<std::uint32_t>(Micros()));
            }
        }else if(before){
            if(presentDefenseRoot&&(r97_melee::defense.MayOwn(actor)||s.defense.observed))
                presentDefenseRoot(s,m,handle,now,data,true);
        }else if(presentRoot){
            const auto phase=r97_melee::visual.MayOwn(m.actor)?r97_commands::Visual(false,m.scope,now):r97_commands::Phase{};
            const r97_commands::Actor victim{{m.scope,m.spawner,m.occurrence},m.actor,m.id,m.look,m.generation,false,false,m.peerId};
            if(phase.Matches(victim,false)){
                p::NativePose body{};
                if(ReadRoot(actor,body)&&StillMapped(m,handle)){
                    const auto root=pair_alignment::FromNative(body.position,body.rotation);
                    if(pair_alignment::Applies(phase.name)){
                        r97_roots::Pose player{},relative{};
                        if(ReadPairPlayer(phase,now,player)&&StillMapped(m,handle)&&pair_alignment::Relative(player,root,relative)&&
                           pair_alignment::Valid(relative)){
                            const auto sourceUs=static_cast<std::uint32_t>(Micros());
                            r97_commands::NotePhaseRoot(phase,relative,sourceUs,now,true);
                            TracePairSpacing(s,phase,root,sourceUs,now,&player);
                        }
                    }else{
                        const auto sourceUs=static_cast<std::uint32_t>(Micros());
                        r97_commands::NotePhaseRoot(phase,root,sourceUs,now);
                        TracePairSpacing(s,phase,root,sourceUs,now);
                    }
                }
                if(localRootShown)localRootShown(m,now);
                return;
            }
            if(presentDefenseRoot&&(r97_melee::defense.MayOwn(actor)||s.defense.observed)&&
               presentDefenseRoot(s,m,handle,now,data,false))return;
            if((localMeleeOwnsRoot&&localMeleeOwnsRoot(m,now))||paired_melee::channel.Protect(m,now)){
                // A transient unavailable sample does not make a historic local
                // locator a new position source for this confirmed attack.
                if((!s.defense.observed||now<s.defense.observed||now-s.defense.observed>DefenseReleaseMs)&&localRootShown)
                    localRootShown(m,now);
                return;
            }
            const bool placed=presentRoot(m,nullptr,now,nullptr);
            if(ordinaryPoseBoundary)ordinaryPoseBoundary(data,2);
            if(placed)ApplyCore(s,m,handle,now,frame,data);
        }
        return;
    }
    if(isHost){
        if(s.overlay.count){RestoreOverlay(s,m,handle,frame,now);if(s.overlay.count)return;}
        if(!before&&paired_melee::channel.MayShow(m.actor)&&ShowVictim(s,m,handle,frame,now))return;
        const auto interval=(std::max)(Clock{45},Clock{1000}*count.load()/72);
        if(s.sampled&&now>=s.sampled&&now-s.sampled<(before?interval:(std::max)(interval,Clock{200})))return;
        if(!Bind(m,s.layout,now))return;
        frame.rig=s.layout.rig;frame.active={};frame.modelActive={};frame.hasNames=true;frame.names=s.layout.jointNames;
        frame.spawner=m.spawner;frame.occurrence=m.occurrence;frame.capturedUs=static_cast<std::uint32_t>(Micros());
        if(!ReadRoot(actor,frame.body)||!ReadLocals(s.layout,frame)||!StillMapped(m,handle))return;
        for(unsigned i=0;i<frame.rig.core;++i){frame.local[i].scale[3]=0;frame.local[i].position[3]=1;}
        if(!ValidLocals(frame)){++invalid;return;}
        if(!TryAcquireSRWLockExclusive(&s.lock))return;
        frame.sequence=++nextSequence;s.published.owner=m;s.published.at=now;s.published.frame=frame;
        ReleaseSRWLockExclusive(&s.lock);s.sampled=now;++captures;
        if(runner_trace::Runner(m.id))runner_trace::Push(runner_trace::Kind::Body,1,m.id,m.spawner,frame.sequence,
            {frame.body.position[0],frame.body.position[1],frame.body.position[2],frame.local[0].position[0],frame.local[0].position[1],frame.local[0].position[2]});
    }else{
        if(!presentRoot||!StillMapped(m,handle))return;
        if(paired_melee::channel.MayCapture(m.actor)){
            const auto local=paired_melee::channel.Current();
            if(paired_melee::Protects(local,m,now)){
                s.target.sequence=0;s.glide.Stop();s.victimAt=now;s.motion.Suspend();if(localRootShown)localRootShown(m,now);
                CaptureVictim(s,m,handle,frame,local,now);++paired_melee::channel.protectedFrames;return;
            }
        }
        if(!TryAcquireSRWLockShared(&s.lock))return;
        const bool present=s.published.owner==m&&s.published.at&&s.published.at>=s.victimAt&&now>=s.published.at&&now-s.published.at<=FrameLife;
        const bool changed=present&&s.target.sequence!=s.published.frame.sequence;
        if(changed)frame=s.published.frame;ReleaseSRWLockShared(&s.lock);
        if(!present){s.target.sequence=0;s.glide.Stop();s.motion.Suspend();presentRoot(m,nullptr,now,nullptr);return;}
        const auto fine=Micros();
        if(changed){if(s.target.sequence)s.glide.Start(s.target,frame,fine);s.target=frame;}
        const auto& shown=s.glide.At(s.target,fine);
        if(!presentRoot(m,&shown.body,now,&s.target)||!StillMapped(m,handle))return;
        if(presentedSegments&&presentedSegments(m,now)){s.motion.Suspend();return;}
        if(!Bind(m,s.layout,now))return;
        const bool remap=s.layout.rig!=s.target.rig;
        if(s.motionInstance!=s.layout.instance||s.motionResource!=s.layout.resource){
            s.motion={};s.motionInstance=s.layout.instance;s.motionResource=s.layout.resource;s.ownRig={};}
        if(remap&&(s.ownRig!=s.layout.rig||s.remoteRig!=s.target.rig)){
            s.motion.Suspend();s.ownRig=s.layout.rig;s.remoteRig=s.target.rig;s.compatible=Compatible(s.layout,s.target,s.indices);
            s.wholeCore=s.compatible&&CompleteCore(s.layout,s.target.rig,s.indices);
        }
        if(remap&&!s.compatible){++rigMismatches;return;}
        if(!StillMapped(m,handle)||!GuestControls(m)||paired_melee::channel.Protect(m,now))return;
        if(!remap)s.motion.Suspend();
        if(WriteLocals(s.layout,shown,remap?&s.indices:nullptr,remap?&s.motion:nullptr)){
            ++plays;
            if(runner_trace::Runner(m.id))runner_trace::Push(runner_trace::Kind::Body,remap?(s.wholeCore?3u:4u):2u,m.id,m.spawner,s.target.sequence,
                {shown.body.position[0],shown.body.position[1],shown.body.position[2],shown.local[0].position[0],shown.local[0].position[1],shown.local[0].position[2]});
            if(remap){++mappedPlays;if(s.wholeCore)++completeCorePlays;else ++partialCorePlays;}
        }else ++invalid;
    }
}
using Callback=std::uint64_t(__fastcall*)(unsigned,void*,bool);
inline Callback original{},observeJob{};
inline void (*stageAfterJob)(void*){};
inline std::uint64_t __fastcall Animation(unsigned type,void* data,bool flag){
    const auto before=GetLastError();if(type==8)Render(data,type,true);SetLastError(before);
    const bool trace=type==0x10&&ordinaryPoseBoundary;
    if(trace){ordinaryPoseBoundary(data,0);SetLastError(before);}
    const auto result=observeJob?observeJob(type,data,flag):original(type,data,flag);const auto after=GetLastError();
    if(trace)ordinaryPoseBoundary(data,1);
    if(type==0x10){Render(data,type,false);if(stageAfterJob)stageAfterJob(data);}
    SetLastError(after);return result;
}
inline bool Install(std::uintptr_t base){
    game=base;readNativeRoot=reinterpret_cast<RootReader>(game+native_join::pin::GetPose.rva);
    worldJoint=reinterpret_cast<JointGetter>(game+0x1353b80);
    return MH_CreateHook(reinterpret_cast<void*>(base+0x17b9980),reinterpret_cast<void*>(&Animation),reinterpret_cast<void**>(&original))==MH_OK;
}
inline p::Assembler assembler;
inline std::uint64_t workerScope{};
inline void WorkerScope(std::uint64_t scope){if(workerScope!=scope){workerScope=scope;assembler.Reset();}}
template<class Sign,class Transmit> void Send(const nr_enemy::Link& link,std::uint64_t scope,Clock now,Sign&& sign,Transmit&& transmit){
    WorkerScope(scope);
    if(!link.host||!link.Fresh(now)||!count||!active||(nativeCommands.load()&&!coreCaptured.load(std::memory_order_relaxed)))return;
    static unsigned cursor{};static Clock last{};
    if(last&&now>=last&&now-last<20)return;last=now;
    const Timing timing{networkPeakUs};unsigned sent{},bytes{},scanned{};
    while(sent<FramesPerTick&&scanned++<Slots){
        const auto i=cursor++%Slots;Map m;if(!GetMap(i,m)||m.scope!=scope)continue;
        auto& s=slots[i];static thread_local p::Frame f;
        if(!TryAcquireSRWLockShared(&s.lock))continue;
        const auto& ready=s.published;
        const auto core=ready.core,hostDeathPose=ready.hostDeathPose;const auto completed=ready.completed;const auto hierarchy=ready.hierarchy;
        const bool due=core==nativeCommands.load()&&ready.owner==m&&ready.at&&now>=ready.at&&now-ready.at<=(core?150:FrameLife)&&(s.sentOwner!=m||s.sent!=ready.frame.sequence);
        if(due)f=ready.frame;ReleaseSRWLockShared(&s.lock);if(!due)continue;
        auto payload=p::EncodeFrame(f);
        if(core)PutCoreIdentity(payload,m,completed,hierarchy,hostDeathPose&&r97_melee::playerDodges.SupportsDeathPose(scope));
        const auto parts=(payload.size()+p::ChunkBytes-1)/p::ChunkBytes;
        const auto budget=payload.size()+parts*(p::HeaderBytes+p::MacBytes);
        if(budget+bytes>BytesPerTick){--cursor;break;}
        p::Header head{link.hostBoot,link.joinBoot,link.run,link.encounter,m.spawner,m.occurrence,f.sequence};
        p::Fragment(payload,head,sign,[&](std::span<const std::uint8_t> packet){
            bytes+=static_cast<unsigned>(packet.size());if(!transmit(packet))return false;sentBytes+=packet.size();return true;
        });
        s.sent=f.sequence;s.sentOwner=m;++sent;++sentFrames;
    }
}
template<class Verify> bool Receive(std::span<const std::uint8_t> bytes,const nr_enemy::Link& link,std::uint64_t scope,Clock now,Verify&& verify){
    if(!p::IsPoseDatagram(bytes))return false;
    WorkerScope(scope);
    p::Header h;
    if(!link.Fresh(now)||link.host||!p::ReadHeader(bytes,h)||h.hostBoot!=link.hostBoot||h.joinBoot!=link.joinBoot||
       h.run!=link.run||h.encounter!=link.encounter||!verify(bytes.first(bytes.size()-p::MacBytes),bytes.last(p::MacBytes)))return true;
    unsigned index{};Map m;if(!Find(0,h.spawner,h.occurrence,index,m)||m.scope!=scope)return true;
    auto buf=assembler.Add(h,bytes.subspan(p::HeaderBytes,h.chunk),now);if(buf.empty())return true;
    const bool core=nativeCommands.load();std::uint64_t completed{};std::uint32_t hierarchy{};
    bool hostDeathPose{};
    if(core&&!ReadCoreIdentity(buf,m,completed,hierarchy,hostDeathPose))return true;
    static thread_local p::Frame frame;
    if(!p::DecodeFrame(buf,frame)||!ValidLocals(frame)){++invalid;return true;}
    frame.spawner=h.spawner;frame.occurrence=h.occurrence;frame.sequence=h.sequence;
    auto& s=slots[index];AcquireSRWLockExclusive(&s.lock);
    const bool accepted=s.published.owner!=m||frame.sequence>s.published.frame.sequence;
    if(accepted){
        if(core){
            const auto& last=s.published;
            if(last.core&&last.owner==m&&last.completed==completed&&last.hierarchy==hierarchy&&last.frame.rig==frame.rig&&
               last.frame.names==frame.names&&frame.capturedUs-last.frame.capturedUs<=150000u)s.previousCore=last;
            else s.previousCore.at=0;
        }
        s.published.hostDeathPose=hostDeathPose;
        s.published.core=core;s.published.completed=completed;s.published.hierarchy=hierarchy;if(core)++coreReceived;
        s.published.owner=m;s.published.at=now;s.published.frame=frame;++receivedFrames;
    }
    ReleaseSRWLockExclusive(&s.lock);
    if(core&&accepted)infected_playback_trace::journal.Note(m,false,infected_playback_trace::Stage::Received,{now,frame.capturedUs});
    return true;
}
}
