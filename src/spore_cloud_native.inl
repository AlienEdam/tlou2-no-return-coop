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
inline void __fastcall World(const void* pose,Id type,const void* owner){
    if(!Known(type))return world(pose,type,owner);
    const auto saved=GetLastError();
    const auto now=GetTickCount64();const auto l=channel.Raw();
    Event e{};Scope(e,l);e.type=type;
    if(!l.Fresh(now)||!nr_enemy::Read(reinterpret_cast<Id>(pose),e.xyz)||!e.Origin().known){
        SetLastError(saved);return world(pose,type,owner);
    }
    e.owner=Owner(owner,l.host);
    if(!l.host){
        std::unique_lock lock(guard,std::try_to_lock);
        if(lock&&recent.Matched(e,now,false)){Refuse(now,"already mirrored",e);SetLastError(saved);return;}
    }
    auto prior=observed;observed=&e;SetLastError(saved);world(pose,type,owner);observed=prior;
}
inline void __fastcall Start(void* cloud,void* source,const void* owner){
    if(!cloud&&replay){Refuse(GetTickCount64(),"stock allocation failed",*replay);return;}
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
            e.duration=static_cast<unsigned>((decay+tail)*1000.f+.5f);
            if(observed&&observed->type==e.type)e.xyz=observed->xyz;
            e.owner=Owner(owner,l.host);
            if(replay&&replay->type==e.type)started=true;
            else if(l.Fresh(now)&&l.host)spores::channel.Created(l,e,now);
            else if(l.Fresh(now)){
                std::unique_lock lock(guard,std::try_to_lock);
                if(lock){recent.Add(e,now,false);journal.Add({now,"stock","guest created",e});}
                else Refuse(now,"stock history busy",e);
            }
        }
    }
    SetLastError(saved);
}
inline void Service(const nr_enemy::Link& l,Id now){
    Event e{};
    if(!spores::channel.Take(l,now,e))return;
    {
        std::unique_lock lock(guard,std::try_to_lock);
        if(!lock){Refuse(now,"history busy",e);return;}
        if(recent.Matched(e,now,true)){Refuse(now,"guest stock already created",e);return;}
    }
    using Resource=std::uintptr_t(__fastcall*)(Id,unsigned);
    if(!world||!start||!base||!reinterpret_cast<Resource>(base+retail::cloudResource)(e.type,0)){
        Refuse(now,"stock resource unavailable",e);return;
    }
    const auto current=channel.Raw();
    if(current.host||!current.Fresh(GetTickCount64())||!e.Matches(current)){Refuse(now,"room changed",e);return;}
    Pose pose{};std::copy_n(e.xyz.begin(),3,pose.position.begin());
    // World effects use the stock no-owner path. A sender handle is never
    // transplanted to this process. Guest stock handles all local exposure.
    const Handle empty{0,0,1};
    started=false;replay=&e;world(&pose,e.type,&empty);replay=nullptr;
    if(!started){Refuse(now,"no stock start",e);return;}
    journal.Add({now,"spawned","guest stock start",e});
    std::unique_lock lock(guard,std::try_to_lock);
    if(lock)recent.Add(e,now,true);else Refuse(now,"mirror history busy",e);
}
}
