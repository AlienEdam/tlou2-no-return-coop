#pragma once
#include <atomic>
#include <cstdint>

namespace standalone::failed_board {
using Id=std::uint64_t;

// A peer may leave during the failed run's trip to the hideout. Completion
// belongs to the local retail flow; a later paired encounter gets a new token.
class Lifetime {
    std::atomic<Id> mark_{};
public:
    Id Active()const {const auto m=mark_.load();return m&1?m>>1:0;}
    void Fail(Id encounter){
        if(!encounter||encounter>(UINT64_MAX>>1))return;
        auto old=mark_.load();
        while((old>>1)<encounter&&!mark_.compare_exchange_weak(old,(encounter<<1)|1)){}
    }
    void Finish(Id token){
        if(!token)return;
        auto old=(token<<1)|1;
        mark_.compare_exchange_strong(old,token<<1);
    }
};

inline Lifetime lifetime;

enum class Remedy {None, AskTutorial, PushBackground, PushScores, ShowScores, FocusScores};
struct Incarnation {Id slot{};unsigned generation{};Id topSlot{};unsigned topGeneration{};bool operator==(const Incarnation&)const=default;};
struct Frame {
    bool waitingForCard{},tutorialRequest{},cardsSettled{},tutorialShowing{},allowContinue{};
    bool pageOnStack{},stackShown{},scoreTop{},backgroundTop{},emptyTop{},foreignFocus{},ourFocus{};
    bool transition{},paused{};
    bool operator==(const Frame&)const=default;
};
inline Remedy Needed(const Frame& f){
    if(f.paused||f.transition||f.tutorialShowing||f.foreignFocus)return Remedy::None;
    if(f.waitingForCard)return f.tutorialRequest&&f.cardsSettled&&(f.backgroundTop||f.emptyTop)?Remedy::AskTutorial:Remedy::None;
    if(!f.allowContinue)return Remedy::None;
    if(f.emptyTop)return Remedy::PushBackground;
    if(f.backgroundTop)return Remedy::PushScores;
    if(!f.scoreTop||!f.pageOnStack)return Remedy::None;
    if(!f.stackShown)return Remedy::ShowScores;
    if(!f.ourFocus)return Remedy::FocusScores;
    return Remedy::None;
}
class Recovery {
    Id token_{},since_{},last_{};
    Incarnation identity_{};
    Remedy problem_{Remedy::None};
public:
    // Require the exact same quiet, failed foreground on successive samples.
    // If a menu request is queued, stock gets the entire transition to apply it.
    Remedy Step(Id token,Incarnation identity,Id now,const Frame& frame){
        const auto next=Needed(frame);
        if(token!=token_||identity!=identity_||next!=problem_||now<since_){
            token_=token;identity_=identity;since_=now;last_=0;problem_=next;return Remedy::None;
        }
        if(!token||!identity.slot||!identity.generation||next==Remedy::None||now-since_<(next==Remedy::AskTutorial?3500u:800u)||
           (last_&&(now<=last_||now-last_<3500)))return Remedy::None;
        last_=now;return next;
    }
};
}
