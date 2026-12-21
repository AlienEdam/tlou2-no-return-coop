#pragma once
#include "failed_board.hpp"
#include "lib/join-run/flow.hpp"

namespace standalone::failed_board {
// Guest Back and automatic return require an absent host and an unobstructed UI.
inline Id DisconnectedGuestAttempt(const native_join::Flow& flow,bool session,bool peer,bool modal){
    if(session||peer||modal||!flow.Client())return 0;
    return flow.OfflineResultsAttempt();
}
struct ExitForeground {
    Incarnation widget{};
    Id postState{},top{};
    bool operator==(const ExitForeground&)const=default;
};
inline bool UnobstructedGuestBoard(bool tutorial,bool waitingForInfo,int pendingPages,bool focusOutsideBoard,Id infoChanged,Id now){
    return !tutorial&&!waitingForInfo&&!pendingPages&&!focusOutsideBoard&&
           (!infoChanged||(now>=infoChanged&&now-infoChanged>=750));
}
class GuestBack {
    Id token_{},attempt_{},since_{},submitted_{};
    ExitForeground foreground_{};
    bool armed_{};
public:
    void Sample(Id token,Id attempt,Id now,const ExitForeground& seen){
        if(!token||!attempt||!seen.widget.slot||!seen.widget.generation){*this={};return;}
        if(token!=token_||attempt!=attempt_||seen!=foreground_||now<since_){
            *this={};token_=token;attempt_=attempt;foreground_=seen;since_=now;
        }
    }
    bool Ready(Id token,Id attempt,Id now)const{
        return token&&token==token_&&attempt==attempt_&&now>=since_&&now-since_>=1500&&
               (!submitted_||(now>=submitted_&&now-submitted_>=3500));
    }
    bool Press(Id token,Id attempt,Id now,bool back){
        if(!Ready(token,attempt,now))return false;
        if(!back){armed_=true;return false;}
        if(!armed_)return false;
        armed_=false;
        return true;
    }
    const ExitForeground& Foreground()const{return foreground_;}
    void Submitted(Id now){submitted_=now;armed_=false;}
};
}
