// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_collision.hpp"
#include "animation_native.hpp"
#include "player_pose_math.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <array>
#include <atomic>
#include <mutex>

namespace standalone::partner_collision::native {
namespace mem=native_join::native;
namespace physics=retail::player_collision;
using Point=std::array<float,4>;
using Pin=tw_player_inputs::detail::Pin;
inline constexpr Pin Pins[]{
    {"GroundCaller",0xc3e665,17,0x2d6afa43741a6914ULL},
    {"OrdinaryEarlyVel",0xc3e724,17,0x6764cee7f68ee16bULL},
    {"OrdinarySteeredVel",0xc3eaaf,19,0x2d1e3b8ce0069f67ULL},
    {"OrdinaryBlendVel",0xc3f070,20,0x9509647065676f3eULL},
    {"OrdinaryDrivenVel",0xc3f203,19,0xfecfd099e765813bULL},
    {"OrdinaryRootVel",0xc3f435,22,0x2b6f3c26465f9376ULL},
    {"OrdinaryEarlyStep",0xc3eb38,56,0x55f441491f26c895ULL},
    {"OrdinaryDrivenStep",0xc3f2ce,55,0x990d645a38d76d22ULL},
    {"OrdinaryRootStep",0xc3f4ef,68,0x5d52e84e1faa6bfdULL},
    {"VelocitySetter",0x1d379f0,13,0xe752ce1d5036305fULL},
    {"GroundSolver",0x1d35690,112,0xf5df3b623e493a6fULL},
    {"SolverUsesDisplacement",0x1d3ad3d,38,0x11fe3ce0ee34fdf3ULL},
    {"ClampRunsBeforeWorld",0x1d3af57,51,0x20c13e75c1dae961ULL},
    {"NativeRadius",0xc93402,53,0xc40e87929b93a590ULL},
    {"EffectiveRadius",0xb451f0,30,0xfced08ce23ee57f3ULL},
    {"WorldRadius",0x1d2f15d,21,0x55c82d3bfbe3e0acULL},
    {"OwnedShapeConstructor",0xb45980,120,0xf2045aa67f17133fULL},
    {"OwnedShapePolicy",0xb45210,312,0x60ca72937b6657ffULL},
    {"PlayerScale",0xda7960,9,0x4c242c04988d12d4ULL},
    {"StanceResource",0x1340d70,46,0x9eb8ecf60cf88d64ULL}
};
inline constexpr std::uintptr_t ControllerTable=0x2ca41e8,
    ShapeTable=0x2ca4330,Radius=0xb451f0,ShapeRadius=0xb45210;
struct Pair {
    Id session{},lease{},look{};std::uint32_t stream{},life{};
    mem::Handle owner{},other{};
    Id epoch{};
    bool operator==(const Pair&)const=default;
};
struct Witness {Pair pair{};Motion peer{};double seconds{};};
inline Witness contact{};
inline std::mutex contactLock;
inline std::atomic<bool> installed{};
inline std::atomic<Reason> available{Reason::NoSession};
using VerifyRoom=Reason(*)(const Pair&,std::uintptr_t,std::uintptr_t,Id);
inline VerifyRoom inRoom{};
inline void Clear(Reason why){
    if(available.load(std::memory_order_acquire)==why)return;
    std::lock_guard lock(contactLock);contact={};available.store(why,std::memory_order_release);
}
inline void Publish(const Pair& pair,const Sample& sample,double seconds){
    if(!pair.session||!pair.lease||!pair.look||!pair.stream||!pair.epoch||!pair.owner.generation||!pair.other.generation||
       pair.owner==pair.other||!sample.seq||!sample.received||!Finite(sample.position)){Clear(Reason::NoSample);return;}
    std::lock_guard lock(contactLock);
    if(contact.pair!=pair){contact={};contact.pair=pair;}
    contact.peer.Update(sample);
    contact.seconds=std::isfinite(seconds)&&seconds>0.&&seconds<=.25?seconds:0.;
    available.store(Reason::Ready,std::memory_order_release);
}
inline bool Verify(std::uintptr_t base){
    if(!base)return false;
    for(const auto& pin:Pins)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    for(const auto& pin:physics::Pins)if(!pin_match::Matches(base,pin))return false;
    return tw_player_locator::MatchImagePointers(base,[&](std::uintptr_t code){
        std::uintptr_t a{},b{},scale{};
        return mem::Read(base+ControllerTable+0x78,a)&&a==code+Radius&&mem::Read(base+ShapeTable+0x40,b)&&b==code+ShapeRadius&&
            mem::Read(base+tw_player_locator::PlayerVtable+0xb30,scale)&&scale==code+0xda7960;
    });
}
inline bool Typed(std::uintptr_t controller,std::uintptr_t actor,mem::Handle expected){
    std::uintptr_t table{},owned{},slot{},object{},actorTable{},scaleMethod{};std::uint32_t generation{};
    return controller&&actor&&mem::Read(actor+0x50c0,owned)&&owned==controller&&
        mem::Read(controller,table)&&table==mem::game+ControllerTable&&mem::Read(controller+0xb0,slot)&&slot==expected.slot&&
        mem::Read(controller+0xb8,generation)&&generation==expected.generation&&mem::Read(slot+8,object)&&object==actor&&
        mem::Read(actor,actorTable)&&actorTable&&mem::Read(actorTable+0xb30,scaleMethod)&&scaleMethod==mem::game+0xda7960;
}
inline bool Width(std::uintptr_t controller,float& radius){
    // This is the same no-shrink query used by the stock world sweep. Keep the
    // shape implementation and override typed before calling the retail method.
    std::uintptr_t shape{},table{};mem::Handle body{},owner{};float configured{};
    if(!mem::Read(controller+0x6a8,shape)||!shape||!mem::Read(shape,table)||table!=mem::game+ShapeTable||
       !mem::Read(controller+0xb0,body)||!mem::Read(shape+8,owner)||owner.slot!=body.slot||owner.generation!=body.generation||
       !mem::Read(controller+0x6a0,configured)||!std::isfinite(configured))return false;
    using ReadRadius=float(__fastcall*)(std::uintptr_t,bool);
    __try{radius=reinterpret_cast<ReadRadius>(mem::game+Radius)(controller,false);}
    __except(NR_FREEZE_FILTER(87,EXCEPTION_EXECUTE_HANDLER)){return false;}
    return SoundRadius(radius);
}
inline Shape OwnerWidth(std::uintptr_t actor,mem::Handle handle){
    std::uintptr_t controller{};float width{};
    return mem::Read(actor+0x50c0,controller)&&Typed(controller,actor,handle)&&Width(controller,width)
        ?Measure(width):Unknown;
}
inline bool Unattached(std::uintptr_t actor){
    std::uint64_t handle{};
    return mem::Read(actor+0x100+offsetof(tw_player_root_commit::Parent,handle),handle)&&!handle;
}

enum class Route {Ground, MeleeXZ, Move, Slide, PointToPoint, NoGround};
inline constexpr std::array RouteNames{"ground","meleeXZ","move","slide","pointToPoint","noGround"};
static_assert(RouteNames.size()==physics::Calls.size());
inline std::array<std::array<std::atomic<Id>,ReasonNames.size()>,RouteNames.size()> decisions{};
inline Vec XYZ(const Point& p){return {p[0],p[1],p[2]};}

// DoMove starts at the controller center, which includes a rotated, stance-specific
// offset. Signed movement locators are feet. Preserve any offset of this sub-step
// from the current center (free movement can supply an already advanced origin).
inline Reason SweepOrigin(Route route,const Point& origin,const native_join::Body& root,const Point& offset,Vec& feet){
    const auto& p=root.v;
    const auto rotated=player_math::Rotate({p[4],p[5],p[6],p[7]},offset);
    feet=Sub(XYZ(origin),XYZ(rotated));
    if(!Finite(feet))return Reason::InvalidMove;
    if(route==Route::PointToPoint||route==Route::NoGround){
        const auto d=Sub(feet,{p[0],p[1],p[2]});
        // A query starting elsewhere in the level is a placement probe.
        if(Dot(d,d)>.5*.5||std::abs(d.y)>1.)return Reason::Probe;
    }
    return Reason::Ready;
}
inline Reason Correct(Route route,std::uintptr_t controller,const Point* from,const Point* input,Point& output){
    const auto availability=available.load(std::memory_order_acquire);
    if(availability!=Reason::Ready)return availability;
    Witness proof;
    {std::lock_guard lock(contactLock);proof=contact;}
    const auto& pair=proof.pair;
    const auto now=GetTickCount64();
    const auto current=[&]{return mem::Seat(0)==pair.owner&&mem::Seat(1)==pair.other;};
    const auto local=mem::Resolve(pair.owner),other=mem::Resolve(pair.other);
    if(!local||!other||local==other||!current())return Reason::Changed;
    if(!Typed(controller,local,pair.owner))return Reason::ForeignController;
    if(!proof.peer.Fresh(now))return Reason::Stale;
    Point origin{},source{};
    if(!mem::Read(reinterpret_cast<std::uintptr_t>(from),origin)||!mem::Read(reinterpret_cast<std::uintptr_t>(input),source))return Reason::InvalidMove;
    const auto step=XYZ(source);
    if(!Finite(step)||!Finite(XYZ(origin)))return Reason::InvalidMove;
    const double distance=Dot(step,step);
    if(distance<1.e-12)return Reason::Stationary;
    if(distance>LongestGroundStep*LongestGroundStep||std::abs(step.y)>3.)return Reason::InvalidMove;
    const auto separation=Sub(XYZ(origin),proof.peer.last.position);
    const auto reach=5.+std::sqrt(distance)+.240*std::sqrt(Dot(proof.peer.velocity,proof.peer.velocity));
    if(Dot(separation,separation)>reach*reach)return Reason::Far;
    if(!Unattached(local)||!Unattached(other))return Reason::AttachedBody;
    const auto room=inRoom(pair,local,other,now);
    if(room!=Reason::Ready)return room;
    native_join::Body root{};Point offset{};Vec at{};
    if(!animation::ReadWorldBody(local,root)||!native_join::ValidBody(root)||!mem::Read(controller+0x5d0,offset))return Reason::InvalidMove;
    const auto start=SweepOrigin(route,origin,root,offset,at);
    if(start!=Reason::Ready)return start;
    float own{};
    if(!Width(controller,own))return Reason::OwnerShape;
    float legacyWidth{};
    if(!HasWidth(proof.peer.last.shape)){
        std::uintptr_t second{};
        if(!mem::Read(other+0x50c0,second)||second==controller||!Typed(second,other,pair.other)||!Width(second,legacyWidth))return Reason::PeerShape;
    }
    // Withdrawals invalidate the epoch even if a new ordinary state has already
    // arrived. A later ordinary packet by itself does not open a one-frame hole.
    {std::lock_guard lock(contactLock);
        if(contact.pair!=pair)return Reason::Changed;
        proof.peer=contact.peer;proof.seconds=contact.seconds;
    }
    const auto shape=proof.peer.last.shape;
    const auto limited=Limit(at,step,HasWidth(shape)?Metres(Measure(own)):own,
                             HasWidth(shape)?Metres(shape):legacyWidth,proof.peer,GetTickCount64(),proof.seconds);
    if(!limited.clipped)return limited.reason;
    if(!current()||mem::Resolve(pair.owner)!=local||mem::Resolve(pair.other)!=other||!Typed(controller,local,pair.owner))return Reason::Changed;
    const auto final=inRoom(pair,local,other,now);
    if(final!=Reason::Ready)return final;
    output=source;output[0]=limited.step.x;output[2]=limited.step.z;
    return Reason::Block;
}
using MoveFn=Point*(__fastcall*)(std::uintptr_t,Point*,const Point*,const Point*,const void*,bool,bool);
inline MoveFn stockMove{};
template<Route route> inline Point* __fastcall Move(std::uintptr_t ctrl,Point* out,const Point* start,const Point* step,
                                                     const void* filter,bool first,bool second){
    const auto error=GetLastError();alignas(16) Point limited{};
    const auto reason=Correct(route,ctrl,start,step,limited);
    decisions[static_cast<unsigned>(route)][static_cast<unsigned>(reason)].fetch_add(1,std::memory_order_relaxed);
    SetLastError(error);
    return stockMove(ctrl,out,start,reason==Reason::Block?&limited:step,filter,first,second);
}
inline constexpr std::array<MoveFn,6> Moves{Move<Route::Ground>,Move<Route::MeleeXZ>,Move<Route::Move>,Move<Route::Slide>,
                                            Move<Route::PointToPoint>,Move<Route::NoGround>};
inline bool Prepare(std::uintptr_t base,VerifyRoom room){
    if(!room||!Verify(base))return false;
    stockMove=reinterpret_cast<MoveFn>(base+physics::DoMove);
    for(std::size_t i=0;i<Moves.size();++i){
        if(MH_CreateCallHook(reinterpret_cast<void*>(base+physics::Calls[i]),reinterpret_cast<void*>(stockMove),
                            reinterpret_cast<void*>(Moves[i]))==MH_OK)continue;
        while(i)MH_RemoveHook(reinterpret_cast<void*>(base+physics::Calls[--i]));
        return false;
    }
    inRoom=room;installed.store(true,std::memory_order_release);return true;
}
inline std::string Status(){
    std::ostringstream out;Id blocks{};
    out<<"{\"routes\":{";
    for(std::size_t i=0;i<RouteNames.size();++i){
        if(i)out<<",";
        out<<'"'<<RouteNames[i]<<"\":{";
        for(std::size_t j=1;j<ReasonNames.size();++j){
            const auto n=decisions[i][j].load(std::memory_order_relaxed);
            if(j==static_cast<unsigned>(Reason::Block))blocks+=n;
            if(j>1)out<<",";
            out<<'"'<<ReasonNames[j]<<"\":"<<n;
        }
        out<<"}";
    }
    out<<"},\"physicalVelocityClipped\":0,\"physicalStepClipped\":"<<blocks<<"}";
    return out.str();
}
}
