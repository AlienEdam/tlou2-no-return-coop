// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "clicker_reaction.hpp"

namespace standalone::clicker_reaction {
struct TimerSample {
    unsigned action{},flags{};
    std::int64_t deadline{},clock{};
    bool Active()const{return action==1&&(flags&NativeWindow::mask);}
    // The controller advances by 1288490188.8 units per millisecond.
    static constexpr std::int64_t Span(unsigned ms){return 6442450944LL*ms/5;}
    NativeWindow Cap(NativeWindow w)const{
        if(deadline<=clock||clock<0)return {};
        if(deadline==0x7000000000000000LL)return w; // An adopted clip, never a timer we can shorten.
        // Invert Span's integer division without losing a whole millisecond.
        if(deadline-clock<Span(w.milliseconds))w.milliseconds=static_cast<unsigned>(((deadline-clock)*5+4)/6442450944LL);
        return w;
    }
};

// Present already excludes nested service of this row. Commit the first
// reservation only at the last check, before stock can re-enter the script.
template<class Game,class Start>
void RequestOwnerStun(auto& book,const Row& r,Playback& p,Game& game,Id ctl,Id now,NativeWindow remaining,Start start){
    if(game.Blocked()){p.firstPending=game.busy;return;}
    if(game.Controller()!=ctl)return;
    const char* result="not issued";
    Id issued{};
    NativeWindow request{};
    const auto deadline=start(result,[&]{
        if(game.Blocked()){p.firstPending=game.busy;return NativeWindow{};}
        if(game.Controller()!=ctl)return NativeWindow{};
        const auto tick=game.Now();
        if(tick<now)return NativeWindow{};
        auto w=remaining.Aged(tick-now);
        if(!w.Valid())return NativeWindow{};
        Id through{};
        const auto permit=book.FollowCurrent(r,p,tick,through,Ledger::Decision::First);
        if(permit!=Ledger::Permit::Yes){
            p.firstPending=permit==Ledger::Permit::Busy;
            return NativeWindow{};
        }
        w.milliseconds=static_cast<unsigned>((std::min)(Id(w.milliseconds),through-tick));
        issued=tick;request=w;
        return w;
    });
    if(p.firstPending)return;
    // A real refusal is terminal. A missed lock above leaves no receipt.
    p.nativeRequested=true;p.nativeController=ctl;p.nativeFlags=remaining.flags;p.nativeDeadline=deadline;
    p.stunReceipt.result=result;p.stunReceipt.tick=issued;p.stunReceipt.requested=request;
}

// The signed stun and its local animation have independent lifetimes. Once
// the clip has been submitted, never replay a hit or restart that layer here.
template<class Game>
void FollowStun(auto& book,const Row& r,Playback& p,Game& game,wd::Probe& probe){
    using Permit=Ledger::Permit;
    auto& f=p.follow;
    if(f.stopped||(!f.active&&!r.OwnerStun()))return;
    const auto ticket=r.DeadlineTicket();
    Id through=r.AllowedEnd(p);
    const auto stop=[&](const char* why){
        p.firstPending=false;f.active=false;f.stopped=why;
        if(p.state<Presentation::Ended){
            p.state=Presentation::Ended;p.exit=game.Now();p.exitFrame=game.Frame();
        }
        probe.Stop(ticket,why,game.Now(),through,f.attempts);
        if(p.nativeDeadline){
            game.End(p);
            p.nativeDeadline=0;
        }
    };
    const auto check=[&](Permit verdict){
        switch(verdict){
        case Permit::Yes:return true;
        case Permit::Busy:case Permit::Cooldown:break;
        case Permit::End:stop("owner ended or withdrew");break;
        case Permit::Replaced:stop("newer hit");break;
        case Permit::Expired:stop("owner time exhausted");break;
        case Permit::Limit:stop("life retry limit");break;
        default:stop("hit or life changed");break;
        }
        return false;
    };
    if(r.peer.endTick||r.kneeWithdrawn)return stop("owner ended or withdrew");
    if(r.superseded||r.followReplaced)return stop("newer hit");
    if(!r.OwnerStun()||r.priorSameClip)return stop("unverified owner stun");
    const auto now=game.Now();
    if(p.firstPending){
        if(now<r.peerAt||now-r.peerAt>StunSearch::windowMs||now>=through)return stop("first request expired");
        return;
    }
    const bool first=!f.active;
    if(first){
        if(!p.nativeDeadline){
            if(p.nativeRequested)return stop("initial request unverified or refused");
            if(r.playback.firstPending)return stop("deferred first request no longer eligible");
            // Adopt only a verified active selection on the settled body.
            if(!game.Adopt())return;
        }else{
            const auto& receipt=p.stunReceipt;
            if(!receipt.tick||!receipt.requested.Valid()||receipt.requested.flags!=r.peer.window.flags||
               p.nativeDeadline<=0||p.nativeDeadline==0x7000000000000000LL)return stop("invalid timer receipt");
        }
        f.controller=p.nativeDeadline?p.nativeController:r.sample.controller;
        f.expected=p.nativeDeadline;
        f.flags=r.peer.window.flags;
        f.active=true;
    }
    if(now<r.peerAt||now>=through)return stop("owner time exhausted");
    // A busy ledger cannot authorize a request. Its snapshot still bounds
    // a running timer we own. Never write to an adopted stock timer.
    const auto inspect=[&](const TimerSample& sample,Id tick){
        const auto verdict=book.FollowCurrent(r,p,tick,through);
        if(verdict!=Permit::Busy&&!check(verdict))return false;
        if(tick<now||tick>=through){stop("owner time exhausted");return false;}
        if(sample.clock<0||sample.deadline<=sample.clock){stop("timer expired");return false;}
        if(sample.Active()&&p.nativeDeadline){
            const auto ms=static_cast<unsigned>(through-tick);
            const auto span=TimerSample::Span(ms);
            // Subtracting two sampled clocks can round the interval up one
            // controller tick. Do not rewrite an already matching timer.
            if(sample.deadline-sample.clock>span+(ms%5!=0)){
                const auto earlier=sample.clock+span;
                if(!game.Shorten(p,earlier)){stop("controller or timer replaced");return false;}
                f.expected=p.nativeDeadline=earlier;
            }
        }
        return verdict==Permit::Yes;
    };
    const auto reason=game.Blocked();
    if(reason&&!game.busy)return stop(reason);
    const auto state=game.Timer(f.controller);
    if(!state||!state->deadline||state->flags!=f.flags||
       (f.expected&&state->deadline!=f.expected))return stop("controller or timer replaced");
    if(!f.expected){
        if(!state->Active())return stop("unverified stock adoption");
        f.expected=state->deadline;
    }
    p.stunReceipt.Observe(now,state->Active());
    if(!inspect(*state,game.Now())||state->Active()||reason)return;
    // An unnumbered knee sender cannot reliably signal loss of proof.
    // Preserve the initial request and stop only on an observed clear.
    if(r.peer.knee&&!r.peer.copyNumber)return stop("unnumbered knee cleared");
    // Wait for a distinct service tick, then recover the first clear immediately.
    // Later clears share the same rate and count limits across hits on this life.
    if(first||now<=p.stunReceipt.tick||(f.lastAttempt&&now-f.lastAttempt<StunSearch::windowMs))return;
    const char* outcome="not issued";
    const char* blocked=nullptr;
    auto permit=Permit::Yes;
    NativeWindow request{};
    Id issued{};bool restored{};
    const auto deadline=game.Reenter(f.controller,outcome,[&]{
        if((blocked=game.Blocked())){
            if(game.busy){blocked=nullptr;permit=Permit::Busy;}
            return NativeWindow{};
        }
        const auto fresh=game.Timer(f.controller);
        if(!fresh||fresh->deadline!=f.expected||fresh->flags!=f.flags){
            blocked="timer changed before request";
            return NativeWindow{};
        }
        const auto tick=game.Now();
        if(fresh->Active()){restored=true;inspect(*fresh,tick);return NativeWindow{};}
        auto w=fresh->Cap(r.peer.window);
        if(tick<now||!w.Valid()){blocked="timer expired before request";return NativeWindow{};}
        permit=book.FollowCurrent(r,p,tick,through,Ledger::Decision::Retry);
        if(permit!=Permit::Yes)return NativeWindow{};
        w.milliseconds=static_cast<unsigned>((std::min)(Id(w.milliseconds),through-tick));
        issued=tick;request=w;
        return w;
    });
    if(blocked)return stop(blocked);
    if(restored||!check(permit))return;
    if(!issued)return stop(outcome);
    f.lastAttempt=issued;++f.attempts;
    probe.Reentry(ticket,f.attempts,outcome,issued,f.controller,request.flags,request.milliseconds,
                  deadline,through,state->action,f.expected);
    if(deadline<=0||deadline==0x7000000000000000LL)return stop(outcome);
    f.expected=p.nativeDeadline=deadline;
    p.nativeRequested=true;p.nativeController=f.controller;p.nativeFlags=request.flags;
    if(const auto conflict=game.Blocked();conflict&&!game.busy)return stop(conflict);
    const auto after=game.Timer(f.controller);
    if(!after||after->deadline!=deadline||after->flags!=f.flags)return stop("controller or timer replaced");
    inspect(*after,game.Now());
}
}
