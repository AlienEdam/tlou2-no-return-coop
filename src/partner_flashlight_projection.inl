// The retail renderer copies its solved lighting bank into a private scene snapshot.
// The primary cone consumes the first two vectors of each submitted row.
struct ProjectionCounts {
    std::atomic<Id> ownerFrames{},ownerSamples{},signedFrames{},selected{},corrected{},readbacks{},origins{},tooFar{};
    std::atomic<Id> strapCallbacks{},strapOwner{},strapPose{},strapSetter{};
    std::atomic<Id> ownerAxis{},peerAxis{};
} inline projectionCounts;
inline std::atomic<unsigned> projectionRow{32}; // Gameplay hint only. Revalidate both weak handles in the actual copy.
inline constexpr unsigned ProjectorStride=0xd0,ProjectorCount=32;
struct SubmittedOwner {Handle actor{},container{},light{};State state{};Id time{};};
inline std::mutex projectedOwnerLock;
inline SubmittedOwner projectedOwner;
inline Handle sourceActor{};
inline native_join::Place sourcePlace{};
inline std::atomic<Id> sourceScope{};
inline std::atomic<bool> ownerObserved{};
inline void ScopeProjection(Handle actor,native_join::Place place){
    std::lock_guard lock(projectedOwnerLock);
    if(sourceActor==actor&&sourcePlace==place)return;
    sourceActor=actor;sourcePlace=place;projectedOwner={};ownerObserved=false;
    sourceScope.fetch_add(1,std::memory_order_release);
}
inline void ForgetProjectedOwner(){
    if(!ownerObserved.load(std::memory_order_acquire))return;
    std::lock_guard lock(projectedOwnerLock);projectedOwner={};ownerObserved=false;
}

inline bool Renderable(std::uintptr_t address){
    std::uint8_t flags{};
    // Retail skips rows other than active registered cone lights. A special particle-light definition has its own path.
    return mem::Read(address+0x60,flags)&&(flags&0x0f)==3;
}
inline bool CurrentRow(std::uintptr_t row,unsigned index,Handle& lamp,Handle& container){
    Handle current{};unsigned actual{};
    if(!mem::Read(row+0x50,lamp)||!mem::Read(mem::game+Pool+index*ProjectorStride,current)||!Same(current,lamp))return false;
    const auto job=mem::Resolve(lamp);
    if(!job||!mem::Read(job+0x1a0,actual)||actual!=index||!mem::Read(job+0x190,container)||!mem::Resolve(container))return false;
    container.reserved=0;lamp.reserved=0;return true;
}
inline bool ReadRenderRay(std::uintptr_t row,State& sample){
    Axis point{},direction{};
    if(!mem::Read(row,point)||!mem::Read(row+0x10,direction))return false;
    const float norm=Dot(direction,direction);
    if(!(norm>.98f&&norm<1.02f))return false;
    direction=Normal(direction);sample={true,true,{}, {true,{point[0],point[1],point[2]}}};
    for(unsigned i=0;i<3;++i)sample.aim[i]=static_cast<std::int16_t>(std::lround(direction[i]*32767.f));
    return sample.Sane();
}
inline Id PackAim(const Aim& aim){
    Id packed{};for(unsigned i=0;i<3;++i)packed|=Id{std::bit_cast<std::uint16_t>(aim[i])}<<(16*i);
    return packed;
}
inline std::string AimJSON(Id packed){
    const auto component=[packed](unsigned i){return std::to_string(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(packed>>(16*i)))/32767.f);};
    return "["+component(0)+","+component(1)+","+component(2)+"]";
}
inline void SampleRenderedOwner(std::uintptr_t row,Id now){
    const auto scope=sourceScope.load(std::memory_order_acquire);
    if(!scope||!Renderable(row)){ForgetProjectedOwner();return;}
    Handle lamp{},container{},singleton{};
    if(!CurrentRow(row,0,lamp,container)||!mem::Read(mem::game+PlayerLamp,singleton)||!Same(container,singleton))return;
    const auto player=mem::Seat(0);State result{};
    if(!player.slot||!ReadRenderRay(row,result))return;
    std::lock_guard lock(projectedOwnerLock);
    if(sourceScope.load(std::memory_order_relaxed)!=scope||!Same(player,sourceActor)||!sourcePlace.node||!sourcePlace.sub)return;
    projectedOwner={player,container,lamp,result,now};ownerObserved=true;projectionCounts.ownerAxis=PackAim(result.aim);++projectionCounts.ownerFrames;
}
inline State SubmittedOwnerLight(Handle actor,Id now){
    if(!projectionReady.load(std::memory_order_acquire)||!Same(mem::Seat(0),actor))return {};
    SubmittedOwner last;
    {std::lock_guard lock(projectedOwnerLock);last=projectedOwner;}
    Handle singleton{},job{};
    if(!last.time||now<last.time||now-last.time>160||!Same(actor,last.actor)||
       !mem::Read(mem::game+PlayerLamp,singleton)||!Same(last.container,singleton)||
       !mem::Read(mem::game+Pool,job)||!Same(last.light,job)||!Renderable(mem::game+Pool-0x50))return {};
    ++projectionCounts.ownerSamples;return last.state;
}
inline bool DisplayedRoot(Handle actor,native_join::Body& out){
    const auto object=mem::Resolve(actor);
    std::array<native_join::Body,2> frames{};
    // BoundFrame's last resolved parent and local transforms. The entire pair is read together;
    // the render thread never invokes the gameplay resolver or writes to an actor.
    if(!object||!mem::Read(object+0x110,frames)||mem::Resolve(actor)!=object)return false;
    for(auto& part:frames){body_read::FixLane(part);if(!native_join::ValidBody(part))return false;}
    const auto rot=RootRotation(frames[0]);const auto local=frames[1].v;
    const auto translation=player_math::Rotate(rot,{local[0],local[1],local[2],0});
    const auto orientation=player_math::Multiply(rot,RootRotation(frames[1]));
    for(unsigned i=0;i<3;++i)out.v[i]=translation[i]+frames[0].v[i];
    out.v[3]=1.f;std::copy(orientation.begin(),orientation.end(),out.v.begin()+4);
    return native_join::ValidBody(out);
}
inline void ProjectPartner(std::uintptr_t rows,unsigned index,Id now){
    const auto row=rows+index*ProjectorStride;
    if(!Renderable(row))return;
    Handle lamp{},container{};
    if(!CurrentRow(row,index,lamp,container)||!frameRequest.Possible(container.slot)||!nativeLight.Private(container))return;
    const auto desired=frameRequest.At(container,now);
    if(!desired.on||desired.aim==Axis{}||!nativeLight.Partner(desired.actor))return;
    ++projectionCounts.selected;
    // Keep the authored W lanes. Only the spatial position and cone axis belong to the partner.
    std::array<float,3> axis{},oldAxis{};
    for(unsigned i=0;i<3;++i)axis[i]=desired.aim[i];
    if(!mem::Read(row+0x10,oldAxis)||!mem::Write(row+0x10,axis))return;
    if(oldAxis!=axis)++projectionCounts.corrected;
    if(desired.source.known){
        native_join::Body root{};std::array<float,3> stock{};float distance2{};
        const auto point=DisplayedRoot(desired.actor,root)?PlacedOrigin(root,desired.source):Origin{};
        if(point.known&&mem::Read(row,stock)){
            for(unsigned i=0;i<3;++i){const float d=stock[i]-point.world[i];distance2+=d*d;}
            if(distance2<=16.f){
                if(mem::Write(row,point.world)&&mem::Read(row,stock)&&stock==point.world)++projectionCounts.origins;
            }else ++projectionCounts.tooFar;
        }
    }
    if(mem::Read(row+0x10,oldAxis)&&oldAxis==axis){
        Aim verified{};for(unsigned i=0;i<3;++i)verified[i]=static_cast<std::int16_t>(std::lround(std::clamp(oldAxis[i],-1.f,1.f)*32767.f));
        projectionCounts.peerAxis=PackAim(verified);++projectionCounts.readbacks;
    }
}
inline void RenderSnapshot(void* target,const void* source,std::size_t bytes,Id now){
    if(!projectionReady.load(std::memory_order_acquire)||!target||target==source||!mem::game||
       source!=reinterpret_cast<const void*>(mem::game+Pool-0x50)||bytes!=ProjectorStride*ProjectorCount)return;
    const auto bank=reinterpret_cast<std::uintptr_t>(target);
    SampleRenderedOwner(bank,now);
    if(!frameRequest.Active())return;
    ++projectionCounts.signedFrames;
    const auto index=projectionRow.load(std::memory_order_relaxed);
    if(index>0&&index<ProjectorCount)ProjectPartner(bank,index,now);
}
using CopyBank=void*(__fastcall*)(void*,const void*,std::size_t);
inline CopyBank stockBankCopy{};
inline void* __fastcall CopyLightBank(void* dest,const void* source,std::size_t bytes){
    void* result=stockBankCopy(dest,source,bytes);
    const auto saved=GetLastError();
    if(result==dest)RenderSnapshot(dest,source,bytes,GetTickCount64());
    SetLastError(saved);return result;
}
inline bool InstallProjection(std::uintptr_t base){
    if(projectionReady.load(std::memory_order_acquire))return true;
    if(!VerifiedProjection(base))return false;
    stockBankCopy=reinterpret_cast<CopyBank>(base+0x2872b20);
    for(const auto offset:{0x2a2054u,0x2a42b4u}){
        if(MH_CreateCallHook(reinterpret_cast<void*>(base+offset),reinterpret_cast<void*>(stockBankCopy),
                             reinterpret_cast<void*>(&CopyLightBank))!=MH_OK){
            if(offset==0x2a42b4u)MH_RemoveHook(reinterpret_cast<void*>(base+0x2a2054));
            stockBankCopy=nullptr;return false;
        }
    }
    projectionReady.store(true,std::memory_order_release);return true;
}
