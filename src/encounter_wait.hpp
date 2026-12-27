#pragma once
#include "lib/run-join/encounter-join/join_core.hpp"
#include "lib/join-run/shared.hpp"
#include <sstream>

namespace standalone::entry_wait {
namespace ej=encounter_join;
namespace nj=native_join;

enum class Mode : unsigned { Idle, Observe, Settling, Hold, Trim };
struct Reading {
    std::uint64_t key{},at{};
    float seconds{};
};
// The worker publishes one deadline and rate together. The script only calls a native
// after a current encounter requests it. The retail multiplier lasts a single frame.
class ClockLease {
    std::atomic<std::uint64_t> key_{},request_{},failedKey_{};
    std::mutex readings_;
    Reading last_{};
public:
    std::atomic<std::uint64_t> holdCalls{},trimCalls{},nativeFailures{};
    void Set(std::uint64_t key,std::uint64_t now,Mode mode) {
        if(key!=key_.load()){request_=0;key_=key;}
        request_=mode==Mode::Idle?0:((now+ej::HoldRenewMs)<<3)|static_cast<unsigned>(mode);
    }
    Mode Current(std::uint64_t now) const {
        const auto r=request_.load();
        return now<(r>>3)?static_cast<Mode>(r&7):Mode::Idle;
    }
    bool Held(std::uint64_t now) const {
        const auto mode=Current(now);return mode==Mode::Hold||mode==Mode::Settling;
    }
    bool Requested() const {return request_.load()!=0;}
    bool Failed(std::uint64_t key) const {return key&&failedKey_.load()==key;}
    Reading Sample(std::uint64_t key,std::uint64_t now) {
        std::lock_guard guard(readings_);
        return key&&last_.key==key&&last_.at<=now&&now-last_.at<=1000?last_:Reading{};
    }
    template<class Natives> void Script(Natives& game,std::uint64_t now,std::uint32_t seq) {
        const auto key=key_.load();
        if(!key||Failed(key)||static_cast<std::uint32_t>(key)!=seq||Current(now)==Mode::Idle)return;
        float seconds{};
        if(!game.ReadClock(seconds)){
            failedKey_=key;++nativeFailures;return;
        }
        if(std::isfinite(seconds)&&seconds>=0&&seconds<1.0e13f){
            std::lock_guard guard(readings_);
            if(key_.load()==key)last_={key,now,seconds};
        }
        const auto mode=Current(now);
        if(key_.load()!=key||(mode!=Mode::Hold&&mode!=Mode::Trim))return;
        if(!game.SetClock(mode==Mode::Hold?ej::HoldClock:ej::TrimClock)){failedKey_=key;++nativeFailures;return;}
        if(mode==Mode::Hold)++holdCalls;else ++trimCalls;
    }
};
inline ClockLease clock;
inline std::atomic<bool> encounterScene{};
inline std::atomic<std::uint64_t> firstWorkerUntil{};
inline void ObserveScene(bool encounter,std::uint32_t seq,std::uint64_t now){
    if(!encounter){
        encounterScene=false;firstWorkerUntil=0;
    }else if(!encounterScene.load()){
        // The first enemy script can run before the worker observes the loaded scene.
        if(seq&&nj::shared.actorAllowed)firstWorkerUntil=now+ej::HoldRenewMs;
        encounterScene=true;
    }
}
inline bool WorldHeld(std::uint64_t now){
    return encounterScene.load()&&nj::shared.actorAllowed.load()&&(now<firstWorkerUntil.load()||clock.Held(now));
}

struct Observation {
    std::uint64_t now{};
    std::uint32_t epoch{},seq{};
    bool authorized{},following{},fresh{},clockFault{};
    nj::Presence here,peer;
    nj::Failure failure=nj::Failure::None;
    std::uint64_t Key() const {return (static_cast<std::uint64_t>(epoch)<<32)|seq;}
};
enum class Reason {
    Idle,LocalLoad,PeerControl,PeerLoad,Place,Run,LocalBody,PeerBody,LocalReplica,PeerReplica,
    Acknowledgement,Alignment,Released,Left,Disconnected,StartFailed,TimedOut,ClockFailure
};
inline const char* Name(Reason reason){
    switch(reason){
    case Reason::LocalLoad:return "waiting_for_local_encounter";
    case Reason::PeerControl:return "waiting_for_fresh_partner";
    case Reason::PeerLoad:return "waiting_for_partner_encounter";
    case Reason::Place:return "encounter_or_start_mismatch";
    case Reason::Run:return "board_or_rules_mismatch";
    case Reason::LocalBody:return "waiting_for_local_body";
    case Reason::PeerBody:return "waiting_for_partner_body";
    case Reason::LocalReplica:return "waiting_for_local_replica_placement";
    case Reason::PeerReplica:return "waiting_for_peer_replica_placement";
    case Reason::Acknowledgement:return "waiting_for_peer_readiness_ack";
    case Reason::Alignment:return "aligning_game_clocks";
    case Reason::Released:return "released";
    case Reason::Left:return "left_encounter_or_session";
    case Reason::Disconnected:return "peer_disconnected";
    case Reason::StartFailed:return "encounter_start_failed";
    case Reason::TimedOut:return "partner_wait_timed_out";
    case Reason::ClockFailure:return "retail_clock_refused";
    default:return "idle";
    }
}
inline Reason Missing(const Observation& in) {
    const auto& h=in.here;const auto& p=in.peer;
    if(!in.fresh)return Reason::PeerControl;
    if(p.scene!=nj::Scene::Encounter)return Reason::PeerLoad;
    if(h.place.start!=in.seq||!nj::SamePlace(h.scene,h.place,p.scene,p.place))return Reason::Place;
    if(!h.boardKnown||!p.boardKnown||h.board!=p.board||!h.rules||h.rules!=p.rules)return Reason::Run;
    if(!h.bodyReady||!nj::ValidBody(h.body))return Reason::LocalBody;
    if(!p.bodyReady||!nj::ValidBody(p.body))return Reason::PeerBody;
    if(!h.spawned||h.replicaReadyStart!=in.seq||!h.replicaReadyAt||in.now<h.replicaReadyAt||
        in.now-h.replicaReadyAt>nj::ReplicaReportMs)return Reason::LocalReplica;
    if(!p.spawned||p.replicaReadyStart!=in.seq)return Reason::PeerReplica;
    return Reason::Released;
}
struct Decision {
    Mode mode=Mode::Idle;
    nj::Failure fail=nj::Failure::None;
    std::uint32_t seenStart{},elapsed=nj::UnknownElapsed;
};
// Both departures are agreed before either map loads. This limit runs only while
// neither PC is loading: a slow load is no reason to end the session, and ending
// it during the load left both games on the loading screen (r828 play).
inline constexpr std::uint64_t ArrivalMs=60000;
// The most an arrived player waits for a partner that is alive but still loading.
inline constexpr std::uint64_t PartnerLoadMs=nj::Flow::LoadMs;
static_assert(ej::EntryWaitMs>=PartnerLoadMs+ArrivalMs);
// The frame callback survives a quiet script VM. Retry the stock request until
// the selected task confirms menu arrival, or the player starts another attempt.
class MenuReturn {
    std::uint64_t attempt_{},next_{};
public:
    template<class AtMenu,class Quit>
    bool Step(std::uint64_t attempt,std::uint64_t now,AtMenu atMenu,Quit quit,bool allowed=true){
        if(!attempt)return false;
        if(attempt!=attempt_){attempt_=attempt;next_=0;}
        if(now<next_)return false;
        if(atMenu())return true;
        if(!allowed)return false; // Ask again next frame, not after the retry time.
        next_=now+3000;
        quit();
        return false;
    }
};
class Controller {
    ej::Barrier barrier_;
    std::uint64_t key_{},loaded_{},departed_{},loadingAt_{};
    bool finished_{},left_{};
    Reason reason_=Reason::Idle,lastEnd_=Reason::Idle,lastTimeoutCause_=Reason::Idle;
    std::uint32_t lastEndSeq_{};
    std::uint64_t entries_{},releases_{},timeouts_{};
    void End(Reason why){
        lastEnd_=why;lastEndSeq_=static_cast<std::uint32_t>(key_);reason_=why;
    }
    void Reset(std::uint64_t key){
        key_=key;loaded_=departed_=loadingAt_=0;finished_=left_=false;barrier_={};reason_=Reason::Idle;
    }
public:
    Reason State() const{return reason_;}
    bool Pending() const{return key_&&!left_&&!finished_;}
    bool Entering() const {return Pending()&&(departed_||loaded_);}
    Decision Step(const Observation& in,const Reading& reading) {
        Decision decision;
        const auto key=in.authorized&&in.seq?in.Key():0;
        if(key!=key_){
            if(Entering()){
                const bool lost=in.failure==nj::Failure::EntryPeerLeft||in.failure==nj::Failure::Disconnected;
                if(lost)lastTimeoutCause_=reason_;
                End(lost?Reason::Disconnected:Reason::Left);
            }
            Reset(key);
        }
        if(!key||left_)return decision;
        const bool committed=in.here.readyStart==in.seq&&in.peer.readyStart==in.seq;
        if(!departed_&&(committed||in.here.scene==nj::Scene::Encounter))departed_=loadingAt_=in.now;
        const bool loadingHere=in.here.scene==nj::Scene::Loading;
        // A stalled loader's last packet can still describe the hideout. Its silence
        // has a limit of its own (DisconnectTimeout).
        const bool loadingThere=in.peer.scene==nj::Scene::Loading||(!in.fresh&&in.peer.scene!=nj::Scene::Encounter);
        if(departed_&&(loadingHere||loadingThere))loadingAt_=in.now;
        const auto since=[&](std::uint64_t at){return in.now>=at?in.now-at:0;};
        const bool expired=!finished_&&departed_&&!loadingHere&&
            (loadingThere?since(loaded_?loaded_:departed_)>=PartnerLoadMs:since(loadingAt_)>=ArrivalMs);
        auto timeout=[&](Reason cause){
            lastTimeoutCause_=cause;End(Reason::TimedOut);left_=true;++timeouts_;
            decision.fail=nj::Failure::EncounterWait;return decision;
        };
        if(!in.following){
            if(expired)return timeout(Reason::StartFailed);
            if(loaded_&&!finished_){
                End(Reason::StartFailed);left_=true;decision.fail=nj::Failure::EncounterWait;
            }
            return decision;
        }
        if(in.here.scene!=nj::Scene::Encounter){
            if(loaded_&&(in.here.scene==nj::Scene::Hub||in.here.scene==nj::Scene::Menu)){
                if(!finished_)End(Reason::Left);
                left_=true;
            }else if(expired)return timeout(Reason::LocalLoad);
            else reason_=Reason::LocalLoad;
            return decision;
        }
        if(!loaded_){loaded_=in.now;++entries_;}
        if(in.clockFault&&!finished_){
            End(Reason::ClockFailure);left_=true;decision.fail=nj::Failure::EncounterClock;return decision;
        }
        const auto missing=Missing(in);
        const bool actorsReady=missing==Reason::Released;
        decision.seenStart=actorsReady?in.seq:0;
        const bool agreed=actorsReady&&in.peer.partnerSeenStart==in.seq;
        if(!agreed&&expired)return timeout(actorsReady?Reason::Acknowledgement:missing);
        ej::BridgeView bridge;bridge.known=true;bridge.encounter=true;bridge.armed=actorsReady;
        ej::BarrierInputs b;b.now=in.now;b.seq=in.seq;b.bridge=&bridge;
        b.following=b.loaded=b.peerPresent=true;
        // Only start r97's clock alignment when the peer has echoed our verified placement.
        // Its character timeout can otherwise release a PC with no partner.
        b.peerLoaded=b.characterReady=b.weaponsReady=b.peerReady=agreed;
        b.paused=!agreed;
        b.clockKnown=reading.key==key&&reading.at&&reading.at<=in.now&&in.now-reading.at<=1000;
        b.clock=reading.seconds;
        b.peerClockKnown=agreed&&in.peer.clockStart==in.seq&&in.peer.entryElapsedMs!=nj::UnknownElapsed;
        b.peerElapsedMs=in.peer.entryElapsedMs;
        barrier_.Step(b);
        if(b.clockKnown&&barrier_.Comparable()&&barrier_.ElapsedMs()>=0&&barrier_.ElapsedMs()<nj::UnknownElapsed)
            decision.elapsed=static_cast<std::uint32_t>(barrier_.ElapsedMs());
        if(!finished_&&!agreed){
            reason_=actorsReady?Reason::Acknowledgement:missing;
            decision.mode=in.now-loaded_>=ej::SettleMs?Mode::Hold:Mode::Settling;
        }else if(!finished_&&barrier_.Holding()){
            reason_=Reason::Alignment;decision.mode=Mode::Hold;
        }else{
            if(!finished_){finished_=true;++releases_;End(Reason::Released);}
            reason_=Reason::Released;
            decision.mode=agreed&&!in.clockFault&&barrier_.Trimming()?Mode::Trim:Mode::Observe;
        }
        return decision;
    }
    std::string Json(std::uint64_t now) const {
        std::ostringstream out;
        out<<"{\"reason\":\""<<Name(reason_)<<"\",\"start\":"<<static_cast<std::uint32_t>(key_)
           <<",\"waiting\":"<<(clock.Held(now)?"true":"false")<<",\"waitStartedAt\":"<<loaded_
           <<",\"departureObservedAt\":"<<departed_<<",\"deadlineMs\":"<<ArrivalMs
           <<",\"lastLoadingAt\":"<<loadingAt_<<",\"partnerLoadMs\":"<<PartnerLoadMs
           <<",\"lastOutcome\":\""<<Name(lastEnd_)<<"\",\"lastOutcomeStart\":"<<lastEndSeq_
           <<",\"lastTimeoutCause\":\""<<Name(lastTimeoutCause_)<<"\",\"entries\":"<<entries_
           <<",\"releases\":"<<releases_<<",\"timeouts\":"<<timeouts_<<",\"nativeHoldFrames\":"<<clock.holdCalls
           <<",\"nativeTrimFrames\":"<<clock.trimCalls<<",\"nativeClockFailures\":"<<clock.nativeFailures<<"}";
        return out.str();
    }
};
template<class Observe> void Service(Controller& state,std::uint64_t now,std::uint32_t epoch,const ej::Session& session,bool signedSession,Observe observe) {
    auto& join=nj::shared;
    std::lock_guard guard(join.mutex);
    Observation in{now,epoch,session.CurrentSeq()};
    in.authorized=signedSession&&join.flow.Paired()&&join.flow.ActorAllowed()&&join.actorAllowed;
    in.following=session.Following();
    in.clockFault=clock.Failed(in.Key());
    in.fresh=join.sessionPresent&&join.peerFresh&&join.otherAt&&now>=join.otherAt&&now-join.otherAt<=nj::ReplicaReportMs;
    in.here=join.local;in.peer=join.other;in.failure=join.flow.Error();
    const auto decision=state.Step(in,clock.Sample(in.Key(),now));
    join.pendingEntryStart=state.Pending()?in.seq:0;
    // A failing entry is still an entry: its way back to the menu must wait for the load.
    join.entryInProgress=state.Entering()||decision.fail!=nj::Failure::None;
    join.local.partnerSeenStart=decision.seenStart;
    join.local.clockStart=decision.elapsed!=nj::UnknownElapsed?in.seq:0;
    join.local.entryElapsedMs=decision.elapsed;
    clock.Set(decision.mode==Mode::Idle?0:in.Key(),now,decision.mode);
    if(!in.authorized||decision.mode!=Mode::Idle)firstWorkerUntil=0;
    if(decision.fail!=nj::Failure::None)join.Fail(decision.fail);
    observe();
}
inline void Service(Controller& state,std::uint64_t now,std::uint32_t epoch,const ej::Session& session,bool signedSession){
    Service(state,now,epoch,session,signedSession,[]{});
}

}
