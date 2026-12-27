#pragma once
// Explicit player intent. This reducer has no game, socket or filesystem access.
// An attempt number fences every asynchronous result, including a late successful
// handshake after cancellation. Transport pairing alone never authorizes an actor.
#include <cstdint>
#include <atomic>

namespace native_join {
enum class Scene : std::uint8_t { Menu, Loading, Hub, Encounter, Other };
enum class Stage : std::uint8_t { Solo, CheckingHost, Selecting, Connecting, AwaitingRules, ConfirmingRun, LoadingRun, Joined, Ending, Failed, EnteringAddress, Hosting, HostSetup, WaitingHost };
enum class Failure : std::uint8_t { None, MissingAddress, Unavailable, Incompatible, Cancelled, TimedOut, NativeRefused, Disconnected, PromptUnavailable, MenuTransition, EncounterWait, EncounterClock, EntryPeerLeft, DirectUnavailable, LobbyUnavailable, LobbyTimeout, InviteFailed, NoOffer, UpdateNeeded, Full, NoResponse, SetupCancelled, WrongInvite, NoAdapter, UnsupportedRun, ProfileMismatch, JoinMode, HoldoutWait, DirectOnlyTimeout };
struct Effects {
    bool probe{},select{},connect{},continueRun{},unpair{},removeActor{},sendLeave{},showFailure{},promptAddress{};
};
class Flow {
    Stage stage_=Stage::Solo;
    Stage endedStage_=Stage::Solo;
    Failure failure_=Failure::None;
    std::uint64_t attempt_=0,deadline_=0;
    bool client_=false,paired_=false,peerInRun_=false,actorAllowed_=false;
    bool wasInRun_=false,peerFinished_=false;
    bool early_=false; // This guest left its menu before the host's run existed.
    // A script may finish a verified fight after losing its peer. Every
    // attempt transition retires the previous permission before re-use.
    alignas(8) mutable std::uint64_t surviving_{};
    void Clear() {std::atomic_ref(surviving_).store(0);paired_=peerInRun_=actorAllowed_=wasInRun_=peerFinished_=early_=false;deadline_=0;}
    Effects End(Failure why,bool notify,bool failed) {
        const bool hadPeer=paired_;
        endedStage_=stage_;++attempt_; Clear(); failure_=why;stage_=failed?Stage::Failed:Stage::Solo;
        if(endedStage_==Stage::Joined&&!notify&&(why==Failure::Disconnected||why==Failure::None))
            std::atomic_ref(surviving_).store(attempt_-1);
        return {.unpair=true,.removeActor=true,.sendLeave=notify&&hadPeer,.showFailure=failed};
    }
public:
    // LoadMs only ends a load whose partner is still alive: silence ends one much sooner.
    // A first visit can compile shaders for longer than three minutes (r828 play).
    static constexpr std::uint64_t ProbeMs=2500,ConnectMs=15000,RulesMs=15000,LoadMs=600000;
    Stage State() const {return stage_;}
    Stage EndedStage() const {return endedStage_;}
    Failure Error() const {return failure_;}
    std::uint64_t Attempt() const {return attempt_;}
    std::uint64_t SurvivingAttempt() const {return std::atomic_ref(surviving_).load();}
    bool Client() const {return client_;}
    bool Paired() const {return paired_;}
    bool Early() const {return early_;}
    bool Confirming() const {return client_&&(paired_||early_)&&stage_==Stage::ConfirmingRun;}
    bool NeedsRun() const {return client_&&paired_&&(early_||stage_==Stage::AwaitingRules);}
    bool ActorAllowed() const {return actorAllowed_;}
    // A quiet peer return and a disconnect both leave the last joined
    // attempt eligible for its own unfinished results. Local Leave does not.
    bool PeerFinished() const {return peerFinished_;}
    void FinishLocalResults() {peerFinished_=false;}
    std::uint64_t OfflineResultsAttempt() const {
        if(paired_||endedStage_!=Stage::Joined||attempt_<2)return 0;
        const bool lost=stage_==Stage::Failed&&failure_==Failure::Disconnected;
        return peerFinished_||lost?attempt_-1:0;
    }
    bool LoadingGuest(std::uint64_t ticket) const {return client_&&(paired_||early_)&&attempt_==ticket&&stage_==Stage::LoadingRun;}
    // New Run never connects or inherits a previous attempt's host settings.
    Effects NewRun() {auto e=End(Failure::None,true,false);client_=false;return e;}
    Effects EnterAddress(bool onRoguePage) {
        if(!onRoguePage||(stage_!=Stage::Solo&&stage_!=Stage::Failed))return {};
        ++attempt_;Clear();client_=false;failure_=Failure::None;stage_=Stage::EnteringAddress;
        return {.promptAddress=true};
    }
    bool FinishHostReply(std::uint64_t ticket) {
        if(ticket!=attempt_||stage_!=Stage::EnteringAddress)return false;
        stage_=Stage::Solo;client_=false;return true;
    }
    bool HostMenu() {
        if(!SwitchToHost())return false;
        ++attempt_;Clear();failure_=Failure::None;stage_=Stage::Hosting;return true;
    }
    bool JoinMenu(std::uint64_t ticket){
        if(ticket!=attempt_||stage_!=Stage::EnteringAddress)return false;
        client_=true;stage_=Stage::CheckingHost;return true;
    }
    bool OpenSetup(){
        if(stage_!=Stage::Hosting)return false;
        stage_=Stage::HostSetup;return true;
    }
    bool WaitForHost(){
        if(stage_!=Stage::Selecting)return false;
        stage_=Stage::WaitingHost;return true;
    }
    // The host's game is loading. Leave the menu now. Its run follows on the
    // setup link and must arrive before this game creates its own.
    Effects StartEarly(std::uint64_t now){
        if(!client_||stage_!=Stage::WaitingHost)return {};
        early_=true;stage_=Stage::ConfirmingRun;deadline_=now+LoadMs;return {.continueRun=true};
    }
    void RunArrived(){early_=false;}
    bool StartTogether(std::uint64_t now){
        if(early_&&!paired_&&(stage_==Stage::ConfirmingRun||stage_==Stage::LoadingRun)){
            paired_=true;return true;
        }
        if(stage_!=(client_?Stage::WaitingHost:Stage::HostSetup))return false;
        paired_=true;stage_=Stage::AwaitingRules;deadline_=now+(client_?RulesMs:LoadMs);return true;
    }
    Effects AddressConfirmed(std::uint64_t ticket,std::uint64_t now,bool direct=false) {
        if(ticket!=attempt_||stage_!=Stage::EnteringAddress)return {};
        client_=true;stage_=Stage::CheckingHost;deadline_=now+(direct?90000:ProbeMs);return {.probe=true};
    }
    Effects Join(bool onRoguePage,bool addressValid,std::uint64_t now) {
        if(!onRoguePage || (stage_!=Stage::Solo&&stage_!=Stage::Failed)) return {};
        ++attempt_;Clear();client_=true;failure_=Failure::None;
        if(!addressValid) {stage_=Stage::Failed;failure_=Failure::MissingAddress;return {.showFailure=true};}
        stage_=Stage::CheckingHost;deadline_=now+ProbeMs;return {.probe=true};
    }
    Effects Available(std::uint64_t ticket,bool available,bool compatible) {
        if(ticket!=attempt_||stage_!=Stage::CheckingHost)return {};
        if(!compatible)return End(Failure::Incompatible,false,true);
        if(!available)return End(Failure::Unavailable,false,true);
        stage_=Stage::Selecting;deadline_=0;return {.select=true};
    }
    Effects CharacterConfirmed(std::uint64_t now) {
        if(stage_!=Stage::Selecting) return {};
        stage_=Stage::Connecting;deadline_=now+ConnectMs;return {.connect=true};
    }
    Effects Cancel() {
        if(stage_==Stage::Solo||stage_==Stage::Failed) return {};
        return End(Failure::Cancelled,true,false);
    }
    Effects Connected(std::uint64_t ticket,std::uint64_t now) {
        if(ticket!=attempt_||stage_!=Stage::Connecting) return {};
        paired_=true;stage_=Stage::AwaitingRules;deadline_=now+RulesMs;return {};
    }
    Effects Rules(std::uint64_t ticket,bool hostInHub,bool supported,std::uint64_t now) {
        if(ticket!=attempt_||stage_!=Stage::AwaitingRules) return {};
        if(!hostInHub) return End(Failure::Unavailable,true,true);
        if(!supported) return End(Failure::Incompatible,true,true);
        stage_=Stage::ConfirmingRun;deadline_=now+LoadMs;return {.continueRun=true};
    }
    bool StartRun() {
        if(stage_!=Stage::ConfirmingRun) return false;
        stage_=Stage::LoadingRun;return true;
    }
    bool SwitchToHost() {
        if(paired_||(stage_!=Stage::Solo&&stage_!=Stage::Failed))return false;
        client_=false;
        return true;
    }
    bool CanHost() const {return !client_&&!paired_&&(stage_==Stage::Solo||stage_==Stage::Failed);}
    bool AcceptHost(bool inHub,bool rulesReady,std::uint64_t now) {
        if(!CanHost()||!inHub||!rulesReady) return false;
        ++attempt_;Clear();failure_=Failure::None;paired_=true;stage_=Stage::AwaitingRules;deadline_=now+LoadMs;return true;
    }
    Effects Observe(Scene local,bool peerInRun,bool fresh) {
        if(!paired_) return {};
        const bool inRun=local==Scene::Hub||local==Scene::Encounter;
        // Loading is a level transition, not Leave Run. An explicit menu return
        // after entering a run terminates it, as does an authenticated peer leave.
        if(wasInRun_&&local==Scene::Menu) return End(Failure::None,true,false);
        wasInRun_=wasInRun_||inRun;
        peerInRun_=peerInRun&&fresh;
        if(local==Scene::Hub&&peerInRun_&&(stage_==Stage::LoadingRun||(!client_&&stage_==Stage::AwaitingRules))) {
            stage_=Stage::Joined;deadline_=0;actorAllowed_=true;
        }
        return {};
    }
    Effects RemoteArrivalCancel() {
        if(client_||!paired_||(stage_!=Stage::AwaitingRules&&stage_!=Stage::Joined))return {};
        return End(Failure::SetupCancelled,false,true);
    }
    Effects RemoteLeave(bool entering=false,bool finished=false) {
        if(!paired_)return {};
        if(finished&&!entering&&stage_==Stage::Joined){
            auto effects=End(Failure::None,false,false);
            peerFinished_=true;
            return effects;
        }
        return End(entering?Failure::EntryPeerLeft:Failure::Disconnected,false,true);
    }
    Effects Leave() {return End(Failure::None,true,false);}
    Effects Fail(std::uint64_t ticket,Failure why) {
        if(ticket!=attempt_||stage_==Stage::Solo||stage_==Stage::Failed) return {};
        return End(why,true,true);
    }
    Effects Tick(std::uint64_t now,bool heartbeatExpired) {
        if(paired_&&heartbeatExpired) return End(Failure::Disconnected,false,true);
        if(deadline_&&now>=deadline_) return End(stage_==Stage::CheckingHost?Failure::Unavailable:Failure::TimedOut,true,true);
        return {};
    }
};
inline const char* StageName(Stage s) {
    switch(s) {
    case Stage::Solo:return "solo";case Stage::CheckingHost:return "checking_host";case Stage::Selecting:return "selecting";case Stage::Connecting:return "connecting";
    case Stage::Hosting:return "hosting";case Stage::HostSetup:return "host_setup";case Stage::WaitingHost:return "waiting_host";
    case Stage::EnteringAddress:return "entering_address";
    case Stage::AwaitingRules:return "awaiting_rules";case Stage::ConfirmingRun:return "confirming_run";
    case Stage::LoadingRun:return "loading_run";case Stage::Joined:return "joined";case Stage::Ending:return "ending";
    default:return "failed";
    }
}
}
