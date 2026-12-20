#pragma once
#include "setup_exchange.hpp"

namespace native_join::setup {
inline std::uint32_t PathBuild(bool typed,bool outside){
    return Build(typed)^(outside?0x00010000u:0u);
}
inline Failure Compatibility(std::uint32_t build){
    if((build^ActiveHandshakeBuild())==0x80000000u)return Failure::ProfileMismatch;
    return build==ActiveHandshakeBuild()?Failure::JoinMode:Failure::UpdateNeeded;
}

// All methods are serialized with Shared::mutex. The UI declares intent.
// Only the network thread runs the handshake, timers and sends.
class Session {
    struct Listener {
        std::unique_ptr<join_flow::HostSession> host;
        Exchange candidate;
        join_flow::Nonce attempt{};
        join_flow::PublicKey owner{};
        Tick pending{};
        void Clear(){host.reset();candidate.Forget();pending=0;}
    };
    // Separate challenges let a LAN retry succeed after a lost WAN challenge or Accept.
    std::array<Listener,3> listeners_;
    std::unique_ptr<join_flow::ClientSession> client_;
    std::shared_ptr<join_flow::Ephemeral> identity_; // Proved across JOINs for this menu session.
    join_flow::Nonce attempt_{};
    Tick nonce_{},retry_{},expires_{},retireUntil_{},retireNext_{};
    Exchange retiring_;
    Kind retireKind_=Kind::Cancel;
    Failure tried_=Failure::NoResponse;
    Failure warning_{};
    static constexpr auto Scope=join_flow::PeerScope::DirectUnicast;
    unsigned Path()const{return targets.invite.typed?2u:targets.Outside()?1u:0u;}
    static std::uint32_t Capability(unsigned path){return PathBuild(path==2,path==1);}
    void Restart(Listener& slot,unsigned path,Tick now){
        slot.Clear();
        slot.host=std::make_unique<join_flow::HostSession>(base,Capability(path),Scope);
        slot.host->Start(now,path==2?join_flow::OpenCode:code);
    }
    void NewProbe(){
        client_.reset();retry_=0;
        join_flow::Random(&nonce_,sizeof(nonce_));
        if(!nonce_)nonce_=1;
    }
    Failure Retry(Tick now,Failure reason){
        if(reason!=Failure::NoResponse)tried_=reason;
        if(!targets.Next(now))return tried_;
        NewProbe();return Failure::None;
    }
    template<class Send> Failure ClientPacket(Endpoint from,Span wire,Tick now,Send& send){
        if(from!=targets.target.ControlEndpoint()||link.Bound()||now>=targets.until)return Failure::None;
        Availability p;
        if(ReadProbe(wire,p)){
            if(client_||!p.reply||p.nonce!=nonce_||!nonce_)return Failure::None;
            if(p.build!=Capability(Path())){
                if((p.build^Capability(Path()))==0x80000000u)return Retry(now,Failure::ProfileMismatch);
                return Retry(now,Compatibility(p.build));
            }
            if(!p.available)return Retry(now,Failure::Full);
            client_=std::make_unique<join_flow::ClientSession>(base,p.build);
            send(from,client_->Start(now,from,targets.invite.secret,&attempt_,identity_));
        }else if(client_){
            if(wire.size()>5&&wire[5]==static_cast<unsigned>(join_flow::Type::Reject)){
                constexpr auto size=join_flow::wire::RejectSize;
                if(wire.size()!=size+attempt_.size()||!std::equal(attempt_.begin(),attempt_.end(),wire.begin()+size)||
                   (Get(wire.data()+8,8)==0)!=(client_->Status().state==join_flow::ClientSession::State::Hello))return Failure::None;
                wire=wire.first(size);
            }
            if(auto response=client_->OnDatagram(now,from,wire))send(from,*response);
            if(client_->Status().state==join_flow::ClientSession::State::Failed){
                switch(client_->LastReason()){
                case join_flow::Reason::BuildMismatch:return Retry(now,Failure::UpdateNeeded);
                case join_flow::Reason::Busy:return Retry(now,Failure::Full);
                default:return Retry(now,Failure::WrongInvite);
                }
            }
            Bytes32 key{};
            if(client_->SessionKey(key)){
                link.Bind(true,from,targets.target.port,key,now);
                SecureZeroMemory(key.data(),key.size());client_.reset();
            }
        }
        return Failure::None;
    }
    template<class Send> void HostPacket(Endpoint from,Span wire,Tick now,Send& send){
        Availability p;
        if(ReadProbe(wire,p)){
            if(p.reply)return;
            unsigned path{};
            for(;path<3&&p.build!=Capability(path);++path){}
            if(path==3){
                auto build=Capability(0);bool profile{};
                for(unsigned i=0;i<3;++i)if((p.build^Capability(i))==0x80000000u){build=Capability(i);profile=true;}
                warning_=profile?Failure::ProfileMismatch:Compatibility(p.build);
                send(from,ProbeWire({true,false,build,p.nonce}));
            }else if(path!=2||Local(from)){
                send(from,ProbeWire({true,!link.Bound(),p.build,p.nonce}));
            }
            return;
        }
        const auto decoded=join_flow::Decode(wire);
        if(!decoded)return;
        const auto* hello=std::get_if<join_flow::Hello>(&*decoded);
        // Only setup extends Reject. Legacy peers keep their original wire.
        auto reply=[&](Datagram bytes,const join_flow::Nonce& nonce){
            if(bytes[5]==static_cast<unsigned>(join_flow::Type::Reject))bytes.insert(bytes.end(),nonce.begin(),nonce.end());
            send(from,bytes);
        };
        if(hello&&link.Bound()){
            reply(join_flow::Encode(join_flow::Reject{0,join_flow::Reason::Busy,0}),hello->clientNonce);return;
        }
        if(link.Bound())return;
        for(unsigned path=0;path<3;++path){
            auto& slot=listeners_[path];
            if((path==2&&!Local(from))||!slot.host||(hello&&hello->build!=Capability(path)))continue;
            if(!hello&&!std::holds_alternative<join_flow::Proof>(*decoded))continue;
            if(hello){
                for(const auto& other:listeners_)if(other.candidate.Bound()&&other.owner!=hello->clientKey){
                    reply(join_flow::Encode(join_flow::Reject{0,join_flow::Reason::Busy,0}),hello->clientNonce);return;
                }
                // Rechallenge without releasing the signed reservation on an unproved Hello.
                if(slot.candidate.Bound()&&slot.host->PeerEndpoint().port&&slot.attempt!=hello->clientNonce)
                    slot.host->Start(now,path==2?join_flow::OpenCode:code);
            }
            auto response=slot.host->OnDatagram(now,from,wire);
            if(!response)continue;
            if(hello&&(*response)[5]==static_cast<unsigned>(join_flow::Type::Challenge))slot.attempt=hello->clientNonce;
            reply(std::move(*response),hello?hello->clientNonce:slot.attempt);
            Bytes32 key{};
            if(!hello&&slot.host->PeerEndpoint()==from&&slot.host->SessionKey(key)&&slot.candidate.key!=key){
                slot.owner=slot.host->ClientKey();
                for(auto& other:listeners_)if(&other!=&slot&&other.host&&other.host->ClientKey()==slot.owner&&
                    (other.candidate.Bound()||path==0))other.Clear(); // LAN also retires a WAN proof still in flight.
                slot.candidate.Forget();
                slot.candidate.Bind(false,from,slot.host->PeerBridgePort(),key,now);
                SecureZeroMemory(key.data(),key.size());slot.pending=now+PeerTimeoutMs;
            }
            break;
        }
    }
public:
    Tick ticket{},loadBy{};
    std::uint16_t base{};
    bool guest{},hostPage{},guestPage{},proceed{},confirmPending{},hostArrived{},blockedStart{};
    Targets targets;
    Exchange link;
    Code code{};
    Failure Warning()const{return warning_;}
    bool Active()const{return ticket!=0;}
    void Host(Tick attempt,std::uint16_t port){
        ticket=attempt;base=port;guest=false;requested.store(ticket);
    }
    void Join(Tick attempt,std::uint16_t port,const Invite& invite,Tick now){
        ticket=attempt;base=port;guest=true;targets.Begin(invite,now);
        if(!identity_)identity_=std::make_shared<join_flow::Ephemeral>();
        join_flow::Random(attempt_.data(),attempt_.size());
    }
    void Stop(Failure why){
        if(!Active())return;
        if(!guest)requested.store(0);
        if(link.Bound()&&!link.finished){
            retiring_=link;retireUntil_=retireNext_=0;
            retireKind_=why==Failure::UnsupportedRun&&!guest?Kind::Unsupported:Kind::Cancel;
        }
        for(auto& slot:listeners_)slot.Clear();
        link.Forget();client_.reset();warning_=Failure::None;nonce_=retry_=expires_=loadBy=ticket=0;
        guest=hostPage=guestPage=proceed=confirmPending=hostArrived=blockedStart=false;targets={};code={};tried_=Failure::NoResponse;
    }
    template<class Send> Failure Receive(Endpoint from,Span wire,Tick now,Send send){
        if(!Active()||wire.size()<4)return Failure::None;
        if(!std::memcmp(wire.data(),"NRJS",4)){
            if(link.Bound()){
                const bool pending=guest&&!link.verified;
                if(pending&&now>=targets.until)return Failure::None;
                const auto why=link.Receive(from,wire,now);
                if(pending&&link.verified)send(from,Encode(link.key,link.Snapshot(Kind::Confirmed)));
                return why;
            }
            if(!guest)for(auto& slot:listeners_){
                auto& trial=slot.candidate;
                if(!trial.Bound()||trial.peer!=from||now>=slot.pending)continue;
                const auto why=trial.Receive(from,wire,now);
                if(why!=Failure::None){slot.Clear();return why==Failure::SetupCancelled?Failure::None:why;}
                if(!trial.verified||trial.other.kind==Kind::Here)continue;
                link=trial;
                for(auto& other:listeners_)other.Clear();
                break;
            }
            return Failure::None;
        }
        if(guest)return ClientPacket(from,wire,now,send);
        HostPacket(from,wire,now,send);return Failure::None;
    }
    template<class Send> Failure Poll(Tick now,const Presence& local,bool controlSeen,Send send){
        if(retiring_.Bound()){
            if(!retireUntil_)retireUntil_=now+2000;
            if(now>=retireUntil_)retiring_.Forget();
            else if(now>=retireNext_){
                send(retiring_.peer,Encode(retiring_.key,retiring_.Snapshot(retireKind_)));
                retireNext_=now+150;
            }
        }
        if(!Active()||link.finished)return Failure::None;
        if(link.promoted&&controlSeen){link.finished=true;SecureZeroMemory(link.key.data(),link.key.size());return Failure::None;}
        if(!link.Bound()){
            if(!guest){
                if(!expires_){
                    do{code=join_flow::NewCode();}while(code==join_flow::OpenCode);
                    expires_=now+join_flow::CodeLifetimeMs;
                }
                if(now>=expires_)return Failure::WrongInvite;
                for(unsigned i=0;i<3;++i){
                    auto& slot=listeners_[i];
                    if(!slot.host||(slot.pending&&now>=slot.pending))Restart(slot,i,now);
                    // A signed Here reserves only this path until the guest confirms the return trip.
                    auto& trial=slot.candidate;
                    if(trial.Bound()&&now>=trial.next){
                        send(trial.peer,Encode(trial.key,trial.Snapshot(trial.verified?Kind::Here:Kind::Offer)));trial.next=now+BeatMs;
                    }
                    if(slot.host->CurrentCode()!=(i==2?join_flow::OpenCode:code))return Failure::WrongInvite;
                }
            }else{
                if(now>=targets.until){
                    const auto why=Retry(now,Failure::NoResponse);
                    if(why!=Failure::None)return why;
                }
                if(!nonce_)NewProbe();
                const auto to=targets.target.ControlEndpoint();
                if(client_){
                    if(auto retry=client_->Poll(now))send(to,*retry);
                }else if(now>=retry_){
                    send(to,ProbeWire({false,false,Capability(Path()),nonce_}));retry_=now+RetryMs;
                }
            }
            return Failure::None;
        }
        if(guest&&!link.verified&&now>=targets.until){
            send(link.peer,Encode(link.key,link.Snapshot(Kind::Cancel)));
            link.Forget();
            return Retry(now,Failure::NoResponse);
        }
        if(guest&&!link.received)return Failure::None;
        if(now>=link.seen+PeerTimeoutMs)return Failure::Disconnected;
        if(loadBy&&now>=loadBy&&!link.promoted)return Failure::TimedOut;
        if(!guest&&link.started&&link.other.kind==Kind::Ready&&local.canJoin&&local.rules){
            const Settings current{local.mode,local.rules,local.board};
            if(link.settings.rules&&link.settings!=current)return Failure::Incompatible;
            if(!link.settings.rules){link.settings=current;link.next=0;}
        }
        if(now>=link.next){
            send(link.peer,Encode(link.key,link.Snapshot(link.Current())));link.next=now+BeatMs;
        }
        return Failure::None;
    }
};
}
