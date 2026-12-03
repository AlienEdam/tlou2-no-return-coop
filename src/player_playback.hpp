#pragma once
#include "animation_wire.hpp"
#include <limits>

namespace standalone::animation {
using native_join::Body;
using SamplePtr=std::shared_ptr<const Sample>;

inline player_math::Pose Transform(const Body& b){
    const auto& v=b.v;
    return {{v[0],v[1],v[2],v[3]},{v[4],v[5],v[6],v[7]}};
}
inline float Distance2(const Body& a,const Body& b){
    float d{};
    for(unsigned i=0;i<3;++i){const auto x=a.v[i]-b.v[i];d+=x*x;}
    return d;
}
inline Body MixBody(const Body& a,const Body& b,float t){
    const auto transform=player_math::BlendPose(Transform(a),Transform(b),t);
    Body out;
    std::copy(transform.position.begin(),transform.position.end(),out.v.begin());
    std::copy(transform.rotation.begin(),transform.rotation.end(),out.v.begin()+4);
    return out;
}
inline bool PresenceBody(const Body& before,std::uint64_t beforeAt,const Body& latest,std::uint64_t at,
                         std::uint64_t now,Body& out){
    if(!at||now<at||now-at>350||!native_join::ValidBody(latest))return false;
    out=latest;
    if(!beforeAt||beforeAt>=at||at-beforeAt>150||Distance2(before,latest)>64.f)return true;
    const auto target=now>native_join::HeartbeatMs?now-native_join::HeartbeatMs:0;
    if(target<=beforeAt)out=before;
    else if(target<at)out=MixBody(before,latest,static_cast<float>(target-beforeAt)/static_cast<float>(at-beforeAt));
    return true;
}
inline bool SameRoot(const Body& a,const Body& b){
    if(!native_join::ValidBody(a)||!native_join::ValidBody(b)||Distance2(a,b)>.000001f)return false;
    float dot{},aa{},bb{};
    for(unsigned i=4;i<8;++i){dot+=a.v[i]*b.v[i];aa+=a.v[i]*a.v[i];bb+=b.v[i]*b.v[i];}
    return std::abs(dot)>=.9999f*std::sqrt(aa*bb);
}
inline bool BlendFrame(const Frame& a,const Frame& b,float t,Frame& out){
    if(!std::isfinite(t)||t<0||t>1||a.rig!=b.rig||a.place!=b.place||
       a.sourceGeneration!=b.sourceGeneration||a.joints.size()!=b.joints.size())return false;
    if(t==1){out=b;return true;}
    out=a;
    if(t==0)return true;
    out.body=MixBody(a.body,b.body,t);
    player_secondary::Blend(a.secondary,b.secondary,t,out.secondary);
    if(!player_math::BlendMatrix(a.skeletonRoot,b.skeletonRoot,t,out.skeletonRoot))return false;
    for(size_t i=0;i<a.joints.size();++i){
        const auto& x=a.joints[i];const auto& y=b.joints[i];auto& joint=out.joints[i];
        if(!player_math::BlendMatrix(x.model,y.model,t,joint.model))return false;
        player_math::Quaternion qx,qy;
        std::copy_n(x.local.begin()+4,4,qx.begin());std::copy_n(y.local.begin()+4,4,qy.begin());
        const auto rotation=player_math::BlendRotation(qx,qy,t);
        std::copy(rotation.begin(),rotation.end(),joint.local.begin()+4);
        for(unsigned j=0;j<3;++j){
            joint.local[j]=std::lerp(x.local[j],y.local[j],t);
            joint.local[8+j]=std::lerp(x.local[8+j],y.local[8+j],t);
        }
    }
    return true;
}
struct Selection {SamplePtr first,second;float fraction{};};

// Only complete, authenticated frames enter the window. Its lag is measured in the
// receiver's clock minus the sender's clock, so the PCs need no clock synchronization.
class Timeline {
    using Tick=std::uint64_t;
    struct Arrival {Tick at{};std::int64_t offset{};};
    std::array<SamplePtr,8> frames_{};
    std::array<Arrival,64> arrivals_{};
    size_t count_{},nextArrival_{};
    Tick lastTarget_{},lastDraw_{};
    double lag_{},desired_{};
    void Plan(const Sample& sample){
        const auto at=sample.at;
        arrivals_[nextArrival_]={at,static_cast<std::int64_t>(at)-static_cast<std::int64_t>(sample.f.captured)};
        nextArrival_=(nextArrival_+1)%arrivals_.size();
        std::array<std::int64_t,64> late{};
        size_t n{};
        for(const auto& v:arrivals_)if(v.at&&v.at<=at&&at-v.at<=2000)late[n++]=v.offset;
        const auto fastest=*std::min_element(late.begin(),late.begin()+n);
        size_t kept{};
        for(size_t i=0;i<n;++i)if(late[i]-fastest<=200)late[kept++]=late[i]-fastest;
        const auto p90=(std::min)(kept-1,kept*9/10);
        std::nth_element(late.begin(),late.begin()+p90,late.begin()+kept);
        std::int64_t interval=33;
        if(count_>=2){
            std::array<std::int64_t,7> d{};const auto m=count_-1;
            for(size_t i=0;i<m;++i)d[i]=static_cast<std::int64_t>(frames_[i+1]->f.captured-frames_[i]->f.captured);
            std::nth_element(d.begin(),d.begin()+m/2,d.begin()+m);
            interval=std::clamp<std::int64_t>(d[m/2],8,80);
        }
        const auto buffer=std::clamp<std::int64_t>(late[p90]+interval+8,25,(std::min)(std::int64_t{250},interval*6));
        desired_=static_cast<double>(fastest+buffer);
        if(!count_)lag_=desired_;
    }
public:
    void Reset(){*this=Timeline{};}
    bool Push(const SamplePtr& next){
        if(!next||!next->ticket||!next->sequence||!next->at||next->at>=(1ULL<<53)||!ValidMotion(next->f))return false;
        if(count_){
            const auto& old=*frames_[count_-1];
            if(next->ticket!=old.ticket)Reset();
            else {
                if(next->sequence<=old.sequence||next->f.captured<=old.f.captured||next->at<old.at)return false;
                if(next->f.place!=old.f.place||next->f.sourceGeneration!=old.f.sourceGeneration||next->f.rig!=old.f.rig)Reset();
            }
        }
        Plan(*next);
        if(count_==frames_.size()){std::move(frames_.begin()+1,frames_.end(),frames_.begin());--count_;}
        frames_[count_++]=next;return true;
    }
    Selection Select(Tick now,Tick ticket,const Place& place,std::uint64_t look){
        if(!count_||now>=(1ULL<<53))return {};
        const auto& newest=*frames_[count_-1];
        if(newest.ticket!=ticket||newest.f.place!=place||newest.f.rig.look!=look||
           now<newest.at||now-newest.at>350)return {};
        if(lastDraw_&&now>lastDraw_){
            const auto step=.05*static_cast<double>(now-lastDraw_);
            lag_+=std::clamp(desired_-lag_,-step,step);
        }
        lastDraw_=(std::max)(lastDraw_,now);
        const auto mapped=static_cast<std::int64_t>(now)-static_cast<std::int64_t>(std::llround(lag_));
        const auto target=(std::max)(lastTarget_,static_cast<Tick>((std::max)(std::int64_t{0},mapped)));
        lastTarget_=target;
        size_t i{};
        while(i+1<count_&&frames_[i+1]->f.captured<=target)++i;
        const auto& a=frames_[i];
        if(i+1==count_||target<=a->f.captured)return {a,{},0};
        const auto& b=frames_[i+1];
        const auto gap=b->f.captured-a->f.captured;
        if(gap>150||Distance2(a->f.body,b->f.body)>64.f)return {a,{},0};
        return {a,b,static_cast<float>(target-a->f.captured)/static_cast<float>(gap)};
    }
};
inline std::mutex playbackMutex;
inline Timeline playback;
inline void ClearPlayback(){
    std::lock_guard lock(playbackMutex);
    playback.Reset();inbound.store({});
}
inline bool Admit(const SamplePtr& s){
    std::lock_guard lock(playbackMutex);
    if(!playback.Push(s))return false;
    inbound.store(s);return true;
}
inline Selection SelectPeer(std::uint64_t now,std::uint64_t ticket,const Place& place,std::uint64_t look){
    std::lock_guard lock(playbackMutex);
    return playback.Select(now,ticket,place,look);
}
}
