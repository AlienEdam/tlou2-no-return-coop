#pragma once
#include "enemy_wound_bindings.hpp"
#include "enemy_wound_native.hpp"
#include "encounter_spawn_native.hpp"

namespace standalone::hit_visuals::native {
namespace fx=enemy_wound_surface;
namespace health=guest_combat;
namespace id=r15_audio::identity;
namespace physics=enemy_ping_hud;
struct Projection {Key key;unsigned ordinal;Body body;physics::CastTicket ray;fx::Pose root;Id at;};
inline std::vector<Projection> projections; // Owned by the script-frame presenter.
inline Verdict ProjectJoint(void* vm,const Packet& p,Body body,const fx::Pose& root,Id now,Id& joint,fx::Quad& contact){
    std::erase_if(projections,[&](const Projection& r){return r.key.scope!=p.key.scope||now-r.at>=enemy_wounds::LifetimeMs;});
    const auto ray=fx::Rotate(root.rotation,{p.impact.ray[0],p.impact.ray[1],p.impact.ray[2],0});
    auto it=std::find_if(projections.begin(),projections.end(),[&](const Projection& r){return r.key==p.key&&r.ordinal==p.ordinal;});
    encounter_spawn::Game game(vm);
    if(it==projections.end()){
        if(projections.size()>=enemy_wounds::Capacity)return {Decision::Pending,"skin projection queue full"};
        encounter_spawn::Point start{},end{};
        start={contact[0]-.28f*ray[0],contact[1]-.28f*ray[1],contact[2]-.28f*ray[2]};
        end={contact[0]+.28f*ray[0],contact[1]+.28f*ray[1],contact[2]+.28f*ray[2]};
        physics::CastTicket ticket{};
        if(!game.CastGround(start,end,0,ticket))return {Decision::Pending,"skin projection ray unavailable"};
        projections.push_back({p.key,p.ordinal,body,ticket,root,now});
        return {Decision::Pending,"awaiting local skin projection"};
    }
    const auto probe=*it;
    float fraction{};Id entity{};
    const auto phase=game.GroundHit(probe.ray,fraction,entity);
    if(phase==physics::PhysicsPhase::Waiting)return {Decision::Pending,"awaiting local skin projection"};
    projections.erase(it);
    if(body!=probe.body||id::Resolve(body)==0||phase!=physics::PhysicsPhase::Previous||entity!=body.id||
       std::abs((fraction-.5f)*.56f)>.22f)return {Decision::Refused,"measured ray missed the original model"};
    const fx::Pose original=fx::World(probe.root,{{p.impact.point[0],p.impact.point[1],p.impact.point[2],1},Facing(p.impact.ray)});
    if(fx::Distance2(original.point,contact)>.0025f)return {Decision::Refused,"model moved during skin projection"};
    alignas(16) Id out[2]{};const Id ticket=probe.ray.number;
    const auto fn=reinterpret_cast<nr_enemy::Native>(native_join::native::game+0x20482f0);
    if(!nr_enemy::GuardedNative(fn,out,1,&ticket,vm)||!out[0])return {Decision::Refused,"projection has no skinned joint"};
    joint=out[0];
    const auto fromRay=fx::Rotate(probe.root.rotation,{p.impact.ray[0],p.impact.ray[1],p.impact.ray[2],0});
    for(unsigned n=0;n<3;++n)contact[n]=original.point[n]+(fraction-.5f)*.56f*fromRay[n];
    return Decision::Presented;
}
inline Verdict Stamp(Ptr base,Body body,Ptr actor,Ptr row,fx::Frame& frame,const fx::Pose& world,Id joint,const Skin& recipe){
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
        return mask::Issue(base,actor,joint,recipe,watched);
    }__except(NR_FREEZE_FILTER(130,EXCEPTION_EXECUTE_HANDLER)){return {Decision::Refused,"attached mask native result indeterminate"};}
}
inline Verdict Mask(void* vm,Ptr actor,Body body,const Packet& p,Id now){
    const Ptr base=fx::installed.load();Id joint=p.impact.joint;
    if(!base||!fx::Loaded(base,BulletMask))return {Decision::Pending,"stock bullet mask resource unavailable"};
    fx::Pose world{},root{};
    if(p.part.kind==Kind::Skin){joint=p.part.skin.joint;}
    else{
        if(!p.impact.located)return {Decision::Refused,"missing measured mask geometry"};
        if(!fx::ReadPose(base,actor+0x100,root))return {Decision::Pending,"mask target pose unavailable"};
        world=fx::World(root,{{p.impact.point[0],p.impact.point[1],p.impact.point[2],1},Facing(p.impact.ray)});
        if(!joint||!skin::JointRow(base,actor,joint)){
            auto projected=ProjectJoint(vm,p,body,root,now,joint,world.point);if(projected!=Decision::Presented)return projected;
        }
    }
    const auto row=skin::JointRow(base,actor,joint);
    fx::Frame frame{};fx::Pose anchor{};
    if(!row||!skin::JointFrame(base,row,frame)||!fx::ReadPose(base,reinterpret_cast<Ptr>(&frame),anchor))
        return {Decision::Refused,"model has no verified skin attachment for this joint"};
    if(p.part.kind==Kind::Skin)world=fx::World(anchor,{p.part.skin.point,p.part.skin.rotation});
    return Stamp(base,body,actor,row,frame,world,joint,p.part.skin);
}
inline Verdict Show(void* vm,Ptr actor,Body body,const Packet& p,Id now){
    return RenderComponent(p,[&](const auto& f){return fx::Present(actor,f,true);},
        [&](const auto& f){return enemy_wound_native::Present(actor,f,now,true);},
        [&](const Packet& hit){return Mask(vm,actor,body,hit,now);});
}
inline float Hp(const enemy_wounds::Body& b){
    const auto actor=id::Resolve({b.handle,b.key.id,b.generation});const auto who=health::Identify(actor);
    Ptr component{};float hp{};
    return actor&&who.id==b.key.id&&who.handle.generation==b.generation&&
        health::ReadHealth(native_join::native::game,who,actor,0,component,hp)?hp:-1.f;
}
inline void Present(void* context,Id now){
    channel.Drain(now,[&](const Packet& p,Id epoch)->Result{
        enemy_wounds::Header h{};h.scope=p.key.scope;h.target=p.key.target;h.seats=p.seats;h.host=p.key.host;
        enemy_wounds::Body b{};Ptr actor{};
        const auto current=[&]{const auto r=channel.Current(GetTickCount64());return epoch==r.generation&&enemy_wounds::Fits(h,r);};
        const auto bound=enemy_wounds::ResolveVisual(context,h,epoch,now,b,actor,current);
        if(bound!=Decision::Presented)return {bound,b.generation};
        if(Family(enemy_animation::Family(actor))!=p.impact.family)return {{Decision::Refused,"local model family differs"},b.generation};
        const enemy_wounds::Presenting scoped;
        return Isolated(b.generation,[&]{return Hp(b);},[&]()->Verdict{
            if(!current())return {Decision::Refused,"visual room retired before submission"};
            return Show(context,actor,{b.handle,b.key.id,b.generation},p,now);
        });
    });
}
}
