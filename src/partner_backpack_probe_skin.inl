// Observe the existing populated skin call only while the hidden opening joint
// is being probed. A completed hidden skin is diagnostic, never a visible draw.
namespace probe_skin {
using Mark=evidence::FrameMark;
inline std::uint64_t Frame(){return native_join::shared.frames.load(std::memory_order_relaxed);}
struct Plan {std::uint64_t serial{};drawing::Target target{};drawing::Output output{};std::uint64_t frame{};};
inline std::atomic<Ptr> locals{},models{},prop{};
inline std::atomic<std::uint64_t> deadline{};
inline std::mutex mutex;
inline drawing::Target target{};
inline evidence::SkinReads reads{};
inline std::uint64_t serial{},lastSampleFrame{};
inline float previousPhase{-1};
inline evidence::ProbePoint previousPoint{};
inline bool previousPointValid{};
inline evidence::Event event{};
// Called with mutex held. Frame serials come from the game-frame callback on both seats.
inline void MarkFrame(std::uint64_t frame,Mark mark,float phase=-1,float motion=-1){
    if(!frame)return;
    if(!reads.firstFrame)reads.firstFrame=frame;
    reads.lastFrame=(std::max)(reads.lastFrame,frame);
    evidence::outfits.Frame(event,frame,mark,motion);
    if(frame<reads.firstFrame||frame-reads.firstFrame>=reads.frames.size()){++reads.outsideFrameWindow;return;}
    auto& f=reads.frames[frame-reads.firstFrame];f.flags|=1u<<unsigned(mark);
    if(phase>=0)f.phase=phase;
    if(motion>=0)f.motion=(std::max)(motion,f.motion);
}
inline void Sample(std::uint64_t token,std::uint64_t frame,float phase,float motion,const evidence::ProbePoint* point){
    std::lock_guard guard(mutex);
    if(!token||token!=serial||!frame)return;
    MarkFrame(frame,Mark::Sample,phase,motion);
    if(phase>=0){
        MarkFrame(frame,Mark::PhaseRead,phase);
        if(lastSampleFrame&&frame>lastSampleFrame&&previousPhase>=0&&phase>previousPhase){
            MarkFrame(frame,Mark::PhaseAdvanced,phase);
            if(previousPhase>0)MarkFrame(frame,Mark::Evaluated);
        }
    }
    if(point&&previousPointValid&&frame>lastSampleFrame&&*point!=previousPoint)MarkFrame(frame,Mark::Evaluated);
    previousPointValid=point!=nullptr;if(point)previousPoint=*point;
    lastSampleFrame=frame;previousPhase=phase;
}

inline std::uint64_t Begin(const Binding& bag,const MeshView& mesh,unsigned joint,const evidence::Event& owner={}){
    if(!bag.prop||!mesh.rows||joint>=mesh.named)return 0;
    std::lock_guard guard(mutex);
    target={};target.binding=bag;target.object=bag.prop;target.group=mesh.group;target.asset=mesh.asset;
    target.hier=mesh.hier;target.joint=joint;target.locals=mesh.rows;target.until=GetTickCount64()+220;
    mem::Read(mesh.group+0xf0,target.models);
    reads={};event=owner;previousPhase=-1;previousPointValid=false;lastSampleFrame=0;++serial;prop.store(bag.prop,std::memory_order_release);deadline.store(target.until,std::memory_order_relaxed);
    models.store(target.models,std::memory_order_relaxed);locals.store(mesh.rows,std::memory_order_release);
    return serial;
}
inline evidence::SkinReads End(std::uint64_t token){
    std::lock_guard guard(mutex);
    if(!token||token!=serial)return {};
    evidence::outfits.Window(event,reads);
    prop.store(0,std::memory_order_release);locals.store(0,std::memory_order_release);models.store(0,std::memory_order_relaxed);++serial;
    return reads;
}
inline void Cancel(){
    if(!prop.load(std::memory_order_acquire))return;
    std::lock_guard guard(mutex);
    if(!prop.load())return;
    evidence::outfits.Window(event,reads);
    prop.store(0,std::memory_order_release);locals.store(0,std::memory_order_release);models.store(0,std::memory_order_relaxed);++serial;
}
// The existing backpack pose publisher receives the private prop in job+8.
template<class Publish> Ptr Published(Ptr job,Publish stock){
    const auto wanted=prop.load(std::memory_order_acquire);
    if(!wanted)return stock(job);
    const auto saved=GetLastError();Ptr object{};std::uint64_t token{};
    const auto frame=Frame();
    if(job&&mem::Read(job+8,object)&&object==wanted){
        std::lock_guard guard(mutex);
        if(prop.load()==object&&GetTickCount64()<target.until)token=serial;
    }
    SetLastError(saved);const auto result=stock(job);const auto error=GetLastError();
    if(token){
        const auto live=Bound(mem::Seat(1));
        std::lock_guard guard(mutex);
        if(token==serial&&!live.active&&!live.visible&&SameInstance(target.binding,live)&&GetTickCount64()<target.until)
            MarkFrame(frame,Mark::PoseJob);
    }
    SetLastError(error);return result;
}
inline Plan Before(Ptr ctx,Ptr src,unsigned segment,unsigned flags){
    const Ptr watch=locals.load(std::memory_order_acquire);
    if(!watch||!(flags&8)||segment>=32||!ctx||!src)return {};
    if(GetTickCount64()>=deadline.load(std::memory_order_relaxed)){
        std::lock_guard guard(mutex);
        if(GetTickCount64()>=target.until){locals.store(0,std::memory_order_release);models.store(0,std::memory_order_relaxed);}
        return {};
    }
    Ptr entries{},local{},model{};
    if(!mem::Read(ctx+0x40,entries)||!entries||!mem::Read(entries,local)||!mem::Read(entries+8,model)||
       (local!=watch&&(!model||model!=models.load(std::memory_order_relaxed))))return {};
    std::lock_guard guard(mutex);
    if(locals.load()!=watch||GetTickCount64()>=target.until||
       (local&&local!=target.locals)||(model&&model!=target.models))return {};
    ++reads.matched;
    Plan p{serial,target};
    if(!drawing::OutputFor(target,ctx,src,segment,entries,p.output))return {};
    p.frame=Frame();++reads.planned;return p;
}
inline void After(const Plan& p,Ptr ctx){
    if(!p.serial)return;
    Ptr buffer{};unsigned done{};measure::Rows inv{},skin{};backpack_track::Point modelPoint{};
    const auto live=Bound(mem::Seat(1));
    if(live.active||live.visible||!mem::Read(ctx+0xc8,done)||!(done&(1u<<p.output.segment))||
       !mem::Read(p.output.entry,buffer)||buffer!=p.output.header||
       !SameInstance(p.target.binding,live)||
       !mem::Read(p.output.inverse,inv)||!mem::Read(p.output.palette,skin)||
       !measure::SkinOrigin(inv,skin,player_math::IdentityMatrix,modelPoint))return;
    std::lock_guard guard(mutex);
    if(serial!=p.serial||GetTickCount64()>=target.until)return;
    if(!reads.completed)reads.first=modelPoint;
    reads.last=modelPoint;++reads.completed;MarkFrame(p.frame,Mark::Skinned);
}
}
