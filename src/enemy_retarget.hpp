#pragma once
#include "world-sync/native-enemy-candidate-v15/pose_wire.hpp"

namespace standalone::enemy_retarget {
namespace pose=nr_enemy::pose;
using Vec=std::array<float,3>;
using Position=std::array<float,4>;
constexpr std::uint64_t RootBit=std::uint64_t{1}<<63;
inline Vec XYZ(const Position& p){return {p[0],p[1],p[2]};}
inline Vec Sub(const Vec& a,const Vec& b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
inline Vec Add(const Vec& a,const Vec& b){return {a[0]+b[0],a[1]+b[1],a[2]+b[2]};}
inline Vec Scale(const Vec& v,float s){return {s*v[0],s*v[1],s*v[2]};}
inline float Dot(const Vec& a,const Vec& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline Vec Cross(const Vec& a,const Vec& b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
inline bool Close(const Vec& a,const Vec& b){const auto d=Sub(a,b);return Dot(d,d)<=1.e-8f;}
inline bool Finite(const Vec& v){return std::all_of(v.begin(),v.end(),[](float x){return std::isfinite(x)&&std::fabs(x)<=64.f;});}
inline bool Direction(const Vec& v,Vec& unit,float& length){
    const auto square=Dot(v,v);if(!(square>=.002f*.002f&&square<=3.f*3.f))return false;
    length=std::sqrt(square);unit=Scale(v,1.f/length);return true;
}
struct Joint {
    Vec donor{},receiver{},last{};bool calibrated{},written{};
    bool Seed(const Vec& source,const Vec& local){
        // Do not use yesterday's replicated offset as a new native reference.
        if(written&&Close(local,last)&&!Close(local,receiver))return false;
        donor=source;receiver=local;calibrated=true;return true;
    }
    bool Apply(const Position& source,Position& local,bool root){
        const auto host=XYZ(source),guest=XYZ(local);if(!Finite(host)||!Finite(guest))return false;
        if(!calibrated&&!Seed(host,guest))return false;
        Vec wanted{};
        if(root){
            // The unique parentless core joint has no parent-to-child bone length.
            // Transfer displacement from the first paired observation, not the
            // donor's absolute origin. A clip/teleport jump re-arms calibration.
            const auto delta=Sub(host,donor);
            if(Dot(delta,delta)>2.25f){calibrated=false;return false;}
            wanted=Add(receiver,delta);
        }else{
            Vec initial{},current{},reference{},unused{};float sourceLength{},currentLength{},referenceLength{},localLength{};
            if(!Direction(donor,initial,sourceLength)||!Direction(host,current,currentLength)||
               !Direction(receiver,reference,referenceLength)||!Direction(guest,unused,localLength))return false;
            // Different bind axes cannot be inferred from a live action. Only
            // transfer angular change from compatible, measured local offsets.
            if(Dot(initial,reference)<.94f||sourceLength>2*referenceLength||referenceLength>2*sourceLength||
               currentLength>2*sourceLength||sourceLength>2*currentLength)return false;
            const float cosine=(std::clamp)(Dot(initial,current),-1.f,1.f);if(cosine<.5f)return false;
            const auto axis=Cross(initial,current);
            const auto rotated=Add(Add(reference,Cross(axis,reference)),Scale(Cross(axis,Cross(axis,reference)),1.f/(1.f+cosine)));
            const auto norm=Dot(rotated,rotated);if(!(norm>.99f&&norm<1.01f))return false;
            wanted=Scale(rotated,localLength/std::sqrt(norm));
        }
        if(!Finite(wanted))return false;
        for(unsigned k=0;k<3;++k)local[k]=wanted[k];last=wanted;written=true;return true;
    }
};
struct Motion {
    std::array<Joint,pose::MaxJoints> joints{};bool running{};
    void Suspend(){running=false;}
    void Start(){if(running)return;for(auto& joint:joints)joint.calibrated=false;running=true;}
};
}
