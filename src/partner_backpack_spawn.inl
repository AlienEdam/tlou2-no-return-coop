struct BagRequest {
    Handle local{},peer{};std::uint64_t art{},until{};bool opened{};
    bool Matches(const BagRequest& other)const{
        return art&&art==other.art&&Same(local,other.local)&&Same(peer,other.peer);
    }
};
inline std::atomic<BagRequest> demand{};
inline std::atomic<BagRequest> loadedBag{};
struct Creation {BagRequest request{};Ptr actor{};};
inline thread_local const Creation* creating{};
inline bool ValidRequest(const BagRequest& r,std::uint64_t now){
    return ready.load(std::memory_order_acquire)&&inventoryPeer.load(std::memory_order_acquire)&&
        negotiated.load(std::memory_order_acquire)&&r.art&&now<r.until&&Same(r.local,mem::Seat(0))&&
        Same(r.peer,mem::Seat(1))&&!Same(r.local,r.peer);
}
inline void Offer(Handle local,Handle remote,const Bag& wanted,std::uint64_t now){
    const BagRequest next{local,remote,wanted.art,now+240,wanted.off};
    const auto old=demand.load(std::memory_order_acquire);
    if(!next.Matches(old)||next.opened!=old.opened||old.until<now+150)demand.store(next,std::memory_order_release);
}
inline bool Descriptor(Ptr desc,Ptr actor){
    Ptr schema{},data{},owner{};std::uint64_t type{};std::uint32_t magic{};
    return desc&&actor&&mem::Read(desc,schema)&&schema==mem::game+0x2afb630&&
        mem::Read(desc+8,type)&&type==0x7811ffd978bca914ULL&&
        mem::Read(desc+0x28,data)&&data&&mem::Read(data,magic)&&magic==0xd00dad00u&&
        mem::Read(data+0x30,owner)&&owner==actor;
}
inline Ptr __fastcall SubmitBag(Ptr descriptor,Ptr errors){
    // Only this one create call inside PlayerBackpackAnimCtrl is redirected.
    // Explicit replicas and a concurrent authentic physical creation keep distinct descriptors.
    const bool explicitPeer=creating&&Descriptor(descriptor,creating->actor);
    const auto r=demand.load(std::memory_order_acquire);const auto now=GetTickCount64();
    if(errors||!ValidRequest(r,now))return explicitPeer?0:stockSubmit(descriptor,errors);
    const auto target=Controller(r.peer);
    if(!Descriptor(descriptor,target.actor))return explicitPeer?0:stockSubmit(descriptor,errors);
    if(!loadedBag.load(std::memory_order_acquire).Matches(r)||
       (explicitPeer&&(!r.opened||!creating->request.Matches(r)))||
       r97_players::ExclusiveFrame(target.actor)||r97_players::Held(target.actor,now)||
       !revive_tracks::drawing.AllowsOrdinary(1,target.actor,r.peer.generation,now))
        return explicitPeer?0:stockSubmit(descriptor,errors);
    std::uint64_t selected{};
    if(!mem::Read(descriptor+0x78,selected)||!partner_hideout::Art(selected))return explicitPeer?0:stockSubmit(descriptor,errors);
    const bool replace=selected!=r.art;
    if(replace&&!mem::Write(descriptor+0x78,r.art))return explicitPeer?0:stockSubmit(descriptor,errors);
    if(replace)++selectedOwnerArt;
    Ptr result{};
    __try{result=stockSubmit(descriptor,errors);}
    __finally{if(replace)mem::Write(descriptor+0x78,selected);}
    if(!result)++factoryMisses;
    return result;
}
inline bool CreateOnVm(const Binding& remote,const native_join::Body& world,const BagRequest& request){
    const Creation pending{request,remote.actor};const auto* previous=creating;creating=&pending;
    bool completed=false;
    __try{
        __try{
            using Create=void(__fastcall*)(Ptr,const native_join::Body*);
            reinterpret_cast<Create>(mem::game+0xafd7f0)(remote.control,&world);completed=true;
        }__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){completed=false;}
    }__finally{creating=previous;}
    return completed;
}
struct Replacement {Binding old{};Handle viewer{};std::uint64_t art{};};
inline thread_local Replacement replacing{};
inline bool DifferentWorn(const Binding& physical,const Binding& remote,std::uint64_t art){
    return PrivatePartner(physical,remote)&&remote.art!=art&&!remote.active&&!remote.visible;
}
inline void FinishReplacement(Handle local,Handle remote){
    const auto old=replacing.old;
    if(!old.prop)return;
    if(!Same(local,replacing.viewer)||!Same(remote,old.owner)||!Same(local,mem::Seat(0))||!Same(remote,mem::Seat(1))){replacing={};return;}
    const auto live=Bound(remote),viewer=ControllerOrProp(local);
    if(!live.prop||Same(live.propHandle,old.propHandle))return;
    Handle parent{};Ptr type{},slot{};std::uint64_t look{};std::uint32_t generation{};
    if(live.art!=replacing.art||!PrivatePartner(viewer,live)||old.actor!=live.actor||old.control!=live.control||
       !PrivatePartner(viewer,old)||mem::Resolve(old.propHandle)!=old.prop||
       !mem::Read(old.prop,type)||type!=mem::game+0x2da2f90||!mem::Read(old.prop+0x80,slot)||slot!=old.propHandle.slot||
       !mem::Read(old.prop+0x94,generation)||generation!=old.propHandle.generation||!mem::Read(old.prop+0x600,parent)||
       !Same(parent,old.owner)||!mem::Read(old.prop+0x180,look)||look!=old.art||
       !Same(local,mem::Seat(0))||!Same(remote,mem::Seat(1))||!SameInstance(Bound(remote),live)){replacing={};return;}
    // The stock controller's cleanup passes its old handle by value. The new
    // owner/skin is bound before retiring the retired-look replica.
    replacing={};auto item=old.propHandle;
    __try{reinterpret_cast<void(__fastcall*)(Handle*)>(mem::game+0x1341480)(&item);++replacedLook;}
    __except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){}
}
inline void ServiceBag(Handle local,Handle remote,std::uint64_t now,void* assets,BagResourcePoll poll){
    FinishReplacement(local,remote);
    const auto r=demand.load(std::memory_order_acquire);
    using evidence::Gate;
    const auto note=[&](Gate gate){
        if(!r.opened||!r.art)return;
        Binding subject{};subject.owner=r.peer;subject.actor=mem::Resolve(r.peer);
        auto event=BagEvent(subject);event.art=r.art;evidence::Note(gate,event);
    };
    if(!assets||!poll){note(Gate::AssetContext);return;}
    if(!Same(r.local,local)||!Same(r.peer,remote)||!ValidRequest(r,now)){
        static thread_local std::uint64_t lastInvalidUntil{};
        if(r.until!=lastInvalidUntil){note(now>=r.until?Gate::Expired:Gate::DemandChanged);lastInvalidUntil=r.until;}
        return;
    }
    const auto n=Controller(remote);
    if(!n.actor||!n.control){note(Gate::SpawnController);return;}
    if(r97_players::ExclusiveFrame(n.actor)||r97_players::Held(n.actor,now)||
       !revive_tracks::drawing.AllowsOrdinary(1,n.actor,remote.generation,now)){note(Gate::Occupied);return;}
    static thread_local BagRequest previous{};
    static thread_local std::uint64_t nextPoll{},nextCreate{};
    if(!previous.Matches(r)){previous=r;nextPoll=nextCreate=0;loadedBag.store({},std::memory_order_release);}
    if(!loadedBag.load(std::memory_order_acquire).Matches(r)){
        if(now<nextPoll){note(Gate::AssetInterval);return;}
        nextPoll=now+250;
        const auto state=poll(assets,r.art);
        if(state!=1){
            ++pendingAssets;
            note(state<0?Gate::AssetFault:Gate::AssetWait);
            return;
        }
        if(!r.Matches(demand.load(std::memory_order_acquire))||!ValidRequest(r,GetTickCount64())){note(Gate::DemandChanged);return;}
        loadedBag.store(r,std::memory_order_release);++readyAssets;
    }
    if(!r.opened)return;
    if(now<nextCreate){note(Gate::CreateInterval);return;}
    if(!SpawnReady(n)){note(Gate::SpawnGuard);return;}
    const auto physical=ControllerOrProp(local),before=Bound(remote);
    const bool replace=DifferentWorn(physical,before,r.art);
    if(!replace&&!CanSpawn(physical,n,{r.art,true})){
        if(!before.prop||before.art!=r.art)note(Gate::SpawnIneligible);
        return;
    }
    alignas(32) native_join::Body world{};
    if(!ReadWorld(n.actor,world)){note(Gate::SpawnWorld);return;}
    const auto still=demand.load(std::memory_order_acquire);const auto current=Controller(remote);
    if(!r.Matches(still)||!still.opened||!ValidRequest(still,GetTickCount64())||current.actor!=n.actor||current.control!=n.control){
        note(still.opened?Gate::DemandChanged:Gate::OfferClosed);return;
    }
    const auto unchanged=[&]{
        const auto check=Bound(remote);
        return SameInstance(check,before)&&DifferentWorn(ControllerOrProp(local),check,r.art);
    };
    if(replace?!unchanged():!CanSpawn(Controller(local),current,{r.art,true})){note(Gate::DemandChanged);return;}
    ++spawnAttempts;nextCreate=now+600;
    if(!CreateOnVm(current,world,r)){note(Gate::CreateFailed);return;}
    if(replace){replacing={before,local,r.art};FinishReplacement(local,remote);}
    const auto seen=Bound(remote);
    if(seen.actor==n.actor&&seen.control==n.control&&seen.art==r.art)++spawnReadbacks;
    else note(Gate::SpawnUnconfirmed);
}
template<class Current> Binding EnsureProp(Handle local,Handle remote,const Bag& wanted,Current current){
    const auto found=Bound(remote);
    if(current()&&inventoryPeer.load(std::memory_order_relaxed)&&Same(local,mem::Seat(0))&&
       Same(remote,mem::Seat(1))&&partner_hideout::Art(wanted.art)&&!Same(local,remote)){
        if(!found.prop)Offer(local,remote,wanted,GetTickCount64());
        else if(found.art!=wanted.art){++otherArtSkipped;Offer(local,remote,wanted,GetTickCount64());}
    }
    return found;
}
