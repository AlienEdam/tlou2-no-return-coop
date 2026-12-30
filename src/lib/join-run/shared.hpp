#pragma once
#include "network_activity.hpp"
#include "control.hpp"
#include "setup_trace.hpp"
#include "../../exit_observations.hpp"
#include "../action-follow/look_catalog.hpp"
#include "partner_animation_assets.hpp"
#include <atomic>
#include <mutex>

namespace native_join {
inline std::uint64_t PublishedLook(std::uint64_t observed,std::uint64_t selected,std::uint64_t previous,bool admitted) {
    if(observed)return observed;
    if(admitted&&previous)return previous;
    return selected;
}
struct ActorLife {
    std::uint64_t ticket{},pointer{};
    std::uint32_t generation{};
    bool operator==(const ActorLife&)const=default;
};
struct AssetDetail {
    const char* check="not_checked";
    std::uint64_t look{},type{},requestedLook{};
    const char* fallbackReason="none";
    std::uint32_t nativeLoaded{},nativeTotal{},extraWants{},definition{},missingState{};
    std::array<char,128> missing{},lastRequested{};
    appearance::PartnerBankStatus partnerBanks{};
    bool faceReadyAtSpawn{};
};
struct BoundAssetSample {
    std::uint64_t attempt{};
    std::uint32_t generation{};
    AssetDetail assets;
};
struct EndRecord {
    std::uint64_t attempt{},frame{};
    Stage stage=Stage::Solo;
    Failure failure=Failure::None;
    Scene local=Scene::Other,peer=Scene::Other;
    const char* spawnCheck="idle";
    const char* assetState="idle";
    std::uint32_t loaded{},total{},trampolineBytes{};
    std::int32_t controllers=-1,controllerSlot=-1;
    std::uint64_t trampolinePrefix{};
    bool boards{},rules{},assets{},actor{};
    AssetDetail assetDetail;
};
struct PortFailure {
    std::atomic<bool> active{},pending{};
    void Set(){pending=true;active=true;}
    template<class Close,class Show> void Service(bool editing,bool busy,bool menu,Close close,Show show){
        if(editing){close();return;}
        if(!busy&&menu&&pending&&show())pending=false;
    }
};
struct Shared {
    PortFailure ports;
    std::mutex mutex;
    Flow flow;
    setup::Session preRun;
    bool unwindSetup{};
    bool BeginHosting(){
        if(!ready||!menuHooks||preRun.Active()||!flow.HostMenu())return false;
        networkActivity.Begin();preRun.Host(flow.Attempt(),defaultBridgePort);
        setupHistory.Begin(preRun,flow.State(),modalPops);
        characterPopped=selectionValid=restoreTypePending=false;hostType=-1;return true;
    }
    bool BeginJoining(std::uint64_t ticket,const setup::Invite& invite,std::uint64_t now){
        if(preRun.Active()||!flow.JoinMenu(ticket))return false;
        auto selected=invite;
        if(!setup::internetAllowed){
            selected.observed={};
            if(!selected.First().port){Fail(Failure::NoResponse);return false;}
        }
        addressPending=false;++addressAccepted;preRun.Join(ticket,defaultBridgePort,selected,now);
        setupHistory.Begin(preRun,flow.State(),modalPops);return true;
    }
    bool Choosing()const{return preRun.Active()&&!flow.ActorAllowed();}
    bool InSetupRun()const{return Choosing()&&(preRun.link.started||flow.State()==Stage::LoadingRun);}
    // Only the current stock first-hub decision belongs to this new run.
    // A stored next destination can still describe the previous run.
    void FirstHub(Hub hub){
        if(setup::enabled&&preRun.ticket==flow.Attempt()&&flow.State()==Stage::HostSetup&&
           !preRun.guest&&preRun.link.started)preRun.firstHub=hub;
    }
    bool StartingHost()const{
        return setup::enabled&&Choosing()&&preRun.ticket==flow.Attempt()&&!preRun.guest&&
            preRun.link.started&&preRun.link.parallelLoad&&preRun.firstHub!=Hub::Unknown&&
            !preRun.hostArrived&&local.scene==Scene::Loading;
    }
    bool LoadingBoard(const Presence& host)const{
        return setup::enabled&&preRun.Active()&&preRun.ticket==flow.Attempt()&&preRun.guest&&
            preRun.link.promoted&&flow.NeedsRun()&&host.scene==Scene::Loading&&
            host.hub!=Hub::Unknown&&preRun.link.settings.Matches(host);
    }
    bool WaitingForGuest()const{
        return preRun.Active()&&!preRun.guest&&preRun.link.started&&
            (!actorAllowed||!sessionPresent||!peerFresh||!boardsMatch||!rulesMatch||
             other.scene!=Scene::Hub||other.hub==Hub::Unknown||other.hub!=local.hub);
    }
    bool WaitingForArrival()const{
        // The guest can reach the board before the host. Do not depend on a
        // fresh heartbeat or a published scene to protect the first input.
        return WaitingForGuest()||(setup::enabled&&preRun.Active()&&preRun.guest&&
            flow.LoadingGuest(preRun.ticket));
    }
    bool BlockBoardStart(std::uint64_t count){
        // A failed join still on its way back to the menu must not start alone.
        if((count!=2&&count!=3)||!(WaitingForArrival()||(setup::enabled&&EntryReturnCurrent())))return false;
        preRun.blockedStart=true;
        return true;
    }
    bool ChooseGuest(){
        if(!preRun.Active()||!selectionValid||selectedCharacter>11||!flow.WaitForHost())return false;
        preRun.link.Choose(selectedCharacter,selectedLook);return true;
    }
    // The host's game has started loading after it saw this guest ready. From here
    // the guest follows the ordinary flow with the character it last confirmed.
    void CommitLobby(){
        if(!setup::lobby||!preRun.Active()||!preRun.guest||preRun.ticket!=flow.Attempt()||
           flow.State()!=Stage::Selecting||!preRun.link.theirs.launched)return;
        if(ChooseGuest()){++characterConfirmed;characterCheck="waiting_for_host";}
        else Fail(Failure::MenuTransition);
    }
    Presence local,other;
    // Called under the frame publisher's lock. Worker reads never refresh this sample.
    void PublishFrameScene(Scene scene,Hub hub,std::uint32_t sequence,std::uint64_t now){
        local.scene=scene;local.hub=StartingHost()?preRun.firstHub:hub;
        if(guestExitAttempt&&(scene!=Scene::Encounter||(sequence&&sequence!=guestExitPlace.start)))guestExitAttempt=0;
        if(auto* state=standalone::exit_observations::live.load())
            state->Scene((std::uint64_t(sequence)<<8)|(1+static_cast<unsigned>(scene)),now);
    }
    std::uint64_t otherAt{};
    std::uint32_t pendingEntryStart{};
    bool entryInProgress{},entryReturnSupported{};
    std::atomic<std::uint64_t> entryReturnAttempt{},entryReturnCalls{},entryMenuConfirmed{};
    // Keep the joined ticket, not the incremented ticket after unpairing.
    // This request is separate from the retrying entry-failure return.
    std::atomic<std::uint64_t> guestExitAttempt{};
    Place guestExitPlace{};
    bool SameGuestEncounter(Place place)const{
        return place.node==guestExitPlace.node&&place.sub==guestExitPlace.sub&&
            (!place.start||place.start==guestExitPlace.start);
    }
    template<class Current,class Unfinished,class Quit>
    void ServiceGuestExit(Current current,Unfinished unfinished,Quit quit){
        const auto ticket=guestExitAttempt.load();
        if(!ticket)return;
        const auto place=current();
        {
            std::lock_guard guard(mutex);
            if(ticket!=guestExitAttempt)return;
            const bool valid=entryReturnSupported&&flow.Client()&&!flow.Paired()&&flow.OfflineResultsAttempt()==ticket&&
                local.scene==Scene::Encounter&&SameGuestEncounter(local.place)&&SameGuestEncounter(place)&&
                unfinished(ticket,guestExitPlace);
            // A score callback can revoke the request even during the last read.
            if(guestExitAttempt.exchange(0)!=ticket||!valid)return;
        }
        quit(); // Once, on the frame thread, outside the network lock.
    }
    bool EntryReturnCurrent() const {
        return entryReturnAttempt&&entryReturnAttempt==flow.Attempt()&&flow.State()==Stage::Failed;
    }
    // Holding the script before any run existed crashed the guest in r825 play:
    // the map table reads the run without checking for one. The guest now makes a
    // run of its own first, and makes it again once the host's has arrived.
    bool hostRunWait{};
    std::uint64_t earlyTicket{};
    bool StartedEarly()const{return earlyTicket&&earlyTicket==flow.Attempt();}
    void StartEarly(int mode,Hub hub,std::uint64_t now){
        if(!hostRunWait||!entryReturnSupported)return;
        const auto effects=flow.StartEarly(now);
        if(!effects.continueRun)return;
        hostType=mode;admittedHostHub=hub;earlyTicket=flow.Attempt();
        ++earlyStarts;Apply(effects);
    }
    // Attempts whose run used the host's seed, and whose run was made again.
    std::uint64_t seededTicket{},recreatedTicket{};
    bool OwnRunFirst()const{return StartedEarly()&&seededTicket!=flow.Attempt();}
    enum class RunStep:unsigned{Keep,Create,Wait};
    // The creating script asks with entering=false and makes the run again once.
    // The step into the hideout asks with entering=true and waits for that.
    RunStep NextRunStep(bool imported,bool entering){
        if(HoldRun(imported))return RunStep::Wait;
        const auto ticket=flow.Attempt();
        if(!hostRunWait||!flow.LoadingGuest(ticket)||!OwnRunFirst()||recreatedTicket==ticket)return RunStep::Keep;
        if(!entering)recreatedTicket=ticket;
        return RunStep::Create;
    }
    // After a failure the load must be able to finish, so nothing is held then.
    bool HoldRun(bool imported){
        const bool hold=hostRunWait&&flow.LoadingGuest(flow.Attempt())&&(flow.Early()||!imported);
        if(hold)++runWaits;
        return hold;
    }
    // Quitting to the menu while a level loads crashed the game or left it loading
    // forever, in the hideout (r825) and in an encounter (r828). Such a return is
    // only asked for while the player stands in a level, also when it is asked again.
    // The hideout stays for a moment after the start is given to the game: that is a load too.
    static constexpr std::uint64_t TravelMs=15000;
    std::uint64_t travelAt{};
    bool MayQuit(Scene scene,std::uint64_t now=0){
        std::lock_guard guard(mutex);
        if(!entryReturnAttempt||scene==Scene::Encounter)return true;
        return scene==Scene::Hub&&!(travelAt&&now>=travelAt&&now-travelAt<TravelMs);
    }
    std::atomic<bool> signedStartRequired{};
    std::atomic<std::uint64_t> transitionSince{};
    std::atomic<Hub> admittedHostHub{Hub::Unknown};
    std::atomic<std::uint64_t> holdoutLocal{},holdoutPeer{},holdoutPeerSeen{};
    std::atomic<std::uint64_t> waveReady{},peerWaveReady{},waveCommit{},peerWaveCommit{};
    bool configured{},addressValid{},connectPending{},probePending{},selectPending{},leavePending{},resetPending{};
    ControlKind leaveKind=ControlKind::Leave;
    bool addressPending{};
    join_flow::Endpoint destination{};
    std::uint16_t defaultBridgePort=28771;
    std::wstring lastJoinAddress; // Session-only prefill; each join still asks.
    std::atomic<std::uint64_t> addressPrompts{},addressAccepted{},addressCancelled{},addressPromptFailures{};
    std::atomic<std::uint64_t> addressSubmitClicks{},addressInvalid{},addressFocusReturns{},addressInputFrames{},addressInputFailures{},addressLabelFailures{};
    std::atomic<const char*> addressCheck{"not_requested"};
    bool continuePending{},failurePending{},progressPending{},characterPopped{},selectionValid{},restoreTypePending{};
    void* rogue{};
    std::uint32_t selectedCharacter{},previousType{};
    std::uint64_t selectedLook{},continueTicket{},selectTicket{};
    std::array<std::uint8_t,28> selection{}; // menu character + three appearance StringIds
    int hostType=-1;
    std::atomic<std::uint64_t> actorAttempt{};
    std::atomic<bool> prepared{},ready{},menuHooks{},actorAllowed{},actorPresent{},assetFault{};
    std::atomic<std::uint64_t> remoteLook{},assetsReady{},frames{},documents{},menuFaults{},spawns{},removals{};
    std::atomic<Failure> displayedError{Failure::None};
    std::atomic<bool> checkingHost{},modalOpen{};
    std::atomic<std::uint64_t> modalPops{},modalWaits{};
    std::atomic<std::uint64_t> difficultyWrites{},spawnAttempts{},assetCallbacks{},assetSteps{};
    std::atomic<const char*> spawnCheck{"idle"},assetState{"idle"};
    std::atomic<std::uint32_t> assetLoaded{},assetTotal{},trampolineBytes{};
    std::atomic<std::int32_t> controllers{-1},controllerSlot{-1};
    std::atomic<std::uint64_t> trampolinePrefix{};
    std::array<EndRecord,16> ended{};
    std::uint64_t endCount{};
    EndRecord lastNativeFailure;
    AssetDetail assetDetail; // Protected by mutex; names copied from bounded native output.
    std::array<BoundAssetSample,2> boundPartnerAssets{};
    // Called under mutex only after the real partner was created or revalidated.
    void RecordPartnerAssets(Scene scene,std::uint64_t attempt,std::uint32_t generation,const AssetDetail& detail){
        assetDetail=detail;
        if(generation&&attempt==flow.Attempt()&&(scene==Scene::Hub||scene==Scene::Encounter))
            boundPartnerAssets[scene==Scene::Hub?0:1]={attempt,generation,detail};
    }
    std::uint64_t outfitAttempt{},peerOutfitRequested{},peerOutfitDisplayed{},peerOutfitAttempt{};
    ActorLife readyLife; // Fresh definition/readiness for manual recovery; protected by mutex.
    std::atomic<std::uint64_t> statusStateCalls{},statusOffCalls{},statusStateFailures{},statusContextFaults{},statusLastRequested{};
    std::atomic<std::uint64_t> statusLastFile{};
    std::atomic<unsigned> statusTrampolineBytes{};
    std::atomic<const char*> statusTrampolineCheck{"not_requested"};
    std::atomic<std::uint64_t> menuFocusReturns{},menuFocusFailures{};
    std::atomic<std::uint64_t> lobbyEvents{};std::array<std::atomic<std::uint64_t>,4> lobbyPresses{};
    std::atomic<std::uint64_t> earlyStarts{},runWaits{};
    std::atomic<std::uint64_t> summarySkipped{},summaryAccepted{},summaryFailures{};
    std::atomic<std::uint64_t> characterConfirmed{},characterExits{},characterWaits{},characterResumed{},characterFailures{};
    std::atomic<std::uint64_t> progressLabelUpdates{},progressLabelFailures{};
    std::atomic<const char*> characterCheck{"idle"};
    std::atomic<std::uint64_t> retainedLooks{},nativeSpawns{},nativeSpawnDenied{},recoveries{},assetContexts{},promptBacks{};
    Scene peerScene=Scene::Other;
    bool peerFresh{},sessionPresent{},boardsMatch{},rulesMatch{};
    setup::SetupHistory setupHistory;
    // Caller holds mutex; effects only schedule work, never call game functions.
    void Apply(Effects e) {
        if(e.promptAddress||e.probe||e.connect||e.unpair||e.continueRun)networkActivity.Begin();
        if(e.unpair){
            // Only an accepted remote Leave (including a quiet menu return)
            // or an expired heartbeat can end a joined guest this way.
            const auto lost=flow.OfflineResultsAttempt();
            guestExitPlace=local.place;
            guestExitAttempt=lost&&!e.sendLeave&&flow.Client()&&entryReturnSupported&&!entryInProgress&&
                local.scene==Scene::Encounter&&SamePlace(local.scene,local.place,local.scene,local.place)?lost:0;
            entryInProgress=false;
            const auto why=flow.Error();
            // Freeze the reason before Stop clears this setup. An ordinary
            // departure from Joined must never request a setup return.
            if(e.sendLeave){
                const bool arrival=setup::enabled&&preRun.guest&&preRun.link.arrivalReturn&&
                    flow.EndedStage()==Stage::LoadingRun&&why==Failure::SetupCancelled;
                leaveKind=arrival?ControlKind::CancelArrival:ControlKind::Leave;
            }
            entryReturnAttempt=(entryReturnSupported&&flow.EndedStage()==Stage::Joined&&
                (why==Failure::EncounterWait||why==Failure::HoldoutWait||why==Failure::EntryPeerLeft||why==Failure::EncounterClock||
                 (setup::enabled&&preRun.Active()&&why==Failure::SetupCancelled)))?flow.Attempt():0;
            if(preRun.Active()){
                auto& row=setupHistory.Current();
                row.stage=flow.EndedStage();row.failure=why;row.pops=modalPops.load()-row.initialPops;
                const bool entering=flow.EndedStage()!=Stage::Joined;
                if(entering&&entryReturnSupported&&flow.State()==Stage::Failed&&
                   (preRun.link.started||flow.EndedStage()==Stage::LoadingRun))
                    entryReturnAttempt=flow.Attempt();
                unwindSetup=entering&&(preRun.hostPage||preRun.guestPage)&&!entryReturnAttempt;
                preRun.Stop(why);selectionValid=false;characterPopped=false;
            }
            EndRecord record{flow.Attempt(),frames.load(),flow.EndedStage(),flow.Error(),local.scene,peerScene,
                spawnCheck.load(),assetState.load(),assetLoaded.load(),assetTotal.load(),trampolineBytes.load(),
                controllers.load(),controllerSlot.load(),trampolinePrefix.load(),boardsMatch,rulesMatch,
                assetsReady.load()!=0,actorPresent.load(),assetDetail};
            standalone::melee_trace::Control(standalone::melee_trace::ResetRequest,static_cast<unsigned short>(record.failure),
                flow.Attempt(),static_cast<unsigned>(flow.EndedStage()),e.sendLeave);
            ended[endCount++%ended.size()]=record;
            if(record.failure==Failure::NativeRefused)lastNativeFailure=record;
        }
        if(e.unpair) {resetPending=true;continuePending=false;connectPending=false;probePending=false;selectPending=false;progressPending=false;failurePending=false;actorAllowed=false;remoteLook=0;readyLife={};restoreTypePending=flow.Client();}
        if(e.unpair){addressPending=false;addressValid=false;destination={};}
        if(e.promptAddress){addressPending=true;addressValid=false;destination={};}
        if(e.sendLeave)leavePending=true;
        if(e.probe) {probePending=true;progressPending=true;checkingHost=true;}
        if(e.select) {selectPending=true;selectTicket=flow.Attempt();progressPending=false;checkingHost=false;}
        if(e.connect) {connectPending=true;progressPending=true;checkingHost=false;}
        if(e.continueRun) {continuePending=true;continueTicket=flow.Attempt();progressPending=false;}
        if(e.showFailure) {displayedError=flow.Error();failurePending=true;}
    }
    bool ConfirmAddress(std::uint64_t ticket,join_flow::Endpoint target,const std::wstring& text,std::uint64_t now,bool direct=false) {
        if(!(direct?target.Unicast():target.JoinTarget()))return false;
        const auto effect=flow.AddressConfirmed(ticket,now,direct);if(!effect.probe)return false;
        destination=target;lastJoinAddress=text;addressValid=true;addressPending=false;++addressAccepted;Apply(effect);return true;
    }
    // An actual front end ends the old pairing. A blank loading frame or the
    // failed encounter itself must not interrupt the stock results flow.
    bool FinishAtMenu(bool confirmed){
        if(!confirmed||!setup::enabled||entryInProgress)return false;
        if(flow.PeerFinished()){
            flow.FinishLocalResults(); // Already unpaired. No second Leave or ticket change.
            return true;
        }
        if(!preRun.Active()||flow.State()!=Stage::Joined)return false;
        local.scene=Scene::Menu;local.canJoin=local.boardKnown=false;
        Apply(flow.Leave());
        return true;
    }
    void PeerLeft(const Presence& peer,bool arrivalCancelled=false){
        if(arrivalCancelled&&setup::enabled&&preRun.Active()&&preRun.ticket==flow.Attempt()&&
           !preRun.guest&&preRun.link.promoted&&preRun.link.arrivalReturn){
            Apply(flow.RemoteArrivalCancel());
            return;
        }
        const bool finished=setup::enabled&&preRun.Active()&&peer.scene==Scene::Menu&&
            !peer.boardKnown&&!local.boardKnown;
        Apply(flow.RemoteLeave(entryInProgress,finished));
    }
    void NewRun() {Apply(flow.NewRun());hostType=-1;characterPopped=false;selectionValid=false;restoreTypePending=false;}
    void Cancel() {
        if(InSetupRun())Fail(Failure::SetupCancelled);
        else Apply(flow.Cancel());
        hostType=-1;characterPopped=false;selectionValid=false;
    }
    void Fail(Failure why) {Apply(flow.Fail(flow.Attempt(),why));}
};
inline Shared shared;
inline const char* FailureText(Failure e) {
    switch(e) {
    case Failure::UpdateNeeded:return "Your co-op mod versions differ. Update the mod on both PCs, restart the game, then host again.";
    case Failure::JoinMode:return setup::OtherMode();
    case Failure::ProfileMismatch:return "Both players need the same practice settings.";
    case Failure::Full:return "This host already has a partner or is no longer accepting players.";
    case Failure::NoResponse:return "No reply at any address. Check the code, local network and UDP ports.";
    case Failure::DirectOnlyTimeout:return "Invite service unavailable. No direct reply. Check the code and UDP ports, then retry.";
    case Failure::SetupCancelled:return "Run setup was cancelled.";
    case Failure::WrongInvite:return "This code is incorrect or has expired. Ask the host for a fresh code.";
    case Failure::NoAdapter:return "Network adapter changed or unavailable. Check Ethernet or Wi-Fi and select HOST again.";
    case Failure::UnsupportedRun:return "Co-op supports Standard and Custom runs. Choose one of those modes.";
    case Failure::MissingAddress:return "Enter your friend's IPv4 address to join their run.";
    case Failure::PromptUnavailable:return "The IP address prompt could not open. Please try JOIN RUN again.";
    case Failure::MenuTransition:return "The join menu could not continue. Please try JOIN RUN again.";
    case Failure::Incompatible:return "Use the same co-op mod version and matching run settings on both PCs.";
    case Failure::InviteFailed:return "Could not create a secure invite. Try INVITE again.";
    case Failure::LobbyUnavailable:return "Could not find the invite. Check the code.<br>Same network? Join with the host's local IP shown on INVITE.";
    case Failure::NoOffer:return "No offer from the host in 60 seconds.<br>Same network? Join with the host's local IP shown on INVITE.";
    case Failure::LobbyTimeout:return "Direct join timed out.<br>Same network? Join with the host's local IP shown on INVITE.";
    case Failure::DirectUnavailable:return "Direct join timed out. Keep the host in the hideout and paste the invite again. If a reply appears, send it to the host.";
    case Failure::Unavailable:return "No game is available at this IP address. Check the address and make sure your friend has started a run and entered the hideout.";
    case Failure::TimedOut:return "The join attempt timed out. Choose Join Run to try again.";
    case Failure::EntryPeerLeft:return "The partner left or stopped responding during encounter entry. The session has ended.";
    case Failure::HoldoutWait:return "Holdout stopped receiving enemies or a finish from the host. The session has ended.";
    case Failure::EncounterWait:return "Both players could not finish entering the encounter in time. The session has ended.";
    case Failure::EncounterClock:return "The game could not wait for the other player in this encounter. The session has ended.";
    case Failure::NativeRefused:return "The partner could not be created in this hideout. The session has ended.";
    case Failure::Disconnected:return "The other player left or the connection was lost. The session has ended.";
    default:return "The run could not be joined. Choose Join Run to try again.";
    }
}
inline const char* FailureTitle(Failure e) {
    if(e==Failure::UpdateNeeded)return "MOD VERSION MISMATCH";
    if(e==Failure::SetupCancelled)return "SESSION ENDED";
    if(e==Failure::Unavailable)return "NO GAMES AVAILABLE";
    if(e==Failure::Disconnected)return "CONNECTION LOST";
    if(e==Failure::EncounterWait||e==Failure::HoldoutWait||e==Failure::EncounterClock||e==Failure::EntryPeerLeft)return "ENCOUNTER WAIT ENDED";
    return "UNABLE TO JOIN";
}
}
