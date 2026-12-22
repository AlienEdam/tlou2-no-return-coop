// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "clicker_reaction.hpp"

namespace standalone::clicker_reaction {
struct TimerSample {
    unsigned action{},flags{};
    std::int64_t deadline{},clock{};
    bool Active()const{return action==1&&(flags&NativeWindow::mask);}
    NativeWindow Cap(NativeWindow w)const{
        if(deadline<=clock||clock<0)return {};
        if(deadline==0x7000000000000000LL)return w; // An adopted clip, never a timer we can shorten.
        const auto ms=double(deadline-clock)/1288490188.8;
        if(ms<w.milliseconds)w.milliseconds=static_cast<unsigned>(ms);
        return w;
    }
};
inline NativeWindow OwnerRemaining(const Row& r,Id now){
    if(!r.peerAt||now<r.peerAt||!std::isfinite(r.peerTransit)||r.peerTransit<0||
       r.peerTransit>=NativeWindow::limit)return {};
    return r.LimitOwner(r.peer.window.Aged(now-r.peerAt).Aged(Id(std::ceil(r.peerTransit))),now);
}

// The signed stun and its local animation have independent lifetimes. Once
// the clip has been submitted, never replay a hit or restart that layer here.
template<class Game>
void FollowStun(Ledger& book,const Row& r,Playback& p,Game& game,wd::Probe& probe){
    using Permit=Ledger::Permit;
    auto& f=p.follow;
    if(f.stopped||(!f.active&&!r.OwnerStun()))return;
    const auto ticket=r.DeadlineTicket();
    const auto stop=[&](const char* why){
        f.active=false;f.stopped=why;
        if(p.state<Presentation::Ended){
            p.state=Presentation::Ended;p.exit=game.Now();p.exitFrame=game.Frame();
        }
        probe.Stop(ticket,why,game.Now(),f.through,f.attempts);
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
    const bool first=!f.active;
    if(first){
        if(!p.nativeDeadline){
            if(p.nativeRequested)return stop("initial request unverified or refused");
            // A matching impact can have entered stock stun on both PCs.
            // Adopt only a verified active selection on the settled body.
            if(!game.Adopt())return;
        }
        const auto remaining=OwnerRemaining(r,now);
        if(!remaining.Valid())return stop("owner time exhausted");
        f.through=now+remaining.milliseconds;
        if(p.nativeDeadline){
            const auto& receipt=p.stunReceipt;
            if(!receipt.tick||!receipt.requested.Valid()||receipt.requested.flags!=r.peer.window.flags||
               p.nativeDeadline<=0||p.nativeDeadline==0x7000000000000000LL)return stop("invalid timer receipt");
            f.through=(std::min)(f.through,receipt.tick+receipt.requested.milliseconds);
        }
        f.controller=p.nativeDeadline?p.nativeController:r.sample.controller;
        f.expected=p.nativeDeadline;
        f.flags=r.peer.window.flags;
        f.active=true;
    }
    if(r.ownerThrough)f.through=(std::min)(f.through,r.ownerThrough);
    const auto timeLeft=[&](Id tick){
        if(tick>=f.through||tick<now)return NativeWindow{};
        auto w=OwnerRemaining(r,tick);
        w.milliseconds=static_cast<unsigned>((std::min)(Id(w.milliseconds),f.through-tick));
        return w;
    };
    if(!timeLeft(game.Now()).Valid())return stop("owner time exhausted");
    if(const auto reason=game.Blocked())return stop(reason);
    if(!check(book.FollowCurrent(r,game.Now(),f.through)))return;
    const auto state=game.Timer(f.controller);
    if(!state||!state->deadline||state->flags!=f.flags||
       (f.expected&&state->deadline!=f.expected))return stop("controller or timer replaced");
    if(!f.expected){
        if(!state->Active())return stop("unverified stock adoption");
        f.expected=state->deadline;
    }
    p.stunReceipt.Observe(now,state->Active());
    if(!state->Cap(timeLeft(game.Now())).Valid())return stop("timer expired");
    if(state->Active())return;
    // Wait for a distinct service tick, then recover the first clear immediately.
    // Later clears share the same rate and count limits across hits on this life.
    if(first||now<=p.stunReceipt.tick||(f.lastAttempt&&now-f.lastAttempt<StunSearch::windowMs))return;
    const char* outcome="not issued";
    const char* blocked=nullptr;
    auto permit=Permit::Yes;
    NativeWindow request{};
    Id issued{};bool restored{};
    const auto deadline=game.Reenter(f.controller,outcome,[&]{
        if((blocked=game.Blocked()))return NativeWindow{};
        const auto fresh=game.Timer(f.controller);
        if(!fresh||fresh->deadline!=f.expected||fresh->flags!=f.flags){
            blocked="timer changed before request";
            return NativeWindow{};
        }
        if(fresh->Active()){restored=true;return NativeWindow{};}
        const auto tick=game.Now();
        auto w=fresh->Cap(timeLeft(tick));
        if(!w.Valid()){blocked="timer expired before request";return NativeWindow{};}
        permit=book.FollowCurrent(r,tick,f.through,true);
        if(permit!=Permit::Yes)return NativeWindow{};
        w.milliseconds=static_cast<unsigned>((std::min)(Id(w.milliseconds),f.through-tick));
        issued=tick;request=w;
        return w;
    });
    if(blocked)return stop(blocked);
    if(!check(permit))return;
    if(!issued){
        if(!restored)return stop(outcome);
        return;
    }
    f.lastAttempt=issued;++f.attempts;
    probe.Reentry(ticket,f.attempts,outcome,issued,f.controller,request.flags,request.milliseconds,
                  deadline,f.through,state->action,f.expected);
    if(deadline<=0||deadline==0x7000000000000000LL)return stop(outcome);
    f.expected=p.nativeDeadline=deadline;
    p.nativeRequested=true;p.nativeController=f.controller;p.nativeFlags=request.flags;
    if(!check(book.FollowCurrent(r,game.Now(),f.through)))return;
    if(!timeLeft(game.Now()).Valid())return stop("owner time exhausted");
    if(const auto reason=game.Blocked())return stop(reason);
}
}
