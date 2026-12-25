#pragma once
#include "player_shot_events.hpp"
#include "thrown_impact_trace.hpp"
#include "lib/run-join/encounter-start/start_core.hpp"
#include "player_throw_impact.hpp"
#include "player_throw_disposal.hpp"
#include "tw_player_locator.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <intrin.h>
#include <utility>

namespace standalone::player_throw_native {
namespace s=player_shots;
namespace ident=r15_audio::identity;
namespace mem=native_join::native;
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
using Pose=native_join::Body;
using Pin=tw_player_inputs::detail::Pin;
using Result=s::Presentation;
inline constexpr Id Bottle=0xed417f0ec4a41b7eULL;
inline constexpr Pin ControllerPin{"player hand release and live actor/weapon arguments",0xd21570,0x86,0x7685eae6bb96a863ULL};
inline constexpr Pin HeldFactory{"player hand creates and casts the actual projectile",0xd27cd0,0x2c4,0x1a0df85d0f5c8bedULL};
inline constexpr Pin NotifyPin{"Player::TryNotifyBuddiesOfProjectileThrow",0xdc38e0,32,0xdb98800ea8c28c51ULL};
inline constexpr Pin Generic{"spawn-player-throwable",0x11b6ed0,32,0x2b0c8bd3d0f21007ULL};
inline constexpr Pin Receiver{"throw-projectile wrapper and nested constructor",0x654cd0,0x253,0x91b868e0193f1978ULL};
inline constexpr Pin Physics{"validate projectile for stock physics",0x11c7070,32,0x96f3d2fff0aa405cULL};
inline constexpr Pin Velocity{"set actual projectile launch velocity",0x11c8b00,0x22f,0x8d3a821ee5d699aeULL};
inline constexpr Pin ReadPose{"resolve projectile world pose",0x133db30,0x112,0xa7fb8a0de78cd044ULL};
inline constexpr Pin SetPose{"set world position and quaternion on thrown process",0x1dc93c0,32,0xd876ce32c60310f9ULL};
inline constexpr Pin Art{"look up stocked throw item",0x1163da0,32,0xa689d66c16639b55ULL};
inline constexpr Pin ReleaseAlloc{"hand release checks the returned bottle",0xd21b46,0x1f,0xcd401422b1c772c6ULL};
inline constexpr Pin ReleaseImpulse{"hand release positions the bottle and applies the impulse",0xd21c1d,0x20,0xdd8c3fc8b79953deULL};
inline constexpr Pin ReleaseNotice{"same release passes origin, target and impulse to buddy notice",0xd2228e,0x38,0xa9be130d99ced0dbULL};
inline constexpr Pin ReadItem{"read weapon item SID",0x1163d80,0xe,0xd71c32482f1066b4ULL};
inline Ptr image{};
inline std::atomic<Id> nextObject{},handLaunches{},genericLaunches{},covered{},created{},applied{},failed{};
inline std::atomic<Id> trackSent{},trackSteered{},trackPlaced{},trackAtRest{},trackStale{};
inline std::string StatusFields(){
    const auto show=[](const auto& counter){return std::to_string(counter.load(std::memory_order_relaxed));};
    return ",\"throwHandReleases\":"+show(handLaunches)+",\"throwGenericReleases\":"+show(genericLaunches)+
           ",\"throwReplicaNativeBlocked\":"+show(covered)+",\"throwBodiesCreated\":"+show(created)+
           ",\"throwVelocitiesApplied\":"+show(applied)+",\"throwNativeFailures\":"+show(failed)+
           ",\"throwTracksSent\":"+show(trackSent)+",\"throwTracksSteered\":"+show(trackSteered)+
           ",\"throwTracksPlaced\":"+show(trackPlaced)+",\"throwTracksAtRest\":"+show(trackAtRest)+",\"throwTracksStale\":"+show(trackStale);
}
// Supplied by the enemy encounter when installing the throw hooks.
inline hits::Scope (*handScope)(bool&){};
inline Id Next(){
    auto value=nextObject.load(std::memory_order_relaxed);
    while(value!=UINT64_MAX)if(nextObject.compare_exchange_weak(value,value+1,std::memory_order_relaxed))return value+1;
    return 0;
}
struct Capture {
    s::Context ctx{};s::BodyPair seats{};ident::Body shooter{};s::Event event{};
    ident::Body allocation{};bool suppress{},network{};
    explicit operator bool()const{return static_cast<bool>(shooter);}
};
inline bool Current(const Capture& c,Id now){
    const auto live=s::channel.Current(now);
    return c&&c.ctx.Fresh(now)&&c.ctx.Same(live)&&c.ctx.binding==live.binding&&c.seats==s::channel.Bodies(now)&&ident::Resolve(c.shooter);
}
inline Capture Source(Ptr owner,Id now,Id item=s::MolotovItem){
    if(!owner||!s::channel.Enabled())return {};
    Capture c;c.ctx=s::channel.Current(now);c.seats=s::channel.Bodies(now);
    if(!c.ctx.Fresh(now)||!c.seats)return {};
    const auto who=ident::BodyOf(owner);if(!who)return {};
    if(who==c.seats.local)c.shooter=who;
    else if(who==c.seats.remote){c.shooter=who;c.suppress=true;}
    if(c){c.event.kind=s::Kind::Throw;c.event.cue=item;}
    return c;
}
inline bool Geometry(s::Event& e,const void* from,const void* to,const void* vel){
    return ident::Read(reinterpret_cast<Ptr>(from),e.start)&&ident::Read(reinterpret_cast<Ptr>(to),e.destination)&&
           ident::Read(reinterpret_cast<Ptr>(vel),e.direction)&&s::Valid(e);
}
inline bool World(Ptr object,Pose& value){
    using Native=Pose*(__fastcall*)(void*,Pose*);
    __try{return image&&object&&reinterpret_cast<Native>(image+ReadPose.rva)(reinterpret_cast<void*>(object+0x100),&value)==&value&&native_join::ValidBody(value);}
    __except(NR_FREEZE_FILTER(146, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline void UsePose(s::Event& e,const Pose& value){
    s::Event candidate=e;std::copy_n(value.v.begin(),3,candidate.start.begin());
    std::copy_n(value.v.begin()+4,4,candidate.rotation.begin());
    if(s::Valid(candidate))e=candidate;
}
inline bool Remember(const Capture& c,Ptr obj,Id now){
    return player_throw_impact::Remember(c.ctx,c.event.objectId,obj,ident::Resolve(c.shooter),!c.network,now,c.event.cue);
}
struct HandRelease {Capture capture{};Ptr gun{},bottle{},evidenceBody{};Id evidenceItem{};};
inline thread_local HandRelease* hand{};
inline thread_local Capture* receiver{};

inline Capture BeforeFactory(Id type,Ptr owner,const void* from,const void* to,const void* velocity,Id item,Id now){
    if(type!=Bottle||!s::IsThrownItem(item))return {};
    auto c=Source(owner,now,item);if(!c)return {};
    if(c.suppress){
        if(receiver&&receiver->event.cue==item&&receiver->shooter==c.shooter&&receiver->ctx.binding==c.ctx.binding&&receiver->ctx.Same(c.ctx))return *receiver;
        ++covered;return c;
    }
    c.event.objectId=Next();
    if(!Geometry(c.event,from,to,velocity))return {};
    return c;
}
template<class Bind,class Publish,class GetWorld>
inline bool Observed(Capture c,Ptr object,Id now,bool handPath,Bind bind,Publish publish,GetWorld getWorld){
    if(!object||!c||c.suppress||!Current(c,now)||!ident::BodyOf(object))return false;
    if(!bind(c,object,now))return false;
    if(c.network)return true;
    alignas(16) Pose actual{};if(getWorld(object,actual))UsePose(c.event,actual);
    if(!s::Valid(c.event)||!publish(c.ctx,c.event,now))return false;
    (handPath?handLaunches:genericLaunches).fetch_add(1,std::memory_order_relaxed);return true;
}
inline void AfterFactory(const Capture& c,Ptr result,Id now){
    const auto observed=Observed(c,result,now,false,&Remember,[](const auto& ctx,const auto& e,Id at){return s::channel.Publish(ctx,e,at);},&World);
    if(observed&&c.network&&receiver)receiver->allocation=ident::BodyOf(result);
}
using Controller=void(__fastcall*)(Ptr,Ptr);
using HandFactory=Ptr(__fastcall*)(const Pose*,Ptr,float,bool);
using Notification=bool(__fastcall*)(Ptr,Ptr,const void*,const void*,const void*);
inline Controller originalController{};inline HandFactory originalHand{};inline Notification originalNotification{};
inline void InvokeController(HandRelease& scope,Ptr controller,Ptr state){
    auto* previous=hand;hand=&scope;
    __try{originalController(controller,state);}__finally{hand=previous;}
}
inline void __fastcall ControllerHook(Ptr controller,Ptr state){
    if(!s::channel.Enabled()){originalController(controller,state);return;}
    const auto saved=GetLastError();HandRelease release;Ptr owner{};Id item{};
    if(controller&&state&&ident::Read(state+8,owner)){
        const auto gun=ident::Resolve(ident::Handle(controller+0x20));
        if(gun&&ident::Read(gun+0x840,item)){
            if(s::IsThrownItem(item)){release.gun=gun;release.capture=Source(owner,GetTickCount64(),item);}
            else if(item==encounter_start::Sid("brick")||item==encounter_start::Sid("bottle")){
                release.gun=gun;release.evidenceItem=item;
            }
        }
    }
    SetLastError(saved);InvokeController(release,controller,state);
}
template<class CreateBody,class Bind> Ptr AllocateHand(HandRelease& release,Id now,CreateBody create,Bind bind){
    auto& c=release.capture;
    if(!Current(c,now))return create();
    if(c.suppress){++covered;return 0;}
    c.event.objectId=Next();const auto body=create();
    if(body&&c.event.objectId&&Current(c,now)&&bind(c,body,now)){release.bottle=body;c.allocation=ident::BodyOf(body);}
    return body;
}
inline Ptr __fastcall HandHook(const Pose* pose,Ptr gun,float scale,bool flag){
    const auto caller=reinterpret_cast<Ptr>(_ReturnAddress());
    if(hand&&hand->evidenceItem&&gun==hand->gun&&caller==image+0xd21b59){
        const auto body=originalHand(pose,gun,scale,flag);
        hand->evidenceBody=body;
        return body;
    }
    // Enemies release held items through other callers of this factory. Recorded
    // only: it shows what a shared enemy throw has to carry.
    if(caller!=image+0xd21b59){
        const auto body=originalHand(pose,gun,scale,flag);
        const auto left=GetLastError();
        thrown_impact_trace::Event row{body?"other hand release":"other hand release without a projectile"};
        mem::Read(gun+0x840,row.item);row.clip=caller-image;
        thrown_impact_trace::Projectile(row,body);
        thrown_impact_trace::Note(row,true);
        SetLastError(left);return body;
    }
    if(!hand||!hand->capture||gun!=hand->gun)return originalHand(pose,gun,scale,flag);
    const auto saved=GetLastError();auto outgoing=saved;
    const auto result=AllocateHand(*hand,GetTickCount64(),[&]{
        SetLastError(saved);const auto body=originalHand(pose,gun,scale,flag);outgoing=GetLastError();return body;
    },&Remember);
    SetLastError(outgoing);return result;
}
// This stock call just notifies other characters. It runs after the successful
// physical launch. A newly created bottle, not the notice's return value, proves release.
template<class Publish,class GetWorld>
inline bool CompleteHand(HandRelease& release,Ptr owner,Ptr gun,const void* from,const void* to,const void* vel,Id now,Publish publish,GetWorld getWorld){
    auto& c=release.capture;
    if(!release.bottle||release.gun!=gun||ident::Resolve(c.shooter)!=owner||ident::Resolve(c.allocation)!=release.bottle)return false;
    const auto body=std::exchange(release.bottle,0);
    return Geometry(c.event,from,to,vel)&&Observed(c,body,now,true,[](const Capture&,Ptr,Id){return true;},publish,getWorld);
}
inline bool __fastcall NotificationHook(Ptr owner,Ptr gun,const void* from,const void* to,const void* vel){
    const auto caller=reinterpret_cast<Ptr>(_ReturnAddress());
    if(hand&&hand->evidenceItem&&gun==hand->gun&&caller==image+0xd222c6){
        const auto saved=GetLastError();
        thrown_impact_trace::Event row{"hand release notice"};
        row.item=hand->evidenceItem;row.physical=owner&&owner==mem::Player(0);
        if(owner)mem::Read(owner+0xc0,row.owner);
        thrown_impact_trace::Projectile(row,hand->evidenceBody);
        thrown_impact_trace::HandContact contact{};
        if(row.physical){
            const auto physical=ident::BodyOf(owner),projectile=ident::BodyOf(hand->evidenceBody);
            if(handScope&&physical&&projectile&&physical==s::channel.Bodies(GetTickCount64()).local){
                row.scope=handScope(row.host);
                contact={row.scope,{physical.entry,physical.generation},{projectile.entry,projectile.generation},
                         row.item,0,physical.id};
            }
        }
        thrown_impact_trace::Note(row,true,contact);
        SetLastError(saved);
    }
    if(hand&&hand->bottle&&gun==hand->gun&&caller==image+0xd222c6){
        const auto saved=GetLastError();CompleteHand(*hand,owner,gun,from,to,vel,GetTickCount64(),
              [](const auto& ctx,const auto& e,Id now){return s::channel.Publish(ctx,e,now);},&World);
        SetLastError(saved);
    }
    return originalNotification(owner,gun,from,to,vel);
}

using Factory=Ptr(__fastcall*)(const float*,const float*,Id,Id,float,Ptr);
inline Ptr Create(const s::Event& e,Ptr owner,Capture& c){
    alignas(16) const float from[]{e.start[0],e.start[1],e.start[2],1.f};
    alignas(16) const float to[]{e.destination[0],e.destination[1],e.destination[2],1.f};
    auto* old=receiver;receiver=&c;Ptr body{};
    __try{
        __try{body=reinterpret_cast<Factory>(image+Receiver.rva)(from,to,e.cue,Bottle,-1.f,owner);}
        __finally{receiver=old;}
    }__except(NR_FREEZE_FILTER(147, EXCEPTION_EXECUTE_HANDLER)){body=0;}
    if(c.allocation)return ident::Resolve(c.allocation);
    return body;
}
inline bool Asset(Id item){
    using Lookup=Ptr(__fastcall*)(Id);
    __try{return image&&s::IsThrownItem(item)&&reinterpret_cast<Lookup>(image+Art.rva)(item)!=0;}__except(NR_FREEZE_FILTER(148, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline Result Apply(Ptr body,const s::Event& e){
    using Cast=Ptr(__fastcall*)(Ptr);using Place=void(__fastcall*)(Ptr,const Pose*);using Set=void(__fastcall*)(Ptr,const float*);
    __try{
        const auto physics=reinterpret_cast<Cast>(image+Physics.rva)(body);if(!physics)return Result::Pending;
        alignas(16) Pose pose{{e.start[0],e.start[1],e.start[2],1.f,e.rotation[0],e.rotation[1],e.rotation[2],e.rotation[3]}};
        if(e.rotation!=std::array<float,4>{})reinterpret_cast<Place>(image+SetPose.rva)(body,&pose);
        alignas(16) const float velocity[]{e.direction[0],e.direction[1],e.direction[2],0.f};
        reinterpret_cast<Set>(image+Velocity.rva)(physics,velocity);return Result::Played;
    }__except(NR_FREEZE_FILTER(149, EXCEPTION_EXECUTE_HANDLER)){return Result::Dropped;}
}
template<class Place,class Spawn,class Set> Result Submit(const s::Event& e,Capture c,s::SoundAttempt& attempt,Id now,Place ready,Spawn spawn,Set set){
    if(e.kind!=s::Kind::Throw||!s::ReadyForWire(e)||!c||!c.network||!Current(c,now))return Result::Dropped;
    Ptr body{};
    if(attempt.entry){
        if(!ident::Read(attempt.entry+8,body))return Result::Dropped;
        const auto alive=ident::BodyOf(body);
        if(!alive||alive.entry!=attempt.entry||alive.generation!=attempt.generation)return Result::Dropped;
    }else{
        if(attempt.bank)return Result::Dropped;
        const auto owner=ident::Resolve(c.shooter);
        if(!owner||!ready(owner,e))return Result::Pending;
        attempt.bank=1; // Even a partial native allocation cannot create a second object on retry.
        body=spawn(e,owner,c);const auto identity=ident::BodyOf(body);
        if(!identity){++failed;return Result::Dropped;}
        attempt.entry=identity.entry;attempt.generation=identity.generation;++created;
    }
    if(attempt.bank==2)return Result::Played;
    const auto result=set(body,e);
    if(result==Result::Played){attempt.bank=2;++applied;}else if(result==Result::Dropped)++failed;
    return result;
}
inline Result Present(const s::Event& e,const s::BodyPair& seats,s::SoundAttempt& attempt,Id now){
    if(!seats||!image)return Result::Dropped;
    auto c=Source(ident::Resolve(seats.remote),now,e.cue);
    if(!c.suppress||c.seats!=seats)return Result::Dropped;
    c.network=true;c.suppress=false;c.event=e;
    const auto existing=player_throw_impact::objects.ByNumber(c.ctx,e.objectId,false,now);
    if(existing&&existing.item!=e.cue)return Result::Dropped;
    if(existing&&existing.phase!=player_throw_impact::Phase::Reserved&&(!attempt.entry||existing.phase!=player_throw_impact::Phase::Flight))return Result::Played;
    const auto ready=[&](Ptr owner,const s::Event& event){
        alignas(16) Pose p{};if(!World(owner,p)||!Asset(event.cue))return false;
        const s::Vec offset{p.v[0]-event.start[0],p.v[1]-event.start[1],p.v[2]-event.start[2]};
        return s::Squared(offset)<=225.f&&player_throw_impact::Reserve(c.ctx,e.objectId,c.shooter,now,e.cue);
    };
    auto make=[](const s::Event& event,Ptr owner,Capture& sample){
        const auto obj=Create(event,owner,sample);
        if(obj&&(sample.allocation||Remember(sample,obj,GetTickCount64())))return obj;
        if(obj)player_throw_disposal::Retire(image,ident::BodyOf(obj));
        player_throw_impact::Cancel(sample.ctx,event.objectId,sample.shooter);return Ptr{};
    };
    return Submit(e,c,attempt,now,ready,make,&Apply);
}
inline bool Install(Ptr base){
    if(image)return image==base&&originalController&&originalHand&&originalNotification;
    if(!player_throw_disposal::Verify(base))return false;
    for(const auto& pin:{ControllerPin,HeldFactory,NotifyPin,Generic,Receiver,Physics,Velocity,ReadPose,SetPose,Art,ReleaseAlloc,ReleaseImpulse,ReleaseNotice,ReadItem})
        if(!tw_player_inputs::detail::Matches(base,pin))return false;
    if(MH_CreateHook(reinterpret_cast<void*>(base+ControllerPin.rva),reinterpret_cast<void*>(&ControllerHook),reinterpret_cast<void**>(&originalController))!=MH_OK)return false;
    if(MH_CreateHook(reinterpret_cast<void*>(base+HeldFactory.rva),reinterpret_cast<void*>(&HandHook),reinterpret_cast<void**>(&originalHand))==MH_OK){
        if(MH_CreateHook(reinterpret_cast<void*>(base+NotifyPin.rva),reinterpret_cast<void*>(&NotificationHook),reinterpret_cast<void**>(&originalNotification))==MH_OK){image=base;return true;}
        MH_RemoveHook(reinterpret_cast<void*>(base+HeldFactory.rva));originalHand=nullptr;
    }
    MH_RemoveHook(reinterpret_cast<void*>(base+ControllerPin.rva));originalController=nullptr;return false;
}
#include "player_throw_flight.inl"
} // namespace standalone::player_throw_native
