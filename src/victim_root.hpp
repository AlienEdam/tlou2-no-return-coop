#pragma once
#include "player_pose_math.hpp"
#include "root_write.hpp"
#include "commands.hpp"
#include "pair_alignment.hpp"
#include "lib/enemy/pose_wire.hpp"
#include <windows.h>
#include <cstring>

namespace standalone::victim_root {
using Matrix=player_math::Matrix;
using GetJoint=void*(__fastcall*)(void*,unsigned);
struct Buffers {
    std::uintptr_t instance{},worldMask{};
    unsigned count{},core{};
    bool operator==(const Buffers&)const=default;
};
inline bool Spacing(const r97_roots::Pose& player,const r97_roots::Pose& victim,std::array<float,8>& out){
    r97_roots::Pose relative{};
    if(!pair_alignment::Relative(player,victim,relative))return false;
    const auto& p=relative.position;const auto& q=relative.rotation;
    out={p[0],p[1],p[2],q[0],q[1],q[2],q[3],0};
    return true;
}
inline bool Rebase(const Matrix& original,const r97_roots::Pose& native,const r97_roots::Pose& drawn,Matrix& result){
    if(!r97_commands::ValidRoot(native)||!r97_commands::ValidRoot(drawn)||!player_math::ValidMatrix(original,1000000.f))return false;
    for(unsigned i=0;i<12;++i)if(std::fabs(original[i])>32.f)return false;
    auto a=native.rotation,b=drawn.rotation;
    const auto unit=[](auto& q){float n{};for(float x:q)n+=x*x;n=std::sqrt(n);for(float& x:q)x/=n;};
    unit(a);unit(b);
    const auto turn=player_math::Multiply(b,{-a[0],-a[1],-a[2],a[3]});
    result=original;
    for(unsigned col=0;col<4;++col){
        player_math::Quaternion v{original[4*col],original[4*col+1],original[4*col+2],0};
        if(col==3)for(unsigned k=0;k<3;++k)v[k]-=native.position[k];
        const auto rotated=player_math::Rotate(turn,v);
        for(unsigned k=0;k<3;++k)result[4*col+k]=rotated[k]+(col==3?drawn.position[k]:0.f);
    }
    return player_math::ValidMatrix(result,1000000.f);
}
// Only the renderer's world-space root and derived world cache change. Model-space
// and local-space joints are the exact output of the r97 command interpreter.
template<unsigned MaxJoints=nr_enemy::pose::MaxJoints,class Current=decltype([]{return true;})>
inline bool Replace(const Buffers& b,const Matrix& expected,const Matrix& replacement,GetJoint solve,
                    Current current={},root_write::Writer writer=root_write::Writer::EnemyRig){
    if(!root_write::Pose(writer,player_math::UsableRigRoot(replacement),b.instance)||
       !root_write::Current(writer,current(),b.instance))return false;
    if(!b.instance||!b.worldMask||!solve||!b.count||!b.core||b.core>b.count||b.count>MaxJoints)return false;
    __try{
        auto* matrix=reinterpret_cast<Matrix*>(b.instance+0x40);
        if(*matrix!=expected)return false;
        auto* hot=reinterpret_cast<std::uint64_t*>(b.worldMask);
        std::array<std::uint64_t,(MaxJoints+63u)/64u> prior{};
        const auto bytes=((b.count+63u)/64u)*sizeof(std::uint64_t);
        std::memcpy(prior.data(),hot,bytes);
        if(!root_write::Current(writer,current(),b.instance))return false;
        *matrix=replacement;std::memset(hot,0,bytes);
        for(unsigned n=b.count;n;--n){
            const unsigned i=n-1;const auto bit=1ULL<<(i%64);
            if((i<b.core||(prior[i/64]&bit))&&!(hot[i/64]&bit)){
                solve(matrix,i);
                if(!root_write::Current(writer,current(),b.instance))return false;
                if(!(hot[i/64]&bit)){std::memset(hot,0,bytes);return false;}
            }
        }
        return *matrix==replacement;
    }__except(NR_FREEZE_FILTER(158, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
}
