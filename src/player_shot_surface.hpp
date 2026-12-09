// SPDX-License-Identifier: GPL-3.0-only
// Twelve Weeks shot_resolve_hook identifies the initiating ordinary firearm at shot+0x110 / +0x1c0.
#pragma once
#include "player_shot_events.hpp"
#include "player_shot_surface_fields.hpp"
#include "player_shot_surface_outputs.hpp"
#include "tw_player_inputs.hpp"
#include "retail_pins.hpp"
#include <cstddef>
#include <intrin.h>

namespace standalone::player_shot_surface {
namespace shot=player_shots;
namespace id=r15_audio::identity;
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
using Pin=tw_player_inputs::detail::Pin;
using Result=shot::Presentation;
inline constexpr Ptr Core=0x11a7d00,Prepare=0x11a27c0,Resolved=0x11a4a40;
inline constexpr Ptr SurfaceReturn=0x11a826b,QueryReturn=0x11a49d0;
inline constexpr std::array Pins{
    Pin{"ordinary bullet per-pellet collision dispatch",0x1155d0e,0x89,0x182ccdac4bdab026ULL},
    Pin{"validated original shooter and weapon",Core,0xd0,0x907412c25ede65e4ULL},
    Pin{"original pellet contact and normalized travel",0x11a7f15,0xf9,0x7b85e9efd527296eULL},
    Pin{"ordinary world material query branch",0x11a8104,0x167,0x2a69b29c33ed3b42ULL},
    Pin{"GenerateHitEffects and copied query context",Prepare,0x41d,0x19f43718ab00b830ULL},
    Pin{"material ray resolves one surface",0x11a4870,0x1c6,0xf6bb358764eaa7aaULL},
    Pin{"resolved material and hit target",Resolved,0x500,0x8d67350648641c14ULL},
    Pin{"attached hit geometry",0x11a4f40,0x500,0x089caae584e59087ULL},
    Pin{"stationary hit skips actor branches",0x11a5440,0x500,0x7ee7dedbf606b610ULL},
    Pin{"world decal and gated target reaction",0x11a5940,0x500,0x34d7f64d95616e16ULL},
    Pin{"final presentation dispatch",0x11a5e40,0x101,0x80d69697cfb76f6bULL},
    Pin{"authored surface sound and particle dispatch",0x11a7410,0x45c,0x1d7d1140eedc7c28ULL},
    Pin{"world surface particle manager",0x11a8990,0x44c,0x50d861d7b2afb3e8ULL},
    Pin{"typed physics material dictionary",0x1650490,0x13b,0x907bb02782a05d4bULL},
    Pin{"material response and matching authored class",0x11a4770,0xf7,0x5e43b607ced74f12ULL},
    Pin{"empty stationary transform handle",0x15f8e90,0x24,0x08c52daefff60103ULL},
    Pin{"decal presentation manager",0x1d042e0,0x370,0x8d7a652d05f9c704ULL},
    Pin{"stock per-particle uniform roll",0x124d840,0x9b,0xca1b101ff12e3600ULL},
    Pin{"actual submitted decal world pose",0x133db30,0x112,0xa7fb8a0de78cd044ULL},
    Pin{"actual decal frame parent check",0x133e2e0,0x18,0x3fc3c1effe818ff1ULL}
};
inline bool Verify(Ptr base){
    return pin_match::Matches(base,retail::gunshot::Material)&&pin_match::Matches(base,retail::gunshot::ProjectileSurface)&&
        pin_match::Matches(base,retail::gunshot::CollisionSurface)&&
        std::all_of(Pins.begin(),Pins.end(),[base](const Pin& p){return tw_player_inputs::detail::Matches(base,p);});
}
using CoreFn=void(__fastcall*)(Ptr,const Quad*,const Quad*,const Id*,Id,Ptr);
using PrepareFn=void(__fastcall*)(Ptr,Id,Id,int,const Quad*,bool);
using ResolveFn=void(__fastcall*)(Ptr,Id,bool,Id,const Quad*,const Quad*,bool,const Quad*,const float*,const Quad*);
inline CoreFn core{};
inline PrepareFn prepare{};
inline ResolveFn resolve{};
inline Ptr image{};
inline std::atomic<Id> ownerRays{},ownerQueries{},matched{},passiveCalls{},faults{},overflow{};
enum class Loss:unsigned {Material,Descriptor,Owner,Query,Geometry,Capability,Outputs,Room,Submit,Count};
inline constexpr std::array<const char*,static_cast<unsigned>(Loss::Count)> lossNames{
    "missingMaterial","nonstationaryOrUnreadableHit","physicalOwnerUnavailable","unmatchedQuery",
    "invalidSurfaceGeometry","extendedGeometryUnavailable","noRepresentableStockOutput","roomChanged","observerSubmissionRefused"};
inline std::array<std::atomic<Id>,lossNames.size()> losses{};
inline std::array<std::atomic<Id>,3> resolveCalls{};
inline bool Miss(Loss why){++losses[static_cast<unsigned>(why)];return false;}
struct NativeHandle {Ptr entry{};unsigned generation{},padding{};};
struct alignas(16) NativeHit {
    NativeHandle shooter{},victim{},target{};
    Id parent{};
    std::array<std::byte,0x48> actorGeometry{};
    Quad basis{},travel{},point{};
    Id weapon{},tick{};
    int effectClass{};std::uint8_t suppress{};
    std::array<std::byte,11> reservedTail{};
};
static_assert(offsetof(NativeHit,parent)==0x30&&offsetof(NativeHit,basis)==0x80&&offsetof(NativeHit,weapon)==0xb0&&
              offsetof(NativeHit,travel)==0x90&&offsetof(NativeHit,point)==0xa0&&offsetof(NativeHit,effectClass)==0xc0&&
              offsetof(NativeHit,suppress)==0xc4&&sizeof(NativeHit)==0xd0);
inline bool Static(NativeHandle shooter,NativeHandle victim,NativeHandle target,Id parent,bool suppressed){
    // Stock copies the shooter into the secondary attribution handle for a world hit.
    const bool worldTarget=(!target.entry&&!target.generation)||
        (target.entry==shooter.entry&&target.generation==shooter.generation);
    return shooter.entry&&shooter.generation&&!victim.entry&&!victim.generation&&worldTarget&&!parent&&!suppressed;
}
struct Source {
    shot::Context ctx{};
    shot::BodyPair pair{};
    Quad point{},travel{};
    Id weapon{},at{};
    int effectClass{};
    explicit operator bool() const{return at&&pair&&weapon;}
};
inline bool Current(const Source& q,Id now){
    const auto ctx=shot::channel.Current(now);
    return q&&q.ctx.Same(ctx)&&q.ctx.binding==ctx.binding&&ctx.Fresh(now)&&q.pair==shot::channel.Bodies(now)&&
           id::Resolve(q.pair.local)&&id::Resolve(q.pair.remote);
}
class Queries {
    // Only unconsumed, real local pellet contacts are kept. Material jobs may finish on another thread.
    std::mutex lock_;
    std::array<Source,128> records_{};
public:
    bool Add(const Source& q){
        if(!q)return false;
        std::lock_guard guard(lock_);
        for(auto& row:records_){
            if(row&&LocalObservationAge(q.at,row.at)<=shot::Life)continue;
            row=q;return true;
        }
        return false;
    }
    bool Take(const Source& sample,Id now,Source& out){
        if(!sample)return false;
        std::lock_guard guard(lock_);
        Source* oldest{};
        for(auto& row:records_){
            if(!row||LocalObservationAge(now,row.at)>shot::Life||!row.ctx.Same(sample.ctx)||row.ctx.binding!=sample.ctx.binding||
               row.pair!=sample.pair||row.weapon!=sample.weapon||row.effectClass!=sample.effectClass||
               row.point!=sample.point||row.travel!=sample.travel)continue;
            if(!oldest||row.at<oldest->at)oldest=&row;
        }
        if(!oldest)return false;
        out=*oldest;*oldest={};return true;
    }
};
inline Queries pending;
inline enemy_wound_fiber::Slot<const Source> activePellet;
inline Source LocalSource(Ptr handle,Id weapon,Id now){
    Source q;
    if(!Firearm(weapon)||!shot::channel.Enabled())return q;
    q.ctx=shot::channel.Current(now);q.pair=shot::channel.Bodies(now);
    if(!q.ctx.Fresh(now)||!q.pair||enemy_wound_actor::ResolveHandle(handle)!=q.pair.local)return {};
    q.weapon=weapon;q.at=now;return q;
}
#include "hit_visual_projectile.inl"
inline void __fastcall CoreHook(Ptr source,const Quad* point,const Quad* normal,const Id* flags,Id parent,Ptr frame){
    const auto saved=GetLastError();
    Source q;
    if(!parent&&shot::channel.Enabled()){
        Id w{},bits{};
        if(id::Read(source+0xb0,w)&&id::Read(reinterpret_cast<Ptr>(flags),bits)&&!(bits&0x4000u)){
            q=LocalSource(source,w,GetTickCount64());
            if(!q||!id::Read(reinterpret_cast<Ptr>(point),q.point))q={};
        }
    }
    const auto flesh=PelletSource(source,point,parent,GetTickCount64());auto ticket=flesh.pellet;
    auto* prevTicket=hit_visuals::pellet.Set(ticket?&ticket:nullptr);
    const auto* prevFlesh=enemy_wound_surface::Current();
    if(ticket)enemy_wound_surface::Exchange(&flesh);
    auto* previous=activePellet.Set(q?&q:nullptr);
    if(q)++ownerRays;
    SetLastError(saved);
    __try{core(source,point,normal,flags,parent,frame);}
    __finally{activePellet.Set(previous);hit_visuals::pellet.Set(prevTicket);if(ticket)enemy_wound_surface::Exchange(prevFlesh);}
}
inline void TrackQuery(Ptr caller,Ptr params,Id gun,int kind,bool suppress,Id now){
    const auto* pellet=activePellet.Get();
    if(pellet&&(caller==SurfaceReturn||caller==retail::gunshot::MaterialReturn)&&gun==pellet->weapon&&kind>=0&&kind<=63){
        Source sample=*pellet;
        NativeHandle shooter{},victim{},target{};Id parent{};Quad point{};
        if(id::Read(params+0x58,shooter)&&id::Read(params+0x48,victim)&&id::Read(params+0x68,target)&&
           id::Read(params+0x78,parent)&&Static(shooter,victim,target,parent,suppress)&&
           enemy_wound_actor::ResolveHandle(params+0x58)==sample.pair.local&&id::Read(params+0x10,point)&&point==sample.point&&
           id::Read(params+0x30,sample.travel)&&Current(sample,now)){
            sample.effectClass=kind;
            if(pending.Add(sample))++ownerQueries;else ++overflow;
        }
    }
}
inline void __fastcall PrepareHook(Ptr params,Id effect,Id gun,int kind,const Quad* normal,bool suppress){
    const auto saved=GetLastError();
    TrackQuery(reinterpret_cast<Ptr>(_ReturnAddress())-image,params,gun,kind,suppress,GetTickCount64());
    SetLastError(saved);prepare(params,effect,gun,kind,normal,suppress);
}
inline shot::Vec XYZ(const Quad& v){return {v[0],v[1],v[2]};}
inline Quad WithLane(const shot::Vec& v,float w){return {v[0],v[1],v[2],w};}
struct SurfaceCall {
    Id material{},mesh{};
    Quad point{},normal{},face{};
    std::array<float,2> uv{};
    bool noMesh{},option{};
};
inline shot::Event Event(const NativeHit& hit,const SurfaceCall& args){
    shot::Event e;
    e.kind=shot::Kind::Surface;e.cue=args.material;e.joint=hit.weapon;e.objectId=args.mesh;
    e.start=XYZ(args.point);e.direction=XYZ(args.normal);e.destination=XYZ(hit.point);e.rotation=hit.basis;
    e.style=static_cast<std::uint8_t>(hit.effectClass);e.origin=(args.noMesh?1u:0u)|(args.option?2u:0u);
    e.surface.travel=XYZ(hit.travel);e.surface.face=args.face;e.surface.uv=args.uv;
    e.surface.lanes={args.point[3],args.normal[3],hit.point[3],hit.travel[3]};
    return e;
}
inline bool Capture(Ptr params,Id material,bool noMesh,Id mesh,const Quad* point,const Quad* normal,bool option,
                    const Quad* face,const float* uv,const Quad* tangent,Id now,Source& delivered,shot::Event& event,Ptr caller=QueryReturn){
    const bool direct=caller==retail::gunshot::ProjectileSurfaceReturn||caller==retail::gunshot::CollisionSurfaceReturn;
    if(!direct&&caller!=QueryReturn)return false;
    ++resolveCalls[caller==QueryReturn?0u:caller==retail::gunshot::ProjectileSurfaceReturn?1u:2u];
    if(!shot::channel.Enabled())return false;
    if(!material)return Miss(Loss::Material);
    NativeHit h{};SurfaceCall args{};
    std::array<std::byte,0xc5> meaningful{};
    if(!id::Read(params,meaningful))return Miss(Loss::Descriptor);
    std::memcpy(&h,meaningful.data(),meaningful.size());
    if(!Static(h.shooter,h.victim,h.target,h.parent,h.suppress)||h.effectClass<0||h.effectClass>63)return Miss(Loss::Descriptor);
    auto q=LocalSource(params,h.weapon,now);if(!q)return Miss(Loss::Owner);
    q.point=h.point;q.travel=h.travel;q.effectClass=h.effectClass;
    args.material=material;args.noMesh=noMesh;args.mesh=mesh;args.option=option;
    if(!id::Read(reinterpret_cast<Ptr>(point),args.point)||!id::Read(reinterpret_cast<Ptr>(normal),args.normal)||
       !id::Read(reinterpret_cast<Ptr>(face),args.face)||!id::Read(reinterpret_cast<Ptr>(uv),args.uv))return Miss(Loss::Geometry);
    event=Event(h,args);
    if(tangent||args.face[1]!=args.face[3]){
        if(!direct||!enemy_wounds::channel.SurfaceGeometry(enemy_wounds::Scope(q.ctx.link),now))return Miss(Loss::Capability);
        event.origin|=DirectFace;
        if(tangent){
            if(!id::Read(reinterpret_cast<Ptr>(tangent),event.surfaceRotation))return Miss(Loss::Geometry);
            event.origin|=Tangent;
        }
    }
    if(!Geometry(event))return Miss(Loss::Geometry);
    if(!direct)return pending.Take(q,now,delivered)||Miss(Loss::Query);
    // Both direct retail producers have already selected the material. They do
    // not call Prepare, and build this input from the physical projectile.
    delivered=q;return true;
}
inline void ObserveSound(Ptr caller,const void* process){effects::ObserveSound(caller,process);}
inline void ScopedResolve(effects::Observation* observation,Ptr params,Id material,bool noMesh,Id mesh,const Quad* point,
                          const Quad* normal,bool option,const Quad* face,const float* uv,const Quad* tangent,
                          const enemy_wound_surface::Source* flesh=nullptr){
    auto* previous=effects::active;effects::active=observation;
    auto* previousFlesh=enemy_wound_surface::Exchange(flesh);
    __try{resolve(params,material,noMesh,mesh,point,normal,option,face,uv,tangent);}
    __finally{effects::active=previous;enemy_wound_surface::Exchange(previousFlesh);}
}
inline enemy_wound_surface::Source Flesh(Ptr params,Id material,bool noMesh,Id now){
    const auto* contact=gunshot_trace::active.Get();
    Id trace=contact?contact->token:0;
    const auto reject=[&](const char* reason){
        gunshot_trace::journal.Note(trace,reason,material);
        return enemy_wound_surface::Source{};
    };
    if(!enemy_wound_surface::Ready())return reject("material capture unavailable");
    const auto owner=enemy_wound_actor::ResolveHandle(params);
    NativeHandle direct{};
    if(!id::Read(params+0x10,direct))return reject("material victim field unreadable");
    const auto hit=enemy_wound_actor::ResolveHandle(params+(direct.entry||direct.generation?0x10:0x20));
    if(!owner)return reject("material shooter unresolved");
    if(!hit||owner==hit)return reject("material victim unresolved or self");
    auto pair=shot::channel.Bodies(now);
    if(!pair&&image&&(hit_visuals::channel.Current(now).generation||enemy_wounds::PeerCapable(enemy_wounds::Feature::Blood,now))){
        // Body-presence updates for player shot presentation can lapse while the
        // wound channel still has this encounter and its two authenticated seats.
        pair={enemy_wound_actor::ResolveHandle(image+0x41227b0),enemy_wound_actor::ResolveHandle(image+0x41227c0)};
    }
    if(!pair||hit==pair.local||hit==pair.remote||(owner!=pair.local&&owner!=pair.remote))return reject("material seat or victim mismatch");
    Id weapon{};int style{};std::uint8_t suppressed{};
    if(!id::Read(params+0xb0,weapon)||!Firearm(weapon))return reject("material firearm descriptor rejected");
    const auto shooter=id::Resolve(owner),victim=id::Resolve(hit);
    if(!shooter||!victim)return reject("material actor retired");
    trace=gunshot_trace::Token(shooter,victim,weapon);
    if(owner==pair.local){
        Quad p{},d{};
        const auto point=id::Read(params+0xa0,p)?gunshot_trace::XYZ(std::optional{p}):gunshot_trace::Geometry{};
        const auto ray=id::Read(params+0x90,d)?gunshot_trace::XYZ(std::optional{d}):gunshot_trace::Geometry{};
        if(!gunshot_trace::journal.SameImpact(trace,point,ray)){
            const auto ctx=shot::channel.Current(now);
            trace=ctx.link.Fresh(now)?gunshot_trace::journal.Begin({enemy_wounds::Scope(ctx.link),{},owner,hit,weapon,now,point,ray,
                UINT32_MAX,ctx.link.host,gunshot_trace::Source::Material}):0;
        }
    }
    if(!material)return reject("material resource missing");
    if(!id::Read(params+0xc0,style)||style<0||style>63)return reject("material effect class rejected");
    if(!id::Read(params+0xc4,suppressed)||suppressed)return reject("material suppressed");
    gunshot_trace::journal.Note(trace,"material accepted",material);
    return {shooter,victim,weapon,material,static_cast<std::uint8_t>(style),static_cast<std::uint8_t>(noMesh),owner==pair.remote,trace};
}
inline void __fastcall ResolvedHook(Ptr params,Id material,bool noMesh,Id mesh,const Quad* point,const Quad* normal,bool option,
                                    const Quad* face,const float* uv,const Quad* tangent){
    const auto saved=GetLastError();
    Source q;shot::Event event;
    const auto caller=reinterpret_cast<Ptr>(_ReturnAddress())-image;
    const bool captured=Capture(params,material,noMesh,mesh,point,normal,option,face,uv,tangent,GetTickCount64(),q,event,caller);
    effects::Observation observed{};observed.mesh=mesh;observed.originalFace=&event.surface.face;
    auto flesh=Flesh(params,material,noMesh,GetTickCount64());
    if(hit_visuals::available&&flesh.shooter&&!flesh.peer){
        if(caller==QueryReturn){
            hit_visuals::QueryKey key{};
            if(id::Read(params,key))flesh.pellet=hit_visuals::queries.Take(key,GetTickCount64());
        }else if(const auto* parent=enemy_wound_surface::Current();parent&&parent->pellet&&
                 parent->shooter==flesh.shooter&&parent->victim==flesh.victim&&parent->weapon==flesh.weapon)flesh.pellet=parent->pellet;
    }
    SetLastError(saved);ScopedResolve(captured?&observed:nullptr,params,material,noMesh,mesh,point,normal,option,face,uv,tangent,
                                     flesh.shooter&&flesh.victim?&flesh:nullptr);
    const auto after=GetLastError();
    if(flesh.pellet&&caller==QueryReturn)hit_visuals::owner.Query(flesh.pellet,true);
    if(captured){
        const auto now=GetTickCount64();
        event.surface.outputs=observed.invalid?(observed.outputs&Decal):observed.outputs;
        if(event.surface.outputs&Decal)event.surface.decal=observed.stamp;
        if(!observed.invalid&&((observed.outputs&~Decal)||observed.selected)){
            event.surface.tableHash=observed.tableHash;event.surface.selected=observed.selected;
        }
        if(!ValidFields(event))Miss(Loss::Outputs);
        else if(!Current(q,now)||LocalObservationAge(now,q.at)>shot::Life||!shot::channel.Publish(q.ctx,event,now))Miss(Loss::Room);
        else ++matched;
    }
    SetLastError(after);
}
inline bool MaterialLoaded(Id material){
    using Find=Ptr(__fastcall*)(Id);
    __try{return image&&reinterpret_cast<Find>(image+0x1650490)(material)!=0;}
    __except(NR_FREEZE_FILTER(128, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
struct alignas(16) Replay {
    NativeHit hit{};
    Quad point{},normal{},face{},tangent{};
    alignas(16) std::array<float,4> uv{};
};
inline Replay Rebuild(const shot::Event& e,id::Body peer){
    Replay r{};
    r.hit.shooter.entry=peer.entry;r.hit.shooter.generation=peer.generation;
    r.hit.basis=e.rotation;r.hit.travel=WithLane(e.surface.travel,e.surface.lanes[3]);
    r.hit.point=WithLane(e.destination,e.surface.lanes[2]);r.hit.weapon=e.joint;r.hit.effectClass=e.style;
    r.point=WithLane(e.start,e.surface.lanes[0]);r.normal=WithLane(e.direction,e.surface.lanes[1]);r.face=e.surface.face;
    r.tangent=e.surfaceRotation;std::copy(e.surface.uv.begin(),e.surface.uv.end(),r.uv.begin());return r;
}
inline bool Issue(const shot::Event& e,Replay& r){
    effects::Observation observed{};observed.expected=&e.surface;observed.mesh=e.objectId;observed.originalFace=&e.surface.face;
    __try{
        ScopedResolve(&observed,reinterpret_cast<Ptr>(&r.hit),e.cue,(e.origin&1u)!=0,e.objectId,
                      &r.point,&r.normal,(e.origin&2u)!=0,&r.face,r.uv.data(),(e.origin&Tangent)?&r.tangent:nullptr);
        return effects::Commit(observed);
    }__except(NR_FREEZE_FILTER(129, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
template<class Loaded,class CurrentPair,class Submit> inline Result Apply(const shot::Event& e,const shot::BodyPair& pair,
        Loaded materialLoaded,CurrentPair current,Submit submit){
    if(e.kind!=shot::Kind::Surface||!ValidFields(e))return Result::Dropped;
    if(!pair||!current()||!materialLoaded(e.cue))return Result::Pending;
    auto replay=Rebuild(e,pair.remote);
    if(!current())return Result::Pending;
    return submit(replay)?Result::Played:Result::Dropped;
}
inline Result Present(const shot::Event& e,const shot::BodyPair& bodies,Id now){
    if(!image||!resolve)return Result::Dropped;
    const auto expected=shot::channel.Current(now);
    if((e.origin&DirectFace)&&!enemy_wounds::channel.SurfaceGeometry(enemy_wounds::Scope(expected.link),now))return Result::Pending;
    const auto current=[&]{
        const auto tick=GetTickCount64();const auto live=shot::channel.Current(tick);
        return expected.Fresh(tick)&&expected.Same(live)&&expected.binding==live.binding&&
               shot::channel.Bodies(tick)==bodies&&id::Resolve(bodies.local)&&id::Resolve(bodies.remote);
    };
    const auto saved=GetLastError();
    const auto result=Apply(e,bodies,MaterialLoaded,current,[&](Replay& replay){
        const bool returned=Issue(e,replay);if(returned)++passiveCalls;else{++faults;Miss(Loss::Submit);}return returned;
    });
    SetLastError(saved);return result;
}
inline bool Install(Ptr base){
    if(image)return image==base&&core&&prepare&&resolve&&effects::bundle&&effects::particle&&effects::decal;
    if(!Verify(base))return false;
    struct Hook {Ptr offset;void* replacement;void** original;};
    const std::array hooks{
        Hook{Core,reinterpret_cast<void*>(&CoreHook),reinterpret_cast<void**>(&core)},
        Hook{Prepare,reinterpret_cast<void*>(&PrepareHook),reinterpret_cast<void**>(&prepare)},
        Hook{Resolved,reinterpret_cast<void*>(&ResolvedHook),reinterpret_cast<void**>(&resolve)},
        Hook{0x11a7410,reinterpret_cast<void*>(&effects::BundleHook),reinterpret_cast<void**>(&effects::bundle)},
        Hook{0x11a8990,reinterpret_cast<void*>(&effects::ParticleHook),reinterpret_cast<void**>(&effects::particle)},
        Hook{0x1d042e0,reinterpret_cast<void*>(&effects::DecalHook),reinterpret_cast<void**>(&effects::decal)}
    };
    for(std::size_t i=0;i<hooks.size();++i){
        if(MH_CreateHook(reinterpret_cast<void*>(base+hooks[i].offset),hooks[i].replacement,hooks[i].original)==MH_OK)continue;
        while(i){--i;MH_RemoveHook(reinterpret_cast<void*>(base+hooks[i].offset));*hooks[i].original=nullptr;}
        return false;
    }
    effects::image=base;image=base;
    enemy_wounds::channel.EnableSurfaceGeometry();
    enemy_wound_surface::Install(base,effects::decal);
    return true;
}
inline std::string Status(){
    const auto n=[](const auto& v){return std::to_string(v.load(std::memory_order_relaxed));};
    std::string reasons="{";
    for(unsigned i=0;i<lossNames.size();++i){
        if(i)reasons+=",";
        reasons+="\""+std::string(lossNames[i])+"\":"+n(losses[i]);
    }
    return "{\"resolveQueryCalls\":"+n(resolveCalls[0])+",\"resolveProjectileCalls\":"+n(resolveCalls[1])+
        ",\"resolveCollisionCalls\":"+n(resolveCalls[2])+",\"refusals\":"+reasons+"},\"ownerPellets\":"+n(ownerRays)+",\"staticQueries\":"+n(ownerQueries)+",\"resolvedSurfaceSent\":"+n(matched)+
           ",\"passiveCommandsReturned\":"+n(passiveCalls)+",\"nativeFaults\":"+n(faults)+",\"queryTableFull\":"+n(overflow)+"}";
}
} // namespace standalone::player_shot_surface
