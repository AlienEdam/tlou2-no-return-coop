#pragma once
#include "segmented_wire.hpp"
#include "../native-owner-candidate-v37/pose_frame.hpp"

namespace nr_enemy::segmented::playback {
namespace fp=nr::fullpose;
// Native 0x21925c0 consumes three transposed matrix rows plus an independent
// four-lane scale vector. Preserve and interpolate that vector too (not padding).
inline fp::Matrix Matrix(const Row& row){
    auto m=fp::IdentityMatrix;for(unsigned r=0;r<3;++r)for(unsigned c=0;c<4;++c)m[c*4+r]=row[r*4+c];return m;
}
inline void Store(const fp::Matrix& m,Row& row){for(unsigned r=0;r<3;++r)for(unsigned c=0;c<4;++c)row[r*4+c]=m[c*4+r];}
struct Bone {fp::Affine value{};bool valid{};};
struct Prepared {Frame frame{};std::array<Bone,MaxRows> bones{};};
inline void Prepare(const Frame& frame,Prepared& out){
    out.frame=frame;
    for(unsigned s=0;s<frame.geometry.segments;++s)if(frame.mask&(1u<<s)){
        const auto& l=frame.geometry.layout[s];
        for(unsigned j=l[0];j<unsigned(l[0])+l[1];++j)out.bones[j].valid=fp::DecomposeAffine(Matrix(frame.rows[j]),out.bones[j].value);
    }
}
inline bool Compatible(const Frame& a,const Frame& b){
    float distance{};for(unsigned j=0;j<3;++j){const auto d=a.root.position[j]-b.root.position[j];distance+=d*d;}
    return a.key==b.key&&a.look==b.look&&a.archetype==b.archetype&&a.geometry==b.geometry&&a.mask==b.mask&&distance<2.25f;
}
inline void Blend(const Prepared& a,const Prepared& b,float t,Frame& out){
    out=a.frame;if(t<=0)return;if(t>=1){out=b.frame;return;}
    out.root=pose::BlendPose(a.frame.root,b.frame.root,t);
    for(unsigned j=0;j<out.geometry.core;++j){const auto& x=a.frame.locals[j];const auto& y=b.frame.locals[j];
        if(!pose::Unit(x.rotation)||!pose::Unit(y.rotation))continue;
        out.locals[j]={pose::Lerp4(x.scale,y.scale,t),pose::Nlerp(x.rotation,y.rotation,t),pose::Lerp4(x.position,y.position,t)};
    }
    for(unsigned s=0;s<out.geometry.segments;++s)if(out.mask&(1u<<s)){
        const auto& l=out.geometry.layout[s];for(unsigned j=l[0];j<unsigned(l[0])+l[1];++j){
            const auto& x=a.bones[j];const auto& y=b.bones[j];if(!x.valid||!y.valid)continue;
            auto value=x.value;value.rigid=nr::owner::BlendPose(x.value.rigid,y.value.rigid,t);
            for(unsigned k=0;k<6;++k)value.upper[k]=std::lerp(x.value.upper[k],y.value.upper[k],t);
            Store(fp::MatrixFromAffine(value),out.rows[j]);
            for(unsigned k=12;k<16;++k)out.rows[j][k]=std::lerp(a.frame.rows[j][k],b.frame.rows[j][k],t);
        }
    }
}
class Timeline {
    struct Sample {Prepared pose{};std::int64_t time{};Clock arrived{};};
    std::array<Sample,8> samples_{};unsigned count_{},next_{};
    struct Arrival {Clock at{};std::int64_t offset{};bool state{};};std::array<Arrival,32> arrivals_{};unsigned arrivalsNext_{};
    std::uint32_t lastSequence_{},lastCapture_{};std::int64_t captured_{},target_{};
    double lag_{};std::int64_t desired_{};Clock evaluated_{};bool planned_{};
    Sample& At(unsigned i){return samples_[(next_+samples_.size()-count_+i)%samples_.size()];}
public:
    std::uint64_t interpolated{},held{},boundaries{},resets{};unsigned bufferMs{};
    void Reset(){count_=next_=arrivalsNext_=0;lastSequence_=lastCapture_=0;captured_=target_=desired_=0;lag_=0;evaluated_=0;planned_=false;arrivals_={};}
    bool Push(const Prepared& pose,Clock now,std::uint64_t presentationUs=0){
        if(!presentationUs)presentationUs=now*1000;
        const auto& f=pose.frame;if(lastSequence_&&f.sequence<=lastSequence_)return false;
        const auto step=static_cast<std::int32_t>(f.capturedUs-lastCapture_);
        if(count_&&(step<=0||step>2000000||At(count_-1).pose.frame.key!=f.key||At(count_-1).pose.frame.geometry!=f.geometry)){
            Reset();++resets;}
        captured_=count_?captured_+step:static_cast<std::int64_t>(f.capturedUs)+(1LL<<32);
        lastCapture_=f.capturedUs;lastSequence_=f.sequence;
        auto& sample=samples_[next_];sample.pose=pose;sample.time=captured_;sample.arrived=now;
        next_=(next_+1)%static_cast<unsigned>(samples_.size());count_=(std::min)(count_+1,static_cast<unsigned>(samples_.size()));
        // r6: state-only and full frames travel very differently; size the buffer from the same kind only.
        const bool state=f.stateOnly;
        arrivals_[arrivalsNext_++%arrivals_.size()]={now,static_cast<std::int64_t>(presentationUs)-captured_,state};
        std::int64_t fastest=INT64_MAX;for(const auto& a:arrivals_)if(a.at&&a.state==state&&now>=a.at&&now-a.at<=2000)fastest=(std::min)(fastest,a.offset);
        std::array<std::int64_t,32> jitter{};unsigned n{};
        for(const auto& a:arrivals_)if(a.at&&a.state==state&&now>=a.at&&now-a.at<=2000&&a.offset-fastest<=200000)jitter[n++]=a.offset-fastest;
        if(!n)return true;std::sort(jitter.begin(),jitter.begin()+n);
        const auto frameUs=count_>1?std::clamp<std::int64_t>(step,33333,150000):50000;
        bufferMs=static_cast<unsigned>(std::clamp<std::int64_t>(frameUs*3/2+jitter[(n-1)*9/10]+8000,state?50000:80000,state?120000:250000)/1000);
        desired_=fastest+bufferMs*1000;if(!planned_){lag_=static_cast<double>(desired_);planned_=true;}
        return true;
    }
    bool Evaluate(Clock now,Frame& out,Clock& received,std::uint64_t presentationUs=0){
        if(!presentationUs)presentationUs=now*1000;
        if(!count_)return false;auto& latest=At(count_-1);
        if(now<latest.arrived||now-latest.arrived>HoldMs)return false;
        if(evaluated_&&presentationUs>evaluated_){const auto amount=static_cast<double>(presentationUs-evaluated_)*.05;
            lag_+=std::clamp(static_cast<double>(desired_)-lag_,-amount,amount);}
        evaluated_=presentationUs;target_=(std::max)(target_,static_cast<std::int64_t>(presentationUs)-static_cast<std::int64_t>(std::llround(lag_)));
        unsigned i{};while(i+1<count_&&At(i+1).time<=target_)++i;
        const auto& a=At(i);out=a.pose.frame;received=a.arrived;
        if(target_<=a.time||i+1==count_){++held;return true;}
        const auto& b=At(i+1);if(b.time-a.time>300000||!Compatible(a.pose.frame,b.pose.frame)){++boundaries;++held;return true;}
        const auto t=static_cast<float>(target_-a.time)/static_cast<float>(b.time-a.time);
        Blend(a.pose,b.pose,t,out);++interpolated;return true;
    }
};
}
