#pragma once
#include "clicker_reaction.hpp"

namespace standalone::knee_reaction {
namespace cr=clicker_reaction;
using Step=cr::Ledger::KneeStep;

inline bool Eligible(const cr::Row& r){
    return enabled&&r.Receiver()&&r.settled&&r.settledBullet&&r.appliedTo&&r.appliedTo.entry==r.slot&&
        r.appliedTo.generation==r.local.generation&&r.peer.knee&&r.peer&&!r.peer.thrownImpact&&!r.peer.fromLayer&&
        r.peer.nativeStun==2&&r.peer.firstFrame&&r.peer.firstTick>=r.peer.onset&&
        r.peer.firstPhase>0.f&&r.peer.firstPhase<1.f&&!r.priorSameClip&&!(r.host&&r.local.nativeStun==2);
}

// No damage or grab operations are available here. Only a locally evaluated
// owner clip can lead to a timed request. An unrelated host flinch cannot.
template<class Adapter,class Ordinary>
cr::Playback Present(const cr::Row& r,Adapter& game,Ordinary ordinary,Id now,float oneWay){
    using P=cr::Presentation;
    auto p=r.playback;
    auto& k=p.knee;
    if(!r.peer.knee||!enabled||k.ordinary||r.kneeWithdrawn)return ordinary();
    const auto stop=[&](const char* reason,bool fade=false){
        // Until the first issue the original wound is still intact. Keep it
        // on the ordinary path even if the refusal clears on the next tick.
        if(!k.submitted&&!p.nativeRequested&&!k.confirmed){
            auto wound=ordinary();wound.knee.ordinary=true;wound.knee.result=reason;return wound;
        }
        if(p.nativeDeadline)game.End(p);
        p.nativeDeadline=0;
        if(fade&&k.submitted&&!r.superseded&&game.Free())game.Fade();
        k.result=reason;p.state=P::Ended;p.exit=game.Now();p.exitFrame=game.Frame();
        return p;
    };
    if(!Eligible(r)||r.superseded)return stop("unverified or replaced wound");
    if(r.peer.endTick)return stop("owner ended",true);
    const Budget budget{r.peerAt,r.peerTransit,r.peer.window};
    const auto remaining=[&]{
        const auto tick=game.Now();
        const auto w=budget.Remaining(tick);
        if(w.Valid())k.through=tick+w.milliseconds;
        return w;
    };
    if(!game.Free()){
        if(game.unreadable&&k.submitted&&!p.nativeRequested&&remaining().Valid()&&game.Current(Step::Check))return p;
        return stop("occupied or binding changed");
    }
    if(!game.Current(Step::Check))return stop("binding changed");
    if(!remaining().Valid())return stop("expired or clock unavailable",true);
    const auto ctl=game.Controller();
    if(!ctl||(k.controller&&ctl!=k.controller))return stop("controller changed");
    k.controller=ctl;
    const auto phase=game.Phase();
    if(!phase||!std::isfinite(*phase)||*phase<0||*phase>=1.f||
       (p.firstTick&&(*phase==0.f||*phase<p.phase)))return stop("layer ended or replaced");
    const auto observe=[&]{
        k.sample=game.Read();k.checked=game.Now();
        if(k.sample.general>=0)p.stunReceipt.Observe(k.checked,k.sample.general==1);
    };
    observe();
    if(!game.Current(Step::Check)||!game.Free()||game.Controller()!=ctl)return stop("target changed during readback");
    if(!k.begun){
        if(!k.sample.Clear()&&!(k.sample.Both()&&*phase>0))return stop("other or unreadable local reaction");
        k.begun=p.began=game.Now();p.beganFrame=game.Frame();
        if(*phase==0){
            const float seconds=game.Seconds();
            if(!std::isfinite(seconds)||seconds<=.2f||seconds>=30.f)return stop("clip unavailable");
            const auto elapsed=budget.Age(game.Now());
            if(elapsed>=r.peer.window.milliseconds)return stop("late owner layer");
            const auto age=elapsed+r.peer.sendAgeMs;
            const auto at=r.peer.firstPhase+float(age)/(seconds*1000.f);
            if(!(at>0&&at<1))return stop("clip expired");
            const bool played=game.Play(at,[&]{
                return k.submitted=game.Free()&&game.Controller()==ctl&&remaining().Valid()&&game.Current(Step::Layer);
            });
            if(!played||!k.submitted)return stop("layer refused");
            // Test ordinary eligibility once, on the frame that submitted the layer.
            if(const auto w=cr::OrdinaryStun(r,p,now,oneWay);w.Valid())p.ordinaryUntil=now+w.milliseconds;
            p.state=P::Witness;p.submittedPhase=at;
            k.result="waiting for local evaluation";
            if(!game.Current(Step::Check)||!game.Free())return stop("occupied after layer");
            return p;
        }
        // A positive phase at intake may belong to an older use of this
        // clip. Only adopt a layer whose age fits the settled local hit.
        const float seconds=game.Seconds();
        const auto sampled=game.Now();
        if(!std::isfinite(seconds)||seconds<=.2f||seconds>=30.f||sampled<r.at||
           *phase*seconds*1000.f>float(sampled-r.at+32))return stop("pre-existing layer");
        p.state=P::Stock;
    }
    if(*phase==0.f)return p;
    if(!p.firstTick){p.firstTick=game.Now();p.firstFrame=game.Frame();}
    p.phase=*phase;
    if(!k.confirmed&&!p.nativeRequested&&k.sample.Clear()){
        if(p.stunReceipt.firstActive)return stop("previous stun cleared",true);
        p.nativeController=ctl;p.nativeFlags=r.peer.window.flags;
        p.nativeDeadline=game.Start(ctl,p.stunReceipt.result,[&]{
            if(!game.Free()||game.Controller()!=ctl)return Window{};
            const auto w=remaining();
            if(!w.Valid()||!game.Current(Step::Stun))return Window{};
            p.nativeRequested=true;p.stunReceipt.requested=w;p.stunReceipt.tick=game.Now();
            return w;
        });
        if(!p.nativeDeadline)return stop("native request refused",p.nativeRequested);
        if(!game.Current(Step::Check)||!game.Free()||game.Controller()!=ctl)return stop("occupied after request");
        observe();
    }
    if(!game.Current(Step::Check)||!game.Free()||game.Controller()!=ctl)return stop("changed after local check");
    if(!remaining().Valid())return stop("expired during evaluation",true);
    if(!k.confirmed&&p.nativeRequested&&(k.checked<p.stunReceipt.tick||k.checked-p.stunReceipt.tick>=125))
        return stop("local verification timed out",true);
    if(k.sample.Both()){
        if(!k.confirmed)k.confirmed=k.checked;
        k.result="local stun and knee verified";
    }else if(k.confirmed||!p.nativeRequested){
        return stop(k.confirmed?"local reaction ended":"local knee unconfirmed",true);
    }else k.result="waiting for both local checks";
    return p;
}
}
