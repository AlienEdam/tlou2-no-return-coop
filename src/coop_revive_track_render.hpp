// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive_timing.hpp"
#include <atomic>
#include <bit>

namespace standalone::revive_tracks {
using Tick=std::uint64_t;
struct Frame {
    std::uintptr_t actor{};
    unsigned generation{},clip{},prior{};
    Tick attempt{},stamp{},expires{},fadeStart{};
    float phase{},priorPhase{},mix{1.f},weight{1.f};
    float phaseLimit{},clipSeconds{},mixLimit{},mixSeconds{},entrySeconds{};
    Tick DrawTime(Tick now)const{return fadeStart?(std::min)(now,fadeStart):now;}
    float Phase(Tick now)const{return Subframe(phase,phaseLimit,clipSeconds,stamp,DrawTime(now));}
    float Mix(Tick now)const{return Subframe(mix,mixLimit,mixSeconds,stamp,DrawTime(now));}
    bool Matches(std::uintptr_t body,unsigned gen,Tick now)const{
        return actor&&body==actor&&generation==gen&&attempt&&stamp<=now&&now<expires;
    }
    float Weight(Tick now)const{
        const float drawWeight=Subframe(weight,1.f,entrySeconds,stamp,DrawTime(now));
        if(!fadeStart)return drawWeight;
        return now>=expires?0.f:drawWeight*std::clamp(float(expires-now)/300.f,0.f,1.f);
    }
};
struct Lease {
    std::atomic<bool> active{};
    std::atomic<Frame> frame[2]{};
    void Set(const std::array<Frame,2>& pair){
        for(unsigned i=0;i<2;++i)frame[i].store(pair[i],std::memory_order_release);
        active.store(true,std::memory_order_release);
    }
    void Release(Tick now,bool blend){
        if(!active.load(std::memory_order_acquire))return;
        if(!blend){active.store(false,std::memory_order_release);return;}
        for(auto& item:frame){auto f=item.load();f.fadeStart=now;f.expires=now+300;item.store(f);}
    }
    void Expire(Tick now){
        if(active.load(std::memory_order_acquire)&&frame[0].load().expires<=now)active.store(false,std::memory_order_release);
    }
    // A freshly published pair owns both actors before either animation worker consumes its first frame.
    bool AllowsOrdinary(unsigned seat,std::uintptr_t actor,unsigned generation,Tick now)const{
        return seat<2&&actor&&generation&&!Get(seat,actor,generation,now).actor;
    }
    Frame Get(unsigned seat,std::uintptr_t actor,unsigned gen,Tick now)const{
        if(seat>1||!active.load(std::memory_order_acquire))return {};
        const auto f=frame[seat].load(std::memory_order_acquire);
        return f.Matches(actor,gen,now)?f:Frame{};
    }
};
inline Lease drawing;
inline std::atomic<Tick> draws[2]{},starts[2]{},refused{},finishes{},stancePreserved{};
float PlacementScale(std::uintptr_t image,std::uintptr_t skeleton,const Clip& clip);
bool Renderable(std::uintptr_t image,std::uintptr_t skeleton,const Clip& clip);
bool ResidentDonor(std::uintptr_t image);

struct Program {
    std::array<std::uint32_t,26> words{};
    unsigned count{},extraSlots{};
    void ClipTo(unsigned target,std::uint32_t source,std::uintptr_t art,float frame){
        const std::array<std::uint32_t,6> op{0x60007,source,static_cast<unsigned>(art),
            static_cast<unsigned>(static_cast<std::uint64_t>(art)>>32),target,std::bit_cast<std::uint32_t>(frame)};
        for(auto word:op)words[count++]=word;
    }
    void BlendTo(unsigned base,unsigned overlay,float weight){
        const std::array<unsigned,6> op{0x60008,base,overlay,base,1,std::bit_cast<unsigned>(weight)};
        for(auto word:op)words[count++]=word;
    }
};
template<class Resolve> Program Overlay(const Catalogue& assets,const Frame& f,Tick now,unsigned slots,Resolve resolve){
    Program p;const float w=f.Weight(now);
    if(!slots||slots>62||!(w>0.f&&w<=1.f&&f.mix>=0.f&&f.mix<=1.f)||f.clip>=assets.clips.size()||f.prior>=assets.clips.size())return p;
    const auto& clip=assets.clips[f.clip];const auto art=resolve(f.clip);
    if(!art||!(f.phase>=0.f&&f.phase<=1.f&&f.priorPhase>=0.f&&f.priorPhase<=1.f))return p;
    const float phase=f.Phase(now);
    const unsigned dest=w<1.f?slots:0u;
    p.extraSlots=w<1.f?1u:0u;
    const float mix=f.Mix(now);
    if(mix<1.f){
        const auto prior=resolve(f.prior);if(!prior)return {};
        const unsigned next=slots+p.extraSlots++;
        const auto& old=assets.clips[f.prior];
        p.ClipTo(dest,old.source,prior,(old.frames-1)*f.priorPhase);
        p.ClipTo(next,clip.source,art,(clip.frames-1)*phase);
        p.BlendTo(dest,next,mix);
    }else p.ClipTo(dest,clip.source,art,(clip.frames-1)*phase);
    if(w<1.f)p.BlendTo(0,dest,w);
    return p;
}
}
