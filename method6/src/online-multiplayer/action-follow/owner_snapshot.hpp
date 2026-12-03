#pragma once
#include "protocol.hpp"
#include <algorithm>
#include <optional>
#pragma warning(push)
#pragma warning(disable:4324) // Native SIMD poses; serialized field by field, never struct padding.

namespace nr::owner {
// Companion protocol. The established movement wire, trace and replay policy
// are unchanged. Native writes need separate verified capabilities on BOTH PCs.
constexpr std::uint32_t Magic=0x3153504e; // NPS1
constexpr std::uint16_t Version=1,Policy=1;
enum Capability : std::uint32_t { Samples=1,CollisionCommit=2,WeaponPose=4,SharedItems=8,SharedCombat=16 };
constexpr std::uint32_t AllCapabilities=31;
enum Locomotion : std::uint32_t { Moving=1,Crouched=2,Prone=4,Backpack=8,Aiming=16,NativeTransition=32 };
constexpr std::uint32_t AllLocomotion=63;
struct Sample {
    std::uint64_t boot{},echoBoot{},epoch{},ackEpoch{},sequence{},captured{},sent{},viewAt{};
    std::uint32_t capabilities=Samples,locomotion{};
    SceneIdentity scene{};
    Pose body{},view{};
    std::array<float,3> velocity{};
    std::uint64_t transition{},weapon{};
    bool hasView{};
};
inline bool Valid(const Sample& s) {
    if(!s.boot || !s.epoch || !s.sequence || !s.captured || s.sent<s.captured || s.sent-s.captured>150
        || s.sent>(1ull<<53) || !nr::Valid(s.scene) || !nr::Valid(s.body)
        || !(s.capabilities&Samples) || (s.capabilities&~AllCapabilities) || (s.locomotion&~AllLocomotion)
        || ((s.locomotion&Crouched) && (s.locomotion&Prone)))return false;
    if(s.hasView && (!nr::Valid(s.view) || !s.viewAt || s.viewAt>s.captured || s.captured-s.viewAt>100))return false;
    float speed=0;
    for(float v:s.velocity){if(!std::isfinite(v))return false;speed+=v*v;}
    return speed<=40000;
}
#pragma warning(pop)
using Payload=std::array<std::uint8_t,SignedBytes>;
inline Payload Encode(const Sample& s) {
    Payload out{};std::size_t at=0;
    auto put=[&](std::uint64_t n,unsigned bytes){for(unsigned i=0;i<bytes;++i)out[at++]=static_cast<std::uint8_t>(n>>(8*i));};
    auto scalar=[&](float n){put(std::bit_cast<std::uint32_t>(n),4);};
    put(Magic,4);put(Version,2);put(Policy,2);put(s.capabilities,4);put(s.locomotion,4);
    for(auto n:{s.boot,s.echoBoot,s.epoch,s.ackEpoch,s.sequence,s.captured,s.sent,s.viewAt})put(n,8);
    for(auto n:{s.scene.world,s.scene.node,s.scene.subnode})put(n,8);
    put(s.scene.seed,4);put(s.scene.mode,4);
    for(const auto* p:{&s.body,&s.view}){for(auto f:p->position)scalar(f);for(auto f:p->rotation)scalar(f);}
    for(auto f:s.velocity)scalar(f);
    put(s.transition,8);put(s.weapon,8);put(s.hasView?1:0,1);
    return out;
}
inline bool Decode(std::span<const std::uint8_t> bytes,Sample& out) {
    if(bytes.size()!=SignedBytes)return false;
    std::size_t at=0;auto get=[&](unsigned size){std::uint64_t n=0;for(unsigned i=0;i<size;++i)n|=std::uint64_t(bytes[at++])<<(i*8);return n;};
    auto scalar=[&](){return std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));};
    if(get(4)!=Magic || get(2)!=Version || get(2)!=Policy)return false;
    Sample s;s.capabilities=static_cast<std::uint32_t>(get(4));s.locomotion=static_cast<std::uint32_t>(get(4));
    for(auto* p:{&s.boot,&s.echoBoot,&s.epoch,&s.ackEpoch,&s.sequence,&s.captured,&s.sent,&s.viewAt})*p=get(8);
    s.scene.world=get(8);s.scene.node=get(8);s.scene.subnode=get(8);s.scene.seed=static_cast<std::uint32_t>(get(4));s.scene.mode=static_cast<std::uint32_t>(get(4));
    for(auto* p:{&s.body,&s.view}){for(auto& f:p->position)f=scalar();for(auto& f:p->rotation)f=scalar();}
    for(auto& f:s.velocity)f=scalar();
    s.transition=get(8);s.weapon=get(8);const auto view=get(1);if(view>1)return false;s.hasView=view==1;
    for(;at<bytes.size();++at)if(bytes[at])return false;
    if(!Valid(s))return false;out=s;return true;
}
inline std::array<float,4> BlendRotation(std::array<float,4> a,std::array<float,4> b,float t) {
    float dot=0;for(unsigned i=0;i<4;++i)dot+=a[i]*b[i];
    if(dot<0)for(auto& v:b)v=-v;
    float norm=0;for(unsigned i=0;i<4;++i){a[i]+=(b[i]-a[i])*t;norm+=a[i]*a[i];}
    norm=std::sqrt(norm);for(auto& v:a)v/=norm;return a;
}
inline Pose BlendPose(Pose a,const Pose& b,float t) {
    for(unsigned i=0;i<3;++i)a.position[i]+=(b.position[i]-a.position[i])*t;
    a.rotation=BlendRotation(a.rotation,b.rotation,t);return a;
}
struct Render {
    Sample sample{};
    bool extrapolated{},frozen{},transitionHeld{};
    std::uint64_t evaluatedAt{},predictionMs{};
};
class Timeline {
    struct Entry {Sample sample;std::uint64_t received;};
    std::array<Entry,64> ring_{};std::size_t count_{};
    std::int64_t clockOffset_{};std::uint64_t lastEvaluation_{};
    std::uint64_t boot_{},epoch_{};SceneIdentity scene_{};
public:
    static constexpr std::uint64_t BufferMs=100,PredictionMs=150;
    std::uint64_t accepted{},duplicates{},reordered{},rejected{};
    void Reset(){count_=0;clockOffset_=0;lastEvaluation_=boot_=epoch_=0;scene_={};}
    bool Push(const Sample& s,std::uint64_t received) {
        if(!Valid(s) || received>(1ull<<53)){++rejected;return false;}
        // Session changes must be admitted by the authenticated owner/scene gate.
        if(count_ && (s.boot!=boot_ || s.epoch!=epoch_ || s.scene!=scene_)){++rejected;return false;}
        for(std::size_t i=0;i<count_;++i)if(ring_[i].sample.sequence==s.sequence || ring_[i].sample.captured==s.captured){++duplicates;return false;}
        const auto offset=static_cast<std::int64_t>(received)-static_cast<std::int64_t>(s.sent);
        if(!count_){boot_=s.boot;epoch_=s.epoch;scene_=s.scene;clockOffset_=offset;}
        else if(s.sent<ring_[count_-1].sample.sent && ring_[count_-1].sample.sent-s.sent>2000){++rejected;return false;}
        else clockOffset_=(std::min)(clockOffset_,offset); // late arrival cannot slow the clock
        std::size_t index=0;while(index<count_ && ring_[index].sample.captured<s.captured)++index;
        if(index<count_)++reordered;
        if(count_==ring_.size()) {
            if(!index){++rejected;return false;}
            std::move(ring_.begin()+1,ring_.end(),ring_.begin());--count_;--index;
        }
        std::move_backward(ring_.begin()+index,ring_.begin()+count_,ring_.begin()+count_+1);
        ring_[index]={s,received};++count_;++accepted;return true;
    }
    std::optional<Render> Evaluate(std::uint64_t now) {
        if(!count_ || now>(1ull<<53))return std::nullopt;
        const auto mapped=static_cast<std::int64_t>(now)-clockOffset_;
        if(mapped<=static_cast<std::int64_t>(BufferMs))return std::nullopt;
        auto target=static_cast<std::uint64_t>(mapped)-BufferMs;
        target=(std::max)(target,lastEvaluation_);lastEvaluation_=target;
        const auto& oldest=ring_[0].sample;if(target<oldest.captured)return std::nullopt;
        std::size_t i=0;while(i+1<count_ && ring_[i+1].sample.captured<=target)++i;
        const auto& a=ring_[i].sample;Render r;r.sample=a;r.evaluatedAt=target;
        if(i+1<count_) {
            const auto& b=ring_[i+1].sample;
            if(a.transition!=b.transition || (a.locomotion&NativeTransition) || (b.locomotion&NativeTransition)) {r.transitionHeld=true;return r;}
            const float t=static_cast<float>(target-a.captured)/static_cast<float>(b.captured-a.captured);
            r.sample.body=BlendPose(a.body,b.body,t);
            for(unsigned k=0;k<3;++k)r.sample.velocity[k]+=(b.velocity[k]-a.velocity[k])*t;
            // Full camera and body use one interpolation fraction. Weapon changes
            // cannot blend two distinct native pose families.
            r.sample.hasView=a.hasView && b.hasView && a.weapon==b.weapon;
            if(r.sample.hasView)r.sample.view=BlendPose(a.view,b.view,t);
        } else {
            const auto missing=target-a.captured;r.predictionMs=(std::min)(missing,PredictionMs);
            r.frozen=missing>=PredictionMs;r.extrapolated=missing>0;
            if(a.locomotion&NativeTransition){r.transitionHeld=true;r.predictionMs=0;return r;}
            for(unsigned k=0;k<3;++k) {
                const float d=a.velocity[k]*static_cast<float>(r.predictionMs)*.001f;
                r.sample.body.position[k]+=d;if(r.sample.hasView)r.sample.view.position[k]+=d;
            }
            if(r.frozen)r.sample.velocity={};
        }
        return r;
    }
};
// Rebase the owner's world-space camera onto the committed replica BODY. This
// is a translation, never a Mirror Mode reflection or a Tommy-specific bone fix.
inline std::optional<Pose> WeaponCamera(const Render& render,const Pose& committedBody) {
    if(!render.sample.hasView || !nr::Valid(committedBody) || render.frozen || render.transitionHeld)return std::nullopt;
    auto camera=render.sample.view;
    for(unsigned i=0;i<3;++i)camera.position[i]+=committedBody.position[i]-render.sample.body.position[i];
    return camera;
}
}
