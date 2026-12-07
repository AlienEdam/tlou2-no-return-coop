#pragma once
#include "player_throw_native.hpp"
#include "world_resources_native.hpp"

namespace standalone::player_throw_mine {
namespace t=player_throw_native;
namespace s=player_shots;
namespace i=player_throw_impact;
namespace id=r15_audio::identity;
namespace loc=tw_player_locator::detail;
using Id=t::Id;using Ptr=t::Ptr;using Pin=t::Pin;using Pose=t::Pose;using Result=s::Presentation;
using Frame=player_throw_disposal::Frame;
using Quaternion=std::array<float,4>;
inline constexpr Id Standard=0x4feac19be6651ba4ULL,Upgraded=0xd688946f3bd20b6fULL;
inline constexpr Pin Controller{"stock player place controller and validated gun",0xc5a200,0x82,0x599b761b40595153ULL};
inline constexpr Pin RealBody{"player creates a typed mine or leaves before deploy",0xc5a393,0x23,0x867ae97923fa23b6ULL};
inline constexpr Pin PlayerDeploy{"player supplies ground normal, position, time and parent",0xc5a4e4,0x19,0xe961f5af96fc0fe0ULL};
inline constexpr Pin Deploy{"stock deployed mine orientation, position, parent and state",0x11cb7d0,0x330,0x0a55c353a1bba27dULL};
inline constexpr Pin ScriptSpawn{"owner-bound stock spawn-trap-mine script and deployment",0x6502c0,0x358,0xf7227ced7e81baf4ULL};
inline constexpr Pin BulletLookup{"stock typed bullet settings",0x1166b00,0x30,0x967e5466a6afd871ULL};
inline Ptr base{};
#include "player_throw_mine_support.inl"
using PlaceFn=void(__fastcall*)(Ptr,Ptr);
using DeployFn=void(__fastcall*)(Ptr,const float*,const float*,float,Ptr);
inline PlaceFn stockPlace{};inline DeployFn stockDeploy{};
struct Local {t::Capture capture{};id::Body gun{};};
struct Replica {s::Context ctx{};id::Body owner{},body{};s::Event event{};bool accepted{};Support support{};};
inline thread_local Local* local{};
inline thread_local Replica* replica{};
inline std::atomic<Id> placements{},created{},removed{},unsupportedSupport{},badNative{};
inline bool ReadBullet(Ptr body,Id& bullet){return id::Read(body+0x768,bullet)&&(bullet==Standard||bullet==Upgraded);}
inline bool Geometry(const s::Event& event,const Pose& settled){
    if(!native_join::ValidBody(settled))return false;
    s::Vec gap{};
    for(unsigned k=0;k<3;++k)gap[k]=settled.v[k]-event.start[k]-.05f*event.direction[k];
    return s::Squared(gap)<=.0001f;
}
inline bool SameRotation(const Quaternion& a,const Quaternion& b){
    float dot{};
    for(unsigned k=0;k<4;++k)dot+=a[k]*b[k];
    return s::UnitRotation(a)&&s::UnitRotation(b)&&std::abs(dot)>.9995f;
}
inline bool WorldPose(Ptr body,const Pose& p){
    using Fn=void(__fastcall*)(Ptr,const Pose*);
    __try{
        alignas(16) const Pose world=p;
        reinterpret_cast<Fn>(base+t::SetPose.rva)(body,&world);return true;
    }__except(NR_FREEZE_FILTER(140, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline void InvokeLocal(Local& scope,Ptr controller,Ptr state){
    auto* prev=local;local=&scope;
    __try{stockPlace(controller,state);}__finally{local=prev;}
}
inline void __fastcall PlaceHook(Ptr controller,Ptr state){
    if(!s::channel.Enabled()){stockPlace(controller,state);return;}
    const auto saved=GetLastError();Ptr actor{};Id item{};
    Local scope;
    if(controller&&state&&id::Read(state+8,actor)){
        scope.gun=id::Handle(controller+0x20);
        const auto gun=id::Resolve(scope.gun);
        if(gun&&id::Read(gun+0x840,item)&&item==s::TrapMineItem)scope.capture=t::Source(actor,GetTickCount64(),item);
    }
    SetLastError(saved);
    if(scope.capture.suppress)return; // The signed replica uses the inventory-independent script factory.
    InvokeLocal(scope,controller,state);
}
template<class Remember,class Publish>
bool Complete(const Local& source,Ptr body,const Pose& before,const Pose& target,const s::Vec& point,
              const s::Vec& normal,float duration,Id bullet,Id now,Remember remember,Publish publish,bool rigid=false){
    if(!t::Current(source.capture,now)||source.capture.suppress||!id::Resolve(source.gun)||!id::BodyOf(body)||
       (bullet!=Standard&&bullet!=Upgraded)||!native_join::ValidBody(before))return false;
    s::Event e;e.kind=s::Kind::MinePlace;e.cue=s::TrapMineItem;e.objectId=t::Next();e.start=point;e.direction=normal;
    e.distance=duration;e.style=static_cast<std::uint8_t>(bullet==Upgraded);e.origin=static_cast<std::uint8_t>(rigid);
    std::copy_n(before.v.begin(),3,e.destination.begin());std::copy_n(before.v.begin()+4,4,e.surfaceRotation.begin());
    std::copy_n(target.v.begin()+4,4,e.rotation.begin());
    const auto owner=id::Resolve(source.capture.shooter);
    if(!Geometry(e,target)||!s::ReadyForWire(e)||!owner||
       !remember(source.capture.ctx,e.objectId,body,owner,true,now,e.cue))return false;
    return publish(source.capture.ctx,e,now);
}
inline void __fastcall DeployHook(Ptr body,const float* position,const float* normal,float duration,Ptr parent){
    const auto caller=reinterpret_cast<Ptr>(_ReturnAddress());const auto saved=GetLastError();
    if(replica&&caller==base+0x6505c5){
        auto& r=*replica;Id bullet{};const auto& e=r.event;
        r.body=id::BodyOf(body);
        if(!r.body||!ReadBullet(body,bullet)||bullet!=(e.style?Upgraded:Standard)){SetLastError(saved);stockDeploy(body,position,normal,duration,parent);return;}
        alignas(16) const Pose starting{{e.destination[0],e.destination[1],e.destination[2],1.f,
            e.surfaceRotation[0],e.surfaceRotation[1],e.surfaceRotation[2],e.surfaceRotation[3]}};
        alignas(16) const float pos[]{e.start[0],e.start[1],e.start[2],1.f};
        alignas(16) const float up[]{e.direction[0],e.direction[1],e.direction[2],0.f};
        const auto owner=id::Resolve(r.owner);const auto now=GetTickCount64();
        const auto localSupport=e.origin?ResolveSupport(r.support):Ptr{};
        r.accepted=owner&&(!e.origin||localSupport)&&i::Remember(r.ctx,e.objectId,body,owner,false,now,s::TrapMineItem)&&WorldPose(body,starting);
        SetLastError(saved);
        if(!r.accepted){stockDeploy(body,position,normal,duration,parent);return;}
        if(e.origin&&ResolveSupport(r.support)!=localSupport){r.accepted=false;stockDeploy(body,position,normal,duration,parent);return;}
        stockDeploy(body,pos,up,e.distance,localSupport);const auto outgoing=GetLastError();
        Pose target{};Quaternion q{};
        r.accepted=id::Resolve(r.body)==body&&id::Read(body+0x16d0,target)&&Geometry(e,target);
        std::copy_n(target.v.begin()+4,4,q.begin());r.accepted=r.accepted&&SameRotation(q,e.rotation);
        SetLastError(outgoing);return;
    }
    if(!local||!local->capture||caller!=base+0xc5a4fd){SetLastError(saved);stockDeploy(body,position,normal,duration,parent);return;}
    const auto current=id::BodyOf(body);Id bullet{};s::Vec point{},up{};alignas(16) Pose before{},target{};
    const bool ok=current&&ReadBullet(body,bullet)&&t::World(body,before)&&id::Read(reinterpret_cast<Ptr>(position),point)&&
        id::Read(reinterpret_cast<Ptr>(normal),up);
    SetLastError(saved);stockDeploy(body,position,normal,duration,parent);const auto outgoing=GetLastError();
    const auto now=GetTickCount64();
    if(ok&&id::Resolve(current)==body&&id::Read(body+0x16d0,target)){
        if(!i::objects.ByBody(current,now)&&Complete(*local,body,before,target,point,up,duration,bullet,now,&i::Remember,
                [](const auto& ctx,const auto& event,Id when){return s::channel.Publish(ctx,event,when);},parent!=0))++placements;
    }
    SetLastError(outgoing);
}
inline void Retire(const i::Object& row,Id){
    if(row.item==s::TrapMineItem&&!row.local&&player_throw_disposal::Retire(base,row.projectile))++removed;
}
inline bool HaveBullet(Id bullet){
    using Find=Ptr(__fastcall*)(Id);
    __try{return reinterpret_cast<Find>(base+BulletLookup.rva)(bullet)!=0;}__except(NR_FREEZE_FILTER(141, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Make(Replica& r,Id nativeOwner){
    const auto& e=r.event;
    alignas(16) const Pose contact{{e.start[0],e.start[1],e.start[2],1.f,e.rotation[0],e.rotation[1],e.rotation[2],e.rotation[3]}};
    loc::Parent noParent{};loc::BoundFrame frame{};Id out[2]{};
    auto* previous=replica;replica=&r;
    __try{
        __try{
            if(reinterpret_cast<loc::InitParent>(base+tw_player_locator::ParentConstructor.rva)(&noParent,nullptr)!=&noParent||
               reinterpret_cast<loc::MakeFrame>(base+tw_player_locator::FrameConstructor.rva)(&frame,&contact,&noParent)!=&frame)return false;
            const std::array<Id,3> args{e.style?Upgraded:Standard,nativeOwner,reinterpret_cast<Ptr>(&frame)};
            return nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(base+ScriptSpawn.rva),out,3,args.data(),player_throw_disposal::gameFrame)&&
                out[0]!=0&&r.accepted&&id::Resolve(r.body);
        }__finally{replica=previous;}
    }__except(NR_FREEZE_FILTER(142, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline Result Present(const s::Event& e,const s::BodyPair& pair,s::SoundAttempt& attempt,Id now){
    const auto ctx=s::channel.Current(now);
    if(!base||!s::IsMine(e.kind)||!s::ReadyForWire(e)||!ctx.Fresh(now)||!pair||pair!=s::channel.Bodies(now))return Result::Dropped;
    auto row=i::objects.ByNumber(ctx,e.objectId,false,now);
    if(row&&(row.item!=s::TrapMineItem||row.owner!=pair.remote))return Result::Dropped;
    if(e.kind==s::Kind::MineRemove){
        if(!row||row.phase==i::Phase::Reserved||!player_throw_disposal::gameFrame)return Result::Pending;
        if(i::RemoveMine(row,now))Retire(row,now);
        return Result::Played;
    }
    if(row&&row.phase!=i::Phase::Reserved)return Result::Played;
    if(attempt.bank||e.joint||!s::UnitRotation(e.surfaceRotation))return Result::Dropped;
    const auto owner=id::Resolve(pair.remote);Id nativeOwner{};
    if(!owner||!player_throw_disposal::gameFrame||!id::Read(owner+0xc0,nativeOwner)||!nativeOwner||!HaveBullet(e.style?Upgraded:Standard))return Result::Pending;
    Support support{};
    if(!Ground(e,owner,support,&ProbeFloor,&RememberSupport)){++unsupportedSupport;return Result::Pending;}
    if(!i::Reserve(ctx,e.objectId,pair.remote,now,s::TrapMineItem))return Result::Pending;
    attempt.bank=1;
    Replica dispatch{ctx,pair.remote,{},e};
    dispatch.support=support;
    if(Make(dispatch,nativeOwner)){++created;return Result::Played;}
    row=i::objects.ByNumber(ctx,e.objectId,false,now);
    if(row&&row.phase!=i::Phase::Reserved)i::RemoveMine(row,now);
    if(dispatch.body)player_throw_disposal::Retire(base,dispatch.body);
    i::Cancel(ctx,e.objectId,pair.remote);++badNative;return Result::Dropped;
}
#include "player_throw_mine_pickup.inl"
inline bool Install(Ptr image){
    if(base)return base==image&&stockPlace&&stockDeploy&&stockPickup&&stockRetire&&stockEnable;
    for(const auto& pin:{Controller,RealBody,PlayerDeploy,Deploy,ScriptSpawn,BulletLookup,Pickup,Interaction,
        ControlOwner,Accepted,RetireBody,Enable,EnableMine,ControlCtor,FloorQuery,GrenadeDef,ResolveRigid,RememberRigid})
        if(!tw_player_inputs::detail::Matches(image,pin))return false;
    if(!player_throw_disposal::Verify(image))return false;
    if(!tw_player_locator::MatchImagePointers(image,[&](Ptr mapped){
        Ptr slot{};return id::Read(image+ControlTable+0x10,slot)&&slot==mapped+Pickup.rva;
    }))return false;
    struct Hook {Ptr target;void* fn;void** previous;};
    const Hook hooks[]{
        {Controller.rva,reinterpret_cast<void*>(&PlaceHook),reinterpret_cast<void**>(&stockPlace)},
        {Deploy.rva,reinterpret_cast<void*>(&DeployHook),reinterpret_cast<void**>(&stockDeploy)},
        {Pickup.rva,reinterpret_cast<void*>(&PickupHook),reinterpret_cast<void**>(&stockPickup)},
        {RetireBody.rva,reinterpret_cast<void*>(&RetireHook),reinterpret_cast<void**>(&stockRetire)},
        {Enable.rva,reinterpret_cast<void*>(&EnableHook),reinterpret_cast<void**>(&stockEnable)}};
    for(unsigned k=0;k<std::size(hooks);++k){
        const auto& hook=hooks[k];
        if(MH_CreateHook(reinterpret_cast<void*>(image+hook.target),hook.fn,hook.previous)==MH_OK)continue;
        while(k){const auto& prior=hooks[--k];MH_RemoveHook(reinterpret_cast<void*>(image+prior.target));*prior.previous=nullptr;}
        return false;
    }
    base=image;i::retireRemoteMine=&Retire;return true;
}
}
