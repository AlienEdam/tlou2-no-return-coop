#pragma once
#include "player_shot_events.hpp"
#include "thrown_impact_trace.hpp"
#include "tw_player_locator.hpp"
#include "lib/join-run/shared.hpp"
#include <optional>
#include <mutex>

namespace standalone::player_throw_impact {
namespace shot=player_shots;
namespace id=r15_audio::identity;
namespace locator=tw_player_locator;
namespace mem=native_join::native;
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
using Body=id::Body;
using Frame=locator::detail::BoundFrame;
using Pose=native_join::Body;
using Vec4=std::array<float,4>;
using Pin=tw_player_inputs::detail::Pin;
inline constexpr Ptr Target=0x11c6420;
inline constexpr Id OwnershipLife=30000,WaitForOwner=700;
inline constexpr Pin Detonate{"retail ProjectileThrowable explosion, descriptor and retirement",Target,0x809,0x4e1f28abea4e9e3cULL};
inline constexpr Pin Contact{"collision supplies two frames and a four-float vector",0x11caae5,0x1f,0x38342ca38ed752b4ULL};
inline constexpr Pin Basis{"stock flare quaternion from two axes",0x1246650,0x65,0x3ae5824a0f132f33ULL};
inline constexpr Pin ApplyRotation{"stock default explosion frame rotation",0x133e9f0,0xac,0x2c9282a54462c5efULL};
inline constexpr Pin World{"read collision frame world position and quaternion",0x133db30,0x112,0xa7fb8a0de78cd044ULL};
inline constexpr Pin ExplosionSpawn{"stock explosion factory, including typed child and projectile handles",0x3e0240,0x1c8,0x4d122c4a458c6815ULL};
inline constexpr Pin ExplosionDescriptor{"ProcessExplosion type, descriptor parameters and actual factory",0x3dff33,0x4f,0x3f46bac39ba16791ULL};
inline constexpr Pin ScriptSetting{"record explosion setting to native descriptor",0x428cd8,0xb,0xd2ee195da771f0e6ULL};
inline constexpr Pin ScriptOwner{"record owner in the explosion descriptor",0x428d79,0x34,0xe0a5843c806838ddULL};
inline constexpr Pin ScriptFactory{"script submits the same descriptor",0x428e67,0x18,0xe5a0dc1e074f26edULL};
inline constexpr Pin Relocate{"stock world transform used by the physical throw controller",0x1dc93c0,32,0xd876ce32c60310f9ULL};
inline constexpr Pin ExplosionEntry{"lookup projectile effects settings",0x11a2cc0,12,0xf0f3230e5196e18bULL};
inline bool Verify(Ptr base){
    for(const auto& p:{Detonate,Contact,Basis,ApplyRotation,World,ExplosionSpawn,ExplosionDescriptor,ScriptSetting,ScriptOwner,ScriptFactory,
                      Relocate,ExplosionEntry,locator::ParentConstructor,locator::FrameConstructor})
        if(!tw_player_inputs::detail::Matches(base,p))return false;
    return true;
}
using Explode=Ptr(__fastcall*)(Ptr,const Frame*,const Frame*,const Vec4*);
inline Explode stock{};
inline bool Same(const shot::Context& a,const shot::Context& b){return a.Same(b)&&a.binding==b.binding;}

enum class Phase {Reserved,Flight,Held,Done,Released,Removed};
inline constexpr Id Pipe=shot::PipeBombItem,Stun=shot::StunBombItem,Smoke=shot::SmokeBombItem,Trap=shot::TrapMineItem;
inline constexpr Id ArrowExplosion=shot::ArrowExplosion,ExplosionProcess=0x6b0b40fd8a64f36dULL;
inline bool Throwable(Id item){return shot::IsThrownItem(item);}
inline bool TrackedItem(Id item){return Throwable(item)||item==Trap;}
inline bool Cloud(Id item){return item==Smoke||item==Stun;}
struct Object {
    shot::Context ctx{};Body projectile{},owner{};Id number{},born{},heldAt{};bool local{};
    Phase phase{Phase::Flight};shot::Event fallback{};Id item{shot::MolotovItem};Body explosion{};
    Id settledAt{},lastRest{};shot::Vec restingPoint{};Id endedAt{};bool finished{};
    explicit operator bool()const{return number&&owner&&(projectile||phase==Phase::Reserved);}
};
struct ScriptOrigin {
    shot::Context ctx{};Body owner{},explosion{};Id item{},number{},at{},weapon{};
};
class Registry {
    std::array<Object,64> rows_{};
    std::array<ScriptOrigin,64> bursts_{};
    mutable std::mutex mutex_;
    std::atomic<unsigned> held_{};
    std::atomic<unsigned> armed_{};
    std::atomic<Id> mineSweep_{};
    std::atomic<Id> latest_{};
    static bool Planted(const Object& r){return r.item==Trap&&(r.phase==Phase::Flight||r.phase==Phase::Held)&&r.projectile;}
    static bool Timely(const Object& r,Id now){
        return Planted(r)||LocalObservationAge(now,r.endedAt?r.endedAt:r.born)<=OwnershipLife;
    }
    static bool Key(const Object& a,const Object& b){
        return a&&b&&a.local==b.local&&a.number==b.number&&a.item==b.item&&a.projectile==b.projectile&&a.owner==b.owner&&Same(a.ctx,b.ctx);
    }
public:
    bool Recent(Id now)const{
        if(armed_.load(std::memory_order_acquire))return true;
        const auto t=latest_.load(std::memory_order_acquire);return t&&LocalObservationAge(now,t)<=OwnershipLife;
    }
    bool ScriptChild(const ScriptOrigin& burst,Body child){
        if(!child||child==burst.owner||!burst.owner||!burst.number||!burst.at||burst.item!=ArrowExplosion)return false;
        std::lock_guard lock(mutex_);ScriptOrigin* space{};
        for(auto& r:bursts_){
            if(!r.at||LocalObservationAge(burst.at,r.at)>OwnershipLife){if(!space)space=&r;continue;}
            if(Same(burst.ctx,r.ctx)&&((burst.number==r.number&&burst.owner==r.owner)||child==r.explosion))
                return r.owner==burst.owner&&r.number==burst.number&&r.explosion==child&&r.item==burst.item;
        }
        if(!space)return false;
        *space=burst;space->explosion=child;
        latest_.store((std::max)(burst.at,latest_.load(std::memory_order_relaxed)),std::memory_order_release);
        return true;
    }
    bool Add(const Object& row){
        if(!row||!row.born||!TrackedItem(row.item)||row.projectile==row.owner)return false;
        std::lock_guard lock(mutex_);Object* space{};
        for(auto& r:rows_){
            if(!r||(r.phase!=Phase::Reserved&&!Timely(r,row.born))){
                if(!space)space=&r;
                continue;
            }
            if(Same(row.ctx,r.ctx)&&((r.local==row.local&&r.number==row.number)||(row.projectile&&r.projectile==row.projectile))){
                if(r.owner!=row.owner||r.local!=row.local||r.number!=row.number||r.item!=row.item)return false;
                if(r.phase==Phase::Reserved&&row.projectile){r=row;if(Planted(r))++armed_;return true;}
                return row.phase!=Phase::Reserved&&Key(r,row);
            }
        }
        if(!space)return false;
        if(space->item!=Trap&&space->phase==Phase::Held)--held_;
        *space=row;
        if(Planted(row))++armed_;
        latest_.store((std::max)(row.born,latest_.load(std::memory_order_relaxed)),std::memory_order_release);
        return true;
    }
    void Cancel(const shot::Context& ctx,Id number,Body owner){
        std::lock_guard lock(mutex_);
        for(auto& r:rows_)if(r.phase==Phase::Reserved&&r.number==number&&r.owner==owner&&!r.local&&Same(r.ctx,ctx)){r={};return;}
    }
    Object ByBody(Body body,Id now)const{
        std::lock_guard lock(mutex_);Object found{};
        if(!body)return {};
        for(const auto& r:rows_)if(r&&r.projectile==body&&Timely(r,now)&&
            (!found||r.born>=found.born))found=r;
        return found;
    }
    Object ByNumber(const shot::Context& ctx,Id number,bool local,Id now)const{
        std::lock_guard lock(mutex_);
        for(const auto& r:rows_)if(r&&r.number==number&&r.local==local&&Same(ctx,r.ctx)&&Timely(r,now))return r;
        return {};
    }
    template<class F> void ForEachLocalFlight(const shot::Context& ctx,Body local,Id now,F visit)const{
        if(!local||!Recent(now))return;
        std::array<unsigned,64> indexes{};unsigned count{};
        {
            std::lock_guard lock(mutex_);
            for(unsigned i=0;i<rows_.size();++i){
                const auto& r=rows_[i];
                if(r&&r.item!=Trap&&r.local&&r.owner==local&&r.phase==Phase::Flight&&Same(ctx,r.ctx)&&Timely(r,now))
                    indexes[count++]=i;
            }
        }
        for(unsigned i=0;i<count;++i){
            Object r;
            {std::lock_guard lock(mutex_);r=rows_[indexes[i]];}
            if(r&&r.item!=Trap&&r.local&&r.owner==local&&r.phase==Phase::Flight&&Same(ctx,r.ctx)&&Timely(r,now))visit(r);
        }
    }
    bool Hold(const Object& row,const shot::Event& fallback,Id now){
        std::lock_guard lock(mutex_);
        for(auto& r:rows_)if(Key(r,row)){
            if(r.phase==Phase::Flight){r.phase=Phase::Held;r.fallback=fallback;r.heldAt=now;if(r.item!=Trap)++held_;}
            return true;
        }
        return false;
    }
    void Settled(const Object& row,const shot::Vec& p,Id now){
        if(row.local||!Cloud(row.item)||!std::isfinite(shot::Squared(p)))return;
        std::lock_guard lock(mutex_);
        for(auto& r:rows_)if(Key(r,row)&&r.phase==Phase::Flight){
            const shot::Vec delta{p[0]-r.restingPoint[0],p[1]-r.restingPoint[1],p[2]-r.restingPoint[2]};
            if(!r.settledAt||LocalObservationAge(now,r.lastRest)>500||shot::Squared(delta)>.4f*.4f){r.settledAt=now;r.restingPoint=p;}
            r.lastRest=now;
            return;
        }
    }
    bool Consume(const Object& row,Id now=0){
        std::lock_guard lock(mutex_);
        for(auto& r:rows_)if(Key(r,row)&&(r.phase==Phase::Flight||r.phase==Phase::Held)){
            if(r.item!=Trap&&r.phase==Phase::Held)--held_;
            if(Planted(r))--armed_;
            r.phase=Phase::Done;r.endedAt=now?now:r.born;
            latest_.store((std::max)(r.endedAt,latest_.load(std::memory_order_relaxed)),std::memory_order_release);
            return true;
        }
        return false;
    }
    void Release(const Object& row){
        std::lock_guard lock(mutex_);
        for(auto& r:rows_)if(Key(r,row)&&r.phase==Phase::Done){r.phase=Phase::Released;return;}
    }
    void Finish(const Object& row){
        std::lock_guard lock(mutex_);
        for(auto& r:rows_)if(Key(r,row)&&r.phase==Phase::Done){r.finished=true;return;}
    }
    bool Child(const Object& row,Body child){
        if(!child||child==row.owner||child==row.projectile)return false;
        std::lock_guard lock(mutex_);
        for(auto& r:rows_)if(Key(r,row)&&r.phase!=Phase::Removed){
            if(r.explosion&&r.explosion!=child)return false;
            r.explosion=child;return true;
        }
        return false;
    }
    bool RemoveMine(const Object& row,Id now,bool relinquishLocal=false){
        std::lock_guard lock(mutex_);
        for(auto& r:rows_)if(Key(r,row)&&Planted(r)){
            --armed_;r.phase=relinquishLocal&&r.local?Phase::Released:Phase::Removed;r.endedAt=now;
            latest_.store((std::max)(now,latest_.load(std::memory_order_relaxed)),std::memory_order_release);
            return true;
        }
        return false;
    }
    template<class F> void RetireMines(const shot::Context& ctx,Id now,F retire){
        if(!armed_.load(std::memory_order_acquire))return;
        const auto last=mineSweep_.load(std::memory_order_relaxed);
        if(last&&LocalObservationAge(now,last)<200)return;
        mineSweep_.store(now,std::memory_order_relaxed);
        std::array<Object,64> snapshot{};unsigned n{};
        {
            std::lock_guard lock(mutex_);
            for(const auto& r:rows_)if(Planted(r))snapshot[n++]=r;
        }
        for(unsigned i=0;i<n;++i){
            const auto& r=snapshot[i];
            if(ctx.Fresh(now)&&Same(ctx,r.ctx)&&id::Resolve(r.projectile))continue;
            if(RemoveMine(r,now,true)&&!r.local)retire(r,now);
        }
    }
    static bool Matches(Body b,mem::Handle source){return b&&b.entry==source.slot&&b.generation==source.generation;}
    ScriptOrigin Origin(const shot::Context& ctx,mem::Handle source,Id tag,Id now)const{
        if(!source.slot||!source.generation)return {};
        std::lock_guard lock(mutex_);
        ScriptOrigin ownerHit{};
        for(const auto& r:rows_){
            if(!r||r.phase==Phase::Removed||!Timely(r,now)||!Same(ctx,r.ctx))continue;
            const ScriptOrigin origin{r.ctx,r.owner,r.explosion,r.item,r.number,r.born};
            if(Matches(r.projectile,source)||Matches(r.explosion,source))return origin;
            // Later stock damage can name the thrower. Require its exact item and
            // a confirmed stock explosion for that owner on this binding.
            if(tag==r.item&&r.phase==Phase::Done&&r.explosion&&Matches(r.owner,source))ownerHit=origin;
        }
        for(const auto& r:bursts_)if(r.at&&Matches(r.explosion,source)&&LocalObservationAge(now,r.at)<=OwnershipLife&&Same(ctx,r.ctx))return r;
        return ownerHit;
    }
    bool Proven(const shot::Context& ctx,mem::Handle source,Id now)const{
        return Origin(ctx,source,0,now).number!=0;
    }
    template<class F> void Due(Id now,const shot::Context& current,F release){
        if(!held_.load(std::memory_order_acquire))return;
        std::array<Object,64> jobs{};unsigned count{};
        {
            std::lock_guard lock(mutex_);
            for(auto& r:rows_){
                if(!r)continue;
                if(r.item!=Trap&&r.phase==Phase::Held&&(!current.Fresh(now)||!Same(current,r.ctx)||LocalObservationAge(now,r.heldAt)>=WaitForOwner)){
                    jobs[count++]=r;r.phase=Phase::Done;r.endedAt=now;--held_;
                }
                if(r.phase!=Phase::Reserved&&!Timely(r,now))r={};
            }
        }
        for(unsigned i=0;i<count;++i)release(jobs[i]);
    }
};
inline Registry objects;
using RetireMine=void(*)(const Object&,Id);
inline RetireMine retireRemoteMine{};
inline bool RemoveMine(const Object& row,Id now){return objects.RemoveMine(row,now);}
inline bool MatureAt(const Object& row,const shot::Vec& p,Id now){
    if(!Cloud(row.item)||row.phase==Phase::Held)return true;
    const shot::Vec delta{p[0]-row.restingPoint[0],p[1]-row.restingPoint[1],p[2]-row.restingPoint[2]};
    return row.settledAt&&row.lastRest&&LocalObservationAge(now,row.lastRest)<=500&&
        LocalObservationAge(now,row.settledAt)>=170&&shot::Squared(delta)<=.4f*.4f;
}
inline void Settled(const Object& row,const shot::Vec& p,Id now){objects.Settled(row,p,now);}
struct Counts {std::atomic<Id> tracked{},ownerEnds{},held{},confirmed{},fallback{},retired{},failed{},hostBurn{},guestBurn{},nativeChildren{},scriptChildren{};};
inline Counts counts;
inline bool Reserve(const shot::Context& ctx,Id number,Body peer,Id now,Id item=shot::MolotovItem){
    const auto pair=shot::channel.Bodies(now);
    if(!peer||!pair||pair.remote!=peer||!ctx.Fresh(now)||!Same(ctx,shot::channel.Current(now)))return false;
    Object reservation{ctx,{},peer,number,now,0,false,Phase::Reserved};reservation.item=item;
    return objects.Add(reservation);
}
inline void Cancel(const shot::Context& ctx,Id number,Body peer){objects.Cancel(ctx,number,peer);}
template<class F> inline void ForEachLocalFlight(const shot::Context& ctx,Body local,Id now,F visit){objects.ForEachLocalFlight(ctx,local,now,visit);}
inline bool Remember(const shot::Context& ctx,Id number,Ptr projectile,Ptr owner,bool local,Id now,Id item=shot::MolotovItem){
    if(!number||!projectile||!owner||!ctx.Fresh(now)||!Same(ctx,shot::channel.Current(now)))return false;
    const auto bodies=shot::channel.Bodies(now);
    const auto who=id::BodyOf(owner),bottle=id::BodyOf(projectile);
    if(!bodies||!who||!bottle||bottle==bodies.local||bottle==bodies.remote||who!=(local?bodies.local:bodies.remote))return false;
    Object row{ctx,bottle,who,number,now,0,local};row.item=item;
    const bool ok=objects.Add(row);
    if(ok)++counts.tracked;
    return ok;
}
inline Id LookupLocal(const shot::Context& ctx,Ptr projectile,Ptr owner,Id now){
    const auto item=objects.ByBody(id::BodyOf(projectile),now);
    return item&&item.local&&Same(ctx,item.ctx)&&id::Resolve(item.owner)==owner?item.number:0;
}
inline bool Here(const Object& row,const shot::Context& current,const shot::BodyPair& bodies,Id now){
    return row&&current.Fresh(now)&&Same(row.ctx,current)&&bodies&&row.owner==(row.local?bodies.local:bodies.remote)&&id::Resolve(row.owner);
}
inline thread_local const Object* executing{};
inline thread_local bool* childObserved{};
inline thread_local ScriptOrigin* scriptOrigin{};
class ScriptExplosionScope {
    ScriptOrigin origin_{};ScriptOrigin* previous_{};
public:
    ScriptExplosionScope(const shot::Context& ctx,Body owner,Id item,Id number,Id now,Id weapon=0):previous_(scriptOrigin){
        const auto bodies=shot::channel.Bodies(now);
        if(item==ArrowExplosion&&number&&now&&bodies&&(owner==bodies.local||owner==bodies.remote)&&id::Resolve(owner)&&
           ctx.Fresh(now)&&Same(ctx,shot::channel.Current(now))){
            origin_={ctx,owner,{},item,number,now,weapon};scriptOrigin=&origin_;
        }else scriptOrigin=nullptr;
    }
    ScriptExplosionScope(const ScriptExplosionScope&)=delete;
    ScriptExplosionScope& operator=(const ScriptExplosionScope&)=delete;
    bool Created()const{return static_cast<bool>(origin_.explosion);}
    ~ScriptExplosionScope(){scriptOrigin=previous_;}
};
inline Ptr Invoke(const Object& row,Ptr projectile,const Frame* point,const Frame* surface,const Vec4* vector,bool* observed=nullptr){
    const auto previous=executing;const auto previousObserved=childObserved;executing=&row;childObserved=observed;
    __try{return stock(projectile,point,surface,vector);}
    __finally{executing=previous;childObserved=previousObserved;}
}
inline bool Configured(Ptr image,Ptr projectile){
    using Settings=Ptr(__fastcall*)(Ptr);
    __try{
        const auto def=reinterpret_cast<Settings>(image+ExplosionEntry.rva)(projectile+0x6c0);Id effect{};
        return def&&id::Read(def+0xa0,effect)&&effect;
    }__except(NR_FREEZE_FILTER(135, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline void ObserveExplosion(void* descriptor,void* result,Ptr returnRva,Id now){
    if(returnRva!=0x3dff82||(!executing&&!scriptOrigin)||!result||!descriptor)return;
    const auto p=reinterpret_cast<Ptr>(descriptor);Id type{};Ptr spec{};
    if(!id::Read(p+8,type)||type!=ExplosionProcess||!id::Read(p+0x28,spec)||!spec)return;
    const auto child=id::BodyOf(reinterpret_cast<Ptr>(result));const auto ctx=shot::channel.Current(now);
    if(!child)return;
    if(executing&&Same(executing->ctx,ctx)){
        mem::Handle first{},second{};
        if(id::Read(spec+0xe8,first)&&id::Read(spec+0xf8,second)&&Registry::Matches(executing->projectile,first)&&
           Registry::Matches(executing->projectile,second)&&objects.Child(*executing,child)){
            if(childObserved)*childObserved=true;
            ++counts.nativeChildren;return;
        }
    }
    if(scriptOrigin&&Same(scriptOrigin->ctx,ctx)){
        Id item{};mem::Handle owner{};
        if(id::Read(spec,item)&&item==scriptOrigin->item&&id::Read(spec+0x108,owner)&&Registry::Matches(scriptOrigin->owner,owner)&&
           objects.ScriptChild(*scriptOrigin,child)){scriptOrigin->explosion=child;++counts.scriptChildren;}
    }
}
inline Body Parent(Body child){
    const auto object=id::Resolve(child);Ptr parent{},sibling{};
    if(!object||!id::Read(object+0x28,parent)||!parent||parent==object)return {};
    const auto up=id::BodyOf(parent);
    if(!up||!id::Read(parent+0x30,sibling))return {};
    // Verify the reverse live parent-child link before accepting the ancestor.
    for(unsigned i=0;sibling&&i<48;++i){
        if(sibling==object)return id::Resolve(child)==object&&id::Resolve(up)==parent?up:Body{};
        Ptr next{};if(!id::Read(sibling+0x38,next)||next==sibling)break;
        sibling=next;
    }
    return {};
}
inline ScriptOrigin DamageOrigin(const shot::Context& ctx,mem::Handle source,Id tag,Id now){
    if(const auto origin=objects.Origin(ctx,source,tag,now);origin.number)return origin;
    const bool empty=!source.slot&&!source.generation;
    // Anonymous or owner-attributed callbacks must occur inside this exact, still-active stock detonation.
    if(executing&&Same(executing->ctx,ctx)&&tag==executing->item&&(empty||Registry::Matches(executing->owner,source)))return {ctx,executing->owner,{},executing->item,executing->number,now};
    if(scriptOrigin&&Same(scriptOrigin->ctx,ctx)&&(tag==scriptOrigin->item||(tag&&tag==scriptOrigin->weapon))&&
       (empty||Registry::Matches(scriptOrigin->owner,source)))return *scriptOrigin;
    if(empty)return {};
    auto actor=id::BodyOf(mem::Resolve(source));
    if(!Registry::Matches(actor,source))return {};
    const auto pair=shot::channel.Bodies(now);
    if(actor==pair.local||actor==pair.remote)return {};
    for(unsigned i=0;i<5;++i){
        actor=Parent(actor);
        if(!actor||actor==pair.local||actor==pair.remote)return {};
        if(const auto origin=objects.Origin(ctx,{actor.entry,actor.generation},0,now);origin.number)return origin;
    }
    return {};
}
inline bool Attributed(const shot::Context& ctx,mem::Handle source,Id tag,Id now){
    return DamageOrigin(ctx,source,tag,now).number!=0;
}
inline bool PoseAt(Ptr image,const Frame& frame,shot::Vec& point,Vec4& rotation){
    using Read=Pose*(__fastcall*)(const Frame*,Pose*);
    alignas(16) Pose p{};
    __try{
        if(reinterpret_cast<Read>(image+World.rva)(&frame,&p)!=&p||!native_join::ValidBody(p))return false;
        std::copy_n(p.v.begin(),3,point.begin());std::copy_n(p.v.begin()+4,4,rotation.begin());
        float norm{};for(float v:rotation)norm+=v*v;
        if(norm<.98f||norm>1.02f){const auto length=std::sqrt(norm);for(auto& v:rotation)v/=length;}
        return true;
    }__except(NR_FREEZE_FILTER(136, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Capture(Ptr image,Ptr projectile,const Frame* contact,const Frame* surface,const Vec4* vector,Id number,shot::Event& e,Id item=shot::MolotovItem){
    using BasisFn=Vec4*(__fastcall*)(Vec4*,const Vec4*,const Vec4*,bool);
    using SetRotation=void(__fastcall*)(Frame*,const Vec4*);
    Frame frame{};e={};e.kind=shot::Kind::ThrowEnd;e.objectId=number;e.cue=item;
    if(!image||!number||!id::Read(contact?reinterpret_cast<Ptr>(contact):projectile+0x100,frame))return false;
    __try{
        if(!contact){
            // Reproduce the native null-contact branch's copy and local rotation on private storage.
            e.origin|=4;
            alignas(16) const Vec4 forward{0,0,1,0},up{0,1,0,0};alignas(16) Vec4 rotation{};
            if(reinterpret_cast<BasisFn>(image+Basis.rva)(&rotation,&forward,&up,true)!=&rotation)return false;
            reinterpret_cast<SetRotation>(image+ApplyRotation.rva)(&frame,&rotation);
        }
        if(!PoseAt(image,frame,e.start,e.rotation))return false;
        if(surface){
            if(!PoseAt(image,*surface,e.destination,e.surfaceRotation))return false;
            e.origin|=1;
        }
        if(vector){
            Vec4 v{};if(!id::Read(reinterpret_cast<Ptr>(vector),v))return false;
            std::copy_n(v.begin(),3,e.direction.begin());e.distance=v[3];e.origin|=2;
        }
        return shot::ReadyForWire(e);
    }__except(NR_FREEZE_FILTER(137, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline Ptr __fastcall Hook(Ptr p,const Frame* point,const Frame* surface,const Vec4* vector){
    const auto saved=GetLastError();const Id now=GetTickCount64();
    if(p&&now<=thrown_impact_trace::releaseUntil.load(std::memory_order_relaxed)){
        thrown_impact_trace::Event hit{"stock projectile impact callback"};
        thrown_impact_trace::Projectile(hit,p);
        if(thrown_impact_trace::MatchRelease({hit.slot,static_cast<unsigned>(hit.generation)},now,hit))
            thrown_impact_trace::Note(hit);
    }
    if(!objects.Recent(now)){SetLastError(saved);return stock(p,point,surface,vector);}
    const auto row=objects.ByBody(id::BodyOf(p),now);
    if(!row||row.phase==Phase::Released){SetLastError(saved);return stock(p,point,surface,vector);}
    if(row.phase==Phase::Done||row.phase==Phase::Removed){SetLastError(saved);return 0;}
    const auto ctx=shot::channel.Current(now);const auto bodies=shot::channel.Bodies(now);
    if(!Here(row,ctx,bodies,now)){
        if(row.item==Trap&&!row.local){SetLastError(saved);return 0;}
        if(!objects.Consume(row,now)){SetLastError(saved);return 0;}
        SetLastError(saved);const auto value=stock(p,point,surface,vector);const auto after=GetLastError();
        objects.Finish(row);SetLastError(after);return value;
    }
    shot::Event e;
    const bool measured=Configured(mem::game,p)&&Capture(mem::game,p,point,surface,vector,row.number,e,row.item);
    if(!row.local&&measured&&objects.Hold(row,e,now)){if(row.phase!=Phase::Held)++counts.held;SetLastError(saved);return 0;}
    if(!row.local&&row.item==Trap){SetLastError(saved);return 0;}
    if(!objects.Consume(row,now)){SetLastError(saved);return 0;}
    bool observed=false;SetLastError(saved);const auto result=Invoke(row,p,point,surface,vector,&observed);const auto after=GetLastError();
    objects.Finish(row);
    if(measured&&row.local&&observed&&shot::channel.Publish(ctx,e,GetTickCount64()))++counts.ownerEnds;
    if(measured&&row.local&&!observed)++counts.failed;
    SetLastError(after);return result;
}
inline bool Make(Ptr image,Frame& frame,const shot::Vec& p,const Vec4& q){
    alignas(16) const Pose world{{p[0],p[1],p[2],1.f,q[0],q[1],q[2],q[3]}};
    locator::detail::Parent parent{};
    const auto init=reinterpret_cast<locator::detail::InitParent>(image+locator::ParentConstructor.rva);
    const auto make=reinterpret_cast<locator::detail::MakeFrame>(image+locator::FrameConstructor.rva);
    return init(&parent,nullptr)==&parent&&make(&frame,&world,&parent)==&frame;
}
enum class Result {Unavailable,Issued,Faulted,Covered};
inline void AlignProp(Ptr image,Ptr projectile,const shot::Vec& p){
    // Secondary stock particles and audible radius reread projectile+0x100.
    // Preserve the prop's own orientation; the main collision frame is separate.
    alignas(16) Pose prop{};
    using Read=Pose*(__fastcall*)(const Frame*,Pose*);using Place=void(__fastcall*)(Ptr,const Pose*);
    __try{
        const auto read=reinterpret_cast<Read>(image+World.rva);
        if(read(reinterpret_cast<const Frame*>(projectile+0x100),&prop)==&prop&&native_join::ValidBody(prop)){
            std::copy(p.begin(),p.end(),prop.v.begin());prop.v[3]=1.f;
            reinterpret_cast<Place>(image+Relocate.rva)(projectile,&prop);
        }
    }__except(NR_FREEZE_FILTER(138, EXCEPTION_EXECUTE_HANDLER)){}
}
inline Result Issue(const Object& row,const shot::Event& e,bool previouslyClaimed){
    const auto image=mem::game,projectile=id::Resolve(row.projectile);
    if(!image||!projectile||!stock||e.objectId!=row.number||e.cue!=row.item||!shot::ReadyForWire(e))return Result::Unavailable;
    Frame point{},surface{};alignas(16) const Vec4 vector{e.direction[0],e.direction[1],e.direction[2],e.distance};
    bool entered=false;
    __try{
        if(!Configured(image,projectile)||(!(e.origin&4)&&!Make(image,point,e.start,e.rotation))||((e.origin&1)&&!Make(image,surface,e.destination,e.surfaceRotation))||
           id::Resolve(row.projectile)!=projectile)return Result::Unavailable;
        // Forward to the original trampoline once. This same bottle creates the
        // explosion and fire at the transmitted frame and enters stock destruction.
        if(!previouslyClaimed&&!objects.Consume(row,GetTickCount64()))return Result::Covered;
        entered=true;
        AlignProp(image,projectile,e.start);
        bool observed=false;Invoke(row,projectile,(e.origin&4)?nullptr:&point,(e.origin&1)?&surface:nullptr,(e.origin&2)?&vector:nullptr,&observed);
        objects.Finish(row);
        return observed?Result::Issued:Result::Faulted;
    }__except(NR_FREEZE_FILTER(139, EXCEPTION_EXECUTE_HANDLER)){
        if(entered)objects.Finish(row);
        return entered?Result::Faulted:Result::Unavailable;
    }
}
inline shot::Presentation Completion(const Object& row){
    using R=shot::Presentation;
    if(!row||row.phase!=Phase::Done)return R::Dropped;
    if(row.explosion)return R::Played;
    return row.finished?R::Dropped:R::Pending;
}
inline shot::Presentation Present(const shot::Event& e,const shot::BodyPair& bodies,Id now){
    using R=shot::Presentation;
    if(e.kind!=shot::Kind::ThrowEnd||!shot::ReadyForWire(e))return R::Dropped;
    const auto ctx=shot::channel.Current(now);
    if(!bodies||!ctx.Fresh(now)||bodies!=shot::channel.Bodies(now))return R::Dropped;
    const auto row=objects.ByNumber(ctx,e.objectId,false,now);
    if(!row||row.phase==Phase::Reserved)return R::Pending; // The authenticated landing may arrive before the launch.
    if(row.item!=e.cue)return R::Dropped;
    if(!Here(row,ctx,bodies,now))return R::Dropped;
    if(row.phase==Phase::Done)return Completion(row);
    if(row.phase==Phase::Released||row.phase==Phase::Removed)return R::Dropped;
    // Smoke and stun clouds require a physically settled canister with the stock
    // fuse ready. Early forced detonation on a fresh canister gives only a flash.
    if(!MatureAt(row,e.start,now))return R::Pending;
    if(!id::Resolve(row.projectile)){++counts.retired;return R::Dropped;}
    const auto saved=GetLastError();const auto result=Issue(row,e,false);SetLastError(saved);
    if(result==Result::Issued){++counts.confirmed;return R::Played;}
    if(result==Result::Covered)return Completion(objects.ByNumber(ctx,e.objectId,false,now));
    if(result==Result::Unavailable)return R::Pending;
    ++counts.failed;return R::Dropped;
}
inline void Pump(Id now){
    const auto ctx=shot::channel.Current(now);
    objects.RetireMines(ctx,now,[](const Object& row,Id when){
        if(retireRemoteMine)retireRemoteMine(row,when);
    });
    objects.Due(now,ctx,[&](const Object& row){
        bool sameWorld{};
        {
            std::lock_guard lock(native_join::shared.mutex);
            sameWorld=native_join::SamePlace(row.ctx.scene,row.ctx.place,native_join::shared.local.scene,native_join::shared.local.place);
        }
        if(!sameWorld||!id::Resolve(row.projectile)||(ctx.Fresh(now)&&!Same(row.ctx,ctx))){objects.Release(row);++counts.retired;return;}
        const auto saved=GetLastError();const auto result=Issue(row,row.fallback,true);SetLastError(saved);
        if(result==Result::Issued)++counts.fallback;
        else{if(result==Result::Unavailable)objects.Release(row);++counts.failed;}
    });
}
inline std::string Status(){
    const auto n=[](const auto& v){return std::to_string(v.load(std::memory_order_relaxed));};
    return "{\"projectiles\":"+n(counts.tracked)+",\"ownerImpacts\":"+n(counts.ownerEnds)+",\"contactsHeld\":"+n(counts.held)+
        ",\"ownerImpactsApplied\":"+n(counts.confirmed)+",\"localFallbacks\":"+n(counts.fallback)+",\"retired\":"+n(counts.retired)+
        ",\"failed\":"+n(counts.failed)+",\"nativeExplosionProcesses\":"+n(counts.nativeChildren)+",\"scriptExplosionProcesses\":"+n(counts.scriptChildren)+
        ",\"hostEnemyContacts\":"+n(counts.hostBurn)+",\"guestEnemyReactions\":"+n(counts.guestBurn)+"}";
}
} // namespace standalone::player_throw_impact
