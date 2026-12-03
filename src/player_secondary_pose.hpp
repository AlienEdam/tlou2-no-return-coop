#pragma once
#include "player_pose_math.hpp"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace standalone::player_secondary {
using player_math::Matrix;
using player_math::Pose;
inline constexpr unsigned Model=1,World=2,ParentWorld=4;
struct Row {
    std::uint16_t index{};
    std::uint8_t flags{};
    Matrix model{};
    Pose relative{};
};
using Rows=std::vector<Row>;
inline bool ValidRelative(const Pose& p){
    return player_math::Unit(p.rotation)&&p.position[3]==1.f&&
        std::all_of(p.position.begin(),p.position.begin()+3,[](float v){return std::isfinite(v)&&std::abs(v)<=32.f;});
}
inline bool ValidRow(const Row& r){
    return (r.flags&(Model|World))&&r.flags<8&&(!(r.flags&ParentWorld)||(r.flags&World))&&(!(r.flags&Model)||player_math::ValidMatrix(r.model))&&
        (!(r.flags&World)||ValidRelative(r.relative));
}
inline Pose Relative(const Pose& parent,const Pose& child){
    const auto& q=parent.rotation;
    const player_math::Quaternion inv{-q[0],-q[1],-q[2],q[3]};
    auto delta=child.position;for(unsigned j=0;j<3;++j)delta[j]-=parent.position[j];
    return {player_math::Rotate(inv,delta),player_math::Multiply(inv,child.rotation)};
}
inline Pose WorldFrom(const Pose& parent,const Pose& relative){
    auto pos=player_math::Rotate(parent.rotation,relative.position);
    for(unsigned j=0;j<3;++j)pos[j]+=parent.position[j];
    return {pos,player_math::Multiply(parent.rotation,relative.rotation)};
}
// A receiver-only secondary row is local to its real core ancestor. Keep its
// attachment offset when the new owner core turns, including scale or shear.
inline bool Reanchor(const Matrix& previous,const Matrix& desired,const Matrix& child,Matrix& result){
    if(!player_math::ValidMatrix(previous)||!player_math::ValidMatrix(desired)||!player_math::ValidMatrix(child))return false;
    if(previous==desired){result=child;return true;}
    using Vec=std::array<double,3>;
    const auto column=[&](unsigned i)->Vec{return {previous[i],previous[i+1],previous[i+2]};};
    const auto cross=[](const Vec& a,const Vec& b)->Vec{return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};};
    const auto dot=[](const Vec& a,const Vec& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
    const auto x=column(0),y=column(4),z=column(8);
    const auto yz=cross(y,z),zx=cross(z,x),xy=cross(x,y);
    const double det=dot(x,yz);
    if(!std::isfinite(det)||std::abs(det)<.000001)return false;
    result=player_math::IdentityMatrix;
    for(unsigned c=0;c<4;++c){
        Vec v{};for(unsigned i=0;i<3;++i)v[i]=child[4*c+i]-(c==3?previous[12+i]:0.f);
        const Vec local{dot(v,yz)/det,dot(v,zx)/det,dot(v,xy)/det};
        for(unsigned i=0;i<3;++i)result[4*c+i]=static_cast<float>(desired[i]*local[0]+desired[4+i]*local[1]+
            desired[8+i]*local[2]+(c==3?desired[12+i]:0.f));
    }
    return player_math::ValidMatrix(result);
}
inline void Blend(const Rows& a,const Rows& b,float t,Rows& result){
    // A component materialized on only one draw follows the closer endpoint.
    // Shared components interpolate, including relative facial movement.
    result=t<.5f?a:b;
    const auto& other=t<.5f?b:a;
    std::size_t k{};
    for(auto& dst:result){
        while(k<other.size()&&other[k].index<dst.index)++k;
        if(k==other.size()||other[k].index!=dst.index)continue;
        const auto& x=t<.5f?dst:other[k];const auto& y=t<.5f?other[k]:dst;
        const auto common=x.flags&y.flags;
        if(common&Model){
            if(std::equal(x.model.begin(),x.model.begin()+12,y.model.begin())){
                for(unsigned j=12;j<15;++j)dst.model[j]=std::lerp(x.model[j],y.model[j],t);
            }else{
                Matrix model;if(player_math::BlendMatrix(x.model,y.model,t,model))dst.model=model;
            }
        }
        if((common&World)&&!((x.flags^y.flags)&ParentWorld))dst.relative=player_math::BlendPose(x.relative,y.relative,t);
    }
}
}
