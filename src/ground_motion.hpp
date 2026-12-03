#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace standalone::ground_motion {
using Id=std::uint64_t;
using Position=std::array<float,3>;
using Rotation=std::array<float,4>;
using Flags=std::array<std::uint8_t,13>;
using Reader=bool(*)(std::uintptr_t,Id) noexcept;
inline std::atomic<Reader> reader{};
inline bool SustainedStill(std::uintptr_t partner,Id now) noexcept {
    const auto current=reader.load(std::memory_order_acquire);
    return partner&&now&&current&&current(partner,now);
}

// The owner sends animation commands only in the successful physical-root-read
// branch. A freshly signed state by itself may repeat a cached living locator.
class Samples {
    static constexpr Id StillMs=600,GapMs=125;
    struct Stamp {
        std::uint32_t seq{};Id source{},received{};
        bool Matches(const Stamp& s)const{return received&&s.received&&seq==s.seq&&source==s.source;}
    };
    struct StateSample {Stamp at{};Position pos{};Rotation rot{};std::uint32_t life{};unsigned stance{};bool eligible{};};
    StateSample state_{},priorState_{};
    Stamp anim_{},priorAnim_{},confirmed_{},first_{};
    Position anchor_{};
    Rotation facing_{};
    Id epoch_{1};
    void Break(){
        if(first_.received||confirmed_.received)++epoch_;
        first_=confirmed_={};
    }
    static bool Consecutive(const Stamp& previous,const Stamp& next){
        return next.seq==previous.seq+1&&next.source>previous.source&&next.source-previous.source<=GapMs*1000&&
               next.received>=previous.received&&next.received-previous.received<=GapMs;
    }
    static bool PoseValid(const Position& p,const Rotation& q){
        for(float v:p)if(!std::isfinite(v)||std::abs(v)>100000.f)return false;
        float norm{};for(float v:q)norm+=v*v;
        return norm>=.99f&&norm<=1.01f;
    }
    bool AtAnchor(const StateSample& sample)const{
        const auto dx=sample.pos[0]-anchor_[0],dz=sample.pos[2]-anchor_[2];
        float dot{},a{},b{};
        for(unsigned i=0;i<4;++i){dot+=sample.rot[i]*facing_[i];a+=sample.rot[i]*sample.rot[i];b+=facing_[i]*facing_[i];}
        // Full orientation includes turns about the vertical axis. q and -q are identical.
        return dx*dx+dz*dz<=.0004f&&std::abs(sample.pos[1]-anchor_[1])<=.025f&&dot*dot>=.99983f*a*b;
    }
    void Confirm(const StateSample& raw){
        if(!raw.eligible||(confirmed_.received&&static_cast<std::int32_t>(raw.at.seq-confirmed_.seq)<=0))return;
        const auto& animation=raw.at.Matches(anim_)?anim_:priorAnim_;
        if(!raw.at.Matches(animation))return;
        const auto latest=(std::max)(raw.at.received,animation.received);
        if(latest-(std::min)(raw.at.received,animation.received)>GapMs)return;
        const Stamp sample{raw.at.seq,raw.at.source,latest};
        if(!confirmed_.received||!Consecutive(confirmed_,sample)||!AtAnchor(raw))Break();
        if(!first_.received){first_=sample;anchor_=raw.pos;facing_=raw.rot;}
        confirmed_=sample;
    }
public:
    void Reset(){const auto next=epoch_+1;*this={};epoch_=next?next:1;}
    void State(std::uint32_t seq,Id source,Id received,std::uint32_t life,bool alive,
               const Position& pos,const Rotation& rot,const Flags& flags){
        const Stamp next{seq,source,received};
        if(state_.at.received&&seq==state_.at.seq)return;
        const unsigned stance=flags[0]|(unsigned(flags[1])<<1)|(unsigned(flags[2])<<2);
        const bool eligible=received&&source&&alive&&!flags[3]&&!flags[4]&&!flags[5]&&!flags[6]&&!flags[7]&&!flags[8]&&PoseValid(pos,rot);
        const StateSample sample{next,pos,rot,life,stance,eligible};
        const bool boundary=state_.at.received&&(!Consecutive(state_.at,next)||state_.life!=life||state_.stance!=stance);
        if(boundary||!eligible||(first_.received&&!AtAnchor(sample))){Break();priorState_={};}
        else priorState_=state_;
        state_=sample;Confirm(priorState_);Confirm(state_);
    }
    void Animation(std::uint32_t seq,Id source,Id received){
        if(anim_.received&&seq==anim_.seq)return;
        const Stamp next{seq,source,received};
        if(anim_.received&&!Consecutive(anim_,next)){Break();priorAnim_={};}
        else priorAnim_=anim_;
        anim_=next;Confirm(priorState_);Confirm(state_);
    }
    Id Witness(Id now)const{
        if(!first_.received||!state_.eligible||state_.at.seq-confirmed_.seq>1||anim_.seq-confirmed_.seq>1||
           (state_.at.seq==anim_.seq&&!state_.at.Matches(anim_))||
           !AtAnchor(state_)||now<state_.at.received||now<anim_.received||now<confirmed_.received)return 0;
        const bool current=state_.at.Matches(confirmed_)&&anim_.Matches(confirmed_);
        // The two datagrams commonly straddle a sound callback. One in-flight
        // adjacent packet may bridge 60 ms; cached root states cannot renew it.
        return now-confirmed_.received<=(current?GapMs:60)&&confirmed_.received>=first_.received&&
               confirmed_.received-first_.received>=StillMs&&confirmed_.source>=first_.source&&
               confirmed_.source-first_.source>=StillMs*1000?epoch_:0;
    }
};
}
