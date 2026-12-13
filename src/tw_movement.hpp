// SPDX-License-Identifier: GPL-3.0-only
// Player movement from Twelve Weeks 461f22bc9aca88eb16309c7da2a91f1b9a1687d0.
// Port of the default winmm receiver and tools/ext/netsmooth.c. The timeline
// consumes the state and animation channels separately, just as the reference does.
#pragma once
#include "root_write.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <mutex>

namespace standalone::tw_movement {
using V3=std::array<float,3>;
using Q4=std::array<float,4>;
using Vectors=std::array<float,20>;
struct Locator {
    V3 position{};
    Q4 rotation{0,0,0,1};
};
struct Display {
    Locator locator{};
    Vectors vectors{};
    double timeMs{},delayMs{};
    float animationTargetMs{};
    uint32_t sourceSeq{},upperSeq{};
    float fraction{};
    bool locatorValid{},buffered{},vectorsValid{},vectorsInterpolated{},animationTargetValid{},sourceInterpolated{};
};
struct Options {
    double fixedDelayMs{},predictionFactor{0.5},maxPredictionMs{60.0};
    bool smoothing{true},rebase{true},dequantize{true},pacedAnimation{};
};

inline double NowMs(){
    return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

namespace detail {
inline int32_t Step(uint32_t a,uint32_t b){return static_cast<int32_t>(a-b);}
template<size_t N> inline bool Finite(const std::array<float,N>& v) {
    return std::all_of(v.begin(),v.end(),[](float x){return std::isfinite(x)&&std::abs(x)<=1.e6f;});
}
inline float Dot(const Q4& a,const Q4& b){
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]+a[3]*b[3];
}
inline void Normalize(Q4& q){
    const float n=std::sqrt(Dot(q,q));
    if(n>1.e-6f)for(auto& x:q)x/=n;
}
inline Q4 Slerp(const Q4& a,Q4 b,float f){
    float dot=Dot(a,b);
    if(dot<0){for(auto& x:b)x=-x;dot=-dot;}
    float wa=1.f-f,wb=f;
    if(dot<.9995f){
        const float angle=std::acos(dot),sine=std::sin(angle);
        wa=std::sin((1.f-f)*angle)/sine;
        wb=std::sin(f*angle)/sine;
    }
    Q4 out{};
    for(unsigned i=0;i<4;++i)out[i]=wa*a[i]+wb*b[i];
    Normalize(out);
    return out;
}
inline float Length(const V3& v){return std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);}
inline void LimitSpeed(V3& v){
    const float length=Length(v);
    if(length>.010f)for(auto& x:v)x*=.010f/length;
}
inline bool StockSane(const Locator& p){
    const float norm=Dot(p.rotation,p.rotation);
    return std::all_of(p.position.begin(),p.position.end(),[](float x){return x>-1.e6f&&x<1.e6f;})&&
           norm>.81f&&norm<1.21f;
}

// ns_rebase uses the receiver's decoded animation-ring occupancy to distinguish a
// clock change from a lone packet from an earlier boot. Unsigned subtraction also
// handles the sender's 32-bit millisecond counter rolling over.
struct Rebase {
    uint32_t base{},lastRaw{},candidate{};
    unsigned candidateCount{};
    bool based{},haveLast{};
    uint32_t Stamp(uint32_t raw,bool ringEmpty,bool& changed,bool& clearRing){
        int32_t relative=Step(raw,base);
        bool change=false;
        if(based&&haveLast){
            const int32_t d=Step(raw,lastRaw);
            if(d < -2000){
                const int32_t spread=Step(raw,candidate);
                candidateCount=candidateCount&&spread > -1000&&spread<1000?candidateCount+1:1;
                candidate=raw;
                if(candidateCount<3&&!ringEmpty)return 0;
                change=true;
            }else{
                candidateCount=0;
                change=relative>(1<<24)&&d>60000;
            }
        }
        if(!based||change||((relative<0||relative>(1<<24))&&ringEmpty)){
            clearRing=change&&!ringEmpty;
            base=raw-1000u;based=true;candidateCount=0;lastRaw=raw;haveLast=true;
            changed=true;relative=1000;
        }
        if(!haveLast||Step(raw,lastRaw)>0){lastRaw=raw;haveLast=true;}
        return relative<0?0u:static_cast<uint32_t>(relative);
    }
};

struct Dequantizer {
    static constexpr unsigned Capacity=24;
    std::array<uint32_t,Capacity> sequences{};
    std::array<double,Capacity> times{};
    uint32_t n{},lastOut{};
    bool haveOut{},quantized{};
    uint32_t Stamp(uint32_t seq,uint32_t time){
        if(n){
            const unsigned last=(n-1)%Capacity;
            const int32_t ds=Step(seq,sequences[last]);
            const double dt=time-times[last];
            if(ds<=0&&ds>-1000)return time;
            if(ds>=1000||dt<0||dt>5000){n=0;haveOut=false;quantized=false;}
        }
        sequences[n%Capacity]=seq;times[n%Capacity]=time;++n;
        const unsigned count=(std::min)(n,Capacity);
        if(count<12)return time;
        const uint32_t first=n-count;
        const double t0=times[first%Capacity];
        const uint32_t s0=sequences[first%Capacity];
        unsigned onGrid=0;
        for(unsigned k=0;k<count;++k){
            const double x=(times[(first+k)%Capacity]-t0)/15.625;
            if(std::abs(x-std::floor(x+.5))<.09)++onGrid;
        }
        if(onGrid*10<count*(quantized?6u:9u)){quantized=false;return time;}
        quantized=true;
        double sx=0,sy=0,sxx=0,sxy=0;
        for(unsigned k=0;k<count;++k){
            const auto i=(first+k)%Capacity;
            const double x=static_cast<double>(Step(sequences[i],s0)),y=times[i]-t0;
            sx+=x;sy+=y;sxx+=x*x;sxy+=x*y;
        }
        const double den=count*sxx-sx*sx;
        if(den<1.e-6)return time;
        const double slope=(count*sxy-sx*sy)/den,intercept=(sy-slope*sx)/count;
        if(slope<3||slope>150)return time;
        const double fitted=t0+intercept+slope*static_cast<double>(Step(seq,s0))+15.625*.5;
        auto out=static_cast<uint32_t>(fitted+.5);
        if(haveOut&&Step(out,lastOut)<=0)out=lastOut+1;
        haveOut=true;lastOut=out;return out;
    }
};

// The stock net player updates these fields even before its extension's buffer
// is ready. Its previous position, newest quaternion and actual render timer
// are used for the 100-ms transition into buffered movement.
struct StockPlayer {
    Locator previous{{},{0,0,0,0}},current{{},{0,0,0,0}};
    Vectors vectors{};
    uint32_t sequence{};
    float duration{.033f},timer{},lastArrivalSec{};
    bool hasState{},hasVectors{};
    bool Push(uint32_t seq,const Locator& value,const Vectors* roots,double arrival){
        const int32_t delta=Step(seq,sequence);
        if(hasState&&delta<=0&&delta>-1024)return false;
        const float seconds=static_cast<float>(arrival*.001);
        const bool restarted=hasState&&delta<=-1024;
        previous=restarted?value:current;
        if(!restarted&&lastArrivalSec>0.f){
            const float measured=std::clamp(seconds-lastArrivalSec,.008f,.2f);
            duration=duration*.8f+measured*.2f;
        }
        sequence=seq;current=value;lastArrivalSec=seconds;timer=0;hasState=true;
        hasVectors=roots&&Finite(*roots);
        if(hasVectors)vectors=*roots;
        return true;
    }
    bool Place(Locator& output,Locator& extensionBase)const{
        if(!StockSane(previous)||!StockSane(current))return false;
        const float alpha=(std::min)(.7f,duration>0.f?timer/duration:1.f);
        output=extensionBase=current;
        for(unsigned i=0;i<3;++i){
            const float p=current.position[i],delta=p-previous.position[i];
            output.position[i]=p+((p+delta)-p)*alpha;
            extensionBase.position[i]=p+alpha*delta;
        }
        return true;
    }
};

struct Sample {
    uint32_t seq{};
    Locator root{};
    Vectors vectors{};
    double time{};
    unsigned timeQuality{}; // 0: untimed, 1: estimated, 2: same-sequence animation
    bool teleported{},hasVectors{};
};
struct ClockBucket {int64_t id{};double maximum{};bool present{};};
struct Stream {
    static constexpr uint32_t Capacity=64,Anchors=32;
    struct Anchor {uint32_t seq{};double time{};};
    std::array<Sample,Capacity> samples{};
    std::array<Anchor,Anchors> anchors{};
    uint32_t n{},nAnchors{},anchorSeq{};
    double anchorTime{},senderFrame{16.7},stateSpacing{},pace{},offset{},jitterPeak{},lastJitter{},loss{};
    bool hasAnchor{},synced{};
    std::array<ClockBucket,8> buckets{};
    double play{},lastFrame{},averageFrame{16.7},delay{},stableDelay{},lastOutput{};
    bool playValid{},outputValid{},extrapolated{},buffered{};
    V3 output{},velocity{},error{};
    Q4 outRotation{},holdRotation{};
    float holdBlend{},transition{};
    void Reset(){*this=Stream{};}
    void State(uint32_t seq,const Locator& value,const Vectors* roots,double arrival){
        Sample* prior=n?&samples[(n-1)%Capacity]:nullptr;
        if(prior&&Step(seq,prior->seq)<=0){Reset();prior=nullptr;}
        auto& sample=samples[n%Capacity];sample={};
        sample.seq=seq;sample.root=value;Normalize(sample.root.rotation);
        sample.hasVectors=roots&&Finite(*roots);
        if(sample.hasVectors)sample.vectors=*roots;
        if(prior){
            const double gap=Step(seq,prior->seq)*senderFrame;
            if(gap<120)stateSpacing=stateSpacing>0?stateSpacing+(gap-stateSpacing)*.05:gap;
            float threshold=4.f;
            if(gap>250){
                const float grown=2.f+.008f*static_cast<float>((std::min)(gap,1500.));
                threshold=(std::max)(threshold,grown);
            }
            const auto& p=prior->root.position;const auto& q=value.position;
            const float x=q[0]-p[0],y=q[1]-p[1],z=q[2]-p[2];
            sample.teleported=x*x+y*y+z*z>threshold*threshold;
        }
        for(uint32_t i=0;i<Anchors&&i<nAnchors;++i){
            if(anchors[i].seq==seq){sample.time=anchors[i].time;sample.timeQuality=2;break;}
        }
        if(!sample.timeQuality){
            double t=synced?arrival+offset:-1.;
            const double d=Step(seq,anchorSeq)*senderFrame;
            if(hasAnchor&&d>-500&&d<500)t=anchorTime+d;
            if(t>=0.){sample.time=t;sample.timeQuality=1;}
        }
        if(sample.timeQuality&&prior&&prior->timeQuality&&sample.time<=prior->time)sample.time=prior->time+.5;
        ++n;
    }
    void Animation(uint32_t seq,double time,double arrival,bool paced){
        const int32_t delta=Step(seq,anchorSeq);
        if(hasAnchor&&delta<=0&&delta>-1000)return;
        if(hasAnchor&&delta>=1&&delta<=1000){
            int gaps=delta-1;
            if(paced){
                const double step=static_cast<double>(gaps)+1.,average=(std::max)(pace,1.);
                gaps=step>1.5*average?static_cast<int>(step-static_cast<double>(static_cast<int>(average+.5))):0;
                pace=average+((std::min)(step,8.)-average)*.05;
            }
            loss+=(static_cast<double>(gaps)/static_cast<double>(gaps+1)-loss)*.02;
        }
        if(hasAnchor&&delta){
            const double interval=(time-anchorTime)/static_cast<double>(delta);
            if(interval>3&&interval<150)senderFrame+=(interval-senderFrame)*.05;
        }
        if(hasAnchor&&(time-anchorTime>60000.||time<anchorTime))Reset();
        hasAnchor=true;anchorSeq=seq;anchorTime=time;
        anchors[nAnchors++%Anchors]={seq,time};

        const double observed=time-arrival;
        const auto id=static_cast<int64_t>(arrival/500.);
        auto& bucket=buckets[static_cast<size_t>(id&7)];
        if(!bucket.present||bucket.id!=id)bucket={id,observed,true};
        else bucket.maximum=(std::max)(bucket.maximum,observed);
        offset=-1.e300;
        for(const auto& b:buckets)if(b.present&&id-b.id<8)offset=(std::max)(offset,b.maximum);
        const double jitter=offset-observed;
        if(!synced){synced=true;jitterPeak=8.;}
        const double elapsed=std::clamp(lastJitter>0.?arrival-lastJitter:10.,0.,500.);
        lastJitter=arrival;
        if(jitter>jitterPeak)jitterPeak+=(jitter-jitterPeak)*.3;
        else jitterPeak-=(jitterPeak-jitter)*(1.-std::exp(-elapsed/2000.));

        int found=-1;
        for(uint32_t k=0;k<24&&k<n;++k){
            auto& sample=samples[(n-1-k)%Capacity];
            if(sample.seq==seq){sample.time=time;sample.timeQuality=2;found=static_cast<int>(k);break;}
            if(Step(sample.seq,seq)<0)break;
        }
        for(int k=found-1;k>=0;--k){
            auto& sample=samples[(n-1-static_cast<uint32_t>(k))%Capacity];
            if(sample.timeQuality!=2){sample.time=time+Step(sample.seq,seq)*senderFrame;sample.timeQuality=1;}
        }
    }

    const Sample* Velocity(uint32_t top,V3& result) const {
        result={};
        const auto& newest=samples[top%Capacity];
        if(!newest.timeQuality||newest.teleported)return nullptr;
        const auto first=n>Capacity?n-Capacity:0;
        const Sample* reference=nullptr;
        for(auto i=top;i>first&&!samples[i%Capacity].teleported;){
            const auto& candidate=samples[--i%Capacity];
            const double age=newest.time-candidate.time;
            if(!candidate.timeQuality||age>200.)break;
            reference=&candidate;
            if(age>=60.)break;
        }
        if(!reference)return nullptr;
        const auto dt=newest.time-reference->time;
        if(!(dt>=1.&&dt<=250.))return nullptr;
        for(size_t i=0;i<3;++i)result[i]=(newest.root.position[i]-reference->root.position[i])/static_cast<float>(dt);
        LimitSpeed(result);
        return reference;
    }
    void Clock(double now,double dt,double oneWay,const Options& options){
        const double interval=(std::max)(stateSpacing,senderFrame);
        const bool adaptive=options.fixedDelayMs<=0.;
        double targetDelay=adaptive?1.3*jitterPeak+interval+2.:options.fixedDelayMs;
        if(adaptive&&loss>.03){
            const double run=(std::min)(6.,std::log(.05)/std::log((std::min)(loss,.7)));
            targetDelay+=std::clamp(interval*(run-1.),0.,80.);
        }
        targetDelay=(std::max)(16.,targetDelay);
        if(adaptive){
            targetDelay=(std::min)(200.,targetDelay);
            if(stableDelay<=0.||dt>300.||targetDelay>stableDelay+6.)stableDelay=targetDelay;
            else if(targetDelay<stableDelay-12.)stableDelay=(std::max)(targetDelay,stableDelay-dt*.008);
            targetDelay=stableDelay;
            if(options.predictionFactor>0.){
                const double floor=(std::max)(24.,interval+jitterPeak+2.);
                const double lead=(std::min)({options.predictionFactor*oneWay,options.maxPredictionMs,targetDelay-floor});
                if(lead>0.)targetDelay-=lead;
            }
        }
        delay=targetDelay;
        const double target=now+offset-delay;
        const double drift=target-(play+dt);
        if(!playValid||dt>300.||std::abs(drift)>300.){
            play=target;playValid=true;outputValid=false;
        }else{
            play+=dt*(1.+std::clamp(drift/250.,-.08,.08));
            averageFrame+=(dt-averageFrame)*.1;
        }
    }
    Locator Extrapolate(const Sample& newest,uint32_t index)const{
        const double ahead=(std::min)(play-newest.time,100.);
        const float eased=static_cast<float>(ahead-ahead*ahead/200.);
        Locator location=newest.root;
        V3 v{};
        const auto* prior=Velocity(index,v);
        for(size_t j=0;j<3;++j)location.position[j]+=v[j]*eased;
        if(prior){
            const auto& a=prior->root.rotation;
            const auto& b=newest.root.rotation;
            const float dot=Dot(a,b);
            const float angle=2.f*std::acos(std::clamp(std::abs(dot),0.f,1.f));
            float f=1.f+static_cast<float>(eased/(newest.time-prior->time));
            if(angle>1.e-4f&&(f-1.f)*angle>.7f)f=1.f+.7f/angle;
            if(angle>1.e-4f&&f>1.f)location.rotation=Slerp(a,b,f);
        }
        return location;
    }
    Locator Correct(const Locator& pose,bool extrapolating,double now){
        double dt=outputValid?now-lastOutput:0.;
        if(outputValid&&dt>0.&&dt<300.){
            const float decay=static_cast<float>(std::exp(-dt/100.));
            for(auto& e:error)e*=decay;
            holdBlend*=decay;
            if(extrapolated&&!extrapolating){
                for(size_t j=0;j<3;++j)error[j]=output[j]+velocity[j]*static_cast<float>(dt)-pose.position[j];
                if(Length(error)>1.5f){error={};holdBlend=0.f;}
                else{holdRotation=outRotation;holdBlend=1.f;}
            }
            float jumpSquared=0.f;
            for(size_t j=0;j<3;++j){
                const float difference=pose.position[j]+error[j]-output[j];
                jumpSquared+=difference*difference;
            }
            if(jumpSquared>16.f){error={};holdBlend=0.f;}
        }else{error={};holdBlend=0.f;dt=0.;}
        Locator result=pose;
        for(size_t j=0;j<3;++j)result.position[j]+=error[j];
        if(holdBlend>.01f)result.rotation=Slerp(result.rotation,holdRotation,holdBlend);
        if(!StockSane(result))return result;
        for(size_t j=0;j<3;++j)velocity[j]=dt>1.?(result.position[j]-output[j])/static_cast<float>(dt):0.f;
        if(extrapolating)LimitSpeed(velocity);
        output=result.position;outRotation=result.rotation;outputValid=true;
        lastOutput=now;extrapolated=extrapolating;
        return result;
    }
    bool Place(double now,double oneWay,const Options& options,const Locator& stock,Display& display){
        const double dt=lastFrame>0.?(std::max)(0.,now-lastFrame):1000.;
        lastFrame=now;
        if(!options.smoothing){playValid=false;outputValid=false;buffered=false;return false;}
        if(!synced||n<2){buffered=false;return false;}
        Clock(now,dt,oneWay,options);
        const Sample *newest=nullptr,*older=nullptr,*newer=nullptr,*oldest=nullptr;
        uint32_t index{};
        for(uint32_t k=0;k<(std::min)(n,Capacity);++k){
            const auto i=n-1-k;
            const auto& sample=samples[i%Capacity];
            if(!sample.timeQuality)continue;
            if(!newest){newest=&sample;index=i;}
            oldest=&sample;
            if(sample.time<=play){older=&sample;break;}
            newer=&sample;
        }
        if(!newest){buffered=false;return false;}
        Locator pose{};
        const bool extrapolating=older&&!newer;
        uint32_t lowerSequence{},upperSequence{};
        float fraction=0.f;
        if(older&&newer){
            pose=older->root;
            lowerSequence=upperSequence=older->seq;
            if(!newer->teleported&&newer->time>older->time){
                const float f=std::clamp(static_cast<float>((play-older->time)/(newer->time-older->time)),0.f,1.f);
                upperSequence=newer->seq;fraction=f;
                for(size_t j=0;j<3;++j)pose.position[j]+=(newer->root.position[j]-older->root.position[j])*f;
                pose.rotation=Slerp(older->root.rotation,newer->root.rotation,f);
            }
        }else if(extrapolating){
            pose=Extrapolate(*newest,index);lowerSequence=upperSequence=newest->seq;
        }else{pose=oldest->root;lowerSequence=upperSequence=oldest->seq;}
        auto result=Correct(pose,extrapolating,now);
        if(!root_write::Pose(root_write::Writer::Movement,StockSane(result))){buffered=false;return false;}
        if(!buffered)transition=1.f;
        display.sourceInterpolated=older&&newer&&!newer->teleported&&transition<=0.f&&Length(error)<=.001f&&holdBlend<=.01f;
        if(transition>0.f&&StockSane(stock)){
            const float f=(std::min)(1.f,transition);
            for(size_t j=0;j<3;++j)result.position[j]+=(stock.position[j]-result.position[j])*f;
            if(Finite(stock.rotation)){
                auto stockRotation=stock.rotation;Normalize(stockRotation);
                result.rotation=Slerp(result.rotation,stockRotation,f);
            }
            transition=(std::max)(0.f,transition-static_cast<float>(dt/100.));
        }
        if(!root_write::Pose(root_write::Writer::Movement,StockSane(result))){buffered=false;return false;}
        display.locator=result;display.buffered=buffered=true;
        display.sourceSeq=lowerSequence;display.upperSeq=upperSequence;display.fraction=fraction;
        display.timeMs=play;display.delayMs=delay;
        if(options.rebase){
            display.animationTargetMs=static_cast<float>(play+averageFrame);
            display.animationTargetValid=true;
        }
        return true;
    }
    bool VectorsAt(double now,Vectors& result)const{
        if(!synced||!playValid||!buffered||n<2||now-lastFrame>=60.)return false;
        const Sample *older=nullptr,*newer=nullptr;
        for(uint32_t k=0;k<(std::min)(n,Capacity);++k){
            const auto& sample=samples[(n-1-k)%Capacity];
            if(!sample.timeQuality||!sample.hasVectors)continue;
            if(sample.time<=play){older=&sample;break;}
            newer=&sample;
        }
        if(!older||!newer||newer->time<=older->time)return false;
        if(newer->teleported){result=older->vectors;return true;}
        const float f=std::clamp(static_cast<float>((play-older->time)/(newer->time-older->time)),0.f,1.f);
        for(size_t base=0;base<20;base+=4){
            Q4 a{},b{},mixed{};
            std::copy_n(older->vectors.begin()+base,4,a.begin());
            std::copy_n(newer->vectors.begin()+base,4,b.begin());
            const auto la=std::sqrt(Dot(a,a)),lb=std::sqrt(Dot(b,b));
            const bool unit=la>.98f&&la<1.02f&&lb>.98f&&lb<1.02f;
            const bool flip=unit&&Dot(a,b)<0.f;
            for(size_t j=0;j<4;++j)mixed[j]=a[j]+((flip?-b[j]:b[j])-a[j])*f;
            if(unit)Normalize(mixed);
            if(flip&&f>=.5f)for(auto& c:mixed)c=-c;
            std::copy(mixed.begin(),mixed.end(),result.begin()+base);
        }
        return true;
    }
};
} // namespace detail

class Timeline {
    std::mutex mutex_;
    Options options_{};
    detail::StockPlayer stock_{};
    detail::Rebase rebase_{};
    detail::Dequantizer dequantizer_{};
    detail::Stream stream_{};
    double previousDraw_{};
    bool drew_{},ringHasStamp_{};
    Display lastDisplay_{};
public:
    void Reset(){
        std::lock_guard lock(mutex_);
        stock_={};rebase_={};dequantizer_={};stream_.Reset();
        previousDraw_=0.;drew_=false;ringHasStamp_=false;lastDisplay_={};
    }
    void EndLocatorHistory(){
        std::lock_guard lock(mutex_);
        // A new living pose must start its own stock pair, extrapolation and
        // correction. Animation packet stamps, clock mapping and cadence survive.
        stock_={};stream_.n=0;stream_.outputValid=false;stream_.buffered=false;
        drew_=false;lastDisplay_={};
    }
    void Configure(Options options){
        std::lock_guard lock(mutex_);
        if(!root_write::Pose(root_write::Writer::Movement,std::isfinite(options.fixedDelayMs)&&std::isfinite(options.predictionFactor)&&std::isfinite(options.maxPredictionMs)))return;
        options.predictionFactor=std::clamp(options.predictionFactor,0.,2.);
        options.maxPredictionMs=std::clamp(options.maxPredictionMs,0.,200.);
        options_=options;
    }
    struct StateEvidence {bool predecessor{},teleported{};};
    bool State(uint32_t seq,const Locator& root,const Vectors* roots,double arrivalMs,StateEvidence* evidence=nullptr){
        if(!root_write::Pose(root_write::Writer::Movement,std::isfinite(arrivalMs)&&detail::StockSane(root)))return false;
        std::lock_guard lock(mutex_);
        if(!stock_.Push(seq,root,roots,arrivalMs))return false;
        if(detail::Finite(root.position)&&detail::Finite(root.rotation)){
            stream_.State(seq,root,roots,arrivalMs);
            if(evidence)*evidence={stream_.n>1,stream_.samples[(stream_.n-1)%stream_.Capacity].teleported};
        }
        return true;
    }
    // Invoke before the animation decoder. On a confirmed sender-clock change the
    // caller must clear the decoded replay time ring before appending this packet.
    uint32_t Animation(uint32_t seq,uint32_t senderMs,double arrivalMs,bool* clearAnimationRing=nullptr,
                       const bool* replayRingEmpty=nullptr){
        std::lock_guard lock(mutex_);
        if(!std::isfinite(arrivalMs)){if(clearAnimationRing)*clearAnimationRing=false;return 0;}
        bool changed=false,clearRing=false;
        const bool empty=replayRingEmpty?*replayRingEmpty:!ringHasStamp_;
        auto time=options_.rebase?rebase_.Stamp(senderMs,empty,changed,clearRing):senderMs;
        if(clearAnimationRing)*clearAnimationRing=clearRing;
        if(changed)stream_.Reset();
        if(options_.dequantize)time=dequantizer_.Stamp(seq,time);
        stream_.Animation(seq,time,arrivalMs,options_.pacedAnimation);
        if(time)ringHasStamp_=true;
        return time;
    }
    // Frame delta is the duration of the outer game frame; receive events can
    // reset the stock interpolation timer inside that frame. Render once and
    // let every native consumer share the resulting locator and five vectors.
    bool Draw(double nowMs,double oneWayMs,Display& display,double frameDeltaMs=-1.){
        std::lock_guard lock(mutex_);
        if(!root_write::Pose(root_write::Writer::Movement,std::isfinite(nowMs)&&std::isfinite(oneWayMs)&&std::isfinite(frameDeltaMs))){display={};return false;}
        if(drew_&&nowMs==previousDraw_){display=lastDisplay_;return stock_.hasState;}
        const double elapsed=frameDeltaMs>=0.?frameDeltaMs:(drew_?nowMs-previousDraw_:0.);
        previousDraw_=nowMs;drew_=true;display={};
        if(stock_.hasState){
            display.sourceSeq=display.upperSeq=stock_.sequence;
            stock_.timer+=static_cast<float>((std::max)(0.,elapsed)*.001);
            Locator extensionBase{};
            display.locatorValid=stock_.Place(display.locator,extensionBase);
            if(display.locatorValid)stream_.Place(nowMs,oneWayMs,options_,extensionBase,display);
            display.vectorsValid=stock_.hasVectors;
            if(stock_.hasVectors)display.vectors=stock_.vectors;
            if(options_.smoothing&&stream_.VectorsAt(nowMs,display.vectors)){
                display.vectorsValid=true;display.vectorsInterpolated=true;
            }
        }
        lastDisplay_=display;
        return stock_.hasState;
    }
    bool AnimationTarget(float& target,double nowMs=NowMs()){
        std::lock_guard lock(mutex_);
        if(!options_.smoothing||!options_.rebase||!stream_.buffered||nowMs-stream_.lastFrame>60.)return false;
        target=static_cast<float>(stream_.play+stream_.averageFrame);
        return true;
    }
};
inline Timeline peer;
} // namespace standalone::tw_movement

