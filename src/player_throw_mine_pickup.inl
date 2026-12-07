// Included inside player_throw_mine. The physical pickup controller is bound to its projectile.
inline constexpr Pin Pickup{"item-pickup controller owner and requesting player handles",0x8808f0,0xc6,0xf58be0df7d929d64ULL};
inline constexpr Pin Interaction{"a mine creates one pickup controller with its definition and owning body",0x11c7cc7,0x5c,0x1aef18548dc66c11ULL};
inline constexpr Pin ControlOwner{"pickup control stores the owning process generation",0x1bb8f75,0x32,0x9591ec4539cb6e27ULL};
inline constexpr Pin Accepted{"stock inventory path retires its physical item",0x881adf,0x38,0x6fb45dba74a5c704ULL};
inline constexpr Pin RetireBody{"stock process retirement",0x1341470,0xa,0x1180fac613c68bc7ULL};
inline constexpr Pin Enable{"stock per-interactable availability",0x1bbb570,0x4c,0xbe2235ee5c153254ULL};
inline constexpr Pin EnableMine{"only the settled projectile's own pickup becomes available",0x11cea3e,0x11,0x8cd19d997c4eb6fcULL};
inline constexpr Pin ControlCtor{"stock pickup controller vtable",0x87a480,0x76,0x3d6466e096b0c64fULL};
inline constexpr Ptr ControlTable=0x2c2bbd0;
using PickupFn=void(__fastcall*)(Ptr,const void*,Ptr,bool*);
using RetireFn=void(__fastcall*)(Ptr);
using EnableFn=void(__fastcall*)(Ptr,bool,bool);
inline PickupFn stockPickup{};inline RetireFn stockRetire{};inline EnableFn stockEnable{};
inline thread_local const i::Object* activePickup{};
inline std::atomic<Id> pickupSent{},pickupDenied{};
inline id::Body ControlBody(Ptr control,Ptr table){
    Ptr actual{},again{};
    if(!control||!id::Read(control,actual)||actual!=table)return {};
    const auto bound=id::Handle(control+0x10);const auto process=id::Resolve(bound);
    return process&&id::Read(process+0x4a8,again)&&again==control?bound:id::Body{};
}
inline i::Object PickupObject(Ptr component,Id now){
    if(!s::channel.Enabled()||!i::objects.Recent(now))return {};
    const auto body=ControlBody(component,base+ControlTable);
    if(!body)return {};
    const auto r=i::objects.ByBody(body,now);const auto ctx=s::channel.Current(now);
    return r&&r.item==s::TrapMineItem&&i::Here(r,ctx,s::channel.Bodies(now),now)?r:i::Object{};
}
template<class Remove,class Publish>
bool OnRetrieval(const i::Object& row,id::Body physical,Id now,Remove claim,Publish publish){
    if(!physical||!row.local||row.item!=s::TrapMineItem||row.projectile!=physical||!claim(row,now))return false;
    s::Event e;e.kind=s::Kind::MineRemove;e.cue=s::TrapMineItem;e.objectId=row.number;
    return publish(row.ctx,e,now);
}
inline void __fastcall RetireHook(Ptr p){
    if(reinterpret_cast<Ptr>(_ReturnAddress())==base+0x881b17)world_resources::native::Retiring(p);
    if(activePickup&&reinterpret_cast<Ptr>(_ReturnAddress())==base+0x881b17){
        const auto saved=GetLastError();const auto now=GetTickCount64();
        if(OnRetrieval(*activePickup,id::BodyOf(p),now,&i::RemoveMine,
               [](const auto& ctx,const auto& e,Id at){return s::channel.Publish(ctx,e,at);}))++pickupSent;
        SetLastError(saved);
    }
    stockRetire(p);
}
inline void InvokePickup(const i::Object& row,Ptr control,const void* input,Ptr mode,bool* result){
    const auto* old=activePickup;activePickup=&row;
    __try{stockPickup(control,input,mode,result);}__finally{activePickup=old;}
}
inline void __fastcall PickupHook(Ptr control,const void* input,Ptr mode,bool* result){
    const auto saved=GetLastError();const auto row=PickupObject(control,GetTickCount64());
    if(!row){
        SetLastError(saved);
        if(world_resources::native::Intercept(control,input,mode,result))return;
        SetLastError(saved);stockPickup(control,input,mode,result);return;
    }
    const auto picker=input?id::Handle(reinterpret_cast<Ptr>(input)):id::Body{};
    if(!row.local||row.phase!=i::Phase::Flight||picker!=row.owner||!id::Resolve(picker)){
        if(result)*result=false;
        ++pickupDenied;SetLastError(saved);return;
    }
    SetLastError(saved);InvokePickup(row,control,input,mode,result);
}
inline void __fastcall EnableHook(Ptr control,bool on,bool extra){
    if(on&&reinterpret_cast<Ptr>(_ReturnAddress())==base+0x11cea4f){
        const auto saved=GetLastError();const auto row=PickupObject(control,GetTickCount64());
        if(row&&(!row.local||row.phase!=i::Phase::Flight))on=false;
        SetLastError(saved);
    }
    stockEnable(control,on,extra);
}
