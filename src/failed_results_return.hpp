#pragma once
#include "disconnected_failed_board.hpp"
#include <utility>
#include "lib/run-join/encounter-start/start_core.hpp"

namespace standalone::failed_board {
using encounter_start::Sid;
enum class Foreground { Stranded, Scores, Info, Tutorial, Dialog, OtherResults, Menu, Unreadable, Count };
enum class PostProgress { Unreadable, Unfinished, Finished };

// Read the actual top selected by stock, including stack and page visibility.
// A registered widget alone has no bearing on which page owns input.
template<class UI> bool ShownPage(UI& ui,Id stack,Id& page){
    page=0;
    if(!stack)return true;
    bool shown{};
    if(!ui.StackShown(stack,shown))return false;
    if(!shown)return true;
    const auto top=ui.Top(stack);
    if(!top)return true;
    if(!ui.Visible(top,shown))return false;
    if(shown)page=top;
    return true;
}
template<class UI> bool MenuInput(UI& ui,Id page,Id focus,bool& readable){
    if(!page)return false;
    if(focus&&focus!=page&&ui.Within(focus,page)&&ui.Eligible(focus))return true;
    Id target{};
    if(!ui.Destination(page,target)){readable=false;return false;}
    if(!target||!ui.Within(target,page)||!ui.Eligible(target))return false;
    return target!=page||ui.HasVisibleChild(page,readable);
}

inline constexpr Id WeaponCross=Sid("canvas.hudRoot.hudMenuStack.pc/hud-weapon-cross/weapon-cross-v2/cross-root-pc");
inline bool PassiveScoreSibling(Id child,Id top,Id score,Id background,bool ownsFocus){
    return child==WeaponCross&&(top==score||top==background)&&!ownsFocus;
}

// The VM owns the input edge. Only a score page observed in this failure can
// arm a later missing-stack exit. Holding Next across the loss is not a press.
enum class ScoreSurface { Other, Scores, Missing };
class DetachedScoreInput {
    bool sawScore_{},watching_{},released_{};
public:
    void Sample(ScoreSurface surface){
        sawScore_|=surface==ScoreSurface::Scores;
        watching_=sawScore_&&surface!=ScoreSurface::Other;
        if(!watching_)released_=false;
    }
    bool Watching()const{return watching_;}
    template<class StackGone> bool Press(bool readable,bool down,StackGone stackGone){
        if(!watching_||!readable){released_=false;return false;}
        if(!down){released_=true;return false;}
        return std::exchange(released_,false)&&stackGone();
    }
};

template<class UI> bool EmptyInputStacks(UI& ui,Id front,Id active){
    for(const auto stack:{front,active}){
        if(!stack)continue;
        Id page{};int pending{};
        if(!ShownPage(ui,stack,page)||page||!ui.Pending(stack,pending)||pending)return false;
        if(front==active)break;
    }
    return true;
}

inline bool FailedAttempt(const native_join::Flow& flow,Id ticket){
    if(!ticket)return false;
    if(flow.Paired())return flow.State()==native_join::Stage::Joined&&flow.Attempt()==ticket;
    return flow.OfflineResultsAttempt()==ticket;
}

class PostFlowWatch {
    std::atomic<Id> seen_{};
public:
    PostProgress Observe(Id token,Id state,bool inFlow){
        if(!token||!state)return PostProgress::Unreadable;
        if(inFlow){
            auto old=seen_.load();
            while(old<token&&!seen_.compare_exchange_weak(old,token)){}
        }
        if(!inFlow&&state==Sid("wait-for-encounter-event"))
            return seen_.load()==token?PostProgress::Finished:PostProgress::Unreadable;
        return PostProgress::Unfinished;
    }
};
struct ResultInputs {
    Id post{},page{},tab{};
    bool dialog{},tutorial{},scoreVisible{},otherResultVisible{},infoVisible{},menu{},readable{true};
    bool allowContinue{},waitingCard{},waitingAnimation{},waitingInfo{},postRun{},hasRunTab{};
    bool pageAnimating{},pageRun{},tabAnimating{};
};
inline Foreground ResultForeground(const ResultInputs& r){
    if(r.dialog)return Foreground::Dialog;
    if(r.tutorial)return Foreground::Tutorial;
    if(r.infoVisible)return Foreground::Info;
    if(r.menu)return Foreground::Menu;
    if(r.otherResultVisible)return Foreground::OtherResults;
    if(!r.readable)return Foreground::Unreadable;
    if(!r.scoreVisible)return Foreground::Stranded;
    // The page polls Inspect, the selected encounter tab polls Skip, and the
    // post controller polls Next. These retail handlers do not test keyboard focus.
    const bool inspect=r.page==Sid("default")&&!r.pageAnimating&&!r.pageRun;
    const bool skip=r.tab==Sid("animating-post")&&r.tabAnimating;
    const bool next=r.post==Sid("show-score")&&r.allowContinue&&!r.waitingCard&&
                    !r.waitingAnimation&&!r.waitingInfo&&(r.postRun||r.hasRunTab);
    return inspect||skip||next?Foreground::Scores:Foreground::Stranded;
}
inline const char* ScoreDetailsFailure(const ResultInputs& r,int index,bool readPending,int pending){
    if(!readPending)return "pending state unreadable";
    if(index<0||index>=6)return "outside encounter tabs";
    if(pending)return "page pending";
    if(!r.readable)return "score flags unreadable";
    if(!r.scoreVisible)return "score page missing";
    if(r.post!=Sid("show-score"))return "outside show-score";
    if(r.pageRun||r.postRun)return "run tab";
    if(r.waitingInfo)return "score info";
    if(r.waitingCard)return "waiting for card";
    if(r.pageAnimating||r.waitingAnimation)return "scores animating";
    if(r.page!=Sid("default"))return "score page state";
    if(r.tab!=Sid("navigation"))return "tab not navigating";
    if(ResultForeground(r)!=Foreground::Scores)return "scores not foreground";
    return nullptr;
}
inline bool ScoreDetailsVisible(const ResultInputs& r,int index,bool readPending,int pending){
    return !ScoreDetailsFailure(r,index,readPending,pending);
}
class ReturnDeadline {
    Id token_{},ticket_{},since_{},last_{};
public:
    static constexpr Id GraceMs=4000,SampleMs=200;
    bool Due(Id token,Id ticket,Id now,bool eligible,Foreground page){
        if(!eligible||!token||!ticket||page!=Foreground::Stranded){*this={};return false;}
        if(token!=token_||ticket!=ticket_||now<last_){
            token_=token;ticket_=ticket;since_=now;
        }
        last_=now;
        return now-since_>=GraceMs;
    }
};
// Both the mapped Back edge and the UI-frame timeout may see the same failure.
class MenuRequest {
    std::atomic<Id> claimed_{};
public:
    bool Claim(Id token){
        auto old=claimed_.load();
        while(token>old){if(claimed_.compare_exchange_weak(old,token))return true;}
        return false;
    }
    bool Claimed(Id token)const{return token&&claimed_.load()==token;}
};
struct ReturnSession {
    Id ticket{};
    native_join::Scene scene{};
    bool current{},gone{};
    bool operator==(const ReturnSession&)const=default;
};
inline ReturnSession SessionOf(const native_join::Flow& flow,Id ticket,native_join::Scene scene,bool present,bool fresh,bool modal){
    ReturnSession result{ticket,scene};
    if(!ticket)return result;
    result.current=flow.Client()&&flow.Attempt()==ticket&&flow.Paired();
    if(DisconnectedGuestAttempt(flow,false,false,false)==ticket){
        result.current=true;
        result.gone=!present&&!fresh&&!modal;
    }
    return result;
}
enum class ReturnAction { Wait, Retire, MenuReached, TaskUnavailable, Automatic, MappedBack, MappedNext, CallRefused, UnreadableTimeout };

// One owner runs this after a stock UI update. The source is read again at the
// dispatch boundary, since the peer, menu or foreground can change during a read.
class GuestMenuReturn {
    ReturnDeadline deadline_;
    MenuRequest request_;
    Id token_{},next_{},unknownSince_{};
    bool unknown_{},expired_{};
    void ResetSample(){deadline_={};unknown_=expired_=false;}
    ReturnAction Unreadable(Id now){
        deadline_={};
        if(!unknown_||now<unknownSince_){unknown_=true;expired_=false;unknownSince_=now;}
        if(now-unknownSince_<RetryMs)return ReturnAction::Wait;
        next_=now+RetryMs;
        if(expired_)return ReturnAction::Wait;
        expired_=true;
        return ReturnAction::UnreadableTimeout;
    }
public:
    static constexpr Id RetryMs=1000;
    ReturnAction AtMenu(Id token)const{
        return request_.Claimed(token)?ReturnAction::MenuReached:ReturnAction::Retire;
    }
    ReturnAction ConfirmMenu(Lifetime& guest,Lifetime& board,std::atomic<Id>& back,std::atomic<Id>& next)const{
        // The next setup can start before the next timed recovery sample.
        const auto token=guest.Active();
        guest.Finish(token);
        board.Finish(board.Active());
        back=0;next=0;
        return AtMenu(token);
    }
    template<class Source> ReturnAction DetachedNext(Id token,Id pressed,Id now,Source& source){
        if(!token||!pressed||now<pressed||now-pressed>200||request_.Claimed(token))return ReturnAction::Wait;
        if(!source.TaskReady()||!source.Detached(token))return ReturnAction::Wait;
        // Both exit paths run serially on the UI frame. A refused call can
        // be retried by releasing and pressing Next again.
        if(!source.Quit())return ReturnAction::CallRefused;
        request_.Claim(token);
        return ReturnAction::MappedNext;
    }
    template<class Source> ReturnAction Frame(Id token,Id now,Source& source){
        using Scene=native_join::Scene;
        if(!token)return ReturnAction::Wait;
        if(token!=token_){token_=token;next_=0;ResetSample();}
        if(now<next_)return ReturnAction::Wait;
        next_=now+ReturnDeadline::SampleMs;
        const auto state=source.Session(token);
        if(!state.ticket)return ReturnAction::Retire;
        if(state.scene==Scene::Menu&&source.MenuActive())return AtMenu(token);
        if(!state.current)return ReturnAction::Retire;
        const auto post=state.scene==Scene::Hub?source.Post(token):PostProgress::Unreadable;
        if(post==PostProgress::Finished)return ReturnAction::Retire;
        const bool back=source.TakeBack(token);
        if(!state.gone||state.scene!=Scene::Hub||request_.Claimed(token)){ResetSample();return ReturnAction::Wait;}
        auto fg=source.Surface(token,now);
        if(fg==Foreground::Stranded&&post==PostProgress::Unreadable)fg=Foreground::Unreadable;
        source.Count(fg);
        if(fg==Foreground::Unreadable)return Unreadable(now);
        unknown_=expired_=false;
        const bool due=deadline_.Due(token,state.ticket,now,true,fg);
        if(!due&&!(back&&(fg==Foreground::Scores||fg==Foreground::Stranded)))return ReturnAction::Wait;
        if(!source.TaskReady())return ReturnAction::TaskUnavailable;
        const auto finalFg=source.Surface(token,now);
        if(finalFg!=fg){
            source.Count(finalFg);
            if(finalFg==Foreground::Unreadable)return Unreadable(now);
            ResetSample();return ReturnAction::Wait;
        }
        const auto finalPost=source.Post(token);
        if(finalPost==PostProgress::Finished)return ReturnAction::Retire;
        if(finalPost==PostProgress::Unreadable){source.Count(Foreground::Unreadable);return Unreadable(now);}
        if(source.Session(token)!=state){ResetSample();return ReturnAction::Wait;}
        if(!request_.Claim(token))return ReturnAction::Wait;
        if(!source.Quit())return ReturnAction::CallRefused;
        return back?ReturnAction::MappedBack:ReturnAction::Automatic;
    }
};
}
