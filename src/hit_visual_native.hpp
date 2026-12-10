#pragma once
#include "enemy_wound_bindings.hpp"
#include "enemy_wound_native.hpp"

namespace standalone::hit_visuals::native {
namespace fx=enemy_wound_surface;
namespace health=guest_combat;
namespace id=r15_audio::identity;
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
inline Verdict Mask(Ptr actor,Body body,const Skin& recipe){
    const Ptr base=fx::installed.load();
    if(!base||!fx::Loaded(base,recipe.group))return {Decision::Pending,"stock bullet mask resource unavailable"};
    const auto row=skin::JointRow(base,actor,recipe.joint);
    if(!row)return {Decision::Refused,"authored joint could not be resolved on recipient model"};
    fx::Frame frame{};fx::Pose anchor{};
    if(!skin::JointFrame(base,row,frame))return {Decision::Refused,"authored joint frame did not bind"};
    if(!fx::ReadPose(base,reinterpret_cast<Ptr>(&frame),anchor))return {Decision::Refused,"authored joint pose unreadable"};
    const auto world=fx::World(anchor,{recipe.point,recipe.rotation});
    return Stamp(base,body,actor,row,frame,world,recipe.joint,recipe);
}
struct EmitterSample {
    Key key{};
    unsigned ordinal{};
    Id group{},frame{};
    fx::Particle handle{};
    int next{-1},fourth{-1};
};
inline std::mutex sampleMutex;
inline std::array<EmitterSample,256> samples{};
inline Id totalSamples{};
inline void SampleFrame(Id frame){
    std::lock_guard lock(sampleMutex);
    for(auto& s:samples){
        if(!s.group||frame<=s.frame||frame-s.frame>4)continue;
        auto* alive=frame-s.frame==1?&s.next:frame-s.frame==4?&s.fourth:nullptr;
        if(alive&&*alive<0)*alive=fx::LiveParticle(s.handle,s.group)?1:0;
    }
}
inline std::string EmitterStatus(){
    std::ostringstream o;
    std::lock_guard lock(sampleMutex);
    o<<"{\"total\":"<<totalSamples<<",\"rows\":[";
    bool comma=false;
    for(const auto& s:samples){
        if(!s.group)continue;
        const auto& k=s.key;
        if(comma)o<<',';
        comma=true;
        o<<"{\"hostBoot\":"<<k.scope.hostBoot<<",\"guestBoot\":"<<k.scope.guestBoot<<",\"run\":"<<k.scope.run
         <<",\"encounter\":"<<k.scope.encounter<<",\"hostShot\":"<<(k.host?"true":"false")
         <<",\"spawner\":"<<k.target.spawner<<",\"occurrence\":"<<k.target.occurrence
         <<",\"hostEnemy\":"<<k.target.hostId<<",\"guestEnemy\":"<<k.target.guestId<<",\"ownerGeneration\":"<<k.generation
         <<",\"damageSerial\":"<<k.damage<<",\"child\":"<<k.child<<",\"ordinal\":"<<s.ordinal
         <<",\"resource\":"<<s.group<<",\"frame\":"<<s.frame<<",\"slot\":"<<s.handle.slot
         <<",\"generation\":"<<s.handle.generation<<",\"aliveNext\":"<<s.next<<",\"aliveFourth\":"<<s.fourth<<'}';
    }
    o<<"]}";
    return o.str();
}
inline Verdict Show(Ptr actor,Body body,const Packet& p,Id now,Id frame){
    return RenderComponent(p,[&](const auto& f){
        fx::Particle returned{};
        auto verdict=fx::Present(actor,f,true,&returned);
        if(f.kind==fx::Kind::Spray&&verdict!=Decision::Pending){
            std::lock_guard lock(sampleMutex);
            samples[totalSamples++%samples.size()]={p.key,p.ordinal,f.group,frame,returned};
        }
        return verdict;
    },
        [&](const auto& f){return enemy_wound_native::Present(actor,f,now,true);},
        [&](const Packet& hit){return Mask(actor,body,hit.part.skin);});
}
inline float Hp(const enemy_wounds::Body& b){
    const auto actor=id::Resolve({b.handle,b.key.id,b.generation});const auto who=health::Identify(actor);
    Ptr component{};float hp{};
    return actor&&who.id==b.key.id&&who.handle.generation==b.generation&&
        health::ReadHealth(native_join::native::game,who,actor,0,component,hp)?hp:-1.f;
}
inline void Present(void* context,Id now,Id frame){
    channel.Drain(now,[&](const Packet& p,Id epoch)->Result{
        enemy_wounds::Header h{};h.scope=p.key.scope;h.target=p.key.target;h.seats=p.seats;h.host=p.key.host;
        enemy_wounds::Body b{};Ptr actor{};
        const auto current=[&]{const auto r=channel.Current(GetTickCount64());return epoch==r.generation&&enemy_wounds::Fits(h,r);};
        const auto bound=enemy_wounds::ResolveVisual(context,h,epoch,now,b,actor,current);
        if(bound!=Decision::Presented)return {bound,b.generation};
        Id look{};
        unsigned skeleton{};
        if(!p.part.Blood()){id::Read(actor+0x180,look);skeleton=r97_commands::ReceiverSkeleton(actor);}
        if(Family(enemy_animation::Family(actor))!=p.impact.family)return {{Decision::Refused,"local model family differs"},b.generation,-1,-1,look,skeleton};
        const enemy_wounds::Presenting scoped;
        auto result=Isolated(b.generation,[&]{return Hp(b);},[&]()->Verdict{
            if(!current())return {Decision::Refused,"visual room retired before submission"};
            return Show(actor,{b.handle,b.key.id,b.generation},p,now,frame);
        });
        result.look=look;result.skeleton=skeleton;return result;
    });
}
}
