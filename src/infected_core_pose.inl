// A post-animation frame carries the result the host evaluated on this particular body.
// The normal command path still owns action selection, scene movement, and combat.
inline constexpr std::uint32_t CoreTag=0x31435049; // IPC1 inside the authenticated pose envelope
inline constexpr std::uint32_t DeadCoreTag=0x32435049; // IPC2, post-melee-death skeleton
inline bool (*hostMeleeDeathBeforeCapture)(const Map&){};
inline void (*corePoseWritten)(const Map&,bool){};
inline constexpr std::size_t CorePrefixBytes=40;
inline std::atomic<std::uint64_t> coreCaptured{},coreReceived{},coreApplied{},coreBlended{},coreRigRefused{},coreTimeRefused{};
inline r97_commands::InfectedPoseWindow CoreWindow(const Map& m,bool publisher,Clock now){
    return r97_commands::InfectedPoseFor(m.scope,m.actor,m.id,m.peerId,m.generation,publisher,now);
}
inline void PutCoreIdentity(std::vector<std::uint8_t>& bytes,const Map& hostMap,std::uint64_t completed,std::uint32_t hierarchy,bool hostDeathPose=false){
    p::Out prefix;
    prefix.Put(hostDeathPose?DeadCoreTag:CoreTag,4);prefix.Put(hostMap.id,8);prefix.Put(hostMap.peerId,8);
    prefix.Put(hostMap.look,8);prefix.Put(completed,8);prefix.Put(hierarchy,4);
    bytes.insert(bytes.begin(),prefix.bytes.begin(),prefix.bytes.end());
}
inline bool ReadCoreIdentity(std::span<const std::uint8_t>& bytes,const Map& guestMap,std::uint64_t& completed,std::uint32_t& hierarchy,bool& hostDeathPose){
    if(bytes.size()<=CorePrefixBytes||!guestMap.id||!guestMap.peerId||!guestMap.look)return false;
    p::In in{bytes.first(CorePrefixBytes)};
    const auto tag=in.Get(4);
    hostDeathPose=tag==DeadCoreTag;
    if((!hostDeathPose&&tag!=CoreTag)||in.Get(8)!=guestMap.peerId||in.Get(8)!=guestMap.id||in.Get(8)!=guestMap.look)return false;
    completed=in.Get(8);hierarchy=static_cast<std::uint32_t>(in.Get(4));
    if(!in.ok||!hierarchy)return false;
    bytes=bytes.subspan(CorePrefixBytes);
    return true;
}
inline bool CoreRig(const Layout& layout,const p::Frame& f,const r97_commands::InfectedPoseWindow& window,std::uint32_t hierarchy){
    if(!window||hierarchy!=window.hierarchy||f.rig!=layout.rig||f.rig.skeleton!=window.skeleton||!f.hasNames)return false;
    return std::equal(layout.jointNames.begin(),layout.jointNames.begin()+layout.rig.core,f.names.begin());
}
// Both samples are from the same signed enemy, appearance, rig and authority interval.
// Time is the wrapped host clock already selected for this guest animation job.
inline bool SelectCore(const Buffer& older,const Buffer& latest,std::uint32_t time,p::Frame& out,bool& hostDeathPose){
    const auto& b=latest.frame;hostDeathPose=latest.hostDeathPose;
    if(older.at&&older.owner==latest.owner&&older.completed==latest.completed&&older.hierarchy==latest.hierarchy){
        const auto& a=older.frame;
        const auto span=b.capturedUs-a.capturedUs,elapsed=time-a.capturedUs;
        if(span&&span<=150000u&&elapsed<=span&&a.rig==b.rig&&a.names==b.names){
            hostDeathPose=(elapsed<span&&older.hostDeathPose)||(elapsed>0&&latest.hostDeathPose);
            p::BlendFrames(a,b,static_cast<float>(elapsed)/static_cast<float>(span),out);
            out.hasNames=true;out.names=b.names;out.capturedUs=time;
            return elapsed>0&&elapsed<span;
        }
        if(span&&span<=150000u&&static_cast<std::int32_t>(elapsed)<0&&r97_commands::CloseTimestamps(a.capturedUs,time)){
            out=a;hostDeathPose=older.hostDeathPose;return false;
        }
    }
    out=b;return false;
}
inline void CaptureCore(Slot& slot,const Map& m,std::uintptr_t handle,Clock now,p::Frame& frame){
    const auto interval=(std::max)(Clock{50},Clock{1000}*count.load()/72);
    if(slot.coreSampled&&now>=slot.coreSampled&&now-slot.coreSampled<interval)return;
    const auto window=CoreWindow(m,true,now);
    if(!window||!m.look||!Bind(m,slot.layout,now)||slot.layout.rig.skeleton!=window.skeleton)return;
    std::uint32_t hierarchy{};
    if(!nr_enemy::Read(slot.layout.hier+4,hierarchy)||hierarchy!=window.hierarchy)return;
    frame.rig=slot.layout.rig;frame.hasNames=true;frame.names=slot.layout.jointNames;
    frame.active={};frame.modelActive={};frame.body={};
    frame.spawner=m.spawner;frame.occurrence=m.occurrence;
    const bool hostDeathPose=hostMeleeDeathBeforeCapture&&hostMeleeDeathBeforeCapture(m);
    frame.capturedUs=static_cast<std::uint32_t>(Micros());
    if(!ReadLocals(slot.layout,frame)||!ValidLocals(frame)||!StillMapped(m,handle)||CoreWindow(m,true,now)!=window)return;
    for(unsigned i=0;i<frame.rig.core;++i){frame.local[i].scale[3]=0;frame.local[i].position[3]=1;}
    if(!TryAcquireSRWLockExclusive(&slot.lock))return;
    frame.sequence=++nextSequence;
    auto& saved=slot.published;saved.owner=m;saved.at=now;saved.frame=frame;
    saved.hostDeathPose=hostDeathPose;
    saved.core=true;saved.completed=window.completed;saved.hierarchy=hierarchy;
    ReleaseSRWLockExclusive(&slot.lock);
    slot.coreSampled=now;++coreCaptured;
    infected_playback_trace::journal.Note(m,true,infected_playback_trace::Stage::Captured,{now,frame.capturedUs});
}
template<class Write> inline bool CommitGuestCore(const Map& m,Write write){
    const auto native=r97_commands::nativeVictimPose.load(std::memory_order_acquire);
    return !(native&&native({m.scope,m.spawner,m.occurrence},m.actor,m.id,m.peerId,m.generation,true))&&write();
}
inline void ApplyCore(Slot& slot,const Map& m,std::uintptr_t handle,Clock now,p::Frame& frame,void* data=nullptr){
    const auto window=CoreWindow(m,false,now);
    if(!window||!TryAcquireSRWLockShared(&slot.lock))return;
    const auto& saved=slot.published;
    const auto hierarchy=saved.hierarchy;
    const bool available=saved.core&&saved.owner==m&&saved.completed==window.completed&&saved.at>window.meleeHandbackAt&&now>=saved.at&&now-saved.at<=150;
    bool blended=false,hostDeathPose=saved.hostDeathPose;
    if(available){
        if(slot.previousCore.at>window.meleeHandbackAt)blended=SelectCore(slot.previousCore,saved,window.sourceUs,frame,hostDeathPose);
        else frame=saved.frame;
    }
    ReleaseSRWLockShared(&slot.lock);
    using Stage=infected_playback_trace::Stage;
    const auto observe=[&](Stage stage){infected_playback_trace::journal.Note(m,false,stage,{now,window.sourceUs});};
    if(!available){observe(Stage::Missing);return;}
    if(!r97_commands::CloseTimestamps(frame.capturedUs,window.sourceUs)){++coreTimeRefused;observe(Stage::Time);return;}
    if(!Bind(m,slot.layout,now))return;
    std::uint32_t localHierarchy{};
    if(!nr_enemy::Read(slot.layout.hier+4,localHierarchy)||localHierarchy!=hierarchy||!CoreRig(slot.layout,frame,window,hierarchy)){++coreRigRefused;observe(Stage::Rig);return;}
    if(!worldJoint||!StillMapped(m,handle)||!GuestControls(m)||paired_melee::channel.Protect(m,now)||
       (localMeleeOwnsRoot&&localMeleeOwnsRoot(m,now))||CoreWindow(m,false,now)!=window)return;
    if(CommitGuestCore(m,[&]{
        const bool watching=(gunshot_draw::activeMask.load(std::memory_order_relaxed)||gunshot_draw::runnerFinisher.load(std::memory_order_relaxed))&&preserveWoundCore;
        if(watching&&preserveWoundCore(m,gunshot_draw::CoreWrite::Before))return false;
        const bool wrote=WriteLocals(slot.layout,frame,nullptr);
        if(watching)preserveWoundCore(m,wrote?gunshot_draw::CoreWrite::Applied:gunshot_draw::CoreWrite::Unverified);
        if(data&&ordinaryPoseBoundary)ordinaryPoseBoundary(data,3);
        return wrote;
    })){
        if(corePoseWritten)corePoseWritten(m,hostDeathPose);
        ++coreApplied;if(blended)++coreBlended;
        infected_playback_trace::journal.Note(m,false,blended?Stage::Blended:Stage::Applied,{now,frame.capturedUs});
    }
}
