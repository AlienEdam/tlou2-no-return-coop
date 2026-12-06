#pragma once
#include "ground_motion.hpp"
#include <mutex>

namespace standalone::player_gait {
using ground_motion::Id;
using ground_motion::Flags;
using ground_motion::Position;
using ground_motion::Rotation;
struct Body {
    std::uintptr_t actor{},slot{};
    unsigned generation{};
    bool operator==(const Body&)const=default;
};
class OwnerRest {
    mutable std::mutex mutex_;
    Body owner_{};
    Id stream_{},first_{},last_{},controlsAt_{};
    Position position_{};
    Rotation rotation_{};
    unsigned stance_{};
    Flags controls_{};
    static bool ValidPose(const Position& p,const Rotation& q){
        for(float x:p)if(!std::isfinite(x)||std::abs(x)>100000.f)return false;
        float length{};for(float x:q)length+=x*x;
        return length>=.99f&&length<=1.01f;
    }
    bool AtAnchor(const Position& p,const Rotation& q)const{
        float distance{},dot{},norm{},anchorNorm{};
        for(unsigned i=0;i<3;++i){const float d=p[i]-position_[i];distance+=d*d;}
        for(unsigned i=0;i<4;++i){dot+=q[i]*rotation_[i];norm+=q[i]*q[i];anchorNorm+=rotation_[i]*rotation_[i];}
        return distance<=.000144f&&dot*dot>=.99996f*norm*anchorNorm;
    }
public:
    void Observe(Body owner,Id stream,Id now,bool ordinary,const Position& p,const Rotation& q,const Flags& flags,bool freshControls=true){
        std::lock_guard guard(mutex_);
        // The source is the physical post-frame root used to generate the outgoing player snapshot.
        // A cached position, locomotion action or a gap cannot certify rest.
        if(freshControls){controlsAt_=now;controls_=flags;}
        if(!owner.actor||!owner.slot||!owner.generation||!stream||!now||!ordinary||!ValidPose(p,q)||
           (!freshControls&&(owner!=owner_||stream!=stream_||!controlsAt_||now<controlsAt_||now-controlsAt_>125))||
           std::any_of(controls_.begin()+3,controls_.begin()+10,[](auto active){return active!=0;})){
            first_=last_=controlsAt_=0;owner_={};return;
        }
        const unsigned stance=controls_[0]|(unsigned(controls_[1])<<1)|(unsigned(controls_[2])<<2);
        if(owner_!=owner||stream_!=stream||!last_||now<last_||now-last_>125||stance!=stance_||!AtAnchor(p,q)){
            owner_=owner;stream_=stream;first_=now;stance_=stance;position_=p;rotation_=q;
        }
        last_=now;
    }
    enum class State { Unknown,Active,Still };
    State Current(Body owner,Id now)const{
        std::lock_guard guard(mutex_);
        if(owner_!=owner||!first_||now<last_||now-last_>125)return State::Unknown;
        return last_-first_>=650?State::Still:State::Active;
    }
};
inline OwnerRest ownerRest;
// A delayed still heartbeat must never undo a newer movement edge.
struct RemoteRest {
    Id sequence{},arrived{};bool still{};
    bool Accept(Id seq,bool resting,Id now){
        if(!seq||seq<=sequence||!now)return false;
        sequence=seq;arrived=now;still=resting;return true;
    }
    bool Current(Id now)const{return still&&now>=arrived&&now-arrived<=350;}
};
}
