#pragma once
#include "enemy_wound_bindings.hpp"
#include "enemy_wound_native.hpp"

namespace standalone::hit_visuals::native {
namespace fx=enemy_wound_surface;
namespace health=guest_combat;
namespace id=r15_audio::identity;
inline Verdict Stamp(Ptr base,Body body,Ptr actor,Ptr row,fx::Frame& frame,const fx::Pose& world,Id joint,const Skin& recipe,fx::Particle* issued=nullptr){
    using SetWorld=void(__fastcall*)(fx::Frame*,const native_join::Body*);
    alignas(16) native_join::Body pose{};
    std::copy(world.point.begin(),world.point.end(),pose.v.begin());std::copy(world.rotation.begin(),world.rotation.end(),pose.v.begin()+4);
    mask::Replay watched{actor,&frame,{body.entry,body.generation}};
    __try{
        reinterpret_cast<SetWorld>(base+0x133e9f0)(&frame,&pose);
        Id key{};fx::Pose placed{};
        if(!id::Read(reinterpret_cast<Ptr>(&frame)+8,key)||skin::Transform(base,key)!=row||!skin::OnModel(actor,row)||
           !fx::ReadPose(base,reinterpret_cast<Ptr>(&frame),placed)||fx::Distance2(world.point,placed.point)>.0001f||
           id::Resolve(body)!=actor)return {Decision::Refused,"attached mask placement could not be verified"};
        auto result=mask::Issue(base,actor,joint,recipe,watched);
        if(issued)*issued=watched.result;
        return result;
    }__except(NR_FREEZE_FILTER(130,EXCEPTION_EXECUTE_HANDLER)){return {Decision::Refused,"attached mask native result indeterminate"};}
}
inline Verdict Mask(Ptr actor,Body body,const Skin& recipe,fx::Particle* issued=nullptr){
    const Ptr base=fx::installed.load();
    if(!base||!fx::Loaded(base,recipe.group))return {Decision::Pending,"stock bullet mask resource unavailable"};
    const auto row=skin::JointRow(base,actor,recipe.joint);
    if(!row)return {Decision::Refused,"authored joint could not be resolved on recipient model"};
    fx::Frame frame{};fx::Pose anchor{};
    if(!skin::JointFrame(base,row,frame))return {Decision::Refused,"authored joint frame did not bind"};
    if(!fx::ReadPose(base,reinterpret_cast<Ptr>(&frame),anchor))return {Decision::Refused,"authored joint pose unreadable"};
    const auto world=fx::World(anchor,{recipe.point,recipe.rotation});
    return Stamp(base,body,actor,row,frame,world,recipe.joint,recipe,issued);
}
inline Verdict Show(Ptr actor,Body body,const Packet& p,Id now,Id epoch){
    const fx::candidate::Observing observed{p.key,body,p.localStart};
    if(p.part.kind==Kind::Candidate)return fx::candidate::Show(actor,body,p.part.candidate,epoch,now);
    return RenderComponent(p,[&](const auto& f){
        fx::Particle returned{};
        auto verdict=fx::Present(actor,f,true,&returned);
        if(verdict!=Decision::Pending){
            RecordEmitter({p.key,p.ordinal,f.group,0,returned.slot,0,0,returned.generation,
                f.kind==fx::Kind::Spray?"observer spray":"observer pooled stamp"},SampleLane::Observer);
        }
        return verdict;
    },
        [&](const auto& f){return enemy_wound_native::Present(actor,f,now,true);},
        [&](const Packet& hit){fx::Particle returned{};
            auto result=Mask(actor,body,hit.part.skin,&returned);
            if(result!=Decision::Pending)RecordEmitter({p.key,p.ordinal,hit.part.skin.group,0,returned.slot,0,0,returned.generation,"observer mask"},SampleLane::Observer);
            return result;});
}
inline float Hp(const enemy_wounds::Body& b){
    const auto actor=id::Resolve({b.handle,b.key.id,b.generation});const auto who=health::Identify(actor);
    Ptr component{};float hp{};
    return actor&&who.id==b.key.id&&who.handle.generation==b.generation&&
        health::ReadHealth(native_join::native::game,who,actor,0,component,hp)?hp:-1.f;
}
template<class Clock,class Resolve,class Submit>
inline void PresentOn(Channel& receiver,Id now,Clock clock,Resolve resolve,Submit submit){
    receiver.Drain(now,[&](const Packet& p,Id epoch)->Result{
        enemy_wounds::Header h{};h.scope=p.key.scope;h.target=p.key.target;h.seats=p.seats;h.host=p.key.host;
        enemy_wounds::Body b{};Ptr actor{};
        const auto current=[&]{const auto r=receiver.Current(clock());return epoch==r.generation&&enemy_wounds::Fits(h,r);};
        const auto bound=resolve(h,epoch,b,actor,current);
        if(bound!=Decision::Presented)return {bound,b.generation};
        Id look{};
        unsigned skeleton{};
        if(!p.part.Blood()){id::Read(actor+0x180,look);skeleton=r97_commands::ReceiverSkeleton(actor);}
        if(Family(enemy_animation::Family(actor))!=p.impact.family)return {{Decision::Refused,"local model family differs"},b.generation,-1,-1,look,skeleton};
        const enemy_wounds::Presenting scoped;
        limb_record::ScopedCapture watch{};
        auto result=Isolated(b.generation,[&]{return Hp(b);},[&]()->Verdict{
            if(!current())return {Decision::Refused,"visual room retired before submission"};
            const Body who{b.handle,b.key.id,b.generation};
            if(limb_record::enabled.load()){
                watch.Bind(limb_record::Contact(p.key.scope,p.key.target,!p.key.host,p.key.host,who,0,p.key.damage,
                    p.impact.weapon,p.impact.joint,unsigned(p.impact.family)),actor);
                watch.pending.point=limb_record::Point::VisualAfter;
            }
            return submit(actor,who,p,now,epoch);
        });
        if(watch.bound&&p.part.kind==Kind::Injury){
            const auto& f=std::get<0>(p.part.stock);
            watch.pending.Add({0,0,0,limb_record::Kind::PeerResult,p.key.damage,f.joint,f.effect,f.table,
                result.before,result.after,f.distance,f.severity,unsigned(p.part.kind),p.ordinal,f.changedRegions});
        }
        watch.End(result.verdict!=Decision::Pending);
        result.look=look;result.skeleton=skeleton;return result;
    });
}
inline void Present(void* context,Id now){
    PresentOn(channel,now,GetTickCount64,[&](const auto& h,Id epoch,auto& body,auto& actor,auto current){
        return enemy_wounds::ResolveVisual(context,h,epoch,now,body,actor,current);
    },Show);
}
}
