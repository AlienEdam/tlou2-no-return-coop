#pragma once
#include "player_shot_events.hpp"
#include "r15_audio.hpp"
#include "world-sync/native-enemy-candidate-v15/pose_wire.hpp"
#include "../method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/player_feedback_pins.hpp"
#include <MinHook.h>
#include <bit>
#include <string>

namespace standalone::player_shot_visual {
namespace shot=player_shots;
namespace id=r15_audio::identity;
namespace pins=nr_feedback::pins;
using Ptr=std::uintptr_t;
using Id=std::uint64_t;
using Spawn=void*(__fastcall*)(void*,void*);
using End=void(__fastcall*)(void*,void*,unsigned char);
using Pose=nr_enemy::pose::NativePose;
using Locator=Pose*(__fastcall*)(void*,Pose*);
inline Ptr imageBase{};
inline End originalEnd{};
inline constexpr Ptr Descriptor=0x2afb630;
inline constexpr unsigned EndpointWait=55;
inline std::atomic<unsigned> pendingCount{};
inline std::atomic<Id> measuredTrails{},rangeTrails{},incompleteDraws{},missingLayers{};
inline std::string StatusFields(){
    return ",\"playerTrailMeasured\":"+std::to_string(measuredTrails.load(std::memory_order_relaxed))+
           ",\"playerTrailRangeFallback\":"+std::to_string(rangeTrails.load(std::memory_order_relaxed))+
           ",\"playerTrailIncompleteDraws\":"+std::to_string(incompleteDraws.load(std::memory_order_relaxed))+
           ",\"playerTrailMissingLayers\":"+std::to_string(missingLayers.load(std::memory_order_relaxed));
}

inline bool IsTracer(Ptr image,Ptr descriptor,Ptr caller){
    Ptr table{};Id type{};
    // This descriptor class also creates ProjectileThrowable. The retail process
    // constructor stores its selected type at +8 before initializing the payload.
    return image&&caller&&id::Read(descriptor,table)&&table==image+Descriptor&&
           id::Read(descriptor+8,type)&&type==0x5dd0047476931cf4ULL;
}

inline Ptr BoundObject(Ptr at){
    Ptr entry{},obj{},back{};unsigned generation{},actual{};std::uint8_t state{};
    return id::Read(at,entry)&&entry&&id::Read(at+8,generation)&&generation&&id::Read(entry+8,obj)&&obj&&
        id::Read(obj+0x80,back)&&back==entry&&id::Read(obj+0x94,actual)&&actual==generation&&
        id::Read(obj+0xc,state)&&!(state&1)?obj:0;
}

struct Capture {
    shot::Context context{};
    id::Body shooter{};
    shot::Event event{};
    bool local{};
    explicit operator bool()const{return static_cast<bool>(shooter);}
};
inline Capture InspectSpawn(Ptr image,Ptr descriptor,Ptr caller,const shot::Context& ctx,Ptr local,Ptr remote){
    if(!local||!remote||local==remote||!IsTracer(image,descriptor,caller))return {};
    Ptr args{};if(!id::Read(descriptor+0x28,args)||!args)return {};
    auto actor=BoundObject(args);
    if(actor&&actor!=local&&actor!=remote){
        Ptr holder{};actor=id::Read(actor+0x4b0,holder)&&holder?BoundObject(holder+0x10):0;
    }
    if(actor!=local&&actor!=remote)return {};
    Capture c;c.context=ctx;c.local=actor==local;c.shooter=id::BodyOf(actor);c.event.kind=shot::Kind::Trail;
    std::uint8_t flags{};auto& e=c.event;
    if(!c.shooter||!id::Read(args+0xa8,e.cue)||!id::Read(args+0x80,e.start)||!id::Read(args+0x30,e.direction)||
       !id::Read(args+0x50,e.distance)||!id::Read(args+0xa1,flags))return {};
    e.style=flags&0x0a;
    const auto target=BoundObject(args+0x10);
    e.target=static_cast<std::uint8_t>(target==actor?1u:target&&(target==local||target==remote)?2u:0u);
    return shot::Valid(e)?c:Capture{};
}

// Under the stock Init, these three generation-checked particle handles distinguish
// a visible trail from a successfully allocated but empty visual process.
inline std::uint8_t Particles(Ptr tracer){
    std::uint8_t result{};
    if(!tracer)return result;
    for(unsigned i=0;i<3;++i){
        const auto at=tracer+0x1b0+16*i;
        Ptr entry{},live{};unsigned generation{},actual{};
        if(id::Read(at,entry)&&entry&&id::Read(at+8,generation)&&generation&&id::Read(entry,live)&&live&&
           id::Read(live,actual)&&actual==generation)result|=static_cast<std::uint8_t>(1u<<i);
    }
    return result;
}

inline bool MeasuredEnd(shot::Event& e,const std::array<float,4>& point){
    const shot::Vec ray{point[0]-e.start[0],point[1]-e.start[1],point[2]-e.start[2]};
    const float distance=std::sqrt(shot::Squared(ray));
    if(!std::isfinite(distance)||distance>20000.f)return false;
    e.distance=distance;
    if(distance>.01f)for(unsigned i=0;i<3;++i)e.direction[i]=ray[i]/distance;
    return true;
}
struct Track {Ptr process{};unsigned generation{};Capture sample{};Id started{};};
inline std::mutex traceLock;
inline std::array<Track,64> tracks{};
inline bool InScope(const Capture& c,Id now){
    const auto current=shot::channel.Current(now);
    const auto bodies=shot::channel.Bodies(now);
    return c.context.Same(current)&&c.context.binding==current.binding&&
        (c.local?bodies.local:bodies.remote)==c.shooter&&id::Resolve(c.shooter)!=0;
}
inline void Finish(Track track,const std::array<float,4>* point,Id now){
    if(!track.started||LocalObservationAge(now,track.started)>shot::Life||!InScope(track.sample,now))return;
    auto& event=track.sample.event;
    const bool measured=point&&MeasuredEnd(event,*point);
    if(event.distance>.01f&&shot::channel.Publish(track.sample.context,event,now))
        (measured?measuredTrails:rangeTrails).fetch_add(1,std::memory_order_relaxed);
}

struct Credit {Capture sample{};Id at{};bool fromWire{};};
inline std::mutex creditLock;
inline std::array<Credit,64> credits{};
inline unsigned creditCursor{};
inline bool SameTrail(const shot::Event& a,const shot::Event& b){
    if(a.cue!=b.cue||a.style!=b.style||a.target!=b.target)return false;
    float squared{},dot{};
    for(unsigned i=0;i<3;++i){
        const auto d=a.start[i]-b.start[i];squared+=d*d;
        dot+=a.direction[i]*b.direction[i];
    }
    const auto lengths=std::sqrt(shot::Squared(a.direction)*shot::Squared(b.direction));
    return squared<=.25f&&lengths>.0001f&&dot>=lengths*.995f;
}
inline bool UseCredit(const Capture& c,bool fromWire,Id now){
    std::lock_guard lock(creditLock);
    for(auto& row:credits){
        if(row.at&&row.fromWire!=fromWire&&LocalObservationAge(now,row.at)<=100&&row.sample.shooter==c.shooter&&
           row.sample.context.binding==c.context.binding&&row.sample.context.Same(c.context)&&SameTrail(row.sample.event,c.event)){
            row={};return true;
        }
    }
    return false;
}
inline void CreditVisible(const Capture& c,bool fromWire,Id now){
    std::lock_guard lock(creditLock);
    credits[creditCursor++%credits.size()]={c,now,fromWire};
}
inline bool Covered(const Capture& c,Id now){return c&&!c.local&&InScope(c,now)&&UseCredit(c,false,now);}

template<class Muzzle> void SpawnedWith(Capture c,void* result,Id now,Muzzle&& muzzle){
    if(!c||!InScope(c,now))return;
    const auto object=reinterpret_cast<Ptr>(result);
    if(c.local)muzzle(c.context,id::Resolve(c.shooter),c.event.start,now);
    c.event.particles=Particles(object);
    // An authored shot can intentionally have no tracer. Its sound and separate
    // muzzle particles are still reported by their own capture paths.
    if(!c.event.particles)return;
    if(!c.local){CreditVisible(c,false,now);return;}
    unsigned generation{};if(!id::Read(object+0x94,generation)||!generation)return;
    const Track track{object,generation,c,now};
    {
        std::lock_guard lock(traceLock);
        for(auto& row:tracks)if(!row.process){
            row=track;pendingCount.fetch_add(1,std::memory_order_release);return;
        }
    }
    Finish(track,nullptr,now);
}
inline void Spawned(Capture c,void* result,Id now){SpawnedWith(c,result,now,&r15_audio::PlayerMuzzle);}

inline bool ReadPose(Locator getPose,void* locator,Pose& pose){
    __try{return getPose&&getPose(locator,&pose)==&pose;}__except(NR_FREEZE_FILTER(131, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline void EndWith(void* process,void* locator,unsigned char hit,Locator getPose,End finish){
    const auto err=GetLastError();
    if(pendingCount.load(std::memory_order_acquire)&&process&&locator){
        const auto ptr=reinterpret_cast<Ptr>(process);
        unsigned generation{};Track saved;
        if(id::Read(ptr+0x94,generation)){
            std::lock_guard lock(traceLock);
            for(auto& row:tracks)if(row.process==ptr&&row.generation==generation){
                saved=row;row={};pendingCount.fetch_sub(1,std::memory_order_release);break;
            }
        }
        if(saved.process){
            Pose pose{};const bool read=ReadPose(getPose,locator,pose);
            Finish(saved,read?&pose.position:nullptr,GetTickCount64());
        }
    }
    SetLastError(err);finish(process,locator,hit);
}
inline void __fastcall EndHook(void* p,void* locator,unsigned char hit){
    EndWith(p,locator,hit,reinterpret_cast<Locator>(imageBase+pins::LocatorPosition.rva),originalEnd);
}
inline void Flush(Id now){
    if(!pendingCount.load(std::memory_order_acquire))return;
    std::array<Track,64> due{};unsigned count{};
    {
        std::lock_guard lock(traceLock);
        for(auto& row:tracks)if(row.process&&LocalObservationAge(now,row.started)>=EndpointWait){
            if(LocalObservationAge(now,row.started)<=shot::Life)due[count++]=row;
            row={};pendingCount.fetch_sub(1,std::memory_order_release);
        }
    }
    for(unsigned i=0;i<count;++i)Finish(due[i],nullptr,now);
}
inline constexpr std::array Pinned{pins::TracerSpawnSite,pins::TracerEndSite,pins::TracerEnd,pins::TracerInit,
    pins::TracerSettings,pins::ResolveSettings,pins::DescribeProcess,pins::DescribeFlags,pins::System,
    pins::LocatorInit,pins::LocatorSet,pins::LocatorPosition};
inline bool Verify(Ptr image){
    for(const auto& p:Pinned){
        std::uint64_t h=14695981039346656037ULL;
        std::array<std::uint8_t,96> bytes{};
        if(p.bytes>bytes.size()||!id::Read(image+p.rva,bytes))return false;
        for(unsigned i=0;i<p.bytes;++i)h=(h^bytes[i])*1099511628211ULL;
        if(h!=p.hash)return false;
    }
    return true;
}
inline bool Install(Ptr image){
    if(originalEnd)return image==imageBase;
    if(!Verify(image))return false;
    imageBase=image;
    return MH_CreateHook(reinterpret_cast<void*>(image+pins::TracerEnd.rva),reinterpret_cast<void*>(&EndHook),
                         reinterpret_cast<void**>(&originalEnd))==MH_OK;
}

template<class T> void Put(void* p,unsigned offset,const T& value){
    std::memcpy(static_cast<std::uint8_t*>(p)+offset,&value,sizeof(value));
}
// This is the r97 cosmetic tracer constructor. Both player handles are rebound
// to the observer's local scene. Each weapon keeps its own ammo particle settings.
template<class Address> bool DrawWith(const shot::Event& e,Ptr image,Ptr local,Ptr remote,Spawn spawn,End finish,Address address){
    using Lookup=Ptr(__fastcall*)(Id);
    using Describe=void*(__fastcall*)(void*,Id);
    using Flags=void(__fastcall*)(void*,unsigned);
    using System=Ptr(__fastcall*)(unsigned,unsigned);
    using Init=void*(__fastcall*)(void*);
    using Set=void*(__fastcall*)(void*,void*);
    if(e.kind!=shot::Kind::Trail||!shot::Valid(e)||!e.particles||e.distance<=.01f||!spawn||!finish||local==remote)return false;
    const auto source=id::BodyOf(remote),viewer=id::BodyOf(local);
    if(!source||!viewer)return false;
    __try{
        const auto slot=reinterpret_cast<Lookup>(address(pins::ResolveSettings))(e.cue);
        Ptr ammo{},settings{},pool{};Id type{};
        if(!slot||!id::Read(slot,ammo)||!ammo||!id::Read(ammo+0x108,settings)||settings<0x10008||
           !id::Read(settings-8,type)||type!=0x6fc8c4b50c8dad8dULL)return false;
        const auto system=reinterpret_cast<System>(address(pins::System))(19,0);
        if(!system||!id::Read(system+0x218,pool)||!pool)return false;
        alignas(32) unsigned char desc[0x100]{},args[0xc0]{},endpoint[0x60]{};
        alignas(16) std::array<float,4> start{},dir{},end{};
        const float length=std::sqrt(shot::Squared(e.direction));
        for(unsigned i=0;i<3;++i){start[i]=e.start[i];dir[i]=e.direction[i]/length;end[i]=start[i]+dir[i]*e.distance;}
        start[3]=end[3]=1.f;
        Put(args,0,source.entry);Put(args,8,source.generation);
        Put(args,0x30,dir);Put(args,0x50,e.distance);Put(args,0x80,start);Put(args,0xa1,e.style);Put(args,0xa8,e.cue);
        if(e.target){const auto target=e.target==1?source:viewer;Put(args,0x10,target.entry);Put(args,0x18,target.generation);}
        reinterpret_cast<Describe>(address(pins::DescribeProcess))(desc,0x5dd0047476931cf4ULL);
        Put(desc,0,image+Descriptor);
        reinterpret_cast<Flags>(address(pins::DescribeFlags))(desc,0);
        Put(desc,0x28,reinterpret_cast<Ptr>(args));Put(desc,0x10,pool);
        reinterpret_cast<Init>(address(pins::LocatorInit))(endpoint);
        reinterpret_cast<Set>(address(pins::LocatorSet))(endpoint,end.data());
        if(id::Resolve(source)!=remote||id::Resolve(viewer)!=local)return false;
        auto* tracer=spawn(desc,nullptr);
        if(!tracer)return false;
        const auto live=Particles(reinterpret_cast<Ptr>(tracer));
        finish(tracer,endpoint,0);
        const auto missing=static_cast<unsigned>(e.particles&~live);
        if(missing){
            incompleteDraws.fetch_add(1,std::memory_order_relaxed);
            missingLayers.fetch_add(static_cast<Id>(std::popcount(missing)),std::memory_order_relaxed);
        }
        return live!=0;
    }__except(NR_FREEZE_FILTER(132, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Draw(const shot::Event& e,Ptr image,Ptr local,Ptr remote,Spawn spawn){
    const auto now=GetTickCount64();
    Capture c{shot::channel.Current(now),id::BodyOf(remote),e,false};
    if(e.kind!=shot::Kind::Trail||!InScope(c,now)||!shot::Valid(e)||!e.particles)return false;
    if(UseCredit(c,true,now))return true;
    if(!DrawWith(e,image,local,remote,spawn,originalEnd,[image](const nr_r3_pin::Pin& p){return image+p.rva;}))return false;
    CreditVisible(c,true,now);return true;
}
}
