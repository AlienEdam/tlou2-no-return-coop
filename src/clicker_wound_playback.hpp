#pragma once
#include "clicker_reaction.hpp"

namespace standalone::clicker_reaction {

// A selected target can appear in the action handles before a second performer
// is enrolled. Require the infected to own the only authored and registered role.
template<class Handle,class Rows>
Control SoloControl(Handle victim,Id body,const std::array<Handle,4>& handles,
                    const std::array<Id,3>& tracks,bool targetVerified,const Rows& rows){
    if(!tracks[0]||handles[0].slot!=victim.slot||handles[0].generation!=victim.generation)
        return Control::Unreadable;
    if(tracks[1]||tracks[2]||handles[2].slot||handles[2].generation||handles[3].slot||handles[3].generation)
        return Control::PhysicalPair;
    if((handles[1].slot||handles[1].generation)&&!targetVerified)return Control::Unreadable;
    unsigned owners{};
    for(const auto& row:rows){
        if(!row.address)continue;
        if(!row.process.live)return Control::Unreadable;
        if(row.process.live!=body)return Control::PhysicalPair;
        if(row.process.slot!=victim.slot||row.process.generation!=victim.generation)return Control::Unreadable;
        ++owners;
    }
    return owners==1?Control::Solo:Control::Unreadable;
}

template<class Game,class Bound,class ReadControl,class CanStart,class Frame>
Playback PresentLayer(const Row& wound,Id entity,Id now,float oneWay,const Game& game,
                      Bound bound,ReadControl readControl,CanStart canStart,Frame frame){
    using P=Presentation;
    auto play=wound.playback;
    const bool verifiedStun=(wound.SignedImpact()&&wound.peer.nativeStun==2&&wound.peer.window.Valid())||
                            (wound.settledBullet&&DirectionalStun(wound.peer.symbol));
    const auto stop=[&](P state){play.state=state;play.exit=now;play.exitFrame=frame();return play;};
    const auto record=[&](ControlRead control){
        if(play.firstControl.kind==Control::Unchecked)play.firstControl=control;
        play.lastControl=control;
    };
    const auto allowed=[&]{
        const auto control=readControl();
        record(control);
        return control.kind==Control::Free||(control.kind==Control::Solo&&verifiedStun);
    };
    const auto blocked=[&]{
        if(play.lastControl.kind!=Control::Unreadable)return stop(P::Yielded);
        // Missing control cannot consume a pending signed retry or an issued layer's timer.
        if(!wound.peer.endTick&&!play.nativeRequested&&
           ((wound.peer.deferred.Valid()&&!wound.peer.window.Valid())||
            (wound.kneeWithdrawn&&play.knee.submitted&&now<play.ordinaryUntil)))return play;
        if(verifiedStun&&play.state==P::Waiting&&!wound.peer.endTick&&wound.peerAt&&now>=wound.peerAt&&
           now-wound.peerAt<StunSearch::windowMs){++play.unreadableWaits;return play;}
        return stop(P::Unavailable);
    };
    if(wound.superseded||!bound()){
        record({wound.superseded?Control::Superseded:Control::TargetChanged});return stop(P::Yielded);
    }
    const auto clip=wound.peer.symbol;
    const auto phase=game.CurrentPhase(entity,clip);
    if((wound.settledBullet||wound.SignedImpact())&&play.state==P::Waiting){
        if(!wound.peer.firstFrame&&wound.peer.firstTick)return stop(P::Unavailable);
        if(!wound.peerAt||now<wound.peerAt||now-wound.peerAt>StunSearch::windowMs||
           (wound.at&&(now<wound.at||now-wound.at>WitnessLifeMs)))return stop(P::Unavailable);
        if(wound.priorSameClip&&!play.sawClear){
            if(!phase||*phase!=0.f)return wound.peer.endTick?stop(P::Ended):play;
            play.sawClear=true;
        }
    }
    // An evaluated stock layer can coexist with an occupied action. Observing it never writes that action.
    if((wound.settledBullet||wound.SignedImpact())&&(play.state==P::Waiting||play.state==P::Stock)&&
       phase&&std::isfinite(*phase)&&*phase>0.f&&*phase<=1.f){
        const auto control=readControl();record(control);
        if(control.kind==Control::TargetChanged||control.kind==Control::Superseded||!bound())return stop(P::Yielded);
        if(!play.firstTick){play.firstTick=now;play.firstFrame=frame();play.began=now;play.beganFrame=play.firstFrame;}
        play.phase=*phase;
        // A stock layer is read-only, including inside a physical pair. If END
        // arrived after adoption, the draw callback may still complete this frame.
        const bool watchStock=play.state==P::Stock&&!wound.draw.contribution.frame&&
            now>=wound.peerAt&&now-wound.peerAt<StunSearch::windowMs;
        if((wound.peer.endTick||*phase==1.f)&&!watchStock)return stop(P::Ended);
        play.state=P::Stock;return play;
    }
    if(play.state==P::Waiting&&play.unreadableWaits&&!wound.peer.endTick&&
       (now<wound.peerAt||now-wound.peerAt>=StunSearch::windowMs))return stop(P::Unavailable);
    if(!allowed())return blocked();
    if(phase&&*phase>0.f){
        if(!play.firstTick){play.firstTick=now;play.firstFrame=frame();}
        play.phase=*phase;
    }
    // The accepted layer can be picked up by the animation worker after the
    // script receives END. Keep only that already-owned submission, inside the
    // original receipt window. Occupation and generation checks above still win.
    if(wound.settledBullet&&play.state==P::Witness&&(wound.peer.endTick||(play.firstTick&&(!phase||*phase==0.f)))&&!wound.draw.contribution.frame&&
       now>=wound.peerAt&&now-wound.peerAt<StunSearch::windowMs)return play;
    if(wound.peer.endTick||(play.firstTick&&phase&&*phase>=1.f)){
        if(play.state==P::Witness&&phase&&*phase<1.f&&allowed())game.Fade(entity,clip,.15f);
        return stop(P::Ended);
    }
    if(play.state==P::Waiting){
        if(phase&&*phase>0.f){play.state=P::Stock;play.began=now;return play;}
        const float seconds=game.Seconds(entity,clip);
        if(!(seconds>.2f&&seconds<30.f))return play;
        if(!wound.peerAt||now<wound.peerAt)return stop(P::Unavailable);
        float ageMs=static_cast<float>(now-wound.peerAt)+std::clamp(oneWay,0.f,250.f);
        if(wound.SignedImpact())ageMs+=static_cast<float>(wound.peer.sendAgeMs);
        if(wound.settledBullet&&wound.at&&wound.peer.firstTick>=wound.peer.onset){
            // The local debit can precede a retransmitted evaluation. Compare elapsed
            // intervals on each seat without subtracting one PC's ticks from the other's.
            const auto sinceHit=now-wound.at;
            const auto toEvaluation=wound.peer.firstTick-wound.peer.onset;
            if(sinceHit>toEvaluation)ageMs=(std::max)(ageMs,static_cast<float>(sinceHit-toEvaluation));
        }
        const float at=wound.peer.firstPhase+ageMs/(1000.f*seconds);
        if(!std::isfinite(at)||at>=1.f)return stop(P::Unavailable);
        bool denied=false;
        const bool started=game.PlayLayer(entity,clip,nullptr,at,.10f,[&]{
            if(!allowed()){denied=true;return false;}
            if(canStart())return true;
            play.lastControl={Control::Superseded};denied=true;return false;
        });
        if(!started)return denied?blocked():stop(P::Unavailable);
        play.state=P::Witness;play.began=now;play.beganFrame=frame();play.submittedPhase=at;
        play.startedOnSolo=play.lastControl.kind==Control::Solo;
    }else if((play.firstTick&&(!phase||*phase==0.f))||(play.began&&now-play.began>30000))return stop(P::Ended);
    return play;
}
}
