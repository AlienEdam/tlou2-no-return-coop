#pragma once
#include "shared.hpp"
#include "board_transfer.hpp"
#include "../player_playback.hpp"
#include "../tw_player_state.hpp"
#include "../player_shot_events.hpp"
#include <mswsock.h>
#include "../world-sync/native-combined-candidate-v16/join_window.hpp"
#include "../action-follow/look_catalog.hpp"
#include <sstream>

namespace native_join {
namespace player_anim=standalone::animation;
class Network {
    join_flow::WindowConfig config_;
    join_flow::HandshakeUdp udp_;
    std::unique_ptr<join_flow::HostSession> host_;
    std::unique_ptr<join_flow::ClientSession> client_;
    Control control_;
    join_flow::Endpoint peer_{};
    join_flow::Endpoint target_{};std::uint64_t targetTicket_{};
    std::uint64_t clientTicket_{},connectedAt_{},sentAt_{};
    std::uint64_t probeNonce_{},probeTicket_{},probeSent_{};
    struct Retired {Control control;join_flow::Endpoint peer;Presence presence;std::uint64_t until{},sent{};bool leave{};};
    std::unique_ptr<Retired> retired_;
    bool hostWaiting_{};
    BoardInbox boardInbox_;
    std::string hostBoard_;
    std::uint32_t nextBoardPage_{};
    std::uint64_t boardSentAt_{};
    std::atomic<std::shared_ptr<const world_import::Target>> pendingBoard_{};
    unsigned boardPagesReceived_{}, boardPagesSent_{}, boardPageRefused_{};
    join_flow::Bytes32 animationKey_{};
    standalone::tw_state::PingClock movementPing_;
    bool MovementAllowed(std::uint64_t now) const {
        return shared.actorAllowed&&shared.boardsMatch&&shared.rulesMatch&&!shared.resetPending&&control_.Fresh(now)&&
            shared.local.boardKnown&&control_.Peer().boardKnown&&shared.local.board==control_.Peer().board&&
            shared.local.rules&&shared.local.rules==control_.Peer().rules&&
            SamePlace(shared.local.scene,shared.local.place,control_.Peer().scene,control_.Peer().place);
    }
    bool ReceiveMovement(join_flow::Span wire,std::uint64_t now) {
        namespace movement=standalone::tw_state;
        if(!movement::Marker(wire))return false;
        if(!control_.Fresh(now))return true;
        const auto arrival=standalone::tw_movement::NowMs();
        movement::Header h;join_flow::Span payload;
        const bool guest=shared.flow.Client();
        if(!movement::Open(wire,guest,animationKey_,h,payload))return true;
        if(h.kind==movement::Kind::Ping){
            udp_.Send(peer_,movement::Wrap({movement::Kind::Pong},guest,animationKey_,payload));
        }else if(h.kind==movement::Kind::Pong){
            double echo{};std::memcpy(&echo,payload.data(),sizeof(echo));movementPing_.Pong(echo,arrival);
        }else if(MovementAllowed(now)&&h.owner.look==control_.Peer().look&&h.owner.place==control_.Peer().place){
            movement::frames.Receive(h,payload,shared.flow.Attempt(),now,arrival);
        }
        return true;
    }
    void SendMovement(std::uint64_t now) {
        namespace movement=standalone::tw_state;
        if(!control_.Fresh(now))return;
        const bool guest=shared.flow.Client();
        const auto stamp=standalone::tw_movement::NowMs();
        if(movementPing_.Due(stamp)){
            const auto data=reinterpret_cast<const std::uint8_t*>(&stamp);
            udp_.Send(peer_,movement::Wrap({movement::Kind::Ping},guest,animationKey_,{data,sizeof(stamp)}));
        }
        if(!MovementAllowed(now))return;
        for(const auto& frame:movement::frames.Take()){
            if(frame.ticket!=shared.flow.Attempt()||frame.owner.look!=shared.local.look||
               frame.owner.place!=shared.local.place||(now>frame.at&&now-frame.at>250))continue;
            movement::Header h{movement::Kind::State,frame.owner,frame.seq,frame.sourceUs};
            if(udp_.Send(peer_,movement::Wrap(h,guest,animationKey_,movement::Encode(frame))))++movement::frames.stateSent;
            if(frame.commands.empty())continue;
            h.kind=movement::Kind::Animation;
            if(udp_.Send(peer_,movement::Wrap(h,guest,animationKey_,frame.commands)))++movement::frames.commandsSent;
        }
    }

    bool ReceiveBoard(join_flow::Span wire,std::uint64_t now) {
        if(wire.size()<4 || std::memcmp(wire.data(),"NJB1",4))return false;
        if(!shared.flow.Client() || !control_.Fresh(now) || wire.size()<=BoardHeader+BoardTag || wire.size()>BoardHeader+BoardChunk+BoardTag) {
            ++boardPageRefused_;return true;
        }
        BoardPiece p;
        p.size=static_cast<std::uint32_t>(Get(wire.data()+4,4));
        p.index=static_cast<std::uint32_t>(Get(wire.data()+8,4));
        p.rules=Get(wire.data()+16,8);
        std::copy_n(wire.data()+24,p.digest.size(),p.digest.data());
        p.bytes=wire.subspan(BoardHeader,wire.size()-BoardHeader-BoardTag);
        join_flow::Bytes32 tag{};
        std::copy_n(wire.end()-BoardTag,BoardTag,tag.begin());
        if(Get(wire.data()+12,4) || !BoardShape(p)
            || !join_flow::Same(tag,control_.BoardMac(wire.first(wire.size()-BoardTag))) || !boardInbox_.Push(p,control_.Peer())) {
            ++boardPageRefused_;return true;
        }
        ++boardPagesReceived_;
        return true;
    }
    void SendBoard(std::uint64_t now) {
        if(shared.flow.Client() || !control_.Active() || hostBoard_.empty() || !shared.local.canJoin
            || now-boardSentAt_<50 || (control_.Peer().boardKnown && control_.Peer().board==shared.local.board))return;
        boardSentAt_=now;
        const auto pages=static_cast<std::uint32_t>((hostBoard_.size()+BoardChunk-1)/BoardChunk);
        for(std::uint32_t i=0;i<(std::min)(pages,4U);++i) {
            const auto index=nextBoardPage_++%pages;
            const auto start=index*BoardChunk;
            const auto count=(std::min)(BoardChunk,hostBoard_.size()-start);
            join_flow::Datagram wire(BoardHeader+count+BoardTag,0);
            std::memcpy(wire.data(),"NJB1",4);
            Put(wire.data()+4,hostBoard_.size(),4);
            Put(wire.data()+8,index,4);
            Put(wire.data()+16,shared.local.rules,8);
            std::copy(shared.local.board.begin(),shared.local.board.end(),wire.begin()+24);
            std::memcpy(wire.data()+BoardHeader,hostBoard_.data()+start,count);
            const auto tag=control_.BoardMac({wire.data(),BoardHeader+count});
            std::copy(tag.begin(),tag.end(),wire.end()-BoardTag);
            if(udp_.Send(peer_,wire))++boardPagesSent_;
        }
    }
    void Reset(std::uint64_t now) {
        if(control_.Active()) {
            retired_=std::make_unique<Retired>();retired_->control=control_;retired_->peer=peer_;retired_->presence=shared.local;
            retired_->until=now+3000;retired_->leave=shared.leavePending;
        }
        pendingBoard_.store({});boardInbox_.Clear();
        standalone::tw_state::frames.Disconnect();movementPing_.Reset();
        SecureZeroMemory(animationKey_.data(),animationKey_.size());
        shared.local.readyStart=0;
        player_anim::ClearPlayback();player_anim::outbound.store({});
        shared.signedStartRequired=false;shared.transitionSince=0;
        shared.waveReady=0;shared.peerWaveReady=0;shared.waveCommit=0;shared.peerWaveCommit=0;
        shared.holdoutLocal=0;shared.holdoutPeer=0;shared.holdoutPeerSeen=0;shared.admittedHostHub=Hub::Unknown;
        nextBoardPage_=0;boardSentAt_=0;
        shared.resetPending=shared.leavePending=false;probeNonce_=0;
        target_={};targetTicket_=0;
        control_.Clear();peer_={};connectedAt_=sentAt_=0;client_.reset();host_->Stop();hostWaiting_=false;
        join_flow::pairing.Clear();join_flow::hostRunType=-1;
        shared.other={};shared.otherAt=0;
        shared.local.replicaReadyStart=shared.local.partnerSeenStart=shared.local.clockStart=0;
        shared.local.replicaReadyAt=0;shared.local.entryElapsedMs=UnknownElapsed;shared.pendingEntryStart=0;
        shared.local.held={};shared.local.heldAt=0;
        shared.assetFault=false;shared.assetsReady=0;shared.actorAllowed=false;shared.remoteLook=0;
    }
    void Paired(const join_flow::Bytes32& key,join_flow::Endpoint endpoint,std::uint16_t port,bool client,std::uint64_t now) {
        peer_=endpoint;control_.Start(key,client);connectedAt_=now;sentAt_=0;animationKey_=key;movementPing_.Reset();
        join_flow::pairing.Set(endpoint.ip,port,key);
    }
public:
    bool Start(const join_flow::WindowConfig& config) {
        config_=config;
        // No hidden weakening of JoinCode=on, and no legacy INI pairing that
        // could authorize P2 before an explicit native Join Run action.
        if(!config.window||!config.codeOff)return false;
        host_=std::make_unique<join_flow::HostSession>(config.bridgePort,ActiveHandshakeBuild());host_->UseOpenCode(true);
        if(!udp_.Open(config.bindIp,static_cast<std::uint16_t>(config.bridgePort+2)))return false;
        join_flow::pairing.Start(true,true);join_flow::pairing.Clear();
        std::lock_guard guard(shared.mutex);shared.configured=true;shared.addressValid=false;
        shared.defaultBridgePort=config.bridgePort;return true;
    }
    HANDLE MovementReadEvent() const{return udp_.ReadEvent();}
    bool Client() {std::lock_guard guard(shared.mutex);return shared.flow.Client();}
    auto PendingBoard() const {return pendingBoard_.load();}
    void Before(std::uint64_t now) {
        std::unique_lock guard(shared.mutex);
        if(shared.resetPending)Reset(now);
        if(retired_) {
            if(now>=retired_->until)retired_.reset();
            else if(retired_->leave&&now-retired_->sent>=100){retired_->sent=now;udp_.Send(retired_->peer,retired_->control.Encode(ControlKind::Leave,retired_->presence));}
        }
        if(shared.connectPending) {
            shared.connectPending=false;clientTicket_=shared.flow.Attempt();
            if(targetTicket_!=clientTicket_||!target_.Private()||!target_.port||target_.port>65533){shared.Fail(Failure::MissingAddress);}
            else {
            host_->Stop();hostWaiting_=false;
            client_=std::make_unique<join_flow::ClientSession>(config_.bridgePort,ActiveHandshakeBuild());
            auto destination=target_;destination.port=static_cast<std::uint16_t>(destination.port+2);
            udp_.Send(destination,client_->Start(now,destination,join_flow::OpenCode));
            }
        }
        if(shared.probePending){
            shared.probePending=false;probeTicket_=shared.flow.Attempt();probeSent_=0;
            // Freeze this attempt's submitted address. A later prompt or stale
            // result cannot redirect an in-flight availability/handshake exchange.
            target_=shared.destination;targetTicket_=probeTicket_;
            if(!shared.addressValid||!target_.Private()||!target_.port||target_.port>65533)
                shared.Fail(Failure::MissingAddress);
            else if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&probeNonce_),sizeof(probeNonce_),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0||!probeNonce_)
                shared.Fail(Failure::Unavailable);
        }
        if(probeNonce_&&shared.flow.State()==Stage::CheckingHost&&probeTicket_==shared.flow.Attempt()&&now-probeSent_>=250){
            auto destination=target_;destination.port=static_cast<std::uint16_t>(destination.port+2);
            udp_.Send(destination,ProbeWire({false,false,ActiveHandshakeBuild(),probeNonce_}));probeSent_=now;
        }
        const bool available=shared.ready&&shared.flow.CanHost()&&shared.local.scene==Scene::Hub&&shared.local.canJoin;
        if(!control_.Active()) {
            if(available&&!hostWaiting_){host_->Start(now);hostWaiting_=true;}
            if(!available&&hostWaiting_){host_->Stop();hostWaiting_=false;}
        }
        udp_.AcknowledgeRead();
        std::vector<std::uint8_t> bytes;join_flow::Endpoint from;
        for(unsigned count=0;count<128&&udp_.Receive(from,bytes,(std::max)(BoardHeader+BoardChunk+BoardTag,standalone::tw_state::MaxDatagram));++count) {
            if(!from.Private())continue;
            Availability availability;
            if(ReadProbe(bytes,availability)){
                if(!availability.reply)udp_.Send(from,ProbeWire({true,available,ActiveHandshakeBuild(),availability.nonce}));
                else {
                    auto expected=target_;expected.port=static_cast<std::uint16_t>(expected.port+2);
                    if(from==expected&&probeNonce_&&availability.nonce==probeNonce_&&probeTicket_==shared.flow.Attempt()){
                        shared.Apply(shared.flow.Available(probeTicket_,availability.available,availability.build==ActiveHandshakeBuild()));probeNonce_=0;
                    }
                }
                continue;
            }
            if(control_.Active() && from==peer_ && ReceiveBoard(bytes,now))continue;
            if(control_.Active() && from==peer_ && ReceiveMovement(bytes,now))continue;
            ControlMessage packet;
            if(retired_&&from==retired_->peer&&retired_->control.Receive(bytes,now,packet)) {
                if(packet.kind==ControlKind::Leave)udp_.Send(from,retired_->control.Encode(ControlKind::LeaveAck,retired_->presence));
                if(packet.kind==ControlKind::LeaveAck)retired_->leave=false;
                continue;
            }
            if(control_.Active()&&from==peer_&&control_.Receive(bytes,now,packet)) {
                if(packet.kind==ControlKind::Leave){udp_.Send(from,control_.Encode(ControlKind::LeaveAck,shared.local));shared.Apply(shared.flow.RemoteLeave());}
                continue;
            }
            if(shared.resetPending)continue;
            if(client_&&shared.flow.State()==Stage::Connecting&&clientTicket_==shared.flow.Attempt()) {
                if(auto reply=client_->OnDatagram(now,from,bytes))udp_.Send(from,*reply);
                join_flow::Bytes32 key{};
                if(client_->SessionKey(key)) {
                    shared.Apply(shared.flow.Connected(clientTicket_,now));Paired(key,from,client_->PeerBridgePort(),true,now);SecureZeroMemory(key.data(),key.size());
                }
            }else if(!shared.flow.Client()) {
                if(auto reply=host_->OnDatagram(now,from,bytes))udp_.Send(from,*reply);
                join_flow::Bytes32 key{};
                if(!control_.Active()&&host_->SessionKey(key)&&shared.flow.AcceptHost(available,shared.local.canJoin,now)) {
                    Paired(key,from,host_->PeerBridgePort(),false,now);SecureZeroMemory(key.data(),key.size());
                }
            }
        }
        if(client_&&shared.flow.State()==Stage::Connecting&&clientTicket_==shared.flow.Attempt()) {
            auto destination=target_;destination.port=static_cast<std::uint16_t>(destination.port+2);
            if(auto retry=client_->Poll(now))udp_.Send(destination,*retry);
            if(client_->Status().state==join_flow::ClientSession::State::Failed)
                shared.Fail(client_->LastReason()==join_flow::Reason::BuildMismatch?Failure::Incompatible:Failure::Unavailable);
        }
        if(control_.Active()&&now-sentAt_>=HeartbeatMs){
            if(!shared.local.replicaReadyAt||now<shared.local.replicaReadyAt||now-shared.local.replicaReadyAt>ReplicaReportMs)
                shared.local.replicaReadyStart=shared.local.partnerSeenStart=0;
            auto presence=shared.local;
            presence.fxIncarnation=standalone::player_shots::channel.AdvertisedIncarnation(now);
            sentAt_=now;udp_.Send(peer_,control_.Encode(ControlKind::State,presence,now));
        }
        SendBoard(now);
        SendMovement(now);
        const bool streaming=shared.flow.ActorAllowed()&&WaitingForLevel(shared.local,control_.Peer(),shared.pendingEntryStart);
        const auto expiry=streaming?90000ULL:PeerTimeoutMs;
        const auto last=(std::max)(connectedAt_,control_.SeenAt());
        const bool expired=control_.Active()&&now>=last&&now-last>=expiry;
        shared.Apply(shared.flow.Tick(now,expired));
        if(shared.resetPending)Reset(now);
    }
    // All arguments are copied out of the existing authenticated run channel on
    // its owning network thread. The game callback publishes only local scene.
    void After(std::uint64_t now,bool runLive,bool rulesReady,int mode,std::uint64_t rulesId,
        bool boardKnown,const join_flow::Bytes32& board,bool sessionPresent,std::string_view boardText) {
        std::lock_guard guard(shared.mutex);
        if(shared.local.board!=board || !runLive || shared.flow.Client()) {
            hostBoard_.clear();nextBoardPage_=0;
        }
        if(!shared.flow.Client() && runLive && boardKnown && hostBoard_.empty() && !boardText.empty() && boardText.size()<=BoardLimit)
            hostBoard_.assign(boardText);
        shared.local.client=shared.flow.Client();shared.local.boardKnown=runLive&&boardKnown;shared.local.board=board;
        shared.local.mode=mode>=0&&mode<=2?static_cast<std::uint32_t>(mode):0;shared.local.rules=rulesId;
        shared.local.canJoin=!shared.flow.Client()&&runLive&&rulesReady&&mode>=0&&mode<=1&&boardKnown&&!hostBoard_.empty()&&shared.local.scene==Scene::Hub&&shared.local.hub!=Hub::Unknown;
        const auto& peer=control_.Peer();const bool fresh=control_.Fresh(now);
        shared.peerScene=peer.scene;shared.peerFresh=fresh;shared.sessionPresent=sessionPresent;
        shared.other=peer; shared.otherAt=control_.SeenAt();
        shared.boardsMatch=boardKnown&&peer.boardKnown&&board==peer.board;
        shared.rulesMatch=rulesId&&rulesId==peer.rules;
        if(shared.flow.Client()&&shared.flow.State()==Stage::AwaitingRules&&rulesReady&&fresh&&sessionPresent) {
            const auto target=boardInbox_.Get(peer);
            if(!target||peer.hub==Hub::Unknown)return;
            shared.admittedHostHub=peer.hub;
            pendingBoard_.store(target);
            shared.hostType=mode;
            shared.Apply(shared.flow.Rules(shared.flow.Attempt(),peer.scene==Scene::Hub&&peer.canJoin,
                mode>=0&&mode<=1&&rulesId&&rulesId==peer.rules,now));
        }
        // Leave is explicitly authenticated. A streaming peer may publish a menu frame while both actors unload.
        shared.signedStartRequired=shared.flow.Client()&&shared.flow.ActorAllowed();
        const bool matches=runLive&&boardKnown&&peer.boardKnown&&board==peer.board&&rulesId&&rulesId==peer.rules&&nr::FindLook(peer.look);
        shared.Apply(shared.flow.Observe(shared.local.scene,peer.scene==Scene::Hub&&matches&&peer.hub!=Hub::Unknown&&peer.hub==shared.local.hub,fresh&&sessionPresent));
        if(shared.flow.ActorAllowed()) {
            // A peer temporarily has no local actor while its next level loads.
            // Keep the look admitted in the matching hub across that interval.
            if(nr::FindLook(peer.look))shared.remoteLook=peer.look;
            else if(shared.remoteLook)++shared.retainedLooks;
            shared.actorAllowed=true;
        }
        if(shared.flow.Paired()&&shared.local.scene==Scene::Hub&&peer.scene==Scene::Hub&&fresh&&runLive&&boardKnown&&peer.boardKnown&&!matches)
            shared.Fail(Failure::Incompatible);
    }
    standalone::player_shots::Context PlayerShotContext(std::uint64_t hostBoot,std::uint64_t joinBoot,bool host,std::uint64_t now){
        std::lock_guard guard(shared.mutex);
        if(!MovementAllowed(now)||host==shared.flow.Client())return {};
        const auto& here=shared.local;
        standalone::player_shots::Context c;
        c.oneWayMs=movementPing_.MeasuredOneWay();c.peerIncarnation=control_.Peer().fxIncarnation;
        // Use the same authenticated board, place and two character looks as movement.
        // A practice shot or a miss has no dependency on the enemy book.
        c.link={hostBoot,joinBoot,here.place.start,0,now,true,host,true};
        c.scene=here.scene;c.place=here.place;c.rules=here.rules;c.board=here.board;
        c.localLook=here.look;c.remoteLook=control_.Peer().look;
        return c;
    }
    Scene LocalScene(){std::lock_guard guard(shared.mutex);return shared.local.scene;}
    std::string Status() {
        std::lock_guard guard(shared.mutex);std::ostringstream out;
        const auto hubName=[](Hub h){return h==Hub::Theater?"Theater":h==Hub::Aquarium?"Aquarium":"unknown";};
        const auto assets=[&](const AssetDetail& d){
            out<<"{\"check\":\""<<d.check<<"\",\"look\":\""<<std::hex<<d.look<<"\",\"type\":\""<<d.type<<std::dec
                <<"\",\"nativeLoaded\":"<<d.nativeLoaded<<",\"nativeTotal\":"<<d.nativeTotal<<",\"extraWants\":"<<d.extraWants
                <<",\"definition\":"<<d.definition<<",\"missing\":\""<<d.missing.data()<<"\",\"missingState\":"<<d.missingState
                <<",\"lastRequested\":\""<<d.lastRequested.data()<<"\",\"facePackage\":\""<<d.partnerBanks.facePackage
                <<"\",\"faceTotal\":"<<d.partnerBanks.faceTotal<<",\"faceWanted\":"<<d.partnerBanks.faceWanted
                <<",\"faceReady\":"<<d.partnerBanks.faceReady<<",\"faceUnknown\":"<<d.partnerBanks.faceUnknown
                <<",\"faceReadyAtSpawn\":"<<(d.faceReadyAtSpawn?"true":"false")
                <<",\"meleeWanted\":"<<d.partnerBanks.meleeWanted<<",\"meleeReady\":"<<d.partnerBanks.meleeReady
                <<",\"meleeUnknown\":"<<d.partnerBanks.meleeUnknown<<"}";
        };
        out<<"{\"kind\":\"standalone-no-return-r17\",\"stage\":\""<<StageName(shared.flow.State())<<"\",\"attempt\":"<<shared.flow.Attempt()
            <<",\"boardPagesSent\":"<<boardPagesSent_<<",\"boardPagesReceived\":"<<boardPagesReceived_
            <<",\"boardPageRefused\":"<<boardPageRefused_<<",\"hostBoardReady\":"<<(pendingBoard_.load()?"true":"false")
            <<",\"localHub\":\""<<hubName(shared.local.hub)<<"\",\"peerHub\":\""<<hubName(shared.other.hub)<<"\""
            <<",\"samePlace\":"<<(SamePlace(shared.local.scene,shared.local.place,shared.other.scene,shared.other.place)?"true":"false")
            <<",\"localLook\":\""<<std::hex<<shared.local.look<<"\",\"peerLook\":\""<<shared.other.look<<"\""<<std::dec
            <<",\"automaticRole\":true,\"addressPrompts\":"<<shared.addressPrompts<<",\"addressAccepted\":"<<shared.addressAccepted
            <<",\"addressCancelled\":"<<shared.addressCancelled<<",\"addressPromptFailures\":"<<shared.addressPromptFailures
            <<",\"addressUi\":\"native\",\"addressCheck\":\""<<shared.addressCheck.load()<<"\""
            <<",\"addressSubmitClicks\":"<<shared.addressSubmitClicks<<",\"addressInvalid\":"<<shared.addressInvalid
            <<",\"addressFocusReturns\":"<<shared.addressFocusReturns<<",\"addressInputFrames\":"<<shared.addressInputFrames
            <<",\"addressInputFailures\":"<<shared.addressInputFailures<<",\"addressLabelFailures\":"<<shared.addressLabelFailures
            <<",\"characterConfirmed\":"<<shared.characterConfirmed<<",\"characterExits\":"<<shared.characterExits
            <<",\"characterWaits\":"<<shared.characterWaits<<",\"characterResumed\":"<<shared.characterResumed
            <<",\"characterFailures\":"<<shared.characterFailures<<",\"characterCheck\":\""<<shared.characterCheck.load()<<"\""
            <<",\"progressUi\":\"native_join_button\",\"progressLabelUpdates\":"<<shared.progressLabelUpdates
            <<",\"progressLabelFailures\":"<<shared.progressLabelFailures
            <<",\"endedStage\":\""<<StageName(shared.flow.EndedStage())<<"\",\"localScene\":"<<static_cast<unsigned>(shared.local.scene)
            <<",\"peerScene\":"<<static_cast<unsigned>(shared.peerScene)<<",\"peerFresh\":"<<(shared.peerFresh?"true":"false")
            <<",\"sessionPresent\":"<<(shared.sessionPresent?"true":"false")<<",\"boardsMatch\":"<<(shared.boardsMatch?"true":"false")
            <<",\"rulesMatch\":"<<(shared.rulesMatch?"true":"false")<<",\"remoteLookKnown\":"<<(nr::FindLook(shared.remoteLook)?"true":"false")
            <<",\"assetsReady\":"<<(shared.assetsReady?"true":"false")<<",\"assetFault\":"<<(shared.assetFault?"true":"false")
            <<",\"modalOpen\":"<<(shared.modalOpen?"true":"false")<<",\"modalPops\":"<<shared.modalPops<<",\"modalWaits\":"<<shared.modalWaits
            <<",\"client\":"<<(shared.flow.Client()?"true":"false")<<",\"paired\":"<<(shared.flow.Paired()?"true":"false")
            <<",\"actorAllowed\":"<<(shared.actorAllowed?"true":"false")<<",\"actorPresent\":"<<(shared.actorPresent?"true":"false")
            <<",\"ready\":"<<(shared.ready?"true":"false")<<",\"menuHooks\":"<<(shared.menuHooks?"true":"false")
            <<",\"documentsPatched\":"<<shared.documents<<",\"menuFaults\":"<<shared.menuFaults<<",\"frames\":"<<shared.frames
            <<",\"spawns\":"<<shared.spawns<<",\"removals\":"<<shared.removals<<",\"failure\":"<<static_cast<unsigned>(shared.flow.Error())
            <<",\"difficultyWrites\":"<<shared.difficultyWrites<<",\"spawnAttempts\":"<<shared.spawnAttempts
            <<",\"retainedLooks\":"<<shared.retainedLooks<<",\"nativeSpawns\":"<<shared.nativeSpawns<<",\"nativeSpawnDenied\":"<<shared.nativeSpawnDenied
            <<",\"recoveries\":"<<shared.recoveries<<",\"assetContexts\":"<<shared.assetContexts<<",\"promptBacks\":"<<shared.promptBacks
            <<",\"spawnCheck\":\""<<shared.spawnCheck.load()<<"\",\"assetState\":\""<<shared.assetState.load()<<"\""
            <<",\"assetCallbacks\":"<<shared.assetCallbacks<<",\"assetSteps\":"<<shared.assetSteps
            <<",\"assetLoaded\":"<<shared.assetLoaded<<",\"assetTotal\":"<<shared.assetTotal
            <<",\"trampolineBytes\":"<<shared.trampolineBytes<<",\"endCount\":"<<shared.endCount<<",\"assetDetail\":";
        assets(shared.assetDetail);
        out<<",\"boundPartnerAssets\":{";
        for(unsigned i=0;i<shared.boundPartnerAssets.size();++i){
            const auto& sample=shared.boundPartnerAssets[i];
            out<<(i?",\"encounter\":" : "\"hideout\":");
            if(!sample.generation)out<<"null";
            else{
                out<<"{\"attempt\":"<<sample.attempt<<",\"generation\":"<<sample.generation<<",\"assets\":";
                assets(sample.assets);out<<"}";
            }
        }
        out<<"}";
        const auto record=[&](const EndRecord& r){
            out<<"{\"attempt\":"<<r.attempt<<",\"frame\":"<<r.frame<<",\"stage\":\""<<StageName(r.stage)
                <<"\",\"failure\":"<<static_cast<unsigned>(r.failure)<<",\"localScene\":"<<static_cast<unsigned>(r.local)
                <<",\"peerScene\":"<<static_cast<unsigned>(r.peer)<<",\"spawnCheck\":\""<<r.spawnCheck
                <<"\",\"assetState\":\""<<r.assetState<<"\",\"assetLoaded\":"<<r.loaded<<",\"assetTotal\":"<<r.total
                <<",\"trampolineBytes\":"<<r.trampolineBytes<<",\"trampolinePrefix\":\""<<std::hex<<r.trampolinePrefix<<std::dec
                <<"\",\"controllers\":"<<r.controllers<<",\"controllerSlot\":"<<r.controllerSlot
                <<",\"boardsMatch\":"<<(r.boards?"true":"false")<<",\"rulesMatch\":"<<(r.rules?"true":"false")
                <<",\"assetsReady\":"<<(r.assets?"true":"false")<<",\"actorPresent\":"<<(r.actor?"true":"false")<<",\"assetDetail\":";
            assets(r.assetDetail);out<<"}";
        };
        out<<",\"lastNativeFailure\":";record(shared.lastNativeFailure);
        out<<",\"recentEnds\":[";
        const auto count=std::min<std::uint64_t>(shared.endCount,shared.ended.size());
        for(std::uint64_t i=0;i<count;++i){if(i)out<<',';record(shared.ended[(shared.endCount-count+i)%shared.ended.size()]);}
        out<<"],\"statusStateCalls\":"<<shared.statusStateCalls<<",\"statusOffCalls\":"<<shared.statusOffCalls
            <<",\"statusStateFailures\":"<<shared.statusStateFailures<<",\"statusContextFaults\":"<<shared.statusContextFaults
            <<",\"statusTrampolineBytes\":"<<shared.statusTrampolineBytes
            <<",\"statusTrampolineCheck\":\""<<shared.statusTrampolineCheck.load()<<"\""
            <<",\"statusLastRequested\":\""<<std::hex<<shared.statusLastRequested.load()<<std::dec<<"\""
            <<",\"statusLastFile\":\""<<std::hex<<shared.statusLastFile.load()<<std::dec<<"\""
            <<",\"menuFocusReturns\":"<<shared.menuFocusReturns<<",\"menuFocusFailures\":"<<shared.menuFocusFailures
            <<",\"summarySkipped\":"<<shared.summarySkipped<<",\"summaryAccepted\":"<<shared.summaryAccepted<<",\"summaryFailures\":"<<shared.summaryFailures
            <<",\"autoReconnect\":false,\"nativeGameplayValidated\":false}";
        return out.str();
    }
};
inline Network network;
}
