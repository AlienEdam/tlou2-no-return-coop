#pragma once
#include "enemy_wound_fiber.hpp"
#include "human_continuity.hpp"
#include "human_clip_probe.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <span>
#include <ostream>
#include <mutex>

namespace standalone::human_layers {
using Id=std::uint64_t;
struct Layer {Id clip{};float phase{},weight{};unsigned frames{};};
struct Layers {std::array<Layer,8> items{};unsigned n{};bool known{};};
inline Layers Combine(Layers a,const Layers& b,float w,bool feather){
    if(!std::isfinite(w)||w<0||w>1)return {};
    if(w==0)return a;
    if(w==1&&!feather)return b;
    if(!a.known||!b.known||a.n+b.n>a.items.size())return {};
    if(!feather)for(unsigned i=0;i<a.n;++i)a.items[i].weight*=1-w;
    for(unsigned i=0;i<b.n;++i){auto layer=b.items[i];layer.weight*=w;a.items[a.n++]=layer;}
    return a;
}
// Source programs carry a clip SID. A built program carries a local asset
// pointer. Resolve supplies the identity and frame count from that actual asset.
struct Snapshot {Id address{};Layers value{};};
using Snapshots=std::array<Snapshot,16>;
template<class Resolve> Layers Output(std::span<const unsigned> words,Resolve resolve,Snapshots* retained=nullptr){
    if(words.size()<4||words.size()>1280||words[0]!=0x20003||!words[1]||words[1]>32)return {};
    const unsigned slots=words[1];
    std::array<Layers,32> values{};
    Snapshots transient{};auto& snapshots=retained?*retained:transient;
    for(unsigned at=2;at<words.size();){
        auto* c=words.data()+at;const auto n=c[0]>>16,op=c[0]&0xffff;
        if(!n||at+n>words.size())return {};
        if(op==4)return n==2&&at+n==words.size()?values[0]:Layers{};
        if(op==7&&n==6&&c[4]<slots){
            const auto phase=std::bit_cast<float>(c[5]);
            const auto l=resolve(Id(c[2])|(Id(c[3])<<32),phase);
            auto& v=values[c[4]];v={};
            if(l.clip&&std::isfinite(phase)&&phase>=0){v.known=true;v.items[0]=l;v.n=1;}
        }else if(op==13&&n==2&&c[1]<slots)values[c[1]]={};
        else if((op==8||op==9)&&n>=6&&c[1]<slots&&c[2]<slots&&c[3]<slots){
            values[c[3]]=c[4]==1?Combine(values[c[1]],values[c[2]],std::bit_cast<float>(c[5]),op==9):Layers{};
        }else if((op==0x21||op==0x22)&&n==4&&c[1]<slots){
            const Id address=Id(c[2])|(Id(c[3])<<32);
            auto s=std::find_if(snapshots.begin(),snapshots.end(),[&](const auto& v){return v.address==address;});
            if(op==0x21)values[c[1]]=s==snapshots.end()?Layers{}:s->value;
            else{
                if(s==snapshots.end())s=std::find_if(snapshots.begin(),snapshots.end(),[](const auto& v){return !v.address;});
                if(s!=snapshots.end())*s={address,values[c[1]]};
            }
        }else if(!((op==10||op==11)&&n==2)&&op!=0xf&&!(op>=0x1b&&op<=0x1d)&&op!=0x10)return {};
        at+=n;
    }
    return {};
}
enum class Outcome { Unavailable,Matching,Different,Native,Missing };
inline constexpr std::array labels{"unavailable","matching","different","native-owned","unresolved required layer"};
enum Fallback : unsigned { EmptyOptional=1, Held=2, Recovery=4, NativeRetry=8, RequiredFeet=16, RequiredOutput=32 };
struct Result {
    unsigned requested{},requestedCapture{},fallbacks{};
    Layers actual{};unsigned sequence{},after{},captureUs{},afterCaptureUs{};float alpha{};bool completed{},peer{},fallback{},required{};
    Outcome outcome{};
    continuity::Decision decision{};
};
inline Outcome Compare(const Result& r,const Layers& expected){
    if(!r.completed)return Outcome::Unavailable;
    if(r.required)return Outcome::Missing;
    if(!r.peer)return Outcome::Native;
    if(!r.sequence||!r.actual.known||!expected.known)return Outcome::Unavailable;
    if(r.actual.n!=expected.n)return Outcome::Different;
    for(unsigned i=0;i<expected.n;++i){
        const auto& a=r.actual.items[i];const auto& b=expected.items[i];
        if(a.clip!=b.clip||std::abs(a.weight-b.weight)>.001f)return Outcome::Different;
        if(a.frames<2)return Outcome::Unavailable;
        if(std::abs(a.phase-b.phase)/(a.frames-1)>.10f)return Outcome::Different;
    }
    return Outcome::Matching;
}
struct Trace {Id actor{};Result result{};Layers expected{};human_clip::Life life{};Id frame{},stockReturn{};human_clip::Tokens samples{};};
inline enemy_wound_fiber::Slot<Trace> tracing;
inline enemy_wound_fiber::Slot<continuity::Decision> firstJob;
inline continuity::Decision* DecisionForJob(){
    if(!continuity::enabled.load(std::memory_order_relaxed))return nullptr;
    if(auto* t=tracing.Get())return &t->result.decision;
    return firstJob.Get();
}
struct State {Id scope{},actor{},entity{},rig{},control{},frame{},at{};unsigned generation{};human_clip::Life life{};bool host{};};
struct Program {Id serial{},frame{},rig{},actor{};Result result{};Layers expected{};human_clip::Tokens samples{};};
struct Watch {State state{};Program program{};Snapshots snapshots{},pending{};Id saved{},completedFrame{},requiredFrame{};};
inline std::array<Watch,32> watches{};
inline std::mutex mutex;
inline std::atomic<unsigned> active{};
using Builder=std::uintptr_t(*)(std::uintptr_t,std::uintptr_t,std::uintptr_t);
inline Id (*inspect)(Id,Id,Id,Builder){};
struct Mark {Id actor{},scope{};unsigned generation{},seq{},us{};};
inline std::array<Mark,4096> marks{},captures{};
inline void MarkSource(Mark m){
    std::lock_guard guard(mutex);marks[m.seq%marks.size()]=m;captures[(m.us^(m.us>>12))%captures.size()]=m;
}
inline void Write(std::ostream& o,const Result& r){
    o<<"{\"outcome\":\""<<labels[static_cast<unsigned>(r.outcome)]<<"\",\"sequence\":"<<r.sequence
     <<",\"afterSequence\":"<<r.after<<",\"captureUs\":"<<r.captureUs<<",\"afterCaptureUs\":"<<r.afterCaptureUs<<",\"alpha\":"<<r.alpha<<",\"completed\":"<<r.completed
     <<",\"peer\":"<<r.peer<<",\"requestedSequence\":"<<r.requested<<",\"requestedCaptureUs\":"<<r.requestedCapture
     <<",\"fallback\":"<<r.fallback<<",\"requiredMiss\":"<<r.required<<",\"fallbacks\":[";
    constexpr std::array reasons{"empty optional slot","held pose","recovery blend","native fallback attempted","required foot placement","required final output"};
    bool comma=false;for(unsigned i=0;i<reasons.size();++i)if(r.fallbacks&(1u<<i)){
        if(comma)o<<',';comma=true;o<<'"'<<reasons[i]<<'"';
    }
    o<<"],\"layers\":[";
    for(unsigned i=0;i<r.actual.n;++i){
        const auto& l=r.actual.items[i];if(i)o<<',';o<<"{\"clip\":"<<l.clip<<",\"weight\":"<<l.weight<<",\"frame\":"<<l.phase<<",\"phase\":";
        if(l.frames>1)o<<l.phase/(l.frames-1);else o<<"null";o<<'}';
    }
    o<<"]}";
}
}
