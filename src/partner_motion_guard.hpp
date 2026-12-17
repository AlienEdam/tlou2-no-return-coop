// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_post_anim_velocity.hpp"
#include "partner_motion_journal.hpp"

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
struct Anchor {Id session,lease,handle,generation;Pose pose;};
inline std::atomic<Id> version{},words[sizeof(Anchor)/8]{};
inline void Commit(Id session,Id lease,Id handle,Id generation,const Pose& pose){
    if(!session||!lease||!handle||!generation||motion_warning::Bad(pose.data(),8))return;
    // Only the placement thread publishes. Readers may use an earlier
    // complete placement, never a mixture of two generations.
    const auto next=std::bit_cast<std::array<Id,std::size(words)>>(Anchor{session,lease,handle,generation,pose});
    ++version;
    for(unsigned i=0;i<next.size();++i)words[i]=next[i];
    ++version;
}
inline bool Last(const Proof& p,Pose& pose){
    for(unsigned attempt=0;attempt<2;++attempt){
        const auto stamp=version.load();
        if(!stamp||(stamp&1))continue;
        std::array<Id,std::size(words)> raw{};
        for(unsigned i=0;i<raw.size();++i)raw[i]=words[i];
        if(stamp!=version.load())continue;
        const auto a=std::bit_cast<Anchor>(raw);
        if(a.session!=p.session||a.lease!=p.lease||a.handle!=p.owner.seat.slot||a.generation!=p.owner.seat.generation)return false;
        pose=a.pose;return true;
    }
    return false;
}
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
inline bool Verify(Id actor,Id controller,Proof& proof){
    if(!actor||!controller||!velocity::ownsPartnerController)return false;
    velocity::proof={};
    if(!velocity::ownsPartnerController(controller))return false;
    proof=velocity::proof;
    return proof.owner.actor==actor&&proof.owner.local&&proof.owner.local!=actor&&
           proof.owner.physicalController&&proof.owner.physicalController!=controller;
}
struct Decision {Pose hold{};bool refused{},have{};Id controller{};Proof proof{};};
inline bool Same(const Decision& d){
    return velocity::ownsPartnerController(d.controller)&&velocity::proof==d.proof;
}
inline Decision Evaluate(Id actor,Source source,const Pose& request,Id caller,const Pose* local=nullptr){
    Decision d{};
    // Never infer authority from a trace identity. Traces can be disabled,
    // and a worker can observe a moved body before the next trace binding.
    if(!actor||mem::Resolve(mem::Seat(1))!=actor||!mem::Read(actor+0x50c0,d.controller)||
       !Verify(actor,d.controller,d.proof))return {};
    d.have=Last(d.proof,d.hold);
    Id parent{};
    if(!mem::Read(actor+0x108,parent))return {};
    if(parent&&source!=World)d.have=false; // local and world differ on a moving parent
    if(!d.have&&(!parent||source!=World)){
        if(local)d.hold=*local;
        else if(!mem::Read(actor+0x130,d.hold))return {};
        d.have=Check(d.hold.data(),nullptr,true)==Good;
    }
    auto why=Check(request.data(),d.have?d.hold.data():nullptr,source!=World);
    if(why==Good)return {};
    if(!Same(d)){++changed;return {};}
    d.refused=true;
    ++refused[source];
    auto c=motion_journal::Actor(actor);
    if(!c.life.actor&&partner_input::enabled&&velocity::verifiedContext.life.actor==actor)c=velocity::verifiedContext;
    log::Event event(c,log::Refusal,caller,source|(Id(why)<<8),d.controller);
    event.Add(0,&request,8);
    if(d.have)event.Add(8,&d.hold,8);
    event.Add(16,reinterpret_cast<void*>(d.controller+0x5a0),4);
    event.Add(20,reinterpret_cast<void*>(d.controller+0x5c0),4);
    event.Send(why==Invalid?log::Position:log::Rolling);
    // Stock retains the displacement and velocity on the collision controller.
    // The target evaluator returns a caller-owned temporary, reset by TraceTarget.
    alignas(16) static constexpr Vec zero{};
    if(Same(d)&&velocity::assign){
        velocity::assign(d.controller,&zero);
        if(Same(d)&&mem::Write(d.controller+0x5c0,zero))++resets;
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
