// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "lib/enemy/types.hpp"
#include <algorithm>
#include <atomic>
#include <array>
#include <limits>

namespace standalone::host_motion {
using Time=std::uint64_t; // microseconds on the receiving clock
using Pose=nr_enemy::Pose;
constexpr Time FreshUs=150000;
enum class Phase { Missing, Fresh, Interpolated, Extrapolated, Expired };
enum class Owner { Ordinary, Signed, Attached, Reaction, Dead, Physics, Identity, Space, Unknown };
enum class Site { None, Setter, Navigation, Presenter };
inline constexpr const char* PhaseNames[]{"missing","fresh","interpolated","extrapolated","expired"};
inline constexpr const char* OwnerNames[]{"ordinary","signed","attached","reaction","dead","physics","identity","space","unverified"};
inline constexpr const char* SiteNames[]{"unobserved","host body setter","host navigation","host presentation"};
using RefusalSink=void(*)(Time,Time,unsigned,Time,unsigned,unsigned,unsigned);
inline std::atomic<RefusalSink> refused{};
using OfferSink=void(*)(Time,Time,unsigned,Time,Time,Time,bool,bool);
inline std::atomic<OfferSink> offered{};
inline constexpr std::array EvidenceFields{"sequence","captureUs","receiveUs","ageUs","maxAgeUs","missed","maxMissed","requests","reacquired","offers","accepted","handbacks","duplicates","animationRefusals","hostGeneration","hostLook","guestLook","hostSkeleton","guestSkeleton","refusedSkeleton","births","relocations","signedEnds","lastOwnerOffer","lastPeerOffer","lastEndWire","firstOrdinaryDraw"};
struct DrawEvidence {
    const char* owner{};const char* writer{};const char* phase{};
    std::array<Time,EvidenceFields.size()> fields{};
    std::array<Time,5> phases{};
    std::array<float,3> proposed{},submitted{};
    std::array<float,4> proposedRotation{},submittedRotation{};bool haveProposal{},haveSubmission{};
};
struct Source {
    Pose pose{};
    Time sequence{},received{},age{};
    std::uint32_t captured{};
};
struct Choice {
    Pose pose{};
    Phase phase=Phase::Missing;
    Time age{};
    bool Ready()const{return phase==Phase::Fresh||phase==Phase::Interpolated||phase==Phase::Extrapolated;}
};
inline Time Age(const Source& src,Time now){
    return src.age+(now>src.received?now-src.received:0);
}
inline Pose Blend(const Pose& a,const Pose& b,double t){
    Pose out{};
    double dot{},norm{};
    for(unsigned i=0;i<4;++i)dot+=a.rotation[i]*b.rotation[i];
    for(unsigned i=0;i<4;++i){
        const double end=dot<0?-b.rotation[i]:b.rotation[i];
        out.rotation[i]=static_cast<float>(a.rotation[i]+t*(end-a.rotation[i]));
        norm+=out.rotation[i]*out.rotation[i];
    }
    for(auto& v:out.rotation)v=static_cast<float>(v/std::sqrt(norm));
    for(unsigned i=0;i<3;++i)out.position[i]=static_cast<float>(a.position[i]+t*(b.position[i]-a.position[i]));
    return out;
}
// Packet receipt and presentation use the same monotone clock. The source stamp
// is checked using wrapped subtraction because the host clock is 32 bits.
class History {
    std::array<Source,8> samples_{};
    unsigned count_{};
    Time floor_{};
    double interval_=33000.;
public:
    const Source* Latest()const{return count_?&samples_[count_-1]:nullptr;}
    void Reset(Time floor=0){count_=0;floor_=floor;interval_=33000.;}
    void KeepLatest(){
        if(const auto* b=Latest()){samples_[0]=*b;count_=1;interval_=33000.;}
    }
    bool Push(const Source& s){
        if(!s.sequence||s.sequence<=floor_||!nr_enemy::Valid(s.pose))return false;
        if(const auto* old=Latest()){
            if(s.sequence<=old->sequence||s.received<old->received||
               static_cast<std::int32_t>(s.captured-old->captured)<0)return false;
            const auto delta=s.received-old->received;
            if(delta>FreshUs||Age(*old,s.received)>FreshUs)Reset(old->sequence);
            else if(delta)interval_=.8*interval_+.2*std::clamp(static_cast<double>(delta),8000.,200000.);
            else {samples_[count_-1]=s;return true;}
        }
        if(count_==samples_.size()){
            std::move(samples_.begin()+1,samples_.end(),samples_.begin());
            --count_;
        }
        samples_[count_++]=s;
        return true;
    }
    Choice Draw(Time present,Time now){
        const auto* b=Latest();
        if(!b)return {};
        const auto age=Age(*b,now);
        if(age>FreshUs){
            Reset(b->sequence);
            return {{},Phase::Expired,age};
        }
        if(present<samples_[0].received)return {};
        for(unsigned i=1;i<count_;++i){
            const auto& a=samples_[i-1];const auto& end=samples_[i];
            if(present>=end.received)continue;
            const auto t=double(present-a.received)/double(end.received-a.received);
            return {Blend(a.pose,end.pose,t),Phase::Interpolated,age};
        }
        Choice out{b->pose,Phase::Fresh,age};
        if(count_<2||present<=b->received)return out;
        const auto& a=samples_[count_-2];
        const double distance=std::sqrt(nr_enemy::Distance2(a.pose,b->pose));
        if(distance==0.)return out;
        const double dt=static_cast<double>(b->received-a.received);
        const double ahead=(std::min)({double(present-b->received),.7*interval_,75000.});
        const double step=(std::min)({distance/dt* ahead,.000012*ahead,.75});
        for(unsigned i=0;i<3;++i)
            out.pose.position[i]+=static_cast<float>((b->pose.position[i]-a.pose.position[i])*step/distance);
        out.phase=Phase::Extrapolated;
        return out;
    }
};
// One choice per render, also when several writers run or a packet arrives
// mid-render. A real owner transition invalidates that choice immediately.
struct Render {
    Time frame{};
    Owner owner=Owner::Unknown;
    Choice choice{};
    Choice Select(History& stream,Time next,Owner who,Time present,Time now){
        if(next!=frame||who!=owner){
            if(who==Owner::Ordinary&&(owner==Owner::Signed||owner==Owner::Attached||owner==Owner::Reaction)){
                stream.KeepLatest();
                if(const auto* b=stream.Latest())present=(std::max)(present,b->received);
            }
            frame=next;owner=who;
            choice=who==Owner::Ordinary?stream.Draw(present,now):Choice{};
        }
        return choice;
    }
};
}
