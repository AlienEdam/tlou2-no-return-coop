// Included in animation after the private locator and independently evaluated rig readers.
namespace copy_evaluation {
namespace commit=tw_player_root_commit;
namespace owner=tw_player_root_owner;
using Entry=commit::PassEntry;
// The dispatcher can update a related object. The actual writer identifies its receiver independently.
struct JobContext;
inline thread_local JobContext* activeJob{};
struct JobContext {
    JobContext* previous{activeJob};
    unsigned type{};bool alternative{};mem::Handle subject{};Entry writtenCopy{};
    JobContext(unsigned kind,bool alt,mem::Handle who):type(kind),alternative(alt),subject(who){activeJob=this;}
    ~JobContext(){activeJob=previous;}
};
inline Entry Begin(std::uintptr_t actor){
    Entry e{};
    if(!actor||commit::networkSetDepth||actor!=owner::passActor.load(std::memory_order_acquire)||
       !TryAcquireSRWLockShared(&commit::admissionLock))return e;
    const auto& t=owner::target;
    if(t.actor==actor&&t.serial&&root_write::Current(root_write::Writer::PartnerCache,mem::Resolve(t.partner)==actor,actor)&&t.access.mode!=owner::RootMode::Blocked&&GetTickCount64()<=t.expires&&
       mem::Read(actor+0x100,e.entry)&&commit::Unparented(e.entry.parent)){
        e.actor=actor;e.generation=t.partner.generation;e.accepted={t.serial,t.frame,t.lowerSeq,t.upperSeq};
    }
    ReleaseSRWLockShared(&commit::admissionLock);return e;
}
inline bool Current(const Entry& e,commit::Selection& out){
    if(!TryAcquireSRWLockShared(&commit::admissionLock))return false;
    const bool ok=owner::Select(e.actor,e.generation,out)&&out.serial==e.accepted.serial&&
                  !std::memcmp(&out.frame,&e.accepted.frame,sizeof(out.frame));
    ReleaseSRWLockShared(&commit::admissionLock);return ok;
}
inline void End(const Entry& e,unsigned pass){
    if(!e.actor||commit::networkSetDepth)return;
    commit::Frame after{};
    const auto partner=mem::Seat(1);
    if(!root_write::Current(root_write::Writer::PartnerCache,partner.generation==e.generation&&mem::Resolve(partner)==e.actor,e.actor)||!mem::Read(e.actor+0x100,after))return;
    const auto drift=commit::PassDrift(e,after,e.accepted);
    if(drift==commit::Divergence::None)return;
    // Frame publication and binding changes share renderLock. Never wait on a native job.
    std::unique_lock g(renderLock,std::try_to_lock);
    if(!g)return;
    commit::Selection current{};
    if(!Current(e,current)||commit::PassDrift(e,after,current)!=drift)return;
    const auto same=[&]{
        commit::Frame live{};
        return Current(e,current)&&mem::Read(e.actor+0x100,live)&&commit::StillPassFrame(e,after,live,current);
    };
    const auto lease=publishedBinding.load();
    if(!lease||!TraceSeat(lease,SeatRole::Partner,e.actor,lease->look,TracePurpose::Placement)||!same())return;
    tw_trace::CopyPass row{};
    row.tick=GetTickCount64();row.pass=pass;row.serial=current.serial;row.lower=current.lowerSeq;row.upper=current.upperSeq;
    row.inside=drift==commit::Divergence::InsidePass;
    row.target=BodyPose(current.frame.local);row.entry=BodyPose(e.entry.local);row.before=BodyPose(after.local);
    row.hasRigBefore=TraceSkeleton(e.actor,row.rigBefore);
    row.completed=commit::ReassertPass([&]{
        commit::NetworkSetScope own;
        return tw_player_locator::Apply(mem::game,e.actor,current.frame.local,same,&row.issued);
    });
    if(same()&&lease==publishedBinding.load()){
        row.hasBody=TraceBody(e.actor,row.bodyAfter);row.hasRig=TraceSkeleton(e.actor,row.rigAfter);
    }
    tw_trace::copyPasses.Note(row);
}
using ChangedFn=std::uintptr_t(__fastcall*)(std::uintptr_t);
inline ChangedFn stockChanged{};
inline std::uintptr_t LocatorChangedImplementation(std::uintptr_t actor, void* callerAddress){
    if(!actor||actor!=owner::passActor.load(std::memory_order_acquire)||commit::networkSetDepth)return stockChanged(actor);
    const auto error=GetLastError();
    const auto e=Begin(actor);
    const auto caller=reinterpret_cast<std::uintptr_t>(callerAddress);
    const bool divergent=commit::PassDrift(e,e.entry,e.accepted)==commit::Divergence::BeforePass;
    SetLastError(error);const auto result=stockChanged(actor);const auto afterError=GetLastError();
    if(divergent){
        commit::Frame after{};commit::Selection selected{};
        if(Current(e,selected)&&mem::Read(actor+0x100,after)&&commit::Unparented(after.parent)&&
           commit::SameParent(after.parent,e.entry.parent)&&native_join::ValidBody(after.local)){
            tw_trace::NativeCopyWriter w{};
            w.tick=GetTickCount64();w.receiver=actor;w.generation=e.generation;w.serial=selected.serial;
            w.lower=selected.lowerSeq;w.upper=selected.upperSeq;
            if(caller>=mem::game&&caller-mem::game<0x4000000)w.callerReturnRva=caller-mem::game;
            w.target=BodyPose(selected.frame.local);w.written=BodyPose(e.entry.local);w.afterRefresh=BodyPose(after.local);
            w.matchedAfterRefresh=commit::SameOutput(after.local,selected.frame.local);
            if(activeJob){
                w.jobType=activeJob->type;w.alternative=activeJob->alternative;
                w.jobHandle=activeJob->subject.slot;w.jobGeneration=activeJob->subject.generation;
                if(!w.matchedAfterRefresh)activeJob->writtenCopy=e;
            }
            tw_trace::copyPasses.NoteWriter(w);
            if(!activeJob&&!w.matchedAfterRefresh)End(e,3);
        }
    }
    SetLastError(afterError);return result;
}
inline std::uintptr_t __fastcall LocatorChanged(std::uintptr_t actor){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::Locator,actor,0,0,0,_ReturnAddress(),-1);
    const auto result=LocatorChangedImplementation(actor,_ReturnAddress());
    return edge.Result(result);
}
}
