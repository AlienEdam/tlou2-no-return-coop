// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive_pose.hpp"
#include "coop_revive_track_render.hpp"
#include <atomic>
#include <bit>
#include <optional>

namespace standalone::coop_revive_play::performers {
struct Body {
    std::uintptr_t object{},slot{};
    Id sid{};
    unsigned generation{};
    bool operator==(const Body&)const=default;
    explicit operator bool()const{return object&&slot&&sid&&generation;}
};
struct Pair {
    Id binding{},episode{};
    std::array<Body,2> seats{};
    unsigned patient{};
    Id attempt{};
    bool operator==(const Pair&)const=default;
    unsigned Helper()const{return 1-patient;}
};
enum class Mode { Off, StockPair, Reach, Stance };
inline bool PatientStandby(const coop_revive::View& v,Mode mode,bool falling){
    return !v.deferFall&&v.localDown&&!v.terminal&&!v.beingHelped&&!v.restorePending&&mode==Mode::Off&&!falling;
}
struct FallLife {
    Id normalEnd{},clipEnd{};
    bool keptForHold{};
    bool Keep(const coop_revive::View& v,Id episode,Id now){
        if(!v.localDown||v.terminal||v.localEpisode!=episode||now>=clipEnd)return false;
        if(v.beingHelped||v.restorePending)keptForHold=true;
        return keptForHold||now<normalEnd;
    }
};
inline bool FirstDown(const coop_revive::View& v,Id previous){
    return !v.deferFall&&v.localDown&&!v.terminal&&v.localEpisode&&v.localEpisode!=previous;
}
enum class RiseResult { Waiting,Standing,Moving };
struct PatientStance {
    bool attempted{},dispatched{},flat{};
    bool owner{},counted{}; // Owner: this PC's own player.
    float startX{},startZ{};
    template<class Posture,class MoveInput,class Stand>
    RiseResult Advance(std::optional<Posture> posture,Posture upright,Posture prone,bool request,float x,float z,MoveInput moveInput,Stand stand){
        if(posture)flat=*posture==prone;
        if(posture==upright)return RiseResult::Standing;
        // A fresh confirmed patient can receive one Stand even when the query
        // is unavailable. Later requests require a positive low-posture read.
        // A key press is not movement while the body is still flat. In r826 play
        // that ended the requests and left the patient stuck on the ground.
        // Crawling is not getting up either. In r842 play the host held a key, crawled
        // away between two requests and stayed on the ground for a minute.
        if(attempted&&((std::hypot(x-startX,z-startZ)>.30f&&!(owner&&flat))||(!flat&&moveInput()))){flat=false;return RiseResult::Moving;}
        if(request&&(posture||!dispatched)){
            if(!attempted){attempted=true;startX=x;startZ=z;}
            if(stand())dispatched=true;
        }
        return RiseResult::Waiting;
    }
};
// The normal player graph runs underneath the authored lift. Start its posture
// change on the same confirmed rescue, before the upright overlay fades away.
struct PatientRise {
    Body body{};
    static constexpr Id RiseMs=1300,FlatMs=10000,SettleMs=700;
    Id binding{},episode{},until{},retryAt{},began{},upAt{};
    bool observedDown{},confirmed{};
    PatientStance stance{};
    // The authored finish waits only for the ordinary rise.
    bool Rising(Id now)const{return until&&!upAt&&now-began<RiseMs;}
    bool NeedsFrame(Id rescued)const{return until||(observedDown&&!confirmed&&episode==rescued);}
    template<class Stand> void Tick(const coop_revive::View& v,unsigned seat,const Body& current,Id now,Stand stand){
        const auto id=seat?v.remoteEpisode:v.localEpisode;
        if(!current||!v.binding||!id||v.terminal){*this={};return;}
        if(current!=body||v.binding!=binding||episode!=id){
            *this={};body=current;binding=v.binding;episode=id;stance.owner=!seat;
        }
        if(seat?v.remoteDown:v.localDown){observedDown=true;return;}
        const auto rescued=seat?v.remoteRescuedEpisode:v.localRescuedEpisode;
        if(rescued!=episode||!observedDown)return;
        if(until&&now>=until&&!(!seat&&(stance.flat||upAt)&&now-began<FlatMs))until=0;
        if(seat&&!v.negotiated)return;
        if(!confirmed){
            confirmed=true;began=now;until=now+RiseMs;
        }
        // Helping from the ground keeps this player prone. The rescue owns their posture.
        if(!seat&&v.helping)until=0;
        if(!until)return;
        // The game can put the player back on the ground right after it stood up, so
        // up only counts once it has lasted. Until then nothing new is asked.
        const bool request=now>=retryAt&&(!upAt||stance.flat);
        if(stand(request)){
            if(!upAt)upAt=now;
            if(seat||now-upAt>=SettleMs)until=0;
            return;
        }
        if(upAt&&stance.flat)upAt=0;
        else if(upAt&&now-upAt>=SettleMs){until=0;return;}
        if(request)retryAt=now+150;
    }
};
inline bool AdoptFall(std::optional<float> phase){return phase&&*phase>.001f&&*phase<1.f;}
enum class Role { Patient, Helper };
inline constexpr unsigned StockFrames=270,StartFrame=24,HoldFrame=74,EndFrame=150;
inline constexpr float HoldSpeed=(HoldFrame-StartFrame)*1000.f/(30.f*coop_revive::HoldMs);
inline constexpr float ExitSpeed=2.f;
inline constexpr Id ExitMs=(EndFrame-HoldFrame)*1000/60;
inline float ExpectedPhase(unsigned ms){
    return (StartFrame+(HoldFrame-StartFrame)*float((std::min)(ms,coop_revive::HoldMs))/coop_revive::HoldMs)/StockFrames;
}
inline std::optional<Pair> Active(const coop_revive::View& v,const std::array<Body,2>& seats){
    if(!v.binding||!v.negotiated||v.terminal||!seats[0]||!seats[1]||seats[0].object==seats[1].object)return {};
    if(v.localDown&&!v.remoteDown&&(v.beingHelped||v.restorePending)&&v.localEpisode)return Pair{v.binding,v.localEpisode,seats,0,v.rescueAttempt};
    if(!v.localDown&&v.remoteDown&&v.helping&&v.remoteEpisode)return Pair{v.binding,v.remoteEpisode,seats,1,v.rescueAttempt};
    return {};
}
inline bool Confirmed(const Pair& p,const coop_revive::View& v){
    return !v.terminal&&p.binding==v.binding&&(p.patient==0?
        !v.localDown&&v.localRescuedEpisode==p.episode:!v.remoteDown&&v.remoteRescuedEpisode==p.episode);
}
// Read by the partner's native animation worker. The actor/generation pair and
// its expiration are published together; recycled puppet objects never match.
struct Drawing {
    std::uintptr_t actor{};unsigned generation{};Id expires{};
    bool For(std::uintptr_t who,unsigned gen,Id now)const{
        return who&&who==actor&&gen&&gen==generation&&now<=expires&&expires-now<=250;
    }
};
class DrawingLease {
    std::atomic<std::uintptr_t> actor{};
    std::atomic<unsigned> generation{},version{};
    std::atomic<Id> expires{};
public:
    bool Active()const{return expires.load(std::memory_order_acquire)!=0;}
    // The scripted presentation is the only writer. Render does one atomic
    // clock read when idle and never takes a lock or spins against that writer.
    void store(const Drawing& value){
        version.fetch_add(1,std::memory_order_acq_rel);
        actor.store(value.actor,std::memory_order_relaxed);
        generation.store(value.generation,std::memory_order_relaxed);
        expires.store(value.expires,std::memory_order_release);
        version.fetch_add(1,std::memory_order_release);
    }
    bool For(std::uintptr_t who,unsigned gen,Id now)const{
        if(!Active())return false;
        const auto before=version.load(std::memory_order_acquire);
        if(before&1)return false;
        const Drawing snapshot{actor.load(),generation.load(),expires.load()};
        return snapshot.For(who,gen,now)&&version.load(std::memory_order_acquire)==before;
    }
};
inline DrawingLease drawing;
inline std::atomic<Id> observedNative{};
inline float Qualified(Id wanted,Id found,unsigned bodyHierarchy,unsigned clipHierarchy,unsigned frames,float fps){
    return wanted&&wanted==found&&bodyHierarchy&&bodyHierarchy==clipHierarchy&&frames>1&&std::isfinite(fps)&&fps>=12.f&&fps<=120.f
        ? float(frames-1)/fps : 0.f;
}
template<class Stance,class Read> std::optional<Stance> ReadStance(Stance prone,Stance crouch,Stance stand,Read read){
    const auto down=read(prone);
    if(!down)return {};
    if(*down)return prone;
    const auto low=read(crouch);
    if(!low)return {};
    return *low?crouch:stand;
}
inline bool RemoteDrawable(Mode mode,bool confirmedBase,unsigned helper,Id armSeen,Id now){
    return mode==Mode::StockPair||confirmedBase||
        (mode==Mode::Reach&&helper==1&&armSeen&&now>=armSeen&&now-armSeen<=300);
}
template<class CurrentAndStart,class Fade> bool BeginBoth(CurrentAndStart start,Fade fade){
    if(!start(0))return false;
    if(start(1))return true;
    fade(0);return false;
}
inline std::optional<float> ReadPhase(bool ok,Id bits){
    if(!ok||bits==UINT64_MAX)return {};
    const auto value=std::bit_cast<float>(static_cast<std::uint32_t>(bits));
    if(!std::isfinite(value)||value<=.035f||value>=.95f)return {};
    return value;
}
enum class ArmStep { Advance, Freeze, Confirm, Retry };
inline ArmStep CheckArm(std::optional<float> phase,float prior,unsigned attempts){
    if(!phase||*phase<.15f)return attempts>=2?ArmStep::Retry:ArmStep::Advance;
    if(*phase>.65f)return ArmStep::Retry;
    if(prior<0.f)return ArmStep::Freeze;
    if(std::abs(*phase-prior)<=.028f)return ArmStep::Confirm;
    return attempts>=2?ArmStep::Retry:ArmStep::Freeze;
}

struct Show {
    Pair pair{};Mode mode=Mode::Off;
    std::optional<revive_tracks::Plan> authored;
    revive_tracks::HoldClock visualHold;
    revive_tracks::Root anchor{};
    std::array<revive_tracks::Root,2> origin{};
    std::array<float,2> rootScale{{1.f,1.f}};
    Id frameTime{},began{},exitBegan{},exitLength=ExitMs,retryAt{},savedWeapon{};
    unsigned progress{};
    Id next{},grabAt{},end{},clip{},gesture{},restoringAt{},armSeen{},releasedUntil{};
    unsigned attempt{},phaseProbes{};
    float lastArmPhase=-1.f;
    bool exiting{},held{},remoteBase{},helperAdjusted{},blendOut=true,reacquired{};
    std::array<float,2> rate{{-1.f,-1.f}};
    template<class Output> void Stop(Output& out,bool recovered){
        if(mode!=Mode::Off)out.Release(*this,recovered);
        *this={};
    }
    template<class Output> void Tick(const coop_revive::View& v,const std::array<Body,2>& bodies,Id now,Output& out,bool patientRising=false){
        auto active=Active(v,bodies);
        const unsigned previousProgress=progress;
        frameTime=now;progress=v.progressMs;
        if(releasedUntil){
            const bool current=now<=releasedUntil&&v.negotiated&&!v.terminal&&!v.localDown&&
                pair.binding==v.binding&&pair.seats==bodies&&pair.episode==v.remoteEpisode&&!active&&!v.awaitingReply&&!v.releaseToRetry&&!v.retryPending;
            if(!current){revive_tracks::drawing.Release(now,false);*this={};}
            else if(Confirmed(pair,v)){releasedUntil=0;reacquired=true;mode=Mode::StockPair;}
            else return;
        }
        const bool same=mode!=Mode::Off&&pair.binding==v.binding&&bodies==pair.seats;
        if(active&&same&&v.restorePending&&!active->attempt&&active->episode==pair.episode)active->attempt=pair.attempt;
        const bool recovered=same&&Confirmed(pair,v);
        // The helper drops helping on the patient's verified Restoring packet;
        // only a live pair may bridge that packet to the owner-confirmed Standing.
        if(!active&&same&&!exiting&&pair.patient==1&&v.negotiated&&!v.terminal&&!v.localDown&&
           v.remoteDown&&v.patientRestoring&&v.remoteEpisode==pair.episode){
            if(!restoringAt)restoringAt=now;
            if(now>=restoringAt&&now-restoringAt<=1000)active=pair;
        }else restoringAt=0;
        const auto episode=pair.patient?v.remoteEpisode:v.localEpisode;
        if(mode!=Mode::Off&&(!same||v.terminal||episode!=pair.episode||(active&&*active!=pair))){blendOut=false;Stop(out,false);}
        if(mode!=Mode::Off&&exiting){
            const bool finished=now>=end&&(!authored||!patientRising);
            if(!recovered||finished||active||out.ExitMovement(*this))Stop(out,recovered);
            else {out.Own(*this,now);return;}
        }
        if(mode!=Mode::Off&&!active){
            if(!recovered){
                // The helper may release after the patient's five seconds and before its signed
                // Standing arrives. Release the visible hold now; only the same late acknowledgement
                // can reacquire these two bodies for the original finishing tracks.
                if(authored&&pair.patient==1&&v.negotiated&&!v.terminal&&!v.localDown&&v.remoteDown&&
                   !v.awaitingReply&&!v.releaseToRetry&&!v.retryPending&&!restoringAt&&previousProgress>=coop_revive::HoldMs-400){
                    out.Release(*this,false);mode=Mode::Off;releasedUntil=now+1000;savedWeapon=0;return;
                }
                Stop(out,false);return;
            }
            if(mode==Mode::StockPair&&out.Finish(*this)){
                exiting=true;exitBegan=now;end=now+exitLength;out.Own(*this,now);return;
            }
            Stop(out,true);return;
        }
        if(!active)return;
        if(mode==Mode::Off){
            pair=*active;frameTime=now;progress=v.progressMs;
            mode=out.BeginPair(*this,v.progressMs)?Mode::StockPair:Mode::Stance;
            if(mode==Mode::Stance)out.BeginFallback(*this,now,v.progressMs);
        }
        if(mode==Mode::StockPair&&!out.MaintainPair(*this,restoringAt?coop_revive::HoldMs:v.progressMs,now)){
            out.LeavePair(*this);mode=Mode::Stance;next=0;
            out.BeginFallback(*this,now,v.progressMs);
        }
        if(mode==Mode::Reach||mode==Mode::Stance)out.MaintainFallback(*this,now);
        out.Own(*this,now);
    }
};
}
