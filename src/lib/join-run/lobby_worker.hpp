#pragma once
#include "lobby_exchange.hpp"
#include "direct_service.hpp"
#include "shared.hpp"

namespace native_join::lobby {
// Read and commit on the same lock as native join. HTTP, crypto and waits
// operate exclusively on worker-owned snapshots, outside the lock.
inline bool Current(const State& job,const direct::Service& svc,const Shared& session,std::uint64_t now) {
    if(job.generation!=svc.lobby.generation||job.pairEpoch!=svc.lobby.pairEpoch||job.phase!=svc.lobby.phase||now>=job.deadline||
       svc.path.paired||session.flow.Paired()||session.resetPending)return false;
    if(job.phase==Phase::Lookup)
        return session.flow.Attempt()==job.ticket&&session.flow.State()==Stage::EnteringAddress;
    if(job.phase==Phase::Joining)
        return session.flow.Attempt()==job.ticket&&svc.path.active&&svc.path.guest&&!svc.path.peer.port;
    return (job.phase==Phase::Publishing||job.phase==Phase::Ready)&&svc.Hosting()&&session.flow.CanHost();
}
enum class Work {Run,Pause,Discard};
inline Work Prepare(const State& job,direct::Service& svc,const Shared& session,std::uint64_t now,
                    Exchange* exchange,std::uint64_t generation){
    const bool host=(job.phase==Phase::Ready||job.phase==Phase::Publishing)&&svc.Hosting()&&now<job.deadline;
    if(host&&exchange&&generation==job.generation)
        exchange->Sync(job,svc.path.paired||session.flow.Paired(),now);
    if(Current(job,svc,session,now)){
        // Retry before HTTP, even between polls. A reset pauses both operations.
        if(host&&exchange&&generation==job.generation)exchange->AcceptPending(svc.path,now);
        networkActivity.Begin(); // Includes every resumed host poll.
        return Work::Run;
    }
    return host&&generation==job.generation?Work::Pause:Work::Discard;
}
inline void Apply(const State& job,const Result& result,direct::Service& svc,Shared& session,std::uint64_t now,
                  Exchange* exchange=nullptr) {
    if(!Current(job,svc,session,now))return;
    if(job.phase==Phase::Ready){
        if(result.unavailable&&!svc.lobby.degraded){
            svc.lobby.degraded=true;svc.lobby.notifyHost=true;
        }
        if(result.ready){svc.lobby.degraded=false;if(!svc.lobby.atCapacity)svc.lobby.notifyHost=false;}
        if(result.atCapacity&&!svc.lobby.atCapacity){
            svc.lobby.atCapacity=true;svc.lobby.notifyHost=true;
        }
    }else if(result.unavailable){
        trace::Record(job.Trace(),now,job.phase==Phase::Lookup?"lookup":"publication","unavailable");
        if(job.phase==Phase::Lookup){svc.Clear();session.Fail(Failure::LobbyUnavailable);}
        else if(svc.Hosting())svc.lobby.Fallback();
        return;
    }
    if(result.ready&&job.phase==Phase::Publishing){
        if(now>=job.publishBy){svc.lobby.Fallback();return;}
        trace::Record(job.Trace(),now,"invite_ready");svc.lobby.phase=Phase::Ready;
    }
    if(!result.remote)return;
    const auto& code=*result.remote;
    if(job.phase==Phase::Ready&&code.reply&&exchange)exchange->AcceptPending(svc.path,now);
    if(job.phase==Phase::Lookup&&!code.reply){
        svc.Found(code,now);
        if(!session.ConfirmAddress(job.ticket,code.endpoint,{},now,true)){
            trace::Record(job.Trace(),now,"address","confirmation_refused");
            svc.Clear();session.Fail(Failure::LobbyUnavailable);
        }else trace::Record(job.Trace(),now,"address_accepted");
    }
}
// Called at the native button boundary under the join lock. Both random
// sources can fail, including after the direct path has been initialized.
template<class StartDirect,class StartShort>
bool OpenInvite(direct::Service& svc,Shared& session,std::uint64_t now,StartDirect startDirect,StartShort startShort) noexcept {
    if(!session.flow.SwitchToHost())return false;
    if(svc.Admits(now))return true;
    try {
        startDirect();
        startShort();
        svc.lobby.ticket=session.flow.Attempt();
        return true;
    }catch(...){
        trace::Record(svc.lobby.Trace(),now,"invite","start_failed");
        svc.Clear();
        session.displayedError=Failure::InviteFailed;
        session.failurePending=true;
        return false;
    }
}
inline bool CanCancel(const State& state,Stage stage){
    return state.Automatic()&&(stage==Stage::EnteringAddress||stage==Stage::CheckingHost);
}
inline const char* JoinButtonText(const State& state,Stage stage){
    if(CanCancel(state,stage))return "CANCEL JOIN";
    if(stage==Stage::CheckingHost)return "CHECKING...";
    if(stage==Stage::Connecting||stage==Stage::AwaitingRules||stage==Stage::ConfirmingRun)return "CONNECTING...";
    return "JOIN RUN";
}
inline bool SelectionReady(const Shared& session) {
    return session.selectPending&&session.selectTicket==session.flow.Attempt()&&session.flow.State()==Stage::Selecting;
}
inline bool CancelJoin(direct::Service& svc,Shared& session){
    if(!CanCancel(svc.lobby,session.flow.State()))return false;
    trace::Record(svc.lobby.Trace(),GetTickCount64(),"join","cancelled");
    svc.Clear();session.Cancel();return true;
}
// Only an automatic copy can survive a refresh. A button press is never queued.
struct CopyIntent {
    bool requested{};
    bool Ready(bool pending)const{return requested&&!pending;}
    template<class Clipboard> bool Press(std::string_view shown,const Clipboard& clipboard){
        if(shown.empty())return false;
        requested=false;
        return clipboard.Copy(shown);
    }
    template<class Clipboard> bool Show(std::string_view code,const Clipboard& clipboard){
        return !code.empty()&&std::exchange(requested,false)&&clipboard.Copy(code);
    }
};
inline std::atomic<bool> workerUnavailable{};
}
