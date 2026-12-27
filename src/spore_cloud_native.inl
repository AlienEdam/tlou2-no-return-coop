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
using spores::Event;using spores::Id;using spores::Types;using spores::Refuse;using spores::journal;
using Pose=nr_enemy::pose::NativePose;
using Handle=native_join::native::Handle;
using WorldFn=void(__fastcall*)(const void*,Id,const void*);
using StartFn=void(__fastcall*)(void*,void*,const void*);
inline WorldFn world{};
inline StartFn start{};
inline thread_local const Event* replay{};
inline thread_local unsigned applied{};
inline thread_local const Event* observed{};
inline bool Known(Id type){return type==Types[0]||type==Types[1];}
inline Id Owner(const void* value){
    Handle handle{};
    if(!value||!nr_enemy::Read(reinterpret_cast<Id>(value),handle)||!handle.slot)return 0;
    const auto body=native_join::native::Resolve(handle);
    Id id{};if(!body||!nr_enemy::Read(body+0xc0,id))return 0;
    return id;
}
inline void Scope(Event& e,const nr_enemy::Link& l){
    e.host=l.hostBoot;e.guest=l.joinBoot;e.run=l.run;e.room=l.encounter;
}
inline bool Local(Id actor){
    return actor&&native_join::native::Player(0)==actor;
}
inline bool Direct(const void* description,Id source=0){
    if(!description||native_join::practiceProfile||!spores::authority.suppress.load())return true;
    const auto l=spores::authority.room.Load();
    const auto d=reinterpret_cast<Id>(description);
    Id kind{},setting{},pose{};Event e{};Scope(e,l);
    if(!nr_enemy::Read(d+8,kind)||kind!=0xf9e2d36ef032b1f0ULL||
       !nr_enemy::Read(d+0x28,setting)||!setting||!nr_enemy::Read(setting,e.type)||!Known(e.type))return true;
    if(Local(source))return true;
    if(nr_enemy::Read(d+0x20,pose)&&pose)nr_enemy::Read(pose,e.xyz);
    // Name the body and its melee move. r826 refused one cloud the host never made.
    const auto body=source?guest_combat::Identify(source):guest_combat::Actor{};
    if(body.id&&body.Matches(source)){
        e.owner=body.id;
        if(spores::currentMove)e.serial=spores::currentMove(source);
    }
    Refuse(GetTickCount64(),"host owns direct cloud",e);return false;
}
inline void __fastcall World(const void* pose,Id type,const void* owner){
    if(!Known(type))return world(pose,type,owner);
    const auto saved=GetLastError();
    const bool guest=spores::authority.suppress.load();
    const auto l=spores::authority.room.Load();
    Handle handle{};
    if(native_join::practiceProfile||(!guest&&!spores::Paired(l))||
       (guest&&owner&&nr_enemy::Read(reinterpret_cast<Id>(owner),handle)&&Local(native_join::native::Resolve(handle)))){
        SetLastError(saved);return world(pose,type,owner);
    }
    Event e{};Scope(e,l);e.type=type;
    const bool read=pose&&nr_enemy::Read(reinterpret_cast<Id>(pose),e.xyz)&&e.Origin().known;
    if(guest){
        Refuse(GetTickCount64(),"host owns wrapped cloud",e);SetLastError(saved);return;
    }
    auto prior=observed;observed=read?&e:nullptr;SetLastError(saved);world(pose,type,owner);observed=prior;
}
// Start has copied the preset into this one process. Keep the stock fade
// where possible, shortening it too when only part of the fade remains.
inline unsigned ApplyRemaining(Id ptr,unsigned ms,float tail){
    const float seconds=ms*.001f;
    const float fade=(std::min)(tail,seconds);
    const float decay=seconds-fade;
    float a{},b{};
    if(!native_join::native::Write(ptr+0x588,decay)||
       (fade!=tail&&!native_join::native::Write(ptr+0x524,fade))||
       !nr_enemy::Read(ptr+0x588,a)||!nr_enemy::Read(ptr+0x524,b)||a!=decay||b!=fade)return 0;
    return static_cast<unsigned>(std::lround((a+b)*1000.f));
}
inline void __fastcall Start(void* cloud,void* source,const void* owner){
    if(!cloud){
        if(replay){Refuse(GetTickCount64(),"stock allocation failed",*replay);return;}
        // These two direct callers still invoke Start after a refused allocation.
        const auto caller=reinterpret_cast<Id>(_ReturnAddress())-base;
        if(caller==retail::cloudStartA||caller==retail::cloudStartB){
            const auto room=spores::authority.room.Load();
            if(room.host&&spores::Paired(room)){Event e{};Scope(e,room);Refuse(GetTickCount64(),"host cloud allocation failed",e);}
            return;
        }
    }
    const auto link=spores::authority.room.Load();
    if(!replay&&(!link.host||!spores::Paired(link)||native_join::practiceProfile))return start(cloud,source,owner);
    const auto began=GetTickCount64();
    start(cloud,source,owner);
    const auto saved=GetLastError();
    const auto ptr=reinterpret_cast<Id>(cloud);
    Event e{};float decay{},tail{};
    const bool typed=nr_enemy::Read(ptr+0x580,e.type);
    if(!Known(e.type)&&!replay){
        // Recorded only. A cloud of another type stays on this PC.
        Scope(e,link);nr_enemy::Read(ptr+0x540,e.xyz);Refuse(GetTickCount64(),typed?"cloud type not shared":"cloud type unreadable",e);
    }else if(typed&&Known(e.type)){
        const auto now=GetTickCount64();Scope(e,link);
        // Lifetime is the configured decay start plus the stock retirement
        // tail. Stock may shorten exposure or interrupt the effect locally.
        if(!nr_enemy::Read(ptr+0x588,decay)||!nr_enemy::Read(ptr+0x524,tail)||
           !std::isfinite(decay+tail)||decay<0||tail<0||decay+tail>120||
           !nr_enemy::Read(ptr+0x540,e.xyz)||!e.Origin().known)Refuse(now,"invalid stock readback");
        else{
            if(replay){
                if(replay->type==e.type)applied=ApplyRemaining(ptr,replay->remaining,tail);
            }else{
                e.duration=static_cast<unsigned>(std::lround((decay+tail)*1000.f));
                if(observed&&observed->type==e.type)e.xyz=observed->xyz;
                e.owner=Owner(owner);
                spores::channel.Created(link,e,began);
            }
        }
    }
    SetLastError(saved);
}
inline void Service(const nr_enemy::Link& l,Id now){
    Event e{};
    const auto safe=[](){return r15_context::OwnsIdleFrame()&&SpawnManagerFree();};
    if(!spores::channel.Take(l,now,e,safe))return;
    const auto version=scopeVersion.load();
    if(!spores::authority.Active(l)){Refuse(now,"capability unavailable",e);return;}
    using Resource=std::uintptr_t(__fastcall*)(Id,unsigned);
    if(!world||!start||!base||!reinterpret_cast<Resource>(base+retail::cloudResource)(e.type,0)){
        Refuse(now,"stock resource unavailable",e);return;
    }
    Pose pose{};std::copy_n(e.xyz.begin(),3,pose.position.begin());
    // World effects use the stock no-owner path. A sender handle is never
    // transplanted to this process. Guest stock handles all local exposure.
    const Handle empty{0,0,1};
    const auto current=spores::authority.room.Load();
    const auto tick=GetTickCount64();
    if(current.host||!spores::Paired(current)||!e.Matches(current)||version!=scopeVersion.load()||
       !spores::authority.Active(l)){Refuse(tick,"room or capability changed",e);return;}
    if(!safe()){Refuse(tick,"process manager changed",e);return;}
    applied=0;replay=&e;world(&pose,e.type,&empty);replay=nullptr;
    if(!applied){Refuse(tick,"stock start or duration unverified",e);return;}
    journal.Add({tick,"spawned","guest stock start",e,applied});
}
}
