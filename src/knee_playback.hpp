#pragma once
#include "clicker_reaction.hpp"

namespace standalone::knee_reaction {
namespace cr=clicker_reaction;
using Step=cr::Ledger::KneeStep;

// A guest bullet can leave the stock controller kneeling while ordinary
// host playback replaces its movement and pose. Use the same frame guard as
// a physical throw. Never start a layer or request another timer here.
// A clicker headshot staggers on the shooter's PC at once, while the host's
// ordinary movement keeps drawing until its own stun is confirmed (281-559 ms
// in r796 play6). Bridge that wait only. An unconfirmed stun returns to the host.
inline constexpr Id HeadshotBridgeMs=750;
inline bool HeadshotBridge(const cr::Row& r,Id now){
    return r.local.zone==0&&infected_archetype::Clicker(r.key.target.spawner)&&r.local.firstTick&&
        now>=r.local.firstTick&&now-r.local.firstTick<HeadshotBridgeMs;
}
struct GuestKnee {
    Id scope{};
    bool active{};
    template<class Supported,class Verify,class Wound=std::nullptr_t>
    void Read(const cr::Row& r,Id now,std::optional<float> phase,bool verified,
              Supported supported,Verify verify,Wound wound=nullptr){
        active=false;
        const auto miss=[&](unsigned why){
            if(r.shooterBullet&&!r.host)obs::Note(obs::Knee,"guest guard","serial guest generation now firstFailed",
                {r.key.serial,r.key.target.guestId,r.local.generation,now,why});
        };
        if(!enabled||r.host||r.Receiver()||!r.shooterBullet||r.superseded||r.kneeWithdrawn||r.kneeReplaced||
           r.local.thrownImpact||r.local.fromLayer||r.local.endTick||!phase||!(*phase>0&&*phase<1))return miss(1);
        if(!r.local.firstTick){active=verified;return;}
        if(r.local.nativeStun!=2)return miss(2);
        if(now<r.local.firstTick)return miss(3);
        if(!r.local.window.Aged(now-r.local.firstTick).Valid())return miss(4);
        if constexpr(!std::is_same_v<Wound,std::nullptr_t>)
            if(HeadshotBridge(r,now)&&wound(r.local.window.flags)){active=true;return;}
        if(!supported())return miss(5);
        // A later positive read protects only this local frame. It cannot
        // sign a late knee, reopen a withdrawal or extend the original window.
        active=r.local.knee?verified:verify(r.local.window.flags);
        if(!active)miss(r.local.knee?6:7);
    }
    Id operator()(const cr::Row& r)const{
        return active&&r.local.firstFrame&&r.local.nativeStun==2&&r.local.window.Valid()&&!r.kneeWithdrawn?scope:0;
    }
};

inline bool Eligible(const cr::Row& r){
    return enabled&&r.Receiver()&&r.settled&&r.settledBullet&&r.appliedTo&&r.appliedTo.entry==r.slot&&
        r.appliedTo.generation==r.local.generation&&r.peer.knee&&r.peer&&!r.peer.thrownImpact&&!r.peer.fromLayer&&
        r.peer.nativeStun==2&&r.peer.firstFrame&&r.peer.firstTick>=r.peer.onset&&
        r.peer.firstPhase>0.f&&r.peer.firstPhase<1.f&&!r.priorSameClip&&!(r.host&&r.local.nativeStun==2);
}

// Ordinary stun runs first. Only the optional extra request belongs to the knee layer.
template<class Adapter,class Ordinary>
cr::Playback Present(const cr::Row& r,Adapter& game,Ordinary ordinary,cr::Playback p){
    using P=cr::Presentation;
    auto& k=p.knee;
    // A general stock stun is not proof of a kneeling pose. Let the
    // signed timer survive a missed local knee check or a shorter layer.
    const bool following=p.follow.active;
    if(!r.peer.knee||!enabled||k.ordinary||r.kneeWithdrawn||p.follow.stopped||p.state>=P::Ended)return ordinary();
    // A contended ordinary check owns the next pass. The extra knee route
    // must not bypass that guard or extend its admission window.
    if(p.firstPending||(r.playback.firstPending&&!p.nativeRequested))return p;
    // Leave the matching host clip and its ordinary request window to stock playback.
    if(r.KeepHostProjectileLayer()&&r.local.symbol==r.peer.symbol&&!p.nativeRequested&&
       (!r.local.firstFrame||r.HostReactionNeedsStun())&&game.Now()-r.peerAt<=cr::StunSearch::windowMs)return ordinary();
    if(!r.playback.nativeRequested&&p.nativeRequested)k.ordinaryTimer=true;
    const Budget budget{r.peerAt,r.peerTransit,r.peer.window};
    const auto remaining=[&]{
        const auto tick=game.Now();
        const auto w=r.LimitOwner(budget.Remaining(tick),tick);
        if(w.Valid())k.through=tick+w.milliseconds;
        return w;
    };
    const auto stop=[&](const char* reason,bool fade=false){
        if(game.unreadable&&!r.superseded&&!r.peer.endTick&&remaining().Valid()&&
           (k.begun||p.nativeRequested||r.KeepHostProjectileLayer()||game.Now()>r.peerAt+cr::StunSearch::windowMs)){
            if(!k.submitted&&!p.firstTick)k.begun=p.began=0;
            return p;
        }
        if(!k.submitted&&(!p.nativeRequested||k.ordinaryTimer)&&!k.confirmed){
            auto wound=ordinary();wound.knee.ordinary=true;wound.knee.result=reason;return wound;
        }
        if(p.nativeDeadline&&!k.ordinaryTimer&&!following){if(!game.unreadable)game.End(p);p.nativeDeadline=0;}
        if(fade&&k.submitted&&!r.superseded&&game.Free())game.Fade();
        k.result=reason;p.state=P::Ended;p.exit=game.Now();p.exitFrame=game.Frame();
        return p;
    };
    if(!Eligible(r)||r.superseded)return stop("unverified or replaced wound");
    if(r.peer.endTick)return stop("owner ended",true);
    if(!game.Free())return stop("occupied or binding changed");
    if(!game.Current(Step::Check))return stop("binding changed");
    if(!remaining().Valid())return stop("expired or clock unavailable",true);
    const auto ctl=game.Controller();
    if(!ctl||(k.controller&&ctl!=k.controller)||(k.ordinaryTimer&&p.nativeController!=ctl))return stop("controller changed");
    k.controller=ctl;
    const auto phase=game.Phase();
    if(!phase||!std::isfinite(*phase)||*phase<0||*phase>=1.f||
       (p.firstTick&&(*phase==0.f||*phase<p.phase)))return stop("layer ended or replaced");
    const auto observe=[&]{
        k.sample=game.Read();k.checked=game.Now();
        if(k.sample.general>=0)p.stunReceipt.Observe(k.checked,k.sample.general==1);
    };
    observe();
    if(k.sample.general<0||k.sample.knee<0)return p;
    if(!game.Current(Step::Check)||!game.Free()||game.Controller()!=ctl)return stop("target changed during readback");
    if(!k.begun){
        const bool own=k.ordinaryTimer&&p.nativeDeadline&&p.nativeController==ctl&&k.sample.general==1&&k.sample.knee>=0;
        if(!own&&!k.sample.Clear()&&!(k.sample.Both()&&*phase>0))return stop("other or unreadable local reaction");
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
    if(!k.confirmed&&!p.nativeRequested&&!following&&k.sample.Clear()){
        if(p.stunReceipt.firstActive)return stop("previous stun cleared",true);
        p.nativeController=ctl;p.nativeFlags=r.peer.window.flags;
        p.nativeDeadline=game.Start(ctl,p.stunReceipt.result,[&]{
            if(!game.Free()||game.Controller()!=ctl)return Window{};
            const auto tick=game.Now();
            auto w=r.LimitOwner(budget.Remaining(tick),tick);
            if(!w.Valid()||!game.Current(Step::Stun,&w,tick))return Window{};
            k.through=tick+w.milliseconds;
            p.nativeRequested=true;p.stunReceipt.requested=w;p.stunReceipt.tick=tick;
            return w;
        });
        if(!p.nativeDeadline)return stop("native request refused",p.nativeRequested);
        if(!game.Current(Step::Check)||!game.Free()||game.Controller()!=ctl)return stop("occupied after request");
        observe();
        if(k.sample.general<0||k.sample.knee<0)return p;
    }
    if(!game.Current(Step::Check)||!game.Free()||game.Controller()!=ctl)return stop("changed after local check");
    if(!remaining().Valid())return stop("expired during evaluation",true);
    if(!following&&!k.confirmed&&p.nativeRequested&&(k.checked<p.stunReceipt.tick||k.checked-p.stunReceipt.tick>=125))
        return stop("local verification timed out",true);
    if(k.sample.Both()){
        if(!k.confirmed)k.confirmed=k.checked;
        k.result="local stun and knee verified";
    }else if(following){
        k.result="following owner stun, local knee unconfirmed";
    }else if(k.confirmed||!p.nativeRequested){
        return stop(k.confirmed?"local reaction ended":"local knee unconfirmed",true);
    }else k.result="waiting for both local checks";
    return p;
}
}
