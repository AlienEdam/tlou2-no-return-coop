#pragma once
#include "shared.hpp"
#include "partner_outfits.hpp"
#include "source_rate.hpp"
#include "internet_join.hpp"
#include "direct_service.hpp"
#include "board_transfer.hpp"
#include "../../player_playback.hpp"
#include "../../tw_player_state.hpp"
#include "../../partner_backpack.hpp"
#include "../../player_shot_events.hpp"
#include "../../enemy_motion_journal.hpp"
#include <mswsock.h>
#include "../combined/join_window.hpp"
#include "../action-follow/look_catalog.hpp"
#include <sstream>

namespace native_join {
namespace player_anim=standalone::animation;
// While a guest can still retry, the first authenticated Accept wins.
// Give control a turn after each of the first 64 queued direct reads.
// Hosts must finish earlier reads before a later Hello can expire a trial.
inline bool TakeQueuedDirect(bool guestRetry,unsigned turn,bool queued){
    return queued&&(!guestRetry||turn>=128||turn%2==0);
}
// Pin only after mutual setup confirmation. Neither a challenge nor a
// provisional acceptance can stop the other candidates from racing.
inline void KeepSetupRoute(const setup::Session& s,direct::Path& path,std::uint64_t ticket){
    const auto& link=s.link;
    if(s.Active()&&s.ticket==ticket&&s.guest==path.guest&&s.directStarted&&
       link.verified&&link.punched&&!link.promoted)
        path.KeepSetup(link.peer,link.seen+PeerTimeoutMs);
}
// Start all UDP candidates in this pass. The separate lobby worker can
// supplement a copied P2 or M2 without restarting the menu handshake.
inline void BeginMenuDirect(setup::Session& s,direct::Service& svc,std::uint64_t now){
    if(!s.Active()||s.directStarted||s.link.verified||!setup::internetAllowed)return;
    const auto& invite=s.targets.invite;
    if(s.guest?(!invite.observed.port&&!invite.MenuExchange()):s.code==setup::Code{})return;
    const auto secret=s.guest?invite.secret:s.code;
    svc.Begin(s.guest,{false,invite.observed,setup::MenuCapability(secret)},s.ticket,now,true);
    s.directStarted=true;s.discoveryAt=now;
    if(s.tag&&(!s.guest||invite.MenuExchange()))
        svc.lobby.Menu(s.guest,secret,s.tag,s.ticket,now,s.InviteDeadline());
    join_observation::Note(join_observation::Menu,s.guest?"join_direct":"host_discovery");
}
class Network {
    join_flow::WindowConfig config_;
    join_flow::HandshakeUdp udp_;
    ingress::SourceRate ingress_;
    struct DirectMessage {
        join_flow::Endpoint from;
        join_flow::Datagram wire;
        std::uint64_t generation,ticket,readAt;
        SOCKET socket;
    };
    std::uint64_t directGeneration_{};
    std::deque<DirectMessage> directInbox_;
    bool directPair_{},directAttempt_{};
    std::optional<direct::Path> retiredMenu_;
    std::uint64_t retireMenuBy_{};
    std::unique_ptr<join_flow::HostSession> directHost_;
    bool SendControl(join_flow::Endpoint to,const join_flow::Datagram& d,bool punched) {
        if(!punched)return udp_.Send(to,d);
        auto& svc=direct::service;
        return svc.path.Verified(to)&&svc.Send(to,svc.path.Wrap(d));
    }
    bool SendPeer(join_flow::Endpoint to,const join_flow::Datagram& d){return SendControl(to,d,directPair_);}
    join_flow::Endpoint Destination() const {
        return directAttempt_?direct::service.path.peer:target_.ControlEndpoint();
    }
    std::unique_ptr<join_flow::HostSession> host_;
    std::unique_ptr<join_flow::ClientSession> client_;
    Control control_;
    join_flow::Endpoint peer_{};
    join_flow::Endpoint target_{};std::uint64_t targetTicket_{};
    std::uint64_t clientTicket_{},connectedAt_{},sentAt_{};
    std::uint64_t probeNonce_{},probeTicket_{},probeSent_{};
    struct Retired {
        Control control;join_flow::Endpoint peer;Presence presence;
        std::uint64_t until{},sent{};bool leave{};
        ControlKind leaveKind=ControlKind::Leave;
        std::optional<direct::Path> directPath;
    };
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
    bool peerOutfitNotices_{},peerBench_{};
    std::uint64_t outfitSent_{},outfitReceived_{};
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
        movementPing_.ObserveHeader(h);
        if(h.kind==movement::Kind::TraversalHello){
            peerBench_=movement::AcceptBenchHello(h,control_);
            if(h.owner.stream==outfits::NoticeVersion){
                peerOutfitNotices_=true;
                if(outfits::CurrentNotice(h.sourceUs,outfitReceived_,h.owner.look,h.owner.place.node,shared.local.look,shared.local.character)){
                    outfitReceived_=h.sourceUs;
                    shared.peerOutfitRequested=h.owner.look;shared.peerOutfitDisplayed=h.owner.place.node;
                    shared.peerOutfitAttempt=shared.flow.Attempt();
                }
            }
            return true;
        }
        standalone::partner_backpack::negotiated.store(movementPing_.DetailsSupported(),std::memory_order_relaxed);
        standalone::partner_backpack::inventoryPeer.store(movementPing_.InventorySupported(),std::memory_order_relaxed);
        standalone::partner_backpack::drawTrackPeer.store(movementPing_.BagTrackSupported(),std::memory_order_release);
        if(h.kind==movement::Kind::Ping){
            std::uint64_t echo{};if(payload.size()==sizeof(echo)){std::memcpy(&echo,payload.data(),sizeof(echo));
                if(!guest)standalone::enemy_motion::journal.Timing(true,std::bit_cast<double>(echo),arrival);
                standalone::melee_trace::Control(standalone::melee_trace::BracketReceive,2,echo,0,guest);}
            SendPeer(peer_,movement::Wrap(movement::ClockHeader(movement::Kind::Pong),guest,animationKey_,payload));
        }else if(h.kind==movement::Kind::Pong){
            double echo{};std::memcpy(&echo,payload.data(),sizeof(echo));
            if(movementPing_.Pong(echo,arrival)&&guest)standalone::enemy_motion::journal.Timing(false,echo,arrival);
            standalone::melee_trace::Control(standalone::melee_trace::BracketAck,2,std::bit_cast<std::uint64_t>(echo),0,!guest);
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
            auto capability=movement::BenchHello(outfits::NoticeVersion);
            const auto& detail=shared.assetDetail;
            if(peerOutfitNotices_&&shared.actorAllowed&&shared.actorPresent&&shared.assetsReady==detail.look&&detail.look&&detail.requestedLook==control_.Peer().look&&
               detail.look!=detail.requestedLook&&shared.outfitAttempt==shared.flow.Attempt()){
                capability.owner.look=detail.requestedLook;capability.owner.place.node=detail.look;
                capability.sourceUs=++outfitSent_;
            }
            SendPeer(peer_,movement::Wrap(capability,guest,animationKey_,{}));
            const auto data=reinterpret_cast<const std::uint8_t*>(&stamp);
            if(SendPeer(peer_,movement::Wrap(movement::ClockHeader(movement::Kind::Ping),guest,animationKey_,{data,sizeof(stamp)})))
                standalone::melee_trace::Control(standalone::melee_trace::BracketSend,2,std::bit_cast<std::uint64_t>(stamp),0,!guest);
        }
        if(!MovementAllowed(now))return;
        for(const auto& frame:movement::frames.Take()){
            if(frame.ticket!=shared.flow.Attempt()||frame.owner.look!=shared.local.look||
               frame.owner.place!=shared.local.place||(now>frame.at&&now-frame.at>250))continue;
            movement::Header h{movement::Kind::State,frame.owner,frame.seq,frame.sourceUs};
            h.cachedLocator=frame.cachedLocator&&movement::frames.collisionPeer.load(std::memory_order_relaxed);
            if(movement::frames.traversalPeer.load(std::memory_order_acquire))h.traversal=frame.traversal;
            h.collisionShape=movement::frames.collisionShapePeer.load(std::memory_order_acquire)?frame.collisionShape:0;
            if(SendPeer(peer_,movement::Wrap(h,guest,animationKey_,movement::Encode(frame,movementPing_.HeadSupported(),movementPing_.DetailsSupported(),
                movementPing_.InventorySupported(),movementPing_.InventoryLegsSupported(),movementPing_.BagTrackSupported())))){
                ++movement::frames.stateSent;
                if(!frame.owner.place.start&&frame.ownerAlive&&movementPing_.HeadSupported())
                    standalone::r97_players::SentHead({frame.owner.look,frame.owner.stream,frame.lifeStartSeq,frame.seq,frame.seq,0},
                        standalone::partner_head::SpineValid(frame.spine.data(),4)?frame.head:standalone::partner_head::Pose{},frame.target);
            }
            if(frame.commands.empty())continue;
            h.kind=movement::Kind::Animation;
            if(SendPeer(peer_,movement::Wrap(h,guest,animationKey_,frame.commands)))++movement::frames.commandsSent;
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
            || !join_flow::Same(tag,control_.BoardMac(wire.first(wire.size()-BoardTag))) || !boardInbox_.Push(p,control_.Peer(),shared.LoadingBoard(control_.Peer()))) {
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
            if(SendPeer(peer_,wire))++boardPagesSent_;
        }
    }
    std::uint64_t traceLastLoop_{},traceSecond_{},traceMax_{},traceLoops_{},traceExpiry_{};
    bool traceExpired_{};
    std::array<std::uint64_t,4> traceMovement_{};
    void TraceLoop(std::uint64_t now,std::uint64_t expiry,bool expired){
        namespace mt=standalone::melee_trace;
        if(!mt::memory.load())return;
        const auto q=mt::Now(),delta=traceLastLoop_?q-traceLastLoop_:0;traceLastLoop_=q;
        traceMax_=(std::max)(traceMax_,delta);++traceLoops_;
        if(traceExpired_!=expired||traceExpiry_!=expiry){mt::Control(mt::Expiry,expired,control_.SeenAt(),expiry,now);traceExpired_=expired;traceExpiry_=expiry;}
        if(now-traceSecond_<1000)return;
        const auto& f=standalone::tw_state::frames;
        const std::array<std::uint64_t,4> next{f.stateSent.load(),f.stateReceived.load(),f.commandsSent.load(),f.commandsReceived.load()};
        for(unsigned i=0;i<2;++i)mt::Control(mt::Movement,static_cast<mt::H>(i),
            next[i*2]-traceMovement_[i*2],next[i*2+1]-traceMovement_[i*2+1],now);
        mt::Control(mt::Worker,0,traceMax_,traceLoops_,control_.SeenAt());
        mt::Control(mt::Expiry,expired,control_.SeenAt(),expiry,now);
        traceSecond_=now;traceMovement_=next;traceMax_=traceLoops_=0;
    }
    void Reset(std::uint64_t now) {
        standalone::melee_trace::Control(standalone::melee_trace::ResetApply,shared.leavePending,control_.SeenAt(),now,static_cast<unsigned>(shared.flow.Error()));
        if(control_.Active()) {
            retired_=std::make_unique<Retired>();retired_->control=control_;retired_->peer=peer_;retired_->presence=shared.local;
            if(directPair_)retired_->directPath=direct::service.path;
            retired_->until=now+3000;retired_->leave=shared.leavePending;retired_->leaveKind=shared.leaveKind;
        }
        pendingBoard_.store({});boardInbox_.Clear();
        standalone::tw_state::frames.Disconnect();movementPing_.Reset();standalone::partner_backpack::drawTrackPeer=false;standalone::partner_backpack::negotiated.store(false,std::memory_order_release);standalone::partner_backpack::inventoryPeer.store(false,std::memory_order_release);
        SecureZeroMemory(animationKey_.data(),animationKey_.size());
        shared.local.readyStart=0;
        player_anim::ClearPlayback();player_anim::outbound.store({});
        shared.signedStartRequired=false;shared.transitionSince=0;
        shared.waveReady=0;shared.peerWaveReady=0;shared.waveCommit=0;shared.peerWaveCommit=0;
        shared.holdoutLocal=0;shared.holdoutPeer=0;shared.holdoutPeerSeen=0;shared.admittedHostHub=Hub::Unknown;
        nextBoardPage_=0;boardSentAt_=0;
        const bool hostEnded=shared.leavePending&&(shared.flow.Error()==Failure::None||shared.flow.Error()==Failure::Cancelled);
        if(direct::service.lobby.Automatic()&&!direct::service.path.paired){
            const auto error=shared.flow.Error();
            lobby::trace::Record(direct::service.lobby.Trace(),now,direct::service.lobby.phase==lobby::Phase::Lookup?
                "lookup":direct::service.path.peer.port?"handshake":"punching",
                error==Failure::Unavailable||error==Failure::TimedOut?"timeout":error==Failure::Incompatible?"incompatible":
                error==Failure::None||error==Failure::Cancelled?"cancelled_or_reset":"failed");
        }
        if(setup::enabled){
            auto& svc=direct::service;
            if(svc.path.active&&svc.path.peer.port){
                retiredMenu_=svc.path;retireMenuBy_=now+2200;
            }
            svc.Clear();
        }else direct::service.EndConnection(hostEnded||shared.flow.Client(),now);
        shared.resetPending=shared.leavePending=false;shared.leaveKind=ControlKind::Leave;probeNonce_=0;
        directPair_=directAttempt_=false;directInbox_.clear();directHost_->Stop();
        target_={};targetTicket_=0;
        control_.Clear();peer_={};connectedAt_=sentAt_=0;client_.reset();host_->Stop();hostWaiting_=false;
        join_flow::pairing.Clear();join_flow::hostRunType=-1;
        shared.other={};shared.otherAt=0;
        shared.local.replicaReadyStart=shared.local.partnerSeenStart=shared.local.clockStart=0;
        shared.local.replicaReadyAt=0;shared.local.entryElapsedMs=UnknownElapsed;shared.pendingEntryStart=0;
        shared.local.held={};shared.local.heldAt=0;
        peerBench_=false;shared.local.CaptureBench({});shared.local.benchSession=0;
        shared.local.inventory={};shared.local.inventoryAt=shared.local.inventoryUntil=0;
        shared.assetFault=false;shared.assetsReady=0;shared.actorAllowed=false;shared.remoteLook=0;
    }
    void Paired(join_flow::Bytes32& key,join_flow::Endpoint endpoint,std::uint16_t port,bool client,std::uint64_t now,bool punched) {
        directPair_=punched;
        if(punched){
            auto& path=direct::service.path;
            direct::service.TracePair(endpoint,now);
            key=path.AppKey(key);
            path.Bind(key,now,endpoint);
        }else{
            // Invalidate pending HTTP results, route proofs and queued envelopes together.
            direct::service.Clear();
            directInbox_.clear();
        }
        if(!client){
            // Leave the winning handshake alive to retransmit a lost Accept.
            (punched?host_:directHost_)->Stop();
            if(punched)direct::service.PairedHost(now);
        }
        standalone::melee_trace::Control(standalone::melee_trace::Pair,client,shared.flow.Attempt(),now);
        peerBench_=peerOutfitNotices_=false;outfitSent_=outfitReceived_=0;shared.outfitAttempt=0;
        peer_=endpoint;
        control_.Start(key,client,setup::enabled&&shared.preRun.Active()&&shared.preRun.link.arrivalReturn);
        connectedAt_=now;sentAt_=0;animationKey_=key;movementPing_.Reset();standalone::partner_backpack::drawTrackPeer=false;standalone::partner_backpack::negotiated.store(false,std::memory_order_release);standalone::partner_backpack::inventoryPeer.store(false,std::memory_order_release);
        shared.local.CaptureBench({});shared.local.benchSession=control_.BenchSession();
        // The guest deliberately selected the host's external service ports. The host learns the
        // guest's gameplay return port on the other socket from this pairing's signed Hello.
        join_flow::pairing.Set(endpoint.ip,client&&!punched?target_.port:port,key);
    }
public:
    // The worker still owns the live control key and both sockets here.
    // Do not wait for an acknowledgement or for a busy game callback.
    bool LeaveOnShutdown(){
        std::unique_lock guard(shared.mutex,std::try_to_lock);
        if(!guard||!control_.Active()||shared.flow.Client()||
           (!shared.flow.Paired()&&!shared.leavePending))return false;
        return SendPeer(peer_,control_.Encode(ControlKind::Leave,shared.local));
    }
    bool DirectDatagram(const sockaddr_in& sender,join_flow::Span bytes,std::uint64_t readAt) {
        namespace nhp=standalone::nhp_wire;
        const auto kind=nhp::Classify(bytes);
        if(kind==nhp::Kind::Preparation||kind==nhp::Kind::HostProjectile)return false;
        const bool envelope=direct::Prefix(bytes,"NDA1")||direct::Prefix(bytes,"NDJ1");
        if(!envelope&&kind==nhp::Kind::Other&&!stun::Marker(bytes))return false;
        const join_flow::Endpoint from{ntohl(sender.sin_addr.s_addr),ntohs(sender.sin_port)};
        std::lock_guard guard(shared.mutex);
        auto& svc=direct::service;
        namespace obs=join_observation;
        const auto drop=[&](const char* why){obs::Drop(obs::Punch,why,from.ip,from.port);return true;};
        obs::SetupTraffic* traffic{};
        if(obs::enabled&&obs::attempt&&shared.preRun.ticket==obs::attempt&&shared.setupHistory.count&&
           shared.setupHistory.Current().ticket==obs::attempt&&!shared.preRun.link.promoted){
            auto& row=shared.setupHistory.Current();
            row.DirectRead(envelope,stun::Marker(bytes));
            if(svc.guestTicket==row.ticket)traffic=&row.traffic;
        }
        if(!envelope){
            if(control_.Active()&&!directPair_)return drop("drop_other_route");
            svc.Observe(from,bytes,readAt,traffic);return true;
        }
        if(retired_&&retired_->directPath&&from==retired_->peer){
            const auto old=retired_->directPath->Unwrap(from,bytes);
            ControlMessage packet;
            if(!old.empty()&&retired_->control.Receive(old,readAt,packet,true)){
                if(packet.Leaving())svc.Send(from,retired_->directPath->Wrap(retired_->control.Encode(ControlKind::LeaveAck,retired_->presence)));
                if(packet.kind==ControlKind::LeaveAck)retired_->leave=false;
                return true;
            }
        }
        if(control_.Active()&&!directPair_)return drop("drop_other_route");
        if(directInbox_.size()>=256)return drop("drop_inbox_full");
        if(!svc.path.Verified(from))return drop("drop_unverified");
        if(svc.Hosting()&&!svc.path.paired&&!svc.Admits(readAt))return drop("drop_expired");
        const auto inner=svc.path.Unwrap(from,bytes,setup::enabled);
        if(inner.empty())return drop("drop_envelope");
        if(traffic&&direct::Prefix(bytes,"NDA1"))++traffic->envelopeAuthenticated;
        directInbox_.push_back({from,join_flow::Datagram(inner.begin(),inner.end()),svc.lobby.generation,
                                svc.guestTicket,readAt,svc.socket});
        return true;
    }
    // Called on the network worker. A migrated endpoint has passed a fresh session-key challenge.
    bool WantsDirectSocket() const {
        std::lock_guard guard(shared.mutex);
        return direct::service.path.active||(retired_&&retired_->directPath.has_value());
    }
    join_flow::Endpoint DirectPeer() const {
        std::lock_guard guard(shared.mutex);
        return directPair_&&direct::service.path.paired?direct::service.path.peer:join_flow::Endpoint{};
    }
    bool Configure(const join_flow::WindowConfig& config,void (*revoke)()=nullptr) {
        config_=config;
        // No hidden weakening of JoinCode=on, and no legacy INI pairing that
        // could authorize P2 before an explicit native Join Run action.
        if(!config.window||!config.codeOff)return false;
        std::lock_guard guard(shared.mutex);shared.configured=true;shared.addressValid=false;
        shared.defaultBridgePort=config.bridgePort;
        if(revoke)networkActivity.Initialize(revoke);
        return true;
    }
    bool Idle(){
        std::lock_guard guard(shared.mutex);
        if(!shared.configured||shared.addressPending||shared.probePending||shared.connectPending||
           shared.resetPending||shared.leavePending||shared.flow.Paired()||shared.sessionPresent||
           shared.peerFresh||hostWaiting_||client_||control_.Active()||retired_||directAttempt_||
           directPair_||!directInbox_.empty()||internet::menuOpen.load())networkActivity.Begin();
        return networkActivity.IdleLocked(direct::service);
    }
    bool Listen(){
        networkActivity.Begin();
        constexpr auto direct=join_flow::PeerScope::DirectUnicast;
        host_=std::make_unique<join_flow::HostSession>(config_.bridgePort,ActiveHandshakeBuild(),direct);host_->UseOpenCode(true);
        directHost_=std::make_unique<join_flow::HostSession>(config_.bridgePort,ActiveHandshakeBuild(),direct);directHost_->UseOpenCode(true);
        if(!udp_.Open(config_.bindIp,static_cast<std::uint16_t>(config_.bridgePort+2),direct))return false;
        join_flow::pairing.Start(true,true);join_flow::pairing.Clear();
        return true;
    }
    bool Start(const join_flow::WindowConfig& config){return Configure(config)&&Listen();}
    // Revoke before either LAN port is bound. No listener, resolver, router
    // discovery, lobby poller or session pump runs during the idle interval.
    template<class Socket,class Address,class ListenControl>
    bool OpenListeners(Socket& socket,const Address& address,ListenControl control){
        networkActivity.Begin();
        try {socket.emplace(address);}
        catch(const std::runtime_error&){return false;}
        return control();
    }
    template<class Socket,class Address>
    bool OpenListeners(Socket& socket,const Address& address){
        return OpenListeners(socket,address,[this]{return Listen();});
    }
    void LatePortFailure(){
        std::lock_guard lock(shared.mutex);
        shared.ready=false;shared.menuHooks=false;shared.ports.Set();
        shared.Cancel();direct::service.Clear();
        shared.addressPending=shared.selectPending=shared.failurePending=false;
    }
    HANDLE MovementReadEvent() const{return udp_.ReadEvent();}
    bool Client() {std::lock_guard guard(shared.mutex);return shared.flow.Client();}
    bool HostingBoardOpen() {
        std::lock_guard guard(shared.mutex);
        return (shared.local.scene==Scene::Menu && internet::menuOpen.load()) ||
               (shared.local.scene==Scene::Hub && shared.local.canJoin);
    }
    auto PendingBoard() const {return pendingBoard_.load();}
    // The existing run channel is invisible to setup until both peers agree
    // on the stock host's rules and board. No setup packet enters run dispatch.
    bool SendSetup(join_flow::Endpoint to,const join_flow::Datagram& data,join_observation::Route lane,bool retiring){
        namespace obs=join_observation;
        bool sent{};
        if(lane==obs::Punch){
            auto& svc=direct::service;
            const auto* path=retiring?(retiredMenu_?&*retiredMenu_:nullptr):&svc.path;
            if(path&&path->Verified(to)){
                if(obs::attempt&&direct::Prefix(data,"NJA2")&&!shared.preRun.guest)
                    obs::Note(lane,"reply_destination",to.ip,to.port);
                sent=svc.Send(to,path->Wrap(data,true));
            }else obs::Drop(lane,"drop_unverified_send",to.ip,to.port);
        }else{
            sent=udp_.Send(to,data);
            const auto error=sent?0:WSAGetLastError();
            if(obs::attempt&&!retiring)obs::Note(lane,!shared.preRun.guest&&direct::Prefix(data,"NJA2")?"reply":"send",
                                                to.ip,to.port,unsigned(data.size()),error);
        }
        if(!retiring&&shared.preRun.Active()){
            auto& row=shared.setupHistory.Current();
            row.Sent(data,sent);
            if(shared.preRun.guest){
                row.triedPublic|=lane==obs::Public;
                row.triedLocal|=lane==obs::Local;
            }
        }
        return sent;
    }
    auto SetupSender(join_observation::SetupTraffic* replies=nullptr){
        return [this,replies](auto to,const auto& data,auto lane,bool retiring){
            const bool sent=SendSetup(to,data,lane,retiring);
            if(replies&&!retiring)++(sent?replies->setupReplies:replies->setupReplyFailures);
        };
    }
    void SetupTick(std::uint64_t now){
        auto& session=shared.preRun;
        const auto why=session.Poll(now,shared.local,control_.Fresh(now),SetupSender(),shared.entryReturnSupported);
        if(session.Active()&&!session.link.promoted)
            shared.setupHistory.Current().Poll(session,shared.flow.State(),now);
        if(why!=Failure::None){
            join_observation::Note(join_observation::Menu,session.guest?"join_failed":"host_failed",0,0,unsigned(why));
            const auto& job=direct::service.lobby;
            const bool fallback=session.guest&&why==Failure::NoResponse&&job.ticket==session.ticket&&job.MenuUnavailable();
            shared.Fail(why);
            if(fallback)shared.displayedError=Failure::DirectOnlyTimeout;
            return;
        }
        auto& link=session.link;
        if(!session.Active()||!link.verified||session.ticket!=shared.flow.Attempt())return;
        KeepSetupRoute(session,direct::service.path,direct::service.guestTicket);
        if(shared.flow.State()==Stage::Hosting)shared.flow.OpenSetup();
        if(shared.flow.State()==Stage::CheckingHost)shared.Apply(shared.flow.Available(session.ticket,true,true));
        if(!link.promoted)shared.setupHistory.Current().stage=shared.flow.State();
        shared.CommitLobby();
        if(!session.Active())return;
        if(!link.punched&&session.directStarted){
            direct::service.Clear();directInbox_.clear();session.directStarted=false;
        }
        if(link.guest&&!link.Handoff()&&link.departure.Valid())
            shared.StartEarly(static_cast<int>(link.departure.mode),link.departure.hub,now);
        if(!link.Handoff())return;
        if(!shared.flow.StartTogether(now)){shared.Fail(Failure::MenuTransition);return;}
        if(link.guest)target_=session.targets.target;
        // Keep the setup key for Start/Ack retransmission across asymmetric promotion.
        auto key=link.key;
        Paired(key,link.peer,link.port,link.guest,now,link.punched);
        SecureZeroMemory(key.data(),key.size());
        join_observation::Note(link.punched?join_observation::Punch:join_observation::Control,
                               "promoted",link.peer.ip,link.peer.port);
        link.promoted=true;
        shared.setupHistory.Current().stage=shared.flow.State();
    }
    // Return the pass time for every consumer of the state published here.
    std::uint64_t Before(std::uint64_t now) {
        std::unique_lock guard(shared.mutex);
        if(shared.resetPending)Reset(now);
        auto& svc=direct::service;
        namespace obs=join_observation;
        if(setup::enabled){
            auto& s=shared.preRun;
            obs::Context(s.link.promoted?0:s.ticket,s.tag);
            if(retiredMenu_&&now>=retireMenuBy_){retiredMenu_->Clear();retiredMenu_.reset();}
            if(s.directStarted&&!s.guest&&svc.path.advertised.port&&!s.link.verified){
                const auto mapping=setup::gateway.load();
                if(mapping&&mapping->ticket==s.ticket&&mapping->mapping.routerWan){
                    const auto wan=mapping->mapping.routerWan;
                    const auto result=(wan>>22)==0x191?"shared_carrier_range":internet::ProviderShared(wan)?"private_router_wan":
                                      wan==svc.path.advertised.ip?"router_stun_ip_agree":"router_stun_ip_mismatch";
                    if(std::string_view(svc.diag.upstream)!=result){
                        svc.diag.upstream=result;obs::Note(obs::Gateway,result,wan,mapping->mapping.port);
                    }
                }
            }
            BeginMenuDirect(s,svc,now);
        }
        // Recover a changed source port before the native five-second control timeout.
        if(directPair_&&svc.path.paired&&now-control_.SeenAt()>=1000&&now-svc.path.lastProbe>=500)
            svc.path.next=now;
        // A read can precede this pass by an entire scheduling interval.
        // Process the bounded setup inbox before either clock retires the route.
        const bool queuedSetup=setup::enabled&&shared.preRun.directStarted&&!shared.preRun.link.promoted&&!directInbox_.empty();
        const bool deferExpiry=!directInbox_.empty()&&!control_.Active();
        if(!deferExpiry&&(!control_.Active()||directPair_))svc.Tick(now);
        if(directPair_&&svc.path.paired)peer_=svc.path.peer;
        if(setup::enabled&&shared.preRun.directStarted&&shared.preRun.guest&&!shared.preRun.link.Bound())
            shared.preRun.targets.verifiedPeer=svc.path.peer;
        if(retired_) {
            if(now>=retired_->until)retired_.reset();
            else if(retired_->leave&&now-retired_->sent>=100){retired_->sent=now;const auto leave=retired_->control.Encode(retired_->leaveKind,retired_->presence);
                if(retired_->directPath)svc.Send(retired_->peer,retired_->directPath->Wrap(leave));
                else udp_.Send(retired_->peer,leave);}
        }
        if(shared.connectPending) {
            shared.connectPending=false;clientTicket_=shared.flow.Attempt();
            if(targetTicket_!=clientTicket_||!Destination().Unicast()){shared.Fail(Failure::MissingAddress);}
            else {
            host_->Stop();hostWaiting_=false;
            client_=std::make_unique<join_flow::ClientSession>(config_.bridgePort,ActiveHandshakeBuild());
            const auto destination=Destination();
            SendControl(destination,client_->Start(now,destination,join_flow::OpenCode),directAttempt_);
            }
        }
        if(shared.probePending){
            shared.probePending=false;probeTicket_=shared.flow.Attempt();probeSent_=0;
            // Freeze this attempt's submitted address. A later prompt or stale
            // result cannot redirect an in-flight availability/handshake exchange.
            target_=shared.destination;targetTicket_=probeTicket_;
            directAttempt_=direct::service.path.active&&direct::service.path.guest&&direct::service.guestTicket==probeTicket_;
            if(!shared.addressValid||!(directAttempt_?target_.Unicast():target_.JoinTarget()))
                shared.Fail(Failure::MissingAddress);
            else if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&probeNonce_),sizeof(probeNonce_),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0||!probeNonce_)
                shared.Fail(Failure::Unavailable);
        }
        if(probeNonce_&&shared.flow.State()==Stage::CheckingHost&&probeTicket_==shared.flow.Attempt()&&now-probeSent_>=250){
            const auto destination=Destination();
            if(destination.port)SendControl(destination,ProbeWire({false,false,ActiveHandshakeBuild(),probeNonce_}),directAttempt_);probeSent_=now;
        }
        const auto canHost=[&]{return !setup::enabled&&!control_.Active()&&!shared.resetPending&&shared.ready&&shared.flow.CanHost()&&
            shared.local.scene==Scene::Hub&&shared.local.canJoin;};
        if(!control_.Active()) {
            const bool available=canHost();
            if(available&&hostWaiting_&&directGeneration_!=svc.lobby.generation){
                directHost_->Stop();directHost_->Start(now);
            }
            directGeneration_=svc.lobby.generation;
            if(available&&!hostWaiting_){host_->Start(now);directHost_->Start(now);hostWaiting_=true;}
            if(!available&&hostWaiting_){host_->Stop();directHost_->Stop();hostWaiting_=false;}
        }
        udp_.AcknowledgeRead();
        std::vector<std::uint8_t> bytes;join_flow::Endpoint from;
        // Poll can reopen selection after a provisional binding times out.
        // Keep one ordering and one admission budget for the whole retry pass.
        const bool guestRetry=setup::enabled&&shared.preRun.guest&&!shared.preRun.link.verified;
        const auto passStart=now;
        for(unsigned count=0;count<256;++count) {
            const bool punched=TakeQueuedDirect(guestRetry,count,!directInbox_.empty());
            std::uint64_t readAt{};
            if(punched){
                auto packet=std::move(directInbox_.front());directInbox_.pop_front();
                if(packet.generation!=svc.lobby.generation){obs::Drop(obs::Punch,"drop_generation");continue;}
                if(queuedSetup&&(packet.ticket!=shared.preRun.ticket||packet.ticket!=svc.guestTicket||packet.socket!=svc.socket)){
                    obs::Drop(obs::Punch,"drop_attempt_or_socket");continue;
                }
                from=packet.from;bytes=std::move(packet.wire);readAt=packet.readAt;
                if(!svc.path.Verified(from)){obs::Drop(obs::Punch,"drop_unverified",from.ip,from.port);continue;}
            }else if(!udp_.Receive(from,bytes,readAt,(std::max)(BoardHeader+BoardChunk+BoardTag,standalone::tw_state::MaxDatagram))){
                if(directInbox_.empty())break;
                continue;
            }
            // Packet deadlines use only the socket stamp. The pass clock is
            // for polling after the batch and cannot predate a control read.
            now=(std::max)(now,readAt);
            const auto drop=[&](const char* why){obs::Drop(punched?obs::Punch:obs::Control,why,from.ip,from.port);};
            if(control_.Active()&&from==peer_&&punched!=directPair_){drop("drop_other_route");continue;}
            const bool currentPeer=(control_.Active()&&from==peer_)||shared.preRun.FromPeer(from,punched);
            if(!from.Unicast()){drop("drop_unicast");continue;}
            if(!ingress_.Allow(from.ip,guestRetry?passStart:readAt,currentPeer)){drop("drop_rate");continue;}
            if(bytes.size()<4){drop("drop_short");continue;}
            if(setup::enabled&&(!std::memcmp(bytes.data(),"NRJS",4)||!std::memcmp(bytes.data(),"NRJP",4)||
                                !std::memcmp(bytes.data(),"NJA2",4))){
                if(!shared.resetPending){
                    auto& session=shared.preRun;
                    const bool verified=session.link.verified;
                    obs::SetupTraffic* traffic{};
                    if(session.Active()&&!session.link.promoted){
                        auto& row=shared.setupHistory.Current();
                        ++row.receives;row.lastReceive=setup::AttemptTrace::Packet(bytes);
                        if(obs::enabled&&row.ticket==session.ticket)traffic=&row.traffic;
                    }
                    const auto why=session.Receive(from,bytes,readAt,SetupSender(traffic),punched,traffic);
                    if(traffic&&!verified&&session.link.verified)++traffic->setupVerified;
                    if(why!=Failure::None)shared.Fail(why);
                }else drop("drop_reset");
                continue;
            }
            if(obs::attempt&&!control_.Active())drop("drop_marker");
            // An earlier proof or leave in this receive batch may have changed the host's status.
            const bool available=canHost();
            Availability availability;
            if(ReadProbe(bytes,availability)){
                if(!availability.reply){
                    // Only a joinable local hideout answers a public availability request (32 bytes each way).
                    if(available||from.Private())SendControl(from,ProbeWire({true,available,ActiveHandshakeBuild(),availability.nonce}),punched);
                }
                else {
                    const auto expected=Destination();
                    if(punched==directAttempt_&&from==expected&&probeNonce_&&availability.nonce==probeNonce_&&probeTicket_==shared.flow.Attempt()){
                        if(availability.build!=ActiveHandshakeBuild())shared.Fail(setup::Compatibility(availability.build));
                        else shared.Apply(shared.flow.Available(probeTicket_,availability.available,true));
                        probeNonce_=0;
                    }
                }
                continue;
            }
            if(control_.Active() && from==peer_ && ReceiveBoard(bytes,readAt))continue;
            if(control_.Active() && from==peer_ && ReceiveMovement(bytes,readAt))continue;
            if(control_.Active() && from==peer_ && control_.ReceiveCarry(bytes,readAt))continue;
            if(control_.Active() && from==peer_ && control_.ReceiveInventory(bytes,readAt))continue;
            if(peerBench_&&control_.Active()&&from==peer_&&control_.ReceiveBench(bytes,readAt))continue;
            if(control_.Active() && from==peer_ && control_.ReceiveFlashlight(bytes,readAt))continue;
            ControlMessage packet;
            if(retired_&&from==retired_->peer&&retired_->control.Receive(bytes,readAt,packet,true)) {
                if(packet.Leaving())udp_.Send(from,retired_->control.Encode(ControlKind::LeaveAck,retired_->presence));
                if(packet.kind==ControlKind::LeaveAck)retired_->leave=false;
                continue;
            }
            if(control_.Active()&&from==peer_&&control_.Receive(bytes,readAt,packet)) {
                if(packet.Leaving()){
                    SendPeer(from,control_.Encode(ControlKind::LeaveAck,shared.local));
                    shared.PeerLeft(packet.presence,packet.kind==ControlKind::CancelArrival);
                }
                continue;
            }
            // Pre-pair traffic is limited to the fixed-size availability exchange and NRJP handshake.
            // In particular, foreign control payload bytes never enter diagnostics or gameplay dispatch.
            if(shared.resetPending||(control_.Active()&&(punched!=directPair_||from!=peer_))||
               !join_flow::Decode(bytes))continue;
            if(client_&&shared.flow.State()==Stage::Connecting&&clientTicket_==shared.flow.Attempt()&&punched==directAttempt_&&from==Destination()) {
                if(auto reply=client_->OnDatagram(readAt,from,bytes))SendControl(from,*reply,punched);
                join_flow::Bytes32 key{};
                if(client_->SessionKey(key)) {
                    shared.Apply(shared.flow.Connected(clientTicket_,readAt));Paired(key,from,client_->PeerBridgePort(),true,readAt,punched);SecureZeroMemory(key.data(),key.size());
                }
            }else if(!shared.flow.Client()&&(available||from.Private()||(control_.Active()&&from==peer_))) {
                if(punched&&!control_.Active()&&!svc.Admits(readAt))continue;
                auto& host=punched?*directHost_:*host_;
                const auto reply=host.OnDatagram(readAt,from,bytes);
                if(reply)SendControl(from,*reply,punched);
                join_flow::Bytes32 key{};
                if(!control_.Active()&&host.PeerEndpoint()==from&&host.SessionKey(key)&&
                   shared.flow.AcceptHost(available,shared.local.canJoin,readAt)) {
                    Paired(key,from,host.PeerBridgePort(),false,readAt,punched);SecureZeroMemory(key.data(),key.size());
                }
            }
        }
        if(client_&&shared.flow.State()==Stage::Connecting&&clientTicket_==shared.flow.Attempt()) {
            const auto destination=Destination();
            if(auto retry=client_->Poll(now))SendControl(destination,*retry,directAttempt_);
            if(client_->Status().state==join_flow::ClientSession::State::Failed)
                shared.Fail(client_->LastReason()==join_flow::Reason::BuildMismatch?Failure::UpdateNeeded:Failure::Unavailable);
        }
        if(setup::enabled)SetupTick(now);
        if(deferExpiry&&!shared.resetPending&&!svc.path.paired)svc.Tick(now);
        if(control_.Active()&&now-sentAt_>=HeartbeatMs){
            if(!shared.local.replicaReadyAt||now<shared.local.replicaReadyAt||now-shared.local.replicaReadyAt>ReplicaReportMs)
                shared.local.replicaReadyStart=shared.local.partnerSeenStart=0;
            auto presence=shared.local;
            presence.fxIncarnation=standalone::player_shots::channel.AdvertisedIncarnation(now);
            sentAt_=now;SendPeer(peer_,control_.Encode(ControlKind::State,presence,now));
            auto carried=control_.EncodeCarry(presence,now);
            if(!carried.empty())SendPeer(peer_,carried);
            auto inventory=control_.EncodeInventory(presence,now);
            if(!inventory.empty())SendPeer(peer_,inventory);
            if(peerBench_&&MovementAllowed(now)){
                auto bench=control_.EncodeBench(presence,now);
                if(!bench.empty())SendPeer(peer_,bench);
            }
            auto light=control_.EncodeFlashlight(presence,now);
            if(!light.empty()){
                SendPeer(peer_,light);
                auto origin=control_.EncodeFlashlightOrigin(presence,now);
                if(!origin.empty())SendPeer(peer_,origin);
            }
        }
        SendBoard(now);
        SendMovement(now);
        const auto expiry=DisconnectTimeout(shared.flow.ActorAllowed(),shared.local,control_.Peer(),shared.pendingEntryStart);
        const auto last=(std::max)(connectedAt_,control_.SeenAt());
        const bool expired=control_.Active()&&now>=last&&now-last>=expiry;
        if(control_.Active())TraceLoop(now,expiry,expired);
        if(expired&&shared.entryInProgress)shared.Fail(Failure::EntryPeerLeft);
        else {
            const bool checkingDirect=directAttempt_&&shared.flow.State()==Stage::CheckingHost;
            shared.Apply(shared.flow.Tick(now,expired));
            if(checkingDirect&&shared.flow.Error()==Failure::Unavailable)shared.displayedError=svc.lobby.Automatic()?Failure::LobbyTimeout:Failure::DirectUnavailable;
        }
        if(shared.resetPending)Reset(now);
        return now;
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
        if(!runLive||!boardKnown||shared.local.board!=board||shared.local.rules!=rulesId)shared.local.CaptureBench({});
        shared.local.client=shared.flow.Client();shared.local.boardKnown=runLive&&boardKnown;shared.local.board=board;
        shared.local.mode=mode>=0&&mode<=2?static_cast<std::uint32_t>(mode):0;shared.local.rules=rulesId;
        shared.local.canJoin=!shared.flow.Client()&&runLive&&rulesReady&&mode>=0&&mode<=1&&boardKnown&&!hostBoard_.empty()&&
            (shared.local.scene==Scene::Hub||shared.StartingHost())&&shared.local.hub!=Hub::Unknown;
        const auto& peer=control_.Peer();const bool fresh=control_.Fresh(now);
        // Never admit a different physical hideout after a concurrent start.
        if(setup::enabled&&shared.Choosing()&&shared.flow.Client()&&fresh&&peer.scene==Scene::Hub&&
           peer.hub!=Hub::Unknown&&shared.admittedHostHub!=Hub::Unknown&&peer.hub!=shared.admittedHostHub){
            shared.Fail(Failure::Incompatible);return;
        }
        shared.peerScene=peer.scene;shared.peerFresh=fresh;shared.sessionPresent=sessionPresent;
        shared.other=peer; shared.otherAt=control_.SeenAt();
        shared.boardsMatch=boardKnown&&peer.boardKnown&&board==peer.board;
        shared.rulesMatch=rulesId&&rulesId==peer.rules;
        if(shared.flow.NeedsRun()&&rulesReady&&fresh&&sessionPresent) {
            const bool loading=shared.LoadingBoard(peer);
            const auto target=boardInbox_.Get(peer,loading);
            if(!target||peer.hub==Hub::Unknown)return;
            if(shared.preRun.Active()&&!shared.preRun.link.settings.Matches(peer)){
                shared.Fail(Failure::Incompatible);return;
            }
            const bool sameRules=rulesId&&rulesId==peer.rules;
            if(shared.flow.Early()){
                // This game already loads the announced hideout and mode.
                if(mode!=shared.hostType||peer.hub!=shared.admittedHostHub||!peer.canJoin||!sameRules){
                    shared.Fail(Failure::Incompatible);return;
                }
                pendingBoard_.store(target);shared.flow.RunArrived();
            }else{
            shared.admittedHostHub=peer.hub;
            pendingBoard_.store(target);
            shared.hostType=mode;
            shared.Apply(shared.flow.Rules(shared.flow.Attempt(),(peer.scene==Scene::Hub||loading)&&peer.canJoin,
                mode>=0&&mode<=1&&sameRules,now));
            }
        }
        // Leave is explicitly authenticated. A streaming peer may publish a menu frame while both actors unload.
        shared.signedStartRequired=shared.flow.Client()&&shared.flow.ActorAllowed();
        const bool matches=runLive&&boardKnown&&peer.boardKnown&&board==peer.board&&rulesId&&rulesId==peer.rules&&peer.look;
        shared.Apply(shared.flow.Observe(shared.local.scene,peer.scene==Scene::Hub&&matches&&peer.hub!=Hub::Unknown&&peer.hub==shared.local.hub,fresh&&sessionPresent));
        if(shared.flow.ActorAllowed()) {
            // A peer temporarily has no local actor while its next level loads.
            // Keep the look admitted in the matching hub across that interval.
            if(peer.look)shared.remoteLook=peer.look;
            else if(shared.remoteLook)++shared.retainedLooks;
            shared.actorAttempt=shared.flow.Attempt();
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
    struct StatusView {
        Flow flow;
        Hub localHub{}, peerHub{};
        Scene localScene{}, peerScene{};
        std::uint64_t localLook{}, peerLook{}, endCount{};
        bool samePlace{}, peerFresh{}, sessionPresent{}, boardsMatch{}, rulesMatch{}, entryReturnSupported{};
        unsigned boardPagesSent{}, boardPagesReceived{}, boardPageRefused{};
        bool hostBoardReady{};
        decltype(Shared::ended) ended{};
        EndRecord lastNativeFailure{};
        AssetDetail assetDetail{};
        std::uint64_t peerOutfitRequested{},peerOutfitDisplayed{},peerOutfitAttempt{};
        decltype(Shared::boundPartnerAssets) boundPartnerAssets{};
        direct::Diagnostics directInternet{};
        setup::SetupHistory setupHistory{};
    };
    // The caller owns this Network's transport and holds shared.mutex.
    StatusView CaptureStatusLocked() const {
        return {shared.flow,shared.local.hub,shared.other.hub,shared.local.scene,shared.peerScene,
                shared.local.look,shared.other.look,shared.endCount,
                SamePlace(shared.local.scene,shared.local.place,shared.other.scene,shared.other.place),
                shared.peerFresh,shared.sessionPresent,shared.boardsMatch,shared.rulesMatch,shared.entryReturnSupported,
                boardPagesSent_,boardPagesReceived_,boardPageRefused_,pendingBoard_.load()!=nullptr,
                shared.ended,shared.lastNativeFailure,shared.assetDetail,shared.peerOutfitRequested,shared.peerOutfitDisplayed,shared.peerOutfitAttempt,shared.boundPartnerAssets,direct::service.diag,shared.setupHistory};
    }
    std::string Status() const {
        StatusView view;
        {std::lock_guard guard(shared.mutex);view=CaptureStatusLocked();}
        return Status(view);
    }
    static std::string Status(const StatusView& view) {
        std::ostringstream out;
        const auto hubName=[](Hub h){return h==Hub::Theater?"Theater":h==Hub::Aquarium?"Aquarium":"unknown";};
        const auto assets=[&](const AssetDetail& d){
            out<<"{\"check\":\""<<d.check<<"\",\"look\":\""<<std::hex<<d.look<<"\",\"displayName\":\""<<nr::LookName(d.look)
                <<"\",\"requestedName\":\""<<nr::LookName(d.requestedLook)<<"\",\"requestedLook\":\""<<d.requestedLook
                <<"\",\"fallbackReason\":\""<<d.fallbackReason<<"\",\"type\":\""<<d.type<<std::dec
                <<"\",\"nativeLoaded\":"<<d.nativeLoaded<<",\"nativeTotal\":"<<d.nativeTotal<<",\"extraWants\":"<<d.extraWants
                <<",\"definition\":"<<d.definition<<",\"missing\":\""<<d.missing.data()<<"\",\"missingState\":"<<d.missingState
                <<",\"lastRequested\":\""<<d.lastRequested.data()<<"\",\"facePackage\":\""<<d.partnerBanks.facePackage
                <<"\",\"faceTotal\":"<<d.partnerBanks.faceTotal<<",\"faceWanted\":"<<d.partnerBanks.faceWanted
                <<",\"faceReady\":"<<d.partnerBanks.faceReady<<",\"faceUnknown\":"<<d.partnerBanks.faceUnknown
                <<",\"faceReadyAtSpawn\":"<<(d.faceReadyAtSpawn?"true":"false")
                <<",\"meleeWanted\":"<<d.partnerBanks.meleeWanted<<",\"meleeReady\":"<<d.partnerBanks.meleeReady
                <<",\"meleeUnknown\":"<<d.partnerBanks.meleeUnknown<<"}";
        };
        const auto host=setup::enabled?setup::gateway.load():nullptr;
        out<<"{\"kind\":\"standalone-no-return-r17\",\"internetJoin\":"<<(host?host->mapping.Status():internet::Current().Status())<<",\"directInternet\":"<<view.directInternet.Json()<<",\"stage\":\""<<StageName(view.flow.State())<<"\",\"attempt\":"<<view.flow.Attempt()
            <<",\"boardPagesSent\":"<<view.boardPagesSent<<",\"boardPagesReceived\":"<<view.boardPagesReceived
            <<",\"boardPageRefused\":"<<view.boardPageRefused<<",\"hostBoardReady\":"<<(view.hostBoardReady?"true":"false")
            <<",\"localHub\":\""<<hubName(view.localHub)<<"\",\"peerHub\":\""<<hubName(view.peerHub)<<"\""
            <<",\"lastPeerOutfitFallback\":{\"attempt\":"<<view.peerOutfitAttempt<<",\"requested\":\""<<std::hex<<view.peerOutfitRequested
            <<"\",\"display\":\""<<view.peerOutfitDisplayed<<"\",\"requestedName\":\""<<nr::LookName(view.peerOutfitRequested)
            <<"\",\"displayName\":\""<<nr::LookName(view.peerOutfitDisplayed)<<"\"}"<<std::dec
            <<",\"samePlace\":"<<(view.samePlace?"true":"false")
            <<",\"localLook\":\""<<std::hex<<view.localLook<<"\",\"peerLook\":\""<<view.peerLook<<"\""<<std::dec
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
            <<",\"endedStage\":\""<<StageName(view.flow.EndedStage())<<"\",\"localScene\":"<<static_cast<unsigned>(view.localScene)
            <<",\"peerScene\":"<<static_cast<unsigned>(view.peerScene)<<",\"peerFresh\":"<<(view.peerFresh?"true":"false")
            <<",\"sessionPresent\":"<<(view.sessionPresent?"true":"false")<<",\"boardsMatch\":"<<(view.boardsMatch?"true":"false")
            <<",\"rulesMatch\":"<<(view.rulesMatch?"true":"false")<<",\"remoteLookKnown\":"<<(shared.remoteLook?"true":"false")
            <<",\"assetsReady\":"<<(shared.assetsReady?"true":"false")<<",\"assetFault\":"<<(shared.assetFault?"true":"false")
            <<",\"modalOpen\":"<<(shared.modalOpen?"true":"false")<<",\"modalPops\":"<<shared.modalPops<<",\"modalWaits\":"<<shared.modalWaits
            <<",\"client\":"<<(view.flow.Client()?"true":"false")<<",\"paired\":"<<(view.flow.Paired()?"true":"false")
            <<",\"actorAllowed\":"<<(shared.actorAllowed?"true":"false")<<",\"actorPresent\":"<<(shared.actorPresent?"true":"false")
            <<",\"ready\":"<<(shared.ready?"true":"false")<<",\"menuHooks\":"<<(shared.menuHooks?"true":"false")
            <<",\"documentsPatched\":"<<shared.documents<<",\"menuFaults\":"<<shared.menuFaults<<",\"frames\":"<<shared.frames
            <<",\"spawns\":"<<shared.spawns<<",\"removals\":"<<shared.removals<<",\"failure\":"<<static_cast<unsigned>(view.flow.Error())
            <<",\"difficultyWrites\":"<<shared.difficultyWrites<<",\"spawnAttempts\":"<<shared.spawnAttempts
            <<",\"retainedLooks\":"<<shared.retainedLooks<<",\"nativeSpawns\":"<<shared.nativeSpawns<<",\"nativeSpawnDenied\":"<<shared.nativeSpawnDenied
            <<",\"recoveries\":"<<shared.recoveries<<",\"assetContexts\":"<<shared.assetContexts<<",\"promptBacks\":"<<shared.promptBacks
            <<",\"spawnCheck\":\""<<shared.spawnCheck.load()<<"\",\"assetState\":\""<<shared.assetState.load()<<"\""
            <<",\"assetCallbacks\":"<<shared.assetCallbacks<<",\"assetSteps\":"<<shared.assetSteps
            <<",\"assetLoaded\":"<<shared.assetLoaded<<",\"assetTotal\":"<<shared.assetTotal
            <<",\"trampolineBytes\":"<<shared.trampolineBytes<<",\"endCount\":"<<view.endCount<<",\"assetDetail\":";
        assets(view.assetDetail);
        out<<",\"boundPartnerAssets\":{";
        for(unsigned i=0;i<view.boundPartnerAssets.size();++i){
            const auto& sample=view.boundPartnerAssets[i];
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
        view.setupHistory.Write(out);
        join_observation::journal.Write(out);
        out<<",\"lastNativeFailure\":";record(view.lastNativeFailure);
        out<<",\"recentEnds\":[";
        const auto count=std::min<std::uint64_t>(view.endCount,view.ended.size());
        for(std::uint64_t i=0;i<count;++i){if(i)out<<',';record(view.ended[(view.endCount-count+i)%view.ended.size()]);}
        out<<"],\"statusStateCalls\":"<<shared.statusStateCalls<<",\"statusOffCalls\":"<<shared.statusOffCalls
            <<",\"statusStateFailures\":"<<shared.statusStateFailures<<",\"statusContextFaults\":"<<shared.statusContextFaults
            <<",\"statusTrampolineBytes\":"<<shared.statusTrampolineBytes
            <<",\"statusTrampolineCheck\":\""<<shared.statusTrampolineCheck.load()<<"\""
            <<",\"statusLastRequested\":\""<<std::hex<<shared.statusLastRequested.load()<<std::dec<<"\""
            <<",\"statusLastFile\":\""<<std::hex<<shared.statusLastFile.load()<<std::dec<<"\""
            <<",\"menuFocusReturns\":"<<shared.menuFocusReturns<<",\"menuFocusFailures\":"<<shared.menuFocusFailures
            <<",\"lobbyEvents\":"<<shared.lobbyEvents<<",\"lobbyPresses\":["<<shared.lobbyPresses[0]<<','<<shared.lobbyPresses[1]<<','
            <<shared.lobbyPresses[2]<<','<<shared.lobbyPresses[3]<<']'
            <<",\"simulatedNetwork\":"<<nr_netsim::Json()<<",\"earlyStarts\":"<<shared.earlyStarts<<",\"hostRunWaits\":"<<shared.runWaits<<",\"summarySkipped\":"<<shared.summarySkipped<<",\"summaryAccepted\":"<<shared.summaryAccepted<<",\"summaryFailures\":"<<shared.summaryFailures
            <<",\"autoReconnect\":false,\"nativeGameplayValidated\":false}";
        return out.str();
    }
};
inline Network network;
inline bool FilterDirect(const sockaddr_in& from,join_flow::Span wire,std::uint64_t readAt){
    return network.DirectDatagram(from,wire,readAt);
}
}
