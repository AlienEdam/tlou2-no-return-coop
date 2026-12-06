#pragma once
#include "failed_board.hpp"
#include <mutex>

namespace standalone::failed_board::guest_scores {
enum class Notice { Next, AnimationStart, AnimationDone, InfoStart, InfoDone };
struct Signals {Id nextAt{};bool animationStarted{},animationDone{},infoStarted{},infoDone{};Id infoChangedAt{};};
// A stock callback may arrive before the VM frame that first samples the failed board.
// Notifications belong to that local failure and survive the peer leaving the run.
class SignalJournal {
    mutable std::mutex mutex_;
    Id episode_{};
    Signals current_{};
public:
    void Record(Id token,Notice event,Id now){
        std::lock_guard lock(mutex_);
        if(!token||token<episode_)return;
        if(token!=episode_){episode_=token;current_={};}
        switch(event){
        case Notice::Next:current_.nextAt=now;break;
        case Notice::AnimationStart:current_.animationStarted=true;current_.animationDone=false;break;
        case Notice::AnimationDone:current_.animationDone=current_.animationStarted;break;
        case Notice::InfoStart:current_.infoStarted=true;current_.infoDone=false;current_.infoChangedAt=now;break;
        case Notice::InfoDone:current_.infoDone=current_.infoStarted;current_.infoChangedAt=now;break;
        }
    }
    Signals Read(Id token)const{
        std::lock_guard lock(mutex_);return token&&episode_==token?current_:Signals{};
    }
};
enum class Repair { None, RestoreAnimation, RestoreInfo, RestoreContinue, Reveal, FocusRow, ShowRunTab, ResumeRunTab, ReplayPage, RestorePageAnimation };
struct Content {
    Id page{},pageSlot{},tabs{},active{},row{},hidden{},runTab{};
    unsigned pageGeneration{};
    int index{-1};
    bool noFocus{},ready{},pageRun{},postRun{},missingAnimationAck{},missingInfoAck{},settledEncounter{},continueTimerMissing{};
    bool missingPageAnimationAck{};
    Id completedRow{};
    unsigned completedRowGeneration{};
    bool operator==(const Content&)const=default;
    bool SameRunTab(Id candidate)const{return runTab&&candidate==runTab;}
};
inline void ObserveAnimation(Content& c,bool pageWaiting,bool postWaiting,bool info,const Signals& seen,bool selectedRowFinished){
    const bool completed=seen.animationStarted&&selectedRowFinished;
    c.ready=(!pageWaiting||completed)&&(!postWaiting||seen.animationDone||completed)&&(!info||seen.infoDone);
    c.missingPageAnimationAck=c.ready&&pageWaiting;
    c.missingAnimationAck=c.ready&&postWaiting;
    c.missingInfoAck=c.ready&&info;
}
inline Repair Choose(const Content& c,bool genuineNext){
    if(!c.ready||!c.page||!c.pageSlot||!c.pageGeneration)return Repair::None;
    if(c.missingInfoAck)return Repair::RestoreInfo;
    if(c.missingPageAnimationAck)return Repair::RestorePageAnimation;
    if(c.missingAnimationAck)return Repair::RestoreAnimation;
    if(c.continueTimerMissing)return Repair::RestoreContinue;
    if(c.pageRun&&c.postRun)return Repair::None;
    if(c.hidden)return Repair::Reveal;
    // The stock encounter tab leaves this placeholder to focus its first score
    // row after its intro. Both are descendants of the otherwise healthy page.
    if(c.noFocus&&c.row&&c.settledEncounter&&c.index>=0&&c.index<6)return Repair::FocusRow;
    if(!genuineNext)return Repair::None;
    if(c.tabs&&c.index==6&&c.active&&c.runTab==c.active)return Repair::ResumeRunTab;
    if(!c.tabs||c.index<0||!c.active||!c.runTab||(c.noFocus&&!c.row&&c.settledEncounter))return Repair::ReplayPage;
    return Repair::ShowRunTab;
}
class Watch {
    Id token_{},since_{},seenNext_{},last_{},reloadFor_{};
    Content previous_{};
    Repair action_{};
    bool replayed_{};
public:
    void NewAttempt(Id token){if(token!=token_){*this={};token_=token;}}
    void Interrupt(){since_=0;action_=Repair::None;previous_={};}
    Repair Step(Id now,const Content& c,Id press){
        const bool recent=press&&now>=press&&now-press<=7000&&press!=seenNext_;
        auto action=Choose(c,recent);
        if(recent&&press==reloadFor_&&(action==Repair::FocusRow||action==Repair::ShowRunTab||action==Repair::ResumeRunTab))
            action=Repair::ReplayPage;
        if(!token_||action==Repair::None){Interrupt();return Repair::None;}
        if(action!=action_||c!=previous_||!since_||now<since_){
            previous_=c;action_=action;since_=now;return Repair::None;
        }
        const Id settle=action==Repair::RestoreContinue?3500u:1200u;
        if(now-since_<settle||(last_&&(now<last_||now-last_<2500))||
           (action==Repair::ReplayPage&&replayed_))return Repair::None;
        return action;
    }
    void Submitted(Id now,Repair action,Id press){
        last_=now;
        if(action==Repair::ResumeRunTab||action==Repair::ReplayPage)seenNext_=press;
        if(action==Repair::ReplayPage)replayed_=true;
        Interrupt();
    }
    void Rejected(Id now,Id press){last_=now;reloadFor_=press;Interrupt();}
};
}
