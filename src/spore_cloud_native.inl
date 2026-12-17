// Both native spawn paths must wait for a pass outside the locked tree walk.
inline bool SpawnManagerFree(){
    std::uintptr_t manager{};std::uint64_t owner{};
    return base&&nr_enemy::Read(base+0x4250bb0+0x13*8,manager)&&manager&&
        nr_enemy::Read(manager+0x180,owner)&&!owner;
}
// Called from the stock world-cloud wrapper and its shared start routine.
// The wire contains no native handles. Only locally loaded stock settings may
// create effects, on the guest's serialized game callback.
namespace cloud_native {
using spores::Event;using spores::Id;using spores::Types;using spores::Recent;using spores::Refuse;using spores::journal;
using Pose=nr_enemy::pose::NativePose;
using Handle=native_join::native::Handle;
using WorldFn=void(__fastcall*)(const void*,Id,const void*);
using StartFn=void(__fastcall*)(void*,void*,const void*);
inline WorldFn world{};
inline StartFn start{};
inline Recent recent;
inline std::mutex guard;
inline thread_local const Event* replay{};
inline thread_local bool started{};
inline thread_local const Event* observed{};
inline bool Known(Id type){return type==Types[0]||type==Types[1];}
inline Id Owner(const void* value,bool host){
    Handle handle{};
    if(!value||!nr_enemy::Read(reinterpret_cast<Id>(value),handle)||!handle.slot)return 0;
    const auto body=native_join::native::Resolve(handle);
    Id id{};if(!body||!nr_enemy::Read(body+0xc0,id))return 0;
    if(host)return id;
    nr_enemy::View row{};
    return book.TryLocal(id,row)&&row.paired?row.peerId:0;
}
inline void Scope(Event& e,const nr_enemy::Link& l){
    e.host=l.hostBoot;e.guest=l.joinBoot;e.run=l.run;e.room=l.encounter;
}
// Reserve before either route can allocate. Keep the reservation through
// stock failure: a refused emission must not be retried by the other route.
inline bool Claim(const Event& e,Id now,bool mirror){
    std::unique_lock lock(guard,std::try_to_lock);
    if(!lock){Refuse(now,"history busy",e);return false;}
    if(recent.Matched(e,now,mirror)){
        Refuse(now,mirror?"guest stock already created":"already mirrored",e);return false;
    }
    if(!recent.Add(e,now,mirror)){Refuse(now,"history full",e);return false;}
    return true;
}
// Direct callers bypass World. Their finalized spawn description holds
// pointers to the local preset and pose. Leave other process kinds alone.
inline bool Direct(const void* description){
    if(!description)return true;
    const auto now=GetTickCount64();const auto l=channel.Raw();
    if(l.host||!l.Fresh(now))return true;
    const auto d=reinterpret_cast<Id>(description);
    Id kind{},setting{},pose{};Event e{};Scope(e,l);
    if(!nr_enemy::Read(d+8,kind)||kind!=0xf9e2d36ef032b1f0ULL||
       !nr_enemy::Read(d+0x28,setting)||!setting||!nr_enemy::Read(setting,e.type)||!Known(e.type)||
       !nr_enemy::Read(d+0x20,pose)||!pose||!nr_enemy::Read(pose,e.xyz)||!e.Origin().known)return true;
    return Claim(e,now,false);
}
inline void __fastcall World(const void* pose,Id type,const void* owner){
    if(!Known(type))return world(pose,type,owner);
    const auto saved=GetLastError();
    const auto now=GetTickCount64();const auto l=channel.Raw();
    Event e{};Scope(e,l);e.type=type;
    if(!l.Fresh(now)||!nr_enemy::Read(reinterpret_cast<Id>(pose),e.xyz)||!e.Origin().known){
        SetLastError(saved);return world(pose,type,owner);
    }
    e.owner=Owner(owner,l.host);
    if(!l.host&&!Claim(e,now,false)){SetLastError(saved);return;}
    auto prior=observed;observed=&e;SetLastError(saved);world(pose,type,owner);observed=prior;
}
inline void __fastcall Start(void* cloud,void* source,const void* owner){
    if(!cloud){
        if(replay){Refuse(GetTickCount64(),"stock allocation failed",*replay);return;}
        // These two direct callers still invoke Start after a refused allocation.
        const auto caller=reinterpret_cast<Id>(_ReturnAddress())-base;
        if(caller==retail::cloudStartA||caller==retail::cloudStartB)return;
    }
    const auto began=GetTickCount64();
    start(cloud,source,owner);
    const auto saved=GetLastError();
    const auto ptr=reinterpret_cast<Id>(cloud);
    Event e{};float decay{},tail{};
    if(nr_enemy::Read(ptr+0x580,e.type)&&Known(e.type)){
        const auto now=GetTickCount64();const auto l=channel.Raw();Scope(e,l);
        // Lifetime is the configured decay start plus the stock retirement
        // tail. Stock may shorten exposure or interrupt the effect locally.
        if(!nr_enemy::Read(ptr+0x588,decay)||!nr_enemy::Read(ptr+0x524,tail)||
           !std::isfinite(decay+tail)||decay<0||tail<0||decay+tail>120||
           !nr_enemy::Read(ptr+0x540,e.xyz)||!e.Origin().known)Refuse(now,"invalid stock readback");
        else{
            e.duration=static_cast<unsigned>((decay+tail)*1000.f);
            if(observed&&observed->type==e.type)e.xyz=observed->xyz;
            e.owner=Owner(owner,l.host);
            if(replay&&replay->type==e.type)started=true;
            else if(l.Fresh(now)&&l.host)spores::channel.Created(l,e,began);
            else if(l.Fresh(now))journal.Add({now,"stock","guest created",e});
        }
    }
    SetLastError(saved);
}
inline void Service(const nr_enemy::Link& l,Id now){
    Event e{};
    const auto safe=[](){return r15_context::OwnsIdleFrame()&&SpawnManagerFree();};
    if(!spores::channel.Take(l,now,e,safe))return;
    const auto version=scopeVersion.load();
    if(!r97_melee::playerDodges.CloudReadyForReplay(version)){Refuse(now,"capability unavailable",e);return;}
    using Resource=std::uintptr_t(__fastcall*)(Id,unsigned);
    if(!world||!start||!base||!reinterpret_cast<Resource>(base+retail::cloudResource)(e.type,0)){
        Refuse(now,"stock resource unavailable",e);return;
    }
    Pose pose{};std::copy_n(e.xyz.begin(),3,pose.position.begin());
    // World effects use the stock no-owner path. A sender handle is never
    // transplanted to this process. Guest stock handles all local exposure.
    const Handle empty{0,0,1};
    const auto current=channel.Raw();
    const auto tick=GetTickCount64();
    if(current.host||!current.Fresh(tick)||!e.Matches(current)||version!=scopeVersion.load()||
       !r97_melee::playerDodges.CloudReadyForReplay(version)){Refuse(tick,"room or capability changed",e);return;}
    if(!safe()){Refuse(tick,"process manager changed",e);return;}
    if(!e.Timely(tick)){Refuse(tick,"expired at factory",e);return;}
    if(!Claim(e,tick,true))return;
    started=false;replay=&e;world(&pose,e.type,&empty);replay=nullptr;
    if(!started){Refuse(tick,"no stock start",e);return;}
    journal.Add({tick,"spawned","guest stock start",e});
}
}
