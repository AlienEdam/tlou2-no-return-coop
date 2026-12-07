#pragma once
#include "enemy_wound_blood_fields.hpp"
#include <mutex>

namespace standalone::enemy_wound_surface {
using enemy_wound_blood::Fields;
using enemy_wound_blood::Kind;
using enemy_wound_blood::Quad;
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
struct Pose {Quad point{},rotation{};};
inline Quad Multiply(const Quad& a,const Quad& b){
    return {a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],
            a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3],a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]};
}
inline Quad Inverse(const Quad& q){
    float n{};for(float x:q)n+=x*x;
    return {-q[0]/n,-q[1]/n,-q[2]/n,q[3]/n};
}
inline Quad Rotate(const Quad& r,Quad point){
    const auto lane=point[3];point[3]=0;
    auto result=Multiply(Multiply(r,point),Inverse(r));result[3]=lane;return result;
}
inline Pose Relative(const Pose& root,Pose world){
    for(unsigned i=0;i<3;++i)world.point[i]-=root.point[i];
    auto r=Inverse(root.rotation);
    return {Rotate(r,world.point),Multiply(r,world.rotation)};
}
inline Pose World(const Pose& root,Pose relative){
    relative.point=Rotate(root.rotation,relative.point);
    for(unsigned i=0;i<3;++i)relative.point[i]+=root.point[i];
    relative.rotation=Multiply(root.rotation,relative.rotation);return relative;
}
inline float Distance2(const Quad& a,const Quad& b){
    float result{};for(unsigned i=0;i<3;++i){const auto d=a[i]-b[i];result+=d*d;}return result;
}
template<class ReadRoot> bool OutputPose(const Fields& f,ReadRoot readRoot,Pose& world){
    world={f.point,f.rotation};
    if(f.kind==Kind::Spray){
        Pose root{};if(!readRoot(root))return false;
        world=World(root,world);
    }
    return enemy_wound_blood::Bounded(world.point,100000.f)&&enemy_wound_blood::Rotation(world.rotation);
}
inline bool SameAppearance(const Fields& a,const Fields& b){
    if(a.kind!=b.kind||a.group!=b.group||a.mesh!=b.mesh||a.scale!=b.scale||a.material!=b.material||
       a.effectClass!=b.effectClass||a.noMesh!=b.noMesh||a.hasParams!=b.hasParams||a.hasFace!=b.hasFace||
       std::abs(a.amount-b.amount)>.0001f||Distance2(a.point,b.point)>.0025f)return false;
    const auto sameComponents=[](const Quad& x,const Quad& y){
        for(unsigned i=0;i<4;++i)if(std::abs(x[i]-y[i])>.002f)return false;
        return true;
    };
    if(!sameComponents(a.face,b.face))return false;
    for(unsigned i=0;i<a.parameter.size();++i)if(!sameComponents(a.parameter[i],b.parameter[i]))return false;
    float dot{},l{},r{};for(unsigned i=0;i<4;++i){dot+=a.rotation[i]*b.rotation[i];l+=a.rotation[i]*a.rotation[i];r+=b.rotation[i]*b.rotation[i];}
    return dot*dot>=.9924f*l*r;
}
struct alignas(16) Particle {Ptr slot{};unsigned generation{},padding{};};
template<class Identity> struct ActorKey {Identity body{};Id epoch{};bool operator==(const ActorKey&)const=default;};
template<class Identity> class Coverage {
    struct Entry {Identity actor{};Fields fields{};Id time{};Particle particle{};bool fromPeer{};};
    std::array<Entry,128> rows_{};unsigned next_{};
public:
    // One receipt covers at most one identical native output. Repeated pellets retain their count.
    void Add(Identity body,const Fields& f,bool fromPeer,Id now,Particle h={}){
        rows_[next_++%rows_.size()]={body,f,now,h,fromPeer};
    }
    bool Take(Identity body,const Fields& f,bool fromPeer,Id now,Particle& h){
        Entry* first{};
        for(auto& row:rows_)
            if(row.time&&now>=row.time&&now-row.time<=450&&row.fromPeer==fromPeer&&row.actor==body&&
               SameAppearance(row.fields,f)&&(!first||row.time<first->time))first=&row;
        if(!first)return false;
        h=first->particle;*first={};return true;
    }
};
// A native worker can still be submitting a matching output when the VM drains
// a packet. A reservation postpones that packet without locking either renderer.
template<class Key> class Submissions {
    struct Row {Key actor{};Fields fields{};Id ticket{};bool fromPeer{};};
    std::array<Row,64> rows_{};Id serial_{};
public:
    bool Busy(Key actor,const Fields& fields,bool fromPeer)const{
        for(const auto& row:rows_)
            if(row.ticket&&row.fromPeer==fromPeer&&row.actor==actor&&SameAppearance(row.fields,fields))return true;
        return false;
    }
    Id Start(Key actor,const Fields& fields,bool fromPeer){
        for(auto& row:rows_)if(!row.ticket){row={actor,fields,++serial_,fromPeer};return row.ticket;}
        return 0;
    }
    void Finish(Id ticket){
        if(ticket)for(auto& row:rows_)if(row.ticket==ticket){row={};return;}
    }
};
} // namespace standalone::enemy_wound_surface
