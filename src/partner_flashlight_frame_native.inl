// Included in standalone::partner_flashlight, after Native and nativeLight.
struct FrameInput {
    Handle container{};std::uintptr_t object{},pool{};Axis source{},direction{};
    explicit operator bool()const{return object&&pool;}
};
struct FrameCounts {
    std::atomic<Id> frames{},latched{},solved{},different{},bothOn{},multipleEntries{},expired{},retiredOn{};
    std::atomic<unsigned> largestOwnedCount{};
} inline frameCounts;
inline bool Same(Handle a,Handle b){return a.slot&&a.slot==b.slot&&a.generation&&a.generation==b.generation;}
#include "partner_flashlight_projection.inl"
inline Aim DrawnOwnerAim(Handle actor,bool allowPending){
    if(!frameReady.load(std::memory_order_acquire)||!Same(actor,mem::Seat(0)))return {};
    Handle stock{},light{},owner{};std::uint8_t flags{};unsigned index{};Axis axis{};
    const auto row=mem::game+Pool;
    if(!mem::Read(mem::game+PlayerLamp,stock)||!mem::Resolve(stock)||!mem::Read(row,light))return {};
    const auto job=mem::Resolve(light);
    if(!job||!mem::Read(job+0x1a0,index)||index||!mem::Read(job+0x190,owner)||!Same(stock,owner)||
       !mem::Read(row+0x10,flags)||!(flags&2)||!mem::Read((allowPending&&(flags&0x20))?row+0x60:row-0x40,axis))return {};
    const auto norm=Dot(axis,axis);
    if(!(norm>.98f&&norm<1.02f))return {};
    axis=Normal(axis);Aim result{};for(unsigned i=0;i<3;++i)result[i]=static_cast<std::int16_t>(std::lround(axis[i]*32767.f));
    return result;
}
template<class Stop> inline FrameInput ForFrame(std::uintptr_t job,Id now,Stop stop){
    Handle container{},light{};unsigned index{};std::uint8_t flags{};
    if(!job||!mem::Read(job+0x190,container))return {};
    container.reserved=0;
    const bool retiring=retiringLights.Has(container,now);
    if(!retiring&&!frameRequest.Possible(container.slot))return {};
    if(!mem::Read(job+0x1a0,index)||!index||index>=32)return {};
    const auto slot=mem::game+Pool+index*0xd0;
    if(!mem::Read(slot,light)||mem::Resolve(light)!=job||!mem::Read(slot+0x10,flags)||!(flags&2))return {};
    if(retiring){
        if(nativeLight.Private(container)){stop(container);++frameCounts.retiredOn;}
        return {};
    }
    const auto wantedFrame=frameRequest.At(container,now);
    if(!nativeLight.Partner(wantedFrame.actor))return {};
    const auto object=nativeLight.Private(container);
    if(!object)return {};
    if(!wantedFrame.on){stop(container);++frameCounts.expired;return {};}
    if(wantedFrame.aim==Axis{})return {};
    projectionRow.store(index,std::memory_order_relaxed);
    return {container,object,slot,{},wantedFrame.aim};
}
inline bool CloseVector(const Axis& a,const Axis& b,float tolerance){
    for(unsigned i=0;i<3;++i)if(!std::isfinite(a[i])||std::abs(a[i]-b[i])>tolerance)return false;
    return true;
}
inline bool Armed(const FrameInput& f){
    std::uint8_t flags{};Axis source{},direction{};
    return mem::Read(f.pool+0x10,flags)&&(flags&0x60)==0x60&&mem::Read(f.pool+0x60,direction)&&
           mem::Read(f.pool+0x70,source)&&CloseVector(source,f.source,.002f)&&CloseVector(direction,f.direction,.002f);
}
inline bool Solved(const FrameInput& f){
    Axis source{},direction{};return mem::Read(f.pool-0x50,source)&&mem::Read(f.pool-0x40,direction)&&
        CloseVector(source,f.source,.025f)&&CloseVector(direction,f.direction,.025f);
}
inline bool WriteFrame(const FrameInput& f){
    using SourceFn=void(__fastcall*)(std::uintptr_t,const float*);
    using AimFn=void(__fastcall*)(std::uintptr_t,const float*,float);
    __try{
        reinterpret_cast<SourceFn>(mem::game+Source.rva)(f.object,f.source.data());
        reinterpret_cast<AimFn>(mem::game+Direction.rva)(f.object,f.direction.data(),-1.f);
        return Armed(f);
    }__except(NR_FREEZE_FILTER(187,r15_context::NativeException(GetExceptionCode()))){++counts.failed;return false;}
}
inline unsigned LitRows(Handle owner){
    unsigned n{};
    for(unsigned i=1;i<32;++i){
        const auto slot=mem::game+Pool+i*0xd0;std::uint8_t flags{};Handle light{},parent{};
        if(!mem::Read(slot+0x10,flags)||!(flags&2)||!mem::Read(slot,light))continue;
        const auto job=mem::Resolve(light);
        if(job&&mem::Read(job+0x190,parent)&&Same(parent,owner))++n;
    }
    return n;
}
template<class Writer,class Original,class Stop> inline void ProcessFrame(std::uintptr_t job,Id now,Writer write,Original original,Stop stop){
    const auto saved=GetLastError();auto f=ForFrame(job,now,stop);
    bool tried=false,armed=false;
    if(f){
        const auto n=frameCounts.frames.fetch_add(1,std::memory_order_relaxed);
        if((n&63u)==0){
            const unsigned rows=LitRows(f.container);
            auto peak=frameCounts.largestOwnedCount.load(std::memory_order_relaxed);
            while(peak<rows&&!frameCounts.largestOwnedCount.compare_exchange_weak(peak,rows,std::memory_order_relaxed)){}
            if(rows>1)++frameCounts.multipleEntries;
        }
        Handle stock{};std::uint8_t ownFlags{};
        if(mem::Read(mem::game+PlayerLamp,stock)&&stock.slot&&mem::Read(mem::game+Pool+0x10,ownFlags)&&(ownFlags&2))++frameCounts.bothOn;
    }
    // Stock resolves the parented strap before looking at the transient projection flags.
    // Its raw +0x130 translation may be relative to a turning parent.
    auto resolved=[&](std::uintptr_t frame,const native_join::Body& pose){
        if(!f||tried)return;
        ++projectionCounts.strapCallbacks;
        if(frame!=f.object+0x100){++projectionCounts.strapOwner;return;}
        auto position=pose;
        body_read::FixLane(position);
        if(!native_join::ValidBody(position)){++projectionCounts.strapPose;return;}
        tried=true;
        for(unsigned i=0;i<3;++i)f.source[i]=pose.v[i]+.15f*f.direction[i];
        f.source[3]=1.f;armed=write(f);if(armed)++frameCounts.latched;else ++projectionCounts.strapSetter;
    };
    SetLastError(saved);original(job,resolved);const auto after=GetLastError();
    if(armed){
        Handle current{};
        if(mem::Read(f.pool,current)&&mem::Resolve(current)==job&&mem::Resolve(f.container)==f.object&&Solved(f))++frameCounts.solved;
        else ++frameCounts.different;
    }
    SetLastError(after);
}
using LightJob=void(__fastcall*)(std::uintptr_t);
inline LightJob stockFrame{};
using ReadFrame=native_join::Body*(__fastcall*)(std::uintptr_t,native_join::Body*);
inline ReadFrame stockPose{};
struct PoseSink {void* context{};void(*accept)(void*,std::uintptr_t,const native_join::Body&){};};
inline thread_local PoseSink* frameSink{};
inline native_join::Body* __fastcall ReadStrap(std::uintptr_t frame,native_join::Body* out){
    auto* result=stockPose(frame,out);
    if(frameSink&&result&&result==out){
        const auto after=GetLastError();
        frameSink->accept(frameSink->context,frame,*out);SetLastError(after);
    }
    return result;
}
template<class Callback> inline void StockFrame(std::uintptr_t job,Callback& callback){
    PoseSink pending{&callback,[](void* c,std::uintptr_t frame,const native_join::Body& pose){
        (*static_cast<Callback*>(c))(frame,pose);
    }};
    auto* previous=frameSink;frameSink=&pending;
    __try{stockFrame(job);}__finally{frameSink=previous;}
}
inline void __fastcall FrameHook(std::uintptr_t process){
    const auto now=GetTickCount64();
    if(!frameRequest.Active()&&!retiringLights.Possible(now)){stockFrame(process);return;}
    ProcessFrame(process,now,WriteFrame,[](auto job,auto& accept){StockFrame(job,accept);},[](Handle h){nativeLight.Switch(h,false);});
}
inline bool InstallFrame(std::uintptr_t base){
    if(frameReady.load(std::memory_order_acquire))return true;
    if(!base||!Verified(base)||!VerifiedFrames(base)||MH_CreateHook(reinterpret_cast<void*>(base+LightFrame.rva),
       reinterpret_cast<void*>(&FrameHook),reinterpret_cast<void**>(&stockFrame))!=MH_OK)return false;
    stockPose=reinterpret_cast<ReadFrame>(base+FrameResolver.rva);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+0xaafe69),reinterpret_cast<void*>(stockPose),
       reinterpret_cast<void*>(&ReadStrap))!=MH_OK){
        MH_RemoveHook(reinterpret_cast<void*>(base+LightFrame.rva));stockFrame=nullptr;stockPose=nullptr;return false;
    }
    frameReady.store(true,std::memory_order_release);
    InstallProjection(base);return true;
}
