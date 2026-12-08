// Observe the existing populated skin call only while the hidden opening joint
// is being probed. A completed hidden skin is diagnostic, never a visible draw.
namespace probe_skin {
struct Plan {std::uint64_t serial{};drawing::Target target{};drawing::Output output{};};
inline std::atomic<Ptr> locals{},models{};
inline std::atomic<std::uint64_t> deadline{};
inline std::mutex mutex;
inline drawing::Target target{};
inline evidence::SkinReads reads{};
inline std::uint64_t serial{};

inline std::uint64_t Begin(const Binding& bag,const MeshView& mesh,unsigned joint){
    if(!bag.prop||!mesh.rows||joint>=mesh.named)return 0;
    std::lock_guard guard(mutex);
    target={};target.binding=bag;target.object=bag.prop;target.group=mesh.group;target.asset=mesh.asset;
    target.hier=mesh.hier;target.joint=joint;target.locals=mesh.rows;target.until=GetTickCount64()+220;
    mem::Read(mesh.group+0xf0,target.models);
    reads={};++serial;deadline.store(target.until,std::memory_order_relaxed);
    models.store(target.models,std::memory_order_relaxed);locals.store(mesh.rows,std::memory_order_release);
    return serial;
}
inline evidence::SkinReads End(std::uint64_t token){
    std::lock_guard guard(mutex);
    if(!token||token!=serial)return {};
    locals.store(0,std::memory_order_release);models.store(0,std::memory_order_relaxed);++serial;
    return reads;
}
inline void Cancel(){
    if(!locals.load(std::memory_order_acquire))return;
    std::lock_guard guard(mutex);
    locals.store(0,std::memory_order_release);models.store(0,std::memory_order_relaxed);++serial;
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
    ++reads.planned;return p;
}
inline void After(const Plan& p,Ptr ctx){
    if(!p.serial)return;
    Ptr buffer{};unsigned done{};measure::Rows inv{},skin{};backpack_track::Point modelPoint{};
    if(!mem::Read(ctx+0xc8,done)||!(done&(1u<<p.output.segment))||
       !mem::Read(p.output.entry,buffer)||buffer!=p.output.header||
       !SameInstance(p.target.binding,Bound(mem::Seat(1)))||
       !mem::Read(p.output.inverse,inv)||!mem::Read(p.output.palette,skin)||
       !measure::SkinOrigin(inv,skin,player_math::IdentityMatrix,modelPoint))return;
    std::lock_guard guard(mutex);
    if(serial!=p.serial||GetTickCount64()>=target.until)return;
    if(!reads.completed)reads.first=modelPoint;
    reads.last=modelPoint;++reads.completed;
}
}
