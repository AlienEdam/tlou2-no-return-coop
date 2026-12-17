// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_post_anim_velocity.hpp"
#include "partner_motion_journal.hpp"
#include "motion_snapshot.hpp"

namespace standalone::motion_guard {
namespace mem=native_join::native;
namespace velocity=post_anim_velocity;
namespace log=motion_journal;
using Id=std::uint64_t;
using Pose=motion_warning::Pose;
using Vec=motion_warning::Vec;
using Proof=velocity::Proof;
// The short-gap teleport threshold in tw_movement::Stream. A successful
// network placement establishes a new origin even across a large teleport.
constexpr double Limit=4.;
enum Source:unsigned {World,Target,Extraction};
enum Reason:unsigned {Good,Invalid,Distant,Rotation};
inline std::atomic<Id> refused[3]{},resets{},failed{},changed{};
struct Binding {
    mem::Handle local,partner;
    Id ticket,traceId,look;
    struct Place {Id node,sub,start;} place;
};
struct Session {Id ticket,serial;};
inline MotionSnapshot<Binding> binding;
inline MotionSnapshot<Session> room;
template<class Allowed> inline bool Owns(Id controller,Allowed allowed){
    Binding lease{};Session session{};
    const auto a=binding.Read(lease),b=room.Read(session);
    if(!a||!b||!lease.traceId||!session.serial)return false;
    const auto current=[&]{return a==binding.stamp.load()&&b==room.stamp.load();};
    namespace live=partner_collision::native;
    const auto owner=live::LiveOwner(controller,[&](Id actor){
        return live::ActivePartner(actor,&lease,&session,allowed,current,lease.place.node&&lease.place.sub);
    });
    if(!owner.actor||!owner.physicalController||!current())return false;
    if(!velocity::proof.owner.actor&&partner_input::enabled){
        auto c=partner_input::Current();
        if(c.life.ticket!=lease.ticket||c.life.handle!=owner.seat.slot||c.life.generation!=owner.seat.generation){
            c={};
            c.life={lease.ticket,lease.place.node,lease.place.sub,lease.place.start,
                owner.seat.slot,owner.seat.generation,owner.actor,controller,lease.look};
        }
        c.life.actor=owner.actor;c.life.controller=controller;mem::Read(owner.actor+0x180,c.life.outfit);
        velocity::verifiedContext=c;
    }
    velocity::proof={owner,lease.traceId,session.serial};
    return current();
}
struct Parent {Id names,handle;Pose reference;bool operator==(const Parent&)const=default;};
struct Anchor {Id session,lease,handle,generation,actor,epoch;Parent parent;Pose pose;};
inline MotionSnapshot<Anchor> placement;
inline std::atomic<Id> epoch{};
inline void Forget(){++epoch;}
inline constexpr Pose Stationary{0,0,0,0,0,0,0,1};
inline constexpr Pose Origin{0,0,0,1,0,0,0,1};
inline Reason Check(const float* request,const float* origin,bool pose){
    if(motion_warning::Bad(request,pose?8u:3u))return Invalid;
    if(pose){
        double q=0;
        for(unsigned i=4;i<8;++i)q+=double(request[i])*request[i];
        if(!(q>.25&&q<4.))return Rotation;
    }
    double d2=0;
    for(unsigned i=0;i<3;++i){
        if(std::abs(request[i])>=100000.f)return Distant;
        if(origin){const double d=double(request[i])-origin[i];d2+=d*d;}
    }
    return d2>Limit*Limit?Distant:Good;
}
inline void Commit(Id session,Id lease,Id handle,Id generation,Id actor,const Pose& pose){
    const auto at=epoch.load();
    Parent parent{};
    if(!session||!lease||!handle||!generation||!actor||Check(pose.data(),nullptr,true)!=Good||
       !mem::Read(actor+0x100,parent)||parent.handle||parent.reference!=Stationary)return;
    placement.Store({session,lease,handle,generation,actor,at,parent,pose});
}
inline bool Verify(Id actor,Id controller,Proof& proof){
    if(!actor||!controller||!velocity::ownsPartnerController)return false;
    velocity::proof={};
    if(!velocity::ownsPartnerController(controller))return false;
    proof=velocity::proof;
    return proof.owner.actor==actor&&proof.owner.local&&proof.owner.local!=actor&&
           proof.owner.physicalController&&proof.owner.physicalController!=controller;
}
struct Decision {Pose hold{};bool refused{},have{},nonfinite{};Id actor{},controller{};Proof proof{};};
inline bool Same(const Decision& d){
    if(d.nonfinite)return !partner_collision::native::PhysicalBody(d.actor);
    return velocity::ownsPartnerController(d.controller)&&velocity::proof==d.proof;
}
// Refusal needs no controller. Only a controller mutation needs a safe
// destination. A body can share the physical controller or have none at all.
inline bool CanReset(const Decision& d){
    if(!d.nonfinite)return Same(d);
    Id current{},table{};
    return d.controller&&Same(d)&&mem::Read(d.actor+0x50c0,current)&&current==d.controller&&
           mem::Read(current,table)&&table==mem::game+partner_collision::native::ControllerTable&&
           !partner_collision::native::PhysicalController(current);
}
inline Decision Evaluate(Id actor,Source source,const Pose& request,Id caller,const Pose* local=nullptr){
    Decision d{};
    if(!actor)return {};
    d.actor=actor;
    d.nonfinite=motion_warning::Bad(request.data(),source==World?3u:8u)||
                (local&&motion_warning::Bad(local->data(),8));
    if(d.nonfinite&&partner_collision::native::PhysicalBody(actor))return {};

    Parent parent{};
    const bool world=mem::Read(actor+0x100,parent)&&!parent.handle&&parent.reference==Stationary;
    Anchor anchor{};
    bool anchored=placement.Read(anchor)&&anchor.epoch==epoch.load();
    if(anchored&&(anchor.actor!=actor||!world||anchor.parent!=parent)){
        // Other actors also visit the world writer. Only a moved partner retires its reference.
        if(anchor.actor==actor||(!d.nonfinite&&mem::Player(1)==actor))epoch.compare_exchange_strong(anchor.epoch,anchor.epoch+1);
        anchored=false;
    }
    Pose fallback{};
    if(local)fallback=*local;
    const bool usable=(world||source!=World)&&(local||mem::Read(actor+0x130,fallback))&&
                      Check(fallback.data(),nullptr,true)==Good;
    Reason why=Invalid;
    if(d.nonfinite){
        // Never borrow a placement from an unverified life. A world write
        // without a usable position is suppressed. Helpers get a finite pose.
        d.have=usable;
        d.hold=usable?fallback:Origin;
        mem::Read(actor+0x50c0,d.controller);
    }else{
        const auto classify=[&]{
            const auto reason=Check(request.data(),anchored?anchor.pose.data():usable?fallback.data():nullptr,source!=World);
            if(reason!=Good||!local)return reason;
            return usable?Check(request.data(),fallback.data(),true):Distant;
        };
        why=classify();
        if(why==Good||!mem::Read(actor+0x50c0,d.controller)||!Verify(actor,d.controller,d.proof))return {};
        if(anchored&&(anchor.session!=d.proof.session||anchor.lease!=d.proof.lease||
           anchor.handle!=d.proof.owner.seat.slot||anchor.generation!=d.proof.owner.seat.generation||anchor.epoch!=epoch.load())){
            anchored=false;
            why=classify();
            if(why==Good)return {};
        }
        d.have=anchored||usable;
        d.hold=anchored?anchor.pose:usable?fallback:Origin;
        if(!Same(d)){++changed;return {};}
    }
    d.refused=true;
    ++refused[source];
    auto c=motion_journal::Actor(actor);
    if(!d.nonfinite&&!c.life.actor&&partner_input::enabled&&velocity::verifiedContext.life.actor==actor)c=velocity::verifiedContext;
    log::Event event(c,log::Refusal,caller,source|(Id(why)<<8),d.controller);
    event.Add(0,&request,8);
    if(d.have)event.Add(8,&d.hold,8);
    event.Add(16,reinterpret_cast<void*>(d.controller+0x5a0),4);
    event.Add(20,reinterpret_cast<void*>(d.controller+0x5c0),4);
    event.Send(why==Invalid?log::Position:log::Rolling);
    // Stock retains the displacement and velocity on the collision controller.
    // The target evaluator returns a caller-owned temporary, reset by TraceTarget.
    alignas(16) static constexpr Vec zero{};
    if(CanReset(d)&&velocity::assign){
        velocity::assign(d.controller,&zero);
        if(CanReset(d)&&mem::Write(d.controller+0x5c0,zero))++resets;
        else ++failed;
    }else ++failed;
    log::Event reset(c,log::Reset,caller,source,d.controller);
    reset.Add(0,reinterpret_cast<void*>(d.controller+0x5a0),4);
    reset.Add(4,reinterpret_cast<void*>(d.controller+0x5c0),4);
    reset.Send();
    return d;
}
inline void Status(std::ostream& out){
    out<<",\"motionGuard\":{\"world\":"<<refused[World].load()<<",\"target\":"<<refused[Target].load()
       <<",\"extraction\":"<<refused[Extraction].load()<<",\"resets\":"<<resets.load()<<",\"resetFailed\":"<<failed.load()
       <<",\"changed\":"<<changed.load()<<",\"traceRows\":"<<log::serial.load()<<",\"traceLost\":"<<log::lost.load()
       <<",\"traceError\":"<<log::startupError.load()<<'}';
}
}
