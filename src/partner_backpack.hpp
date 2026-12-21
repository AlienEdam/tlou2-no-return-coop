// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_hideout_pose.hpp"
#include "partner_backpack_receipt.hpp"
#include "partner_backpack_pins.hpp"
#include "tw_player_inputs.hpp"
#include "enemy_wound_surface_pins.hpp"
#include "player_pose_math.hpp"
#include "players.hpp"
#include "coop_revive_track_render.hpp"
#include "partner_backpack_vm.hpp"
#include "backpack_job.hpp"
#include "tw_player_root_commit.hpp"
#include "lib/method6/enemy/clip_packages.hpp"
#include "lib/join-run/shared.hpp"
#include <intrin.h>
#include <atomic>
#include <mutex>
namespace standalone::partner_backpack {
namespace mem=native_join::native;
using Handle=mem::Handle;
using Bag=partner_hideout::Bag;
using Ptr=std::uintptr_t;
inline std::atomic<bool> ready{},negotiated{},inventoryPeer{};
inline auto& drawTrackPeer=backpack_track::negotiated;
struct Binding {
    Handle owner{},propHandle{};
    Ptr actor{},control{},prop{};
    std::uint64_t art{};
    bool active{},visible{},option{};
};
inline evidence::Event BagEvent(const Binding& bag,std::uint64_t binding=0,unsigned clip=0){
    evidence::Event event{bag.art,binding,GetTickCount64(),0,bag.owner.generation,bag.propHandle.generation,clip};
    event.boundArt=bag.art;
    if(bag.actor)mem::Read(bag.actor+0x180,event.outfit);
    return event;
}
inline bool Same(const Handle& a,const Handle& b){return a.slot&&a.slot==b.slot&&a.generation&&a.generation==b.generation;}
template<class Reader,class Resolve> Binding Inspect(Ptr base,Handle seat,Reader read,Resolve resolve){
    Binding v;v.owner=seat;v.actor=resolve(seat);Ptr type{},controllerOwner{};
    std::uint8_t active{},visible{},option{}; Handle parent{},self{};Ptr propType{};
    if(!base||!v.actor||!read(v.actor+0x2f58,v.control)||!v.control||!read(v.control,type)||type!=base+0x2c99d98||
       !read(v.control+0x118,controllerOwner)||controllerOwner!=v.actor||!read(v.control+0x198,v.propHandle)||
       !(v.prop=resolve(v.propHandle))||v.prop==v.actor||!read(v.prop,propType)||propType!=base+0x2da2f90||
       !read(v.prop+0x80,self.slot)||!read(v.prop+0x94,self.generation)||
       !Same(self,v.propHandle)||!read(v.prop+0x600,parent)||!Same(parent,seat)||!read(v.prop+0x180,v.art)||
       !partner_hideout::Art(v.art)||!read(v.control+0x190,active)||!read(v.control+0x191,option)||
       !read(v.prop+0x611,visible)||active>1||visible>1||option>1||resolve(seat)!=v.actor||resolve(v.propHandle)!=v.prop)return {};
    v.active=active!=0;v.visible=visible!=0;v.option=option!=0;return v;
}
inline Binding Bound(Handle h){
    return Inspect(mem::game,h,[](Ptr a,auto& v){return mem::Read(a,v);},[](Handle x){return mem::Resolve(x);});
}
inline Binding Controller(Handle h){
    Binding b{};b.owner=h;b.actor=mem::Resolve(h);
    Ptr cls{},owner{};
    if(!b.actor||!mem::Read(b.actor+0x2f58,b.control)||!b.control||!mem::Read(b.control,cls)||cls!=mem::game+0x2c99d98||
       !mem::Read(b.control+0x118,owner)||owner!=b.actor||!mem::Read(b.control+0x198,b.propHandle)||mem::Resolve(h)!=b.actor)return {};
    return b;
}
inline Binding ControllerOrProp(Handle h){
    auto loaded=Bound(h);return loaded.prop?loaded:Controller(h);
}
inline bool PrivatePartner(const Binding& local,const Binding& remote){
    return local.actor&&remote.actor&&remote.prop&&local.actor!=remote.actor&&local.control&&remote.control&&
        local.control!=remote.control&&local.prop!=remote.prop&&!Same(local.owner,remote.owner)&&
        !Same(local.propHandle,remote.propHandle);
}
inline bool Distinct(const Binding& physical,const Binding& peer){
    return physical.actor&&peer.actor&&physical.actor!=peer.actor&&physical.control!=peer.control&&
           physical.prop!=peer.prop&&!Same(physical.owner,peer.owner)&&!Same(physical.propHandle,peer.propHandle);
}
inline bool SameInstance(const Binding& a,const Binding& b){
    return a.actor&&a.actor==b.actor&&a.control==b.control&&a.prop==b.prop&&a.art==b.art&&
        Same(a.owner,b.owner)&&Same(a.propHandle,b.propHandle);
}
inline void CaptureDraw(Handle owner,partner_hideout::Inventory& v,std::uint64_t* selected=nullptr);
#include "partner_inventory_mesh.inl"
inline bool RenderWorld(Ptr actor,native_join::Body& out,Ptr expectedGroup=0,Ptr expectedAsset=0){
    Ptr group{},asset{},again{},resource{};
    player_math::Matrix matrix{},confirmed{};player_math::Pose pose{};
    if(!mem::Read(actor+0x1c0,group)||!group||(expectedGroup&&group!=expectedGroup)||!mem::Read(group+0x28,asset)||!asset||(expectedAsset&&asset!=expectedAsset)||
       !mem::Read(group+0x40,matrix)||!player_math::RigidRoot(matrix,pose)||
       !mem::Read(group+0x40,confirmed)||matrix!=confirmed||!mem::Read(actor+0x1c0,again)||again!=group||
       !mem::Read(group+0x28,resource)||resource!=asset)return false;
    std::copy_n(pose.position.begin(),3,out.v.begin());out.v[3]=1.f;
    std::copy(pose.rotation.begin(),pose.rotation.end(),out.v.begin()+4);
    return native_join::ValidBody(out);
}
inline bool ReadBoundWorld(Ptr p,native_join::Body& out){
    using Read=native_join::Body*(__fastcall*)(Ptr,native_join::Body*);
    alignas(16) native_join::Body v{};
    __try{
        if(!enemy_wound_surface::FrameParentReadable(p+0x100,mem::game+0x8f0b080)||
           reinterpret_cast<Read>(mem::game+0x133db30)(p+0x100,&v)!=&v)return false;
    }__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
    v.v[3]=1.f;if(!native_join::ValidBody(v))return false;out=v;return true;
}
inline bool ReadWorld(Ptr p,native_join::Body& out){
    return p&&(ReadBoundWorld(p,out)||RenderWorld(p,out));
}
inline player_math::Quaternion Rotation(const native_join::Body& b){return {b.v[4],b.v[5],b.v[6],b.v[7]};}
inline bool Relative(const native_join::Body& actor,const native_join::Body& prop,Bag& bag){
    auto rotation=Rotation(actor);tw_movement::detail::Normalize(rotation);
    const player_math::Quaternion inverse{-rotation[0],-rotation[1],-rotation[2],rotation[3]};
    const auto at=player_math::Rotate(inverse,{prop.v[0]-actor.v[0],prop.v[1]-actor.v[1],prop.v[2]-actor.v[2],0});
    std::copy_n(at.begin(),3,bag.point.begin());bag.rotation=player_math::Multiply(inverse,Rotation(prop));
    bag.placed=true;bag.placed=partner_hideout::Track(bag);return bag.placed;
}
inline bool Placed(const native_join::Body& actor,const Bag& bag,native_join::Body& out){
    if(!partner_hideout::Track(bag))return false;
    auto q=Rotation(actor);tw_movement::detail::Normalize(q);
    const auto at=player_math::Rotate(q,{bag.point[0],bag.point[1],bag.point[2],1});
    const auto rot=player_math::Multiply(q,bag.rotation);
    for(unsigned i=0;i<3;++i)out.v[i]=actor.v[i]+at[i];out.v[3]=1.f;
    std::copy(rot.begin(),rot.end(),out.v.begin()+4);return native_join::ValidBody(out);
}
inline Bag Capture(Handle h){
    if(!ready.load(std::memory_order_relaxed)||!negotiated.load(std::memory_order_relaxed)||!Same(h,mem::Seat(0)))return {};
    const auto v=Bound(h);
    // Object show/hide is dispatched by the engine. Transmit the exact
    // completed swap after both the controller and the actual prop agree.
    if(!v.actor||v.active!=v.visible)return {};
    Bag bag{v.art,v.active,v.active&&v.option};
    native_join::Body actor{},prop{};
    if(v.active){
        // The negotiated track composes two bound locators in one space.
        if(drawTrackPeer.load(std::memory_order_acquire)){
            if(ReadBoundWorld(v.actor,actor)&&ReadBoundWorld(v.prop,prop))Relative(actor,prop,bag);
        }else if(RenderWorld(v.actor,actor)&&RenderWorld(v.prop,prop)){
            if(Relative(actor,prop,bag))++capturedRendered;
        }else if(!inventoryPeer.load(std::memory_order_relaxed)&&ReadWorld(v.actor,actor)&&ReadWorld(v.prop,prop)){
            Relative(actor,prop,bag);
        }
    }
    const auto seen=Bound(h);
    if(!Same(h,mem::Seat(0))||!SameInstance(v,seen)||v.active!=seen.active||v.visible!=seen.visible||v.option!=seen.option)return {};
    ++sampled;if(v.active)++sampledOpen;lastSourceArt.store(v.art,std::memory_order_relaxed);
    return bag;
}
enum class Change {None,Open,Close,ShowProp,HideProp};
inline Change Transition(const Binding& physical,const Binding& peer,Bag wanted){
    if(!PrivatePartner(physical,peer)||!partner_hideout::Art(wanted.art)||peer.art!=wanted.art)return Change::None;
    if(peer.active!=wanted.off)return wanted.off?Change::Open:Change::Close;
    if(peer.visible!=wanted.off)return wanted.off?Change::ShowProp:Change::HideProp;
    return Change::None;
}
inline bool AllowSingleton(bool isPeer,Handle attached,const Binding& physical,const Binding& peer){
    if(!physical.actor||!peer.actor||physical.actor==peer.actor||physical.control==peer.control)return !isPeer;
    const auto& other=isPeer?physical:peer; const auto& own=isPeer?peer:physical;
    if(Same(attached,other.owner)||Same(attached,other.propHandle))return false;
    return !isPeer||Same(attached,own.owner)||Same(attached,own.propHandle);
}
using ClassifyFn=Ptr(__fastcall*)(Ptr);
using ReparentFn=void(__fastcall*)(Ptr,Ptr,std::uint64_t,void*,std::uint64_t,std::uint64_t);
inline ReparentFn reparent{};inline ClassifyFn attachable{};
struct Context { bool peer{};Binding local,remote; };
inline thread_local const Context* inSwitch{};
inline void __fastcall Reparent(Ptr ctrl,Ptr prop,std::uint64_t on,void* root,std::uint64_t a,std::uint64_t b){
    if(!ready.load(std::memory_order_acquire)||!negotiated.load(std::memory_order_acquire))
        return reparent(ctrl,prop,on,root,a,b);
    Context ctx{false,ControllerOrProp(mem::Seat(0)),ControllerOrProp(mem::Seat(1))};
    const bool distinct=ctx.local.actor&&ctx.remote.actor&&ctx.local.actor!=ctx.remote.actor&&ctx.local.control!=ctx.remote.control;
    const bool match=distinct&&((ctx.local.control==ctrl&&ctx.local.prop==prop)||
                                                       (ctx.remote.control==ctrl&&ctx.remote.prop==prop));
    ctx.peer=ctrl==ctx.remote.control;
    const auto previous=inSwitch;inSwitch=match?&ctx:nullptr;
    __try{reparent(ctrl,prop,on,root,a,b);}__finally{inSwitch=previous;}
}
inline Ptr __fastcall Singleton(Ptr object){
    const auto result=attachable(object);const auto* ctx=inSwitch;
    if(!result||!ctx)return result;
    Ptr attachment{};Handle parent{};
    if(mem::Read(result+0x4b0,attachment)&&attachment)mem::Read(attachment+0x10,parent);
    return AllowSingleton(ctx->peer,parent,ctx->local,ctx->remote)?result:0;
}
struct CarryLease {Handle owner{};std::uint64_t until{};};
inline std::atomic<CarryLease> bagOwnsCarry{};
struct SwapLease {
    Handle owner{},prop{};Ptr controller{};std::uint64_t until{};
    bool Holds(Handle player,Handle item,Ptr ctrl,std::uint64_t now)const{
        return controller&&controller==ctrl&&Same(owner,player)&&Same(prop,item)&&now<until;
    }
};
inline std::atomic<SwapLease> remoteBound{};
using EnterFn=void(__fastcall*)(Ptr,std::uint8_t,std::uint8_t);
using LeaveFn=void(__fastcall*)(Ptr,std::uint8_t);
using VisibleFn=void(__fastcall*)(Ptr,bool);
inline EnterFn stockEnter{};inline LeaveFn stockLeave{};inline VisibleFn stockVisible{};
inline bool HeldRemote(Ptr control,Ptr prop){
    if(!ready.load(std::memory_order_acquire)||!inventoryPeer.load(std::memory_order_relaxed))return false;
    const auto lease=remoteBound.load(std::memory_order_acquire);const auto now=GetTickCount64();
    if(!lease.controller||now>=lease.until||(control&&lease.controller!=control))return false;
    const auto peer=Bound(mem::Seat(1));
    return peer.actor&&(!prop||peer.prop==prop)&&!Same(peer.owner,mem::Seat(0))&&
        lease.Holds(peer.owner,peer.propHandle,peer.control,now)&&
        revive_tracks::drawing.AllowsOrdinary(1,peer.actor,peer.owner.generation,now)&&
        !r97_players::ExclusiveFrame(peer.actor)&&!r97_players::Held(peer.actor,now);
}
#include "partner_backpack_draw.inl"
namespace drawing {
inline Binding DrawBinding(Handle seat,bool loose);
inline bool SameDrawBinding(const Binding& a,const Binding& b);
}
#include "backpack_orientation.inl"
#include "partner_backpack_palette.inl"
// Both ordinary callers set DL alone. The stock controller consumes that byte.
inline void LeaveFrom(Ptr ctrl,std::uint8_t force,Ptr caller){
    const auto saved=GetLastError();
    if(PassiveStow(force,caller,mem::game)&&HeldRemote(ctrl,0)){
        ++nativeLeaveHeld;if(force)++passiveForcedLeaves;SetLastError(saved);return;
    }
    const bool prev=passingHide;passingHide=prev||force!=0;
    SetLastError(saved);
    __try{stockLeave(ctrl,force);}__finally{passingHide=prev;}
}
__declspec(noinline) inline void __fastcall NativeLeave(Ptr ctrl,std::uint8_t force){
    LeaveFrom(ctrl,force,reinterpret_cast<Ptr>(_ReturnAddress()));
}
inline void __fastcall NativeVisibility(Ptr prop,bool visible){
    if(!visible&&!passingHide&&HeldRemote(0,prop)){++nativeHideHeld;return;}
    stockVisible(prop,visible);
}
inline bool MayCorrectCarry(Handle remote){
    const auto lease=bagOwnsCarry.load(std::memory_order_acquire);
    return !negotiated.load(std::memory_order_relaxed)||!Same(remote,lease.owner)||GetTickCount64()>=lease.until;
}
using SubmitFn=Ptr(__fastcall*)(Ptr,Ptr);
inline SubmitFn stockSubmit{};
using CompleteFn=Ptr(__fastcall*)(Ptr);
inline CompleteFn stockComplete{},stockPublish{};
inline Ptr __fastcall SubmitBag(Ptr descriptor,Ptr errors);
inline Ptr __fastcall CompleteProp(Ptr prop);
inline Ptr __fastcall PublishProp(Ptr job);
inline std::uint64_t __fastcall CopyDrawnSegment(void* context,void* other,void* input,unsigned segment,unsigned flags);
inline bool Prepare(Ptr base){
    if(!Verify(base))return false;
    stockEnter=reinterpret_cast<EnterFn>(base+0xaff010);
    const auto leave=reinterpret_cast<void*>(base+0xaff400),show=reinterpret_cast<void*>(base+0x1159530);
    if(MH_CreateHook(leave,reinterpret_cast<void*>(&NativeLeave),reinterpret_cast<void**>(&stockLeave))!=MH_OK)return false;
    if(MH_CreateHook(show,reinterpret_cast<void*>(&NativeVisibility),reinterpret_cast<void**>(&stockVisible))!=MH_OK){
        MH_RemoveHook(leave);return false;
    }
    const auto cls=base+0x1cd43c0;attachable=reinterpret_cast<ClassifyFn>(cls);
    const auto hide=reinterpret_cast<void*>(base+0x11590d0);
    if(MH_CreateHook(hide,reinterpret_cast<void*>(&NativeModelHide),reinterpret_cast<void**>(&stockModelHide))!=MH_OK){
        MH_RemoveHook(show);MH_RemoveHook(leave);return false;
    }
    const auto fn=reinterpret_cast<void*>(base+0xafc740);
    if(MH_CreateHook(fn,reinterpret_cast<void*>(&Reparent),reinterpret_cast<void**>(&reparent))!=MH_OK){
        MH_RemoveHook(hide);MH_RemoveHook(show);MH_RemoveHook(leave);return false;
    }
    const auto singleton=reinterpret_cast<void*>(base+0xafc7e9);
    if(MH_CreateCallHook(singleton,reinterpret_cast<void*>(cls),reinterpret_cast<void*>(&Singleton))!=MH_OK){
        MH_RemoveHook(fn);MH_RemoveHook(hide);MH_RemoveHook(show);MH_RemoveHook(leave);return false;
    }
    stockSubmit=reinterpret_cast<SubmitFn>(base+0x14cd790);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+0xafda1e),reinterpret_cast<void*>(stockSubmit),
                         reinterpret_cast<void*>(&SubmitBag))!=MH_OK){
        MH_RemoveHook(singleton);MH_RemoveHook(fn);MH_RemoveHook(hide);MH_RemoveHook(show);MH_RemoveHook(leave);return false;
    }
    stockComplete=reinterpret_cast<CompleteFn>(base+retail::backpack::propComplete);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+retail::backpack::propCompleteCall),reinterpret_cast<void*>(stockComplete),
                         reinterpret_cast<void*>(&CompleteProp))!=MH_OK){
        MH_RemoveHook(reinterpret_cast<void*>(base+0xafda1e));MH_RemoveHook(singleton);MH_RemoveHook(fn);
        MH_RemoveHook(hide);MH_RemoveHook(show);MH_RemoveHook(leave);return false;
    }
    stockPublish=reinterpret_cast<CompleteFn>(base+retail::backpack::propPublish);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+retail::backpack::propPublishCall),reinterpret_cast<void*>(stockPublish),
                         reinterpret_cast<void*>(&PublishProp))!=MH_OK){
        MH_RemoveHook(reinterpret_cast<void*>(base+retail::backpack::propCompleteCall));
        MH_RemoveHook(reinterpret_cast<void*>(base+0xafda1e));MH_RemoveHook(singleton);MH_RemoveHook(fn);
        MH_RemoveHook(hide);MH_RemoveHook(show);MH_RemoveHook(leave);return false;
    }
    stockSkinCopy=reinterpret_cast<CopyPalette>(base+retail::backpack::skinCopy);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+retail::backpack::skinCopyCall),reinterpret_cast<void*>(stockSkinCopy),
                         reinterpret_cast<void*>(&CopyDrawnSegment))!=MH_OK){
        for(const Ptr site:{retail::backpack::propPublishCall,retail::backpack::propCompleteCall,Ptr{0xafda1e}})
            MH_RemoveHook(reinterpret_cast<void*>(base+site));
        MH_RemoveHook(singleton);MH_RemoveHook(fn);MH_RemoveHook(hide);MH_RemoveHook(show);MH_RemoveHook(leave);return false;
    }
    ready.store(true,std::memory_order_release);return true;
}
struct Attempts {
    Handle owner{},prop{};Change last{};std::uint64_t at{};
    bool Due(Handle h,Handle item,Change change,std::uint64_t now){
        if(change==Change::None){last=change;return false;}
        if(Same(h,owner)&&Same(item,prop)&&now>=at){
            if(last==change&&now-at<180)return false;
            if(((last==Change::Open&&change==Change::ShowProp)||(last==Change::Close&&change==Change::HideProp))&&now-at<120)return false;
        }
        owner=h;prop=item;last=change;at=now;return true;
    }
};
// Twelve Weeks composes two bound locators. Stock FrameGroup placement then
// adds the prop's authored offset, including its non-rigid basis.
inline float RootDistanceSquared(const native_join::Body& a,const native_join::Body& b){
    float d{};for(unsigned i=0;i<3;++i){const auto diff=a.v[i]-b.v[i];d+=diff*diff;}
    return d;
}
inline bool NearFrame(const native_join::Body& a,const native_join::Body& b){
    return RootDistanceSquared(a,b)<.0001f&&std::abs(tw_movement::detail::Dot(Rotation(a),Rotation(b)))>.99994f;
}
struct TrackedRoot {
    Ptr group{},asset{};
    native_join::Body bound{},rendered{};
    bool corrected{};
};
template<class Read,class Set,class Stage,class Current> bool PlaceLocator(Ptr actor,Ptr prop,const Bag& track,Read read,Set set,Stage stage,
                                                                          TrackedRoot& receipt,Current current){
    native_join::Body player{},target{},seen{};
    if(!current()||!read(actor,player)||!Placed(player,track,target)||!read(prop,seen))return false;
    const bool adjust=RootDistanceSquared(seen,target)>.000001f||
        std::abs(tw_movement::detail::Dot(Rotation(seen),Rotation(target)))<.99999f;
    if((adjust&&!set(target))||!stage(target,receipt)||!read(prop,seen)||!NearFrame(seen,target)||!current())return false;
    receipt.bound=target;receipt.corrected=receipt.corrected||adjust;
    if(receipt.corrected)++placed;
    ++verified;
    return true;
}
template<class Current> bool ApplyLocator(const Binding& bag,const Bag& track,Current current,TrackedRoot* submitted=nullptr){
    namespace loc=tw_player_locator;
    if(loc::preparedBase.load()!=mem::game||bag.art!=track.art||!partner_hideout::Track(track))return false;
    const auto valid=[&]{
        if(!current())return false;
        const auto live=Bound(mem::Seat(1));
        return SameInstance(bag,live)&&live.active&&live.visible&&PrivatePartner(ControllerOrProp(mem::Seat(0)),live);
    };
    if(!valid())return false;
    const auto base=mem::game;
    const loc::detail::Calls calls{reinterpret_cast<loc::detail::InitParent>(base+loc::ParentConstructor.rva),
        reinterpret_cast<loc::detail::MakeFrame>(base+loc::FrameConstructor.rva),
        reinterpret_cast<loc::detail::SetFrame>(base+loc::ObjectSetter.rva),reinterpret_cast<loc::detail::Finish>(base+0x3582e0)};
    const auto set=[&](const native_join::Body& target){return loc::detail::ApplyTo(bag.prop,target,calls,valid);};
    const auto stage=[&](const native_join::Body& target,TrackedRoot& result){
        Ptr group{},asset{},other{};const auto viewer=ControllerOrProp(mem::Seat(0));
        native_join::Body before{};
        if(!valid()||!mem::Read(bag.prop+0x1c0,group)||!group||!mem::Read(group+0x28,asset)||!asset)return false;
        for(const auto body:{bag.actor,viewer.actor,viewer.prop})
            if(body&&(!mem::Read(body+0x1c0,other)||other==group))return false;
        const bool observedBefore=RenderWorld(bag.prop,before,group,asset);
        alignas(32) const auto world=target;
        using Place=void(__fastcall*)(Ptr,const native_join::Body*,bool);
        __try{reinterpret_cast<Place>(base+retail::backpack::placeFrameGroup)(group,&world,true);}
        __except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
        if(!RenderWorld(bag.prop,result.rendered,group,asset))return false;
        result.group=group;result.asset=asset;result.corrected=observedBefore&&!NearFrame(before,result.rendered);
        return true;
    };
    TrackedRoot receipt{};
    if(!PlaceLocator(bag.actor,bag.prop,track,ReadBoundWorld,set,stage,receipt,valid))return false;
    if(submitted)*submitted=receipt;
    return true;
}
template<class Current> bool SetRoot(const Binding& v,const Bag& wanted,Current current){
    if(drawTrackPeer.load())return ApplyLocator(v,wanted,current);
    namespace loc=tw_player_locator;
    native_join::Body body{},seen{},target{};
    if(!partner_hideout::Track(wanted)||!RenderWorld(v.actor,body)||!RenderWorld(v.prop,seen)||!Placed(body,wanted,target))return false;
    const auto matchesPosition=[&](const native_join::Body& p){
        float dist=0;for(unsigned i=0;i<3;++i){const float delta=p.v[i]-target.v[i];dist+=delta*delta;}
        return dist<.0001f&&std::abs(tw_movement::detail::Dot(Rotation(p),Rotation(target)))>.99994f;
    };
    const auto base=mem::game;
    const auto still=[&]{
        const auto live=Bound(v.owner),physical=ControllerOrProp(mem::Seat(0));
        return current()&&SameInstance(v,live)&&PrivatePartner(physical,live)&&live.art==wanted.art&&
            live.active&&live.visible&&Same(mem::Seat(1),v.owner);
    };
    if(matchesPosition(seen)){if(!still())return false;++verified;return true;}
    // Let the stock drawing job finish a locator write that the simulation already accepted.
    // Its matrix is checked again after the next update.
    if(ReadBoundWorld(v.prop,seen)&&matchesPosition(seen)){++pendingRendered;return false;}
    using namespace loc::detail;
    const Calls calls{reinterpret_cast<InitParent>(base+loc::ParentConstructor.rva),reinterpret_cast<MakeFrame>(base+loc::FrameConstructor.rva),
        reinterpret_cast<SetFrame>(base+loc::ObjectSetter.rva),reinterpret_cast<Finish>(base+0x3582e0)};
    if(loc::preparedBase.load()!=base)return false;
    if(!loc::detail::ApplyTo(v.prop,target,calls,still)||!still())return false;
    ++placed;
    if(!RenderWorld(v.prop,seen)||!matchesPosition(seen)){++pendingRendered;return false;}
    ++verified;return true;
}
inline bool StockReady(const Binding& v){
    Ptr model{},ctrl{},table{},fn{};unsigned count{};
    return mem::Read(v.actor+0x2c00,model)&&model&&mem::Read(model+0xa0,count)&&count<512&&
        mem::Read(v.actor+0x2fc8,ctrl)&&ctrl&&mem::Read(ctrl,table)&&
        table>=mem::game+tw_player_inputs::detail::ReadOnlyBegin&&table<=mem::game+tw_player_inputs::detail::ReadOnlyEnd-0x2a0&&
        mem::Read(table+0x298,fn)&&fn>=mem::game+tw_player_inputs::detail::CodeBegin&&fn<mem::game+tw_player_inputs::detail::CodeEnd;
}
inline bool CanSpawn(const Binding& local,const Binding& remote,Bag wanted){
    return wanted.off&&partner_hideout::Art(wanted.art)&&local.actor&&remote.actor&&local.actor!=remote.actor&&
        !Same(local.owner,remote.owner)&&local.control&&remote.control&&local.control!=remote.control&&
        !remote.prop&&!remote.propHandle.slot&&!remote.propHandle.generation;
}
inline bool SpawnReady(const Binding& remote){
    Ptr vt{};
    if(!mem::Read(remote.actor,vt)||vt<mem::game+tw_player_inputs::detail::ReadOnlyBegin||
       vt>mem::game+tw_player_inputs::detail::ReadOnlyEnd-0xb20)return false;
    for(const auto offset:{0xb18u,0x3a8u,0x390u}){
        Ptr fn{};if(!mem::Read(vt+offset,fn)||fn<mem::game+tw_player_inputs::detail::CodeBegin||
            fn>=mem::game+tw_player_inputs::detail::CodeEnd)return false;
    }
    return true;
}
#include "partner_backpack_spawn.inl"
// The normal presenter and release run under tw_player_native::renderLock, including callback hand-offs.
// A render lease can end without retiring the actor or its bag. Only cleanup
// survives that boundary. Opening proof and placement still belong to one lease.
struct RestoreTarget {
    Handle owner{},prop{};std::uint64_t art{};WornParts worn{};
    void Remember(const Binding& copy){
        if(!Same(owner,copy.owner)||!Same(prop,copy.propHandle)||art!=copy.art)
            *this={copy.owner,copy.propHandle,copy.art};
    }
};
inline RestoreTarget presented{};
// Open and rollback use different guards but must share the same retry interval.
inline thread_local Attempts stockAttempts;
template<class Current> bool Apply(Handle local,Handle remote,Bag desired,Current current,const Binding* expected=nullptr,bool* stockUnconfirmed=nullptr){
    if(!ready.load(std::memory_order_relaxed)||!negotiated.load(std::memory_order_relaxed)||!partner_hideout::Art(desired.art)||
       !Same(local,mem::Seat(0))||!Same(remote,mem::Seat(1)))return false;
    const auto own=ControllerOrProp(local),copy=EnsureProp(local,remote,desired,current);
    if(!PrivatePartner(own,copy)||copy.art!=desired.art||(expected&&!SameInstance(*expected,copy))||!current())return false;
    // Stock can change either flag or draw before the next read succeeds.
    if(desired.off)presented.Remember(copy);
    lastObserverArt.store(copy.art,std::memory_order_relaxed);
    const auto now=GetTickCount64();
    bagOwnsCarry.store({remote,desired.off?now+220:0},std::memory_order_release);
    const auto change=Transition(own,copy,desired);
    if(!stockAttempts.Due(remote,copy.propHandle,change,now)){
        if(change==Change::None&&copy.active&&copy.visible)SetRoot(copy,desired,current);
        return true;
    }
    const auto localNow=ControllerOrProp(local),copyNow=Bound(remote);
    if(!current()||!Same(local,mem::Seat(0))||!Same(remote,mem::Seat(1))||
       localNow.actor!=own.actor||localNow.control!=own.control||!SameInstance(copy,copyNow)||!PrivatePartner(localNow,copyNow)||
       Transition(localNow,copyNow,desired)!=change)return false;
    DrawParts bodyDraw{},propDraw{};
    const bool streamed=Parts(copy.actor,bodyDraw)&&Parts(copy.prop,propDraw);
    if(streamed&&!PrivateDraws(localNow,copyNow,bodyDraw,propDraw)){
        if(change==Change::Open)evidence::Note(evidence::Gate::DrawPrivacy,BagEvent(copy));
        return false;
    }
    // Enter/Leave use the No Return partner's own PlayerBackpackAnimCtrl,
    // unlike an NPC puppet. Never open UI, change inventory or emulate TAB.
    __try{
        if(change==Change::ShowProp||change==Change::HideProp){
            if(!streamed)return false;
            if(stockUnconfirmed)*stockUnconfirmed=true;
            SetModel(copy.prop,desired.off,0);
        }else if(!StockReady(copy)){
            if(change==Change::Open)evidence::Note(evidence::Gate::ControllerNotReady,BagEvent(copy));
            return false;
        }else if(change==Change::Open){
            evidence::Note(evidence::Gate::OpenIssued,BagEvent(copy));
            if(stockUnconfirmed)*stockUnconfirmed=true;
            stockEnter(copy.control,desired.option,0);
        }else{
            if(stockUnconfirmed)*stockUnconfirmed=true;
            stockLeave(copy.control,0);
        }
    }__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){++refused;return false;}
    const auto result=Bound(remote);
    if(!SameInstance(result,copy)){++refused;return false;}
    if(result.active==desired.off&&result.visible==desired.off){
        if(stockUnconfirmed)*stockUnconfirmed=false;
        if(desired.off)++opened;else ++closed;
        if(desired.off)SetRoot(result,desired,current);
    }else ++refused;
    return true;
}
#include "partner_backpack_play.inl"
struct RemoteBag {
    Handle owner{},prop{};std::uint64_t binding{},art{};
    bool Owns(Handle h,std::uint64_t key)const{return key&&binding==key&&Same(owner,h);}
};
enum class RevealRoute {Waiting,Proof,SignedHold};
struct Opening {
    RemoteBag bag{};
    std::uint64_t firstUs{},lastUs{},outfit{},sourceLife{},rejectedUs{};
    RevealRoute route{RevealRoute::Waiting};
    bool recorded{};
    bool Observe(const Binding& copy,std::uint64_t binding,std::uint64_t look,
                 bool signedHolding,std::uint64_t sourceUs,std::uint64_t life=0){
        if(sourceLife!=life||!bag.Owns(copy.owner,binding)||!Same(bag.prop,copy.propHandle)||bag.art!=copy.art||outfit!=look){
            *this={};bag={copy.owner,copy.propHandle,binding,copy.art};outfit=look;sourceLife=life;
        }
        if(rejectedUs&&sourceUs>=rejectedUs&&sourceUs-rejectedUs>=100000)rejectedUs=0;
        if(!signedHolding||!sourceUs){firstUs=lastUs=0;return false;}
        // Use the signed source clock. Repeated presentation of a single packet earns no time.
        if(!lastUs||sourceUs<lastUs||sourceUs-lastUs>180000)firstUs=sourceUs;
        lastUs=sourceUs;
        return sourceUs-firstUs>=160000;
    }
};
inline Opening openingAttempt{};
struct FinalMesh {
    Binding target{};partner_hideout::BagMesh pose{};Bag bag{};
    partner_hideout::InventoryPhase phase{};std::uint64_t binding{};
};
inline std::mutex meshLock{};
inline FinalMesh meshToRender{};
inline std::atomic<Ptr> wantedActor{},wantedProp{};
inline bool CommitGroupWorld(Ptr group){
    using Commit=void(__fastcall*)(Ptr,Ptr,bool);
    __try{reinterpret_cast<Commit>(mem::game+retail::backpack::groupWorldCommit)(group+0x40,group+0x1d0,true);return true;}
    __except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
}
struct SubmittedFloor {
    Ptr group{},asset{};native_join::Body world{};bool repaired{};
};
template<class Current,class Commit> bool SubmitFloor(const Binding& viewer,const Binding& p,const Bag& bag,Current current,
                                                      Commit commit,SubmittedFloor* submitted=nullptr){
    if(!partner_hideout::Track(bag)||!current()||!PrivatePartner(viewer,p))return false;
    native_join::Body actor{},target{},render{};
    if(!RenderWorld(p.actor,actor)||!Placed(actor,bag,target)||!RenderWorld(p.prop,render))return false;
    // The attachment may have replaced both the simulation and render roots.
    // Stock submits the private group's staging matrix through its world setter.
    Ptr group{},actorGroup{},localGroup{},localPropGroup{},asset{},again{};
    player_math::Matrix old{},snapshot{};player_math::Affine affine{};
    if(!mem::Read(p.prop+0x1c0,group)||!group||!mem::Read(p.actor+0x1c0,actorGroup)||group==actorGroup||
       !mem::Read(viewer.actor+0x1c0,localGroup)||group==localGroup||
       (viewer.prop&&(!mem::Read(viewer.prop+0x1c0,localPropGroup)||group==localPropGroup))||
       !mem::Read(group+0x28,asset)||!asset||!mem::Read(group+0x40,old)||!player_math::DecomposeAffine(old,affine))return false;
    Ptr mask{};unsigned words{};
    if(!mem::Read(group+0xa0,mask)||!mem::Read(group+0xb8,words)||words>128||(!mask&&words))return false;
    if(words)for(auto other:{actorGroup,localGroup,localPropGroup}){
        Ptr otherMask{};
        if(other&&(!mem::Read(other+0xa0,otherMask)||otherMask==mask))return false;
    }
    const bool repair=!NearFrame(target,render);
    if(repair){
        std::copy_n(target.v.begin(),4,affine.rigid.position.begin());affine.rigid.rotation=Rotation(target);
        const auto matrix=player_math::MatrixFromAffine(affine);
        if(!player_math::ValidMatrix(matrix,1000000)||!mem::Read(group+0x40,snapshot)||snapshot!=old||!current()||
           !mem::Read(group+0x28,again)||again!=asset||!mem::Read(p.prop+0x1c0,again)||again!=group||
           !mem::Write(group+0x1d0,matrix)||!commit(group))return false;
    }
    if(!RenderWorld(p.prop,render,group,asset)||!NearFrame(render,target)||!current())return false;
    if(submitted)*submitted={group,asset,target,repair};
    return true;
}
enum class FloorPass {Presentation,Attachment,Publication};
template<class Current,class Commit> bool PresentMesh(const Binding& viewer,const FinalMesh& offer,FloorPass pass,Current current,
                                                       Commit commit,SubmittedFloor* submitted=nullptr){
    SubmittedFloor floor{};
    const bool placedAtOwner=SubmitFloor(viewer,offer.target,offer.bag,current,commit,&floor);
    if(placedAtOwner){
        if(submitted)*submitted=floor;
        if(pass==FloorPass::Presentation)++presentationRoots;
        if(pass==FloorPass::Attachment){++finalRoots;if(floor.repaired)++finalRepairs;}
    }
    if(offer.pose.count&&current()&&DisplayMesh(offer.target,offer.pose,current))++propMeshShown;
    return placedAtOwner;
}
inline FloorCheck MeshAccess(const Binding& target){
    if(wantedProp.load(std::memory_order_acquire)!=target.prop||
       !inventoryPeer.load(std::memory_order_acquire)||!negotiated.load(std::memory_order_acquire))return FloorCheck::OfferChanged;
    const auto live=Bound(mem::Seat(1));
    if(!SameInstance(target,live)||!PrivatePartner(ControllerOrProp(mem::Seat(0)),live))return FloorCheck::BindingChanged;
    const auto now=GetTickCount64();
    if(!remoteBound.load(std::memory_order_acquire).Holds(live.owner,live.propHandle,live.control,now))return FloorCheck::LeaseEnded;
    if(!live.active)return FloorCheck::ControllerStowed;
    if(!live.visible)return FloorCheck::PropHidden;
    if(!revive_tracks::drawing.AllowsOrdinary(1,live.actor,live.owner.generation,now)||
       r97_players::ExclusiveFrame(live.actor)||r97_players::Held(live.actor,now))return FloorCheck::ActorOccupied;
    return FloorCheck::Matched;
}
struct Publication {
    FloorCheck check{FloorCheck::OfferChanged};Binding target{};Bag bag{};SubmittedFloor floor{};
    partner_hideout::InventoryPhase phase{};std::uint64_t binding{};
};
template<class Commit> FloorCheck RefreshMesh(Ptr updated,FloorPass pass,Commit commit,Publication* publication=nullptr){
    if(!updated||(wantedActor.load(std::memory_order_relaxed)!=updated&&wantedProp.load(std::memory_order_relaxed)!=updated))
        return FloorCheck::OfferChanged;
    std::unique_lock guard(meshLock,std::try_to_lock);
    if(!guard)return FloorCheck::LockBusy;
    const auto& offer=meshToRender;
    if(!offer.target.prop||(updated!=offer.target.actor&&updated!=offer.target.prop))return FloorCheck::OfferChanged;
    FloorCheck access=FloorCheck::Matched;
    const auto current=[&]{
        if(access==FloorCheck::Matched)access=MeshAccess(offer.target);
        return access==FloorCheck::Matched;
    };
    SubmittedFloor floor{};
    if(!PresentMesh(ControllerOrProp(mem::Seat(0)),offer,pass,current,commit,&floor))
        return access==FloorCheck::Matched?FloorCheck::RootUnavailable:access;
    if(publication)*publication={FloorCheck::Matched,offer.target,offer.bag,floor,offer.phase,offer.binding};
    return FloorCheck::Matched;
}
inline void RefreshMesh(Ptr updated,FloorPass pass=FloorPass::Presentation){
    if(drawTrackPeer.load()){
        if(!updated||wantedProp.load()!=updated)return;
        FinalMesh offer{};
        {std::unique_lock lock(meshLock,std::try_to_lock);if(!lock)return;offer=meshToRender;}
        if(offer.target.prop==updated&&ApplyLocator(offer.target,offer.bag,[&]{return MeshAccess(offer.target)==FloorCheck::Matched;})&&
           pass==FloorPass::Presentation)++presentationRoots;
        return;
    }
    RefreshMesh(updated,pass,CommitGroupWorld);
}
// A stock publication can reenter the presenter. Hold no mutex over the call,
// and only credit the same signed offer, prop generation, frame group and asset.
inline FloorCheck PublishedRoot(const Publication& p){
    if(p.check!=FloorCheck::Matched)return p.check;
    std::unique_lock guard(meshLock,std::try_to_lock);
    if(!guard)return FloorCheck::LockBusy;
    if(meshToRender.binding!=p.binding||meshToRender.phase!=p.phase||meshToRender.bag!=p.bag||
       !SameInstance(meshToRender.target,p.target))return FloorCheck::OfferChanged;
    const auto access=MeshAccess(p.target);
    if(access!=FloorCheck::Matched)return access;
    native_join::Body seen{};
    if(!RenderWorld(p.target.prop,seen,p.floor.group,p.floor.asset))return FloorCheck::RootUnavailable;
    const auto still=MeshAccess(p.target);
    if(still!=FloorCheck::Matched)return still;
    const auto phase=static_cast<unsigned>(p.phase);
    const auto mm=static_cast<std::uint64_t>(std::ceil(1000.0*std::sqrt(RootDistanceSquared(seen,p.floor.world))));
    NoteMaximum(maxRootErrorMm[phase],mm);
    if(!NearFrame(seen,p.floor.world))return FloorCheck::PublishedRootChanged;
    ++publishedPhases[phase];++publicationRoots;++finalRoots;
    if(p.floor.repaired)++finalRepairs;
    return FloorCheck::Matched;
}
inline Ptr __fastcall CompleteProp(Ptr prop){
    const auto saved=GetLastError();
    if(prop&&wantedProp.load(std::memory_order_acquire)==prop){
        ++attachmentCallbacks;
        RefreshMesh(prop,FloorPass::Attachment);
    }
    SetLastError(saved);
    return stockComplete(prop);
}
struct TrackedOffer {Binding target{};Bag bag{};partner_hideout::InventoryPhase phase{};std::uint64_t binding{},epoch{};};
inline FloorCheck TrackedOfferFor(Ptr prop,TrackedOffer& offer){
    std::unique_lock guard(meshLock,std::try_to_lock);
    if(!guard)return FloorCheck::LockBusy;
    if(!prop||meshToRender.target.prop!=prop||!meshToRender.binding||!drawTrackPeer.load()||
       (offer.binding&&(offer.binding!=meshToRender.binding||offer.phase!=meshToRender.phase||
                       offer.epoch!=openingEpoch.load()||offer.bag!=meshToRender.bag||!SameInstance(offer.target,meshToRender.target))))return FloorCheck::OfferChanged;
    if(!offer.binding)offer={meshToRender.target,meshToRender.bag,meshToRender.phase,meshToRender.binding,openingEpoch.load()};
    return MeshAccess(offer.target);
}
// Verify the TW bound locator independently of the group's authored render offset.
// Stock can move the displayed body or replace its attachment during publication.
template<class Read,class Place> FloorCheck FinishTrackedRoot(TrackedOffer& offer,TrackedRoot staged,Read read,Place place){
    const auto& target=offer.target;
    const auto current=[&]{return TrackedOfferFor(target.prop,offer)==FloorCheck::Matched;};
    bool repaired=staged.corrected;
    bool repairAccepted=true;
    for(unsigned attempt=0;attempt<2;++attempt){
        const auto access=TrackedOfferFor(target.prop,offer);
        if(access!=FloorCheck::Matched)return access;
        native_join::Body player{},expected{},bound{},render{};
        if(!read(target.actor,player)||!Placed(player,offer.bag,expected)||!read(target.prop,bound)||
           !RenderWorld(target.prop,render,staged.group,staged.asset))return FloorCheck::RootUnavailable;
        const auto still=TrackedOfferFor(target.prop,offer);
        if(still!=FloorCheck::Matched)return still;
        const bool matches=NearFrame(expected,bound)&&NearFrame(expected,staged.bound)&&NearFrame(render,staged.rendered);
        if(!matches&&!attempt){
            TrackedRoot replacement{};
            if(place(target,offer.bag,current,&replacement)){
                if(replacement.group!=staged.group||replacement.asset!=staged.asset)return FloorCheck::BindingChanged;
                repaired=repaired||replacement.corrected;staged=replacement;continue;
            }
            repairAccepted=false;continue;
        }
        const auto mm=[](float squared){return static_cast<std::uint64_t>(std::ceil(1000.0*std::sqrt(squared)));};
        const auto phase=static_cast<unsigned>(offer.phase);
        NoteMaximum(maximumPlacementErrorMm,mm(RootDistanceSquared(expected,bound)));
        NoteMaximum(maxRootErrorMm[phase],mm(RootDistanceSquared(render,staged.rendered)));
        ++trackedRootReadbacks;
        if(!repairAccepted)return FloorCheck::RootUnavailable;
        if(!matches)return FloorCheck::PublishedRootChanged;
        ++publishedPhases[phase];++publicationRoots;++finalRoots;
        if(repaired)++finalRepairs;
        return FloorCheck::Matched;
    }
    return FloorCheck::RootUnavailable;
}
template<class Publish,class Place,class Read> Ptr PublishTracked(Ptr job,Ptr prop,DWORD error,Publish publish,Place place,Read read){
    TrackedOffer offer{};TrackedRoot staged{};
    auto check=TrackedOfferFor(prop,offer);
    if(check==FloorCheck::Matched){
        const auto current=[&]{return TrackedOfferFor(prop,offer)==FloorCheck::Matched;};
        if(!place(offer.target,offer.bag,current,&staged)){
            check=TrackedOfferFor(prop,offer);
            if(check==FloorCheck::Matched)check=FloorCheck::RootUnavailable;
        }
    }
    SetLastError(error);const auto result=publish(job);const auto stockError=GetLastError();
    if(check==FloorCheck::Matched)check=FinishTrackedRoot(offer,staged,read,place);
    ++publicationChecks[static_cast<unsigned>(check)];
    SetLastError(stockError);return result;
}
// The backpack-specific pose job passes its job record to the stock publisher.
template<class Commit,class Publish> Ptr PublishPropJob(Ptr job,Commit commit,Publish publish){
    const auto error=GetLastError();
    const auto expected=wantedProp.load(std::memory_order_acquire);
    Ptr prop{};
    if(!expected||!job||!mem::Read(job+8,prop)||prop!=expected){SetLastError(error);return publish(job);}
    ++publicationCallbacks;
    if(drawTrackPeer.load()){
        const auto place=[](const Binding& bag,const Bag& track,const auto& current,TrackedRoot* receipt){
            return ApplyLocator(bag,track,current,receipt);
        };
        return PublishTracked(job,prop,error,publish,place,ReadBoundWorld);
    }
    Publication pending{};
    pending.check=RefreshMesh(prop,FloorPass::Publication,commit,&pending);
    SetLastError(error);
    const auto result=publish(job);
    const auto stockError=GetLastError();
    ++publicationChecks[static_cast<unsigned>(PublishedRoot(pending))];
    SetLastError(stockError);
    return result;
}
inline Ptr __fastcall PublishProp(Ptr job){
    return probe_skin::Published(job,[](Ptr j){return PublishPropJob(j,CommitGroupWorld,stockPublish);});
}
inline void ReleaseAuthority(){
    openingAttempt={};
    demand.store({},std::memory_order_release);
    const auto previous=playRequest.exchange({});
    if(previous.bag.art){++openingEpoch;evidence::Note(evidence::Gate::NoRequest,PlayEvent(previous));}
    probe_skin::Cancel();clipProof.store({});drawing::watched[1]=0;
    wantedActor.store(0,std::memory_order_release);wantedProp.store(0,std::memory_order_release);
    remoteBound.store({},std::memory_order_release);bagOwnsCarry.store({},std::memory_order_release);
}
template<class Current> bool StowPresented(Handle local,Handle remote,Current current,
                                           drawing::WornName wornName,decltype(&SetWorn) set=SetWorn){
    if(!presented.art||!remote.slot||!remote.generation||!current())return false;
    if(!Same(presented.owner,remote)){presented={};return false;}
    const auto copy=Bound(remote);
    if(!copy.actor)return false; // An unreadable controller is not proof of replacement.
    if(copy.art!=presented.art||!Same(presented.prop,copy.propHandle)){presented={};return false;}
    const auto exact=[&]{
        return current()&&Same(mem::Seat(0),local)&&Same(mem::Seat(1),remote)&&
            SameInstance(copy,Bound(remote))&&PrivatePartner(ControllerOrProp(local),copy);
    };
    if((copy.active||copy.visible)&&!Apply(local,remote,{presented.art,false},exact))return false;
    const auto seen=Bound(remote);
    if(!seen.actor)return false;
    if(seen.art!=presented.art||!Same(presented.prop,seen.propHandle)){presented={};return false;}
    if(!seen.active&&!seen.visible){
        const auto still=[&]{
            const auto live=Bound(remote);
            return current()&&Same(mem::Seat(0),local)&&Same(mem::Seat(1),remote)&&SameInstance(seen,live)&&!live.active&&!live.visible;
        };
        if(RestoreWornDraw(ControllerOrProp(local),seen,wornName,still,presented.worn,set)){presented={};return true;}
    }
    return false;
}
template<class Current> void Restore(Handle local,Handle remote,std::uint64_t binding,Current current,
                                     drawing::WornName wornName=WornPart,decltype(&SetWorn) set=SetWorn){
    ReleaseAuthority();
    if(binding)StowPresented(local,remote,current,wornName,set);
}
template<class Current> void DrawInventory(Handle local,Handle remote,std::uint64_t binding,const partner_hideout::Inventory& v,
                                          Bag legacy,Current current,drawing::WornName wornName=WornPart,std::uint64_t sourceUs=0,std::uint64_t sourceLife=0){
    using evidence::Gate;
    const auto noteOffer=[&](Gate gate,const Binding& candidate=Binding{}){
        auto bag=candidate;
        if(!bag.actor)bag.actor=mem::Resolve(remote);
        auto event=BagEvent(bag,binding,v.track.clip);event.art=v.bag.art;event.actorGeneration=remote.generation;
        evidence::Note(gate,event);
    };
    if(!inventoryPeer.load(std::memory_order_relaxed)){
        if(v.bag.off||v.track.clip)noteOffer(Gate::Capability);
        ReleaseAuthority();
        if(!legacy.off&&presented.art)StowPresented(local,remote,current,wornName);
        else Apply(local,remote,legacy,current);
        return;
    }
    ++displayPhases[static_cast<unsigned>(v.phase)];
    const bool tracking=drawTrackPeer.load()&&v.track.enabled;
    const bool opening=v.bag.off||v.track.clip||v.phase==partner_hideout::InventoryPhase::Opening;
    if(v.phase==partner_hideout::InventoryPhase::Unknown||!current()){
        if(opening)noteOffer(v.phase==partner_hideout::InventoryPhase::Unknown?Gate::UnknownPhase:Gate::RequestChanged);
        Restore(local,remote,binding,current,wornName);return;
    }
    if(!v.bag.art||!v.bag.off){
        openingAttempt={};
        if(!v.bag.art&&(opening||v.phase==partner_hideout::InventoryPhase::Holding))noteOffer(Gate::NoBagLook);
        if(v.phase==partner_hideout::InventoryPhase::Holding&&!v.bag.art)return;
        const bool warming=tracking&&v.track.clip&&v.track.stage==backpack_track::Stage::Opening;
        if(opening&&!warming&&v.bag.art)noteOffer(!tracking?Gate::PeerUntracked:!v.track.clip?Gate::PeerClipMissing:Gate::OwnerWorn);
        const bool pending=presented.art!=0;
        if(!warming||Same(presented.owner,remote))Restore(local,remote,binding,current,wornName);
        if(v.bag.art&&current()){
            Offer(local,remote,v.bag,GetTickCount64());
            if(!pending)Apply(local,remote,v.bag,current);
            auto worn=Bound(remote);
            if(warming){
                auto loose=v.bag;loose.off=true;worn=EnsureProp(local,remote,loose,current);
                if(!worn.prop)noteOffer(Gate::PropMissing,worn);
                else if(worn.art!=loose.art)noteOffer(Gate::WrongLook,worn);
                else if(!PrivatePartner(ControllerOrProp(local),worn))noteOffer(Gate::PrivateBinding,worn);
                else if(!current())noteOffer(Gate::RequestChanged,worn);
                else{
                    const auto event=BagEvent(worn,binding,v.track.clip);
                    playRequest.store({worn,v.track,GetTickCount64()+180,binding,event.outfit,false,openingEpoch.load()});
                    evidence::Note(Gate::ProbeSubmitted,event);
                }
            }
            if(tracking&&worn.prop&&!worn.visible&&!worn.active&&worn.art==v.bag.art&&current())
                drawing::Watch(1,worn,false,v.track.stage,v.track,GetTickCount64());
        }
        else if(warming&&v.bag.art)noteOffer(Gate::WarmDeferred);
        if(tracking&&!v.bag.art&&!v.bag.off&&current()){
            const auto worn=drawing::DrawBinding(remote,false);
            if(worn.actor&&!worn.prop)drawing::Watch(1,worn,false,v.track.stage,v.track,GetTickCount64());
        }
        return;
    }
    const auto copy=EnsureProp(local,remote,v.bag,current);
    auto subject=copy;if(!subject.actor)subject.actor=mem::Resolve(remote);
    auto event=BagEvent(subject,binding,v.track.clip);
    event.art=v.bag.art;event.actorGeneration=remote.generation;
    evidence::Note(!tracking?Gate::PeerUntracked:v.track.clip?Gate::PeerClip:Gate::PeerClipMissing,event);
    const auto refusedOffer=[&](Gate why){openingAttempt={};evidence::Note(why,event);};
    if(!copy.actor){refusedOffer(Gate::PropMissing);return;}
    if(copy.art!=v.bag.art){refusedOffer(Gate::WrongLook);return;}
    if(!PrivatePartner(ControllerOrProp(local),copy)){refusedOffer(Gate::PrivateBinding);return;}
    if(!current()){refusedOffer(Gate::RequestChanged);return;}
    if(!tracking)openingAttempt={};
    const auto now=GetTickCount64();
    if(tracking){
        const bool held=v.phase==partner_hideout::InventoryPhase::Holding&&v.track.loose&&v.track.stage!=backpack_track::Stage::Returning;
        const bool due=openingAttempt.Observe(copy,binding,event.outfit,held,sourceUs,sourceLife);
        PlayRequest request{copy,v.track,now+180,binding,event.outfit,false,openingEpoch.load()};
        const bool retry=openingAttempt.rejectedUs!=0;
        if(!openingAttempt.recorded){
            if(retry)openingAttempt.route=RevealRoute::Waiting;
            else if(Proved(request,now))openingAttempt.route=RevealRoute::Proof;
            else openingAttempt.route=due?RevealRoute::SignedHold:RevealRoute::Waiting;
        }
        request.revealedWithoutProof=openingAttempt.route==RevealRoute::SignedHold;
        playRequest.store(request);evidence::Note(Gate::ProbeSubmitted,event);
        if(openingAttempt.route==RevealRoute::Waiting){
            evidence::Note(retry?Gate::SwapRetry:Gate::WaitForLid,event);
            DrawParts loose{};
            if(copy.active||copy.visible||(Parts(copy.prop,loose)&&(loose.primary&1u)))presented.Remember(copy);
            if(presented.art)StowPresented(local,remote,current,wornName);
            return;
        }
    }
    const auto reject=[&](bool readable){
        remoteBound.store({});wantedProp.store(0);wantedActor.store(0);
        openingAttempt.recorded=false;openingAttempt.rejectedUs=sourceUs;
        const bool restored=readable&&StowPresented(local,remote,current,wornName);
        evidence::Note(restored?Gate::SwapRolledBack:Gate::SwapRollbackUnmeasured,event);
    };
    if(tracking&&openingAttempt.route==RevealRoute::SignedHold&&copy.active&&!copy.visible){
        presented.Remember(copy);
        DrawParts body{},prop{};
        if(!Parts(copy.actor,body)||!Parts(copy.prop,prop)||!PresentWorn(ControllerOrProp(local),copy,body,prop,false,current,presented.worn,wornName)){
            evidence::Note(Gate::SwapUnmeasured,event);reject(true);return;
        }
    }
    remoteBound.store({remote,copy.propHandle,copy.control,now+180},std::memory_order_release);
    bool stockUnconfirmed=false;
    const bool readable=Apply(local,remote,v.bag,current,&copy,&stockUnconfirmed);
    const auto live=readable&&current()?Bound(remote):Binding{};
    const bool same=SameInstance(copy,live);
    if(same&&live.active&&live.visible&&current()){
        static thread_local Handle probed{};static thread_local std::uint64_t nextProbe{};
        const bool poll=!Same(probed,live.propHandle)||now>=nextProbe;
        const auto still=[&]{return current()&&HeldRemote(live.control,live.prop);};
        const bool first=tracking&&!openingAttempt.recorded;
        if(poll||first){
            probed=live.propHandle;nextProbe=now+100;
            PresentParts(live,still,presented.worn,wornName);
        }
        if(first||!copy.active||!copy.visible||poll){
            if(still()&&VisibleOpenSwap(live,wornName,&presented.worn)&&still()){
                evidence::Note(Gate::SwapVisible,event);
                if(first){
                    if(openingAttempt.route==RevealRoute::SignedHold)
                        evidence::outfits.FallbackSpan(event,openingAttempt.lastUs-openingAttempt.firstUs);
                    evidence::Note(openingAttempt.route==RevealRoute::SignedHold?Gate::RevealFallback:Gate::RevealProof,event);
                    openingAttempt.recorded=true;
                }
            }else{
                evidence::Note(Gate::SwapUnmeasured,event);
                if(tracking&&current()&&(openingAttempt.route==RevealRoute::SignedHold||SubmittedWorn(live,wornName)==DrawState::Visible)){
                    reject(true);
                    return;
                }
            }
        }
        {
            std::unique_lock guard(meshLock,std::try_to_lock);
            if(!guard)return;
            meshToRender={live,v.mesh,v.bag,v.phase,binding};
            wantedActor.store(live.actor,std::memory_order_release);
            wantedProp.store(live.prop,std::memory_order_release);
        }
        if(tracking)drawing::Watch(1,live,true,v.track.stage,v.track,now);
        RefreshMesh(live.prop);
    }else{
        // A missed follow-up keeps the accepted swap and stow guard unless
        // stock ran without confirming both flags on the same copy.
        if(tracking&&openingAttempt.recorded&&!stockUnconfirmed&&!live.actor){
            wantedProp.store(0);wantedActor.store(0);
            evidence::Note(Gate::SwapUnmeasured,event);
            return;
        }
        if(tracking)reject(same);
        else{remoteBound.store({});wantedProp.store(0);wantedActor.store(0);}
    }
}
}
