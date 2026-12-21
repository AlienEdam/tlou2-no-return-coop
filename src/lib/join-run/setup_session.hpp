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
    using HostSession=join_flow::HostSession;
    std::array<std::unique_ptr<HostSession>,3> listeners_;
    std::deque<HostSession::Pending> challenges_;
    Exchange trial_;
    join_flow::PublicKey owner_{};
    Datagram accept_;
    Tick deadline_{},accepted_{};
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
    static unsigned Route(std::uint32_t build){
        unsigned path=0;
        while(path<3&&build!=Capability(path))++path;
        return path;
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
            const auto path=Route(p.build);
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
        auto busy=[&](const join_flow::Hello& h,Tick session){
            if(!link.Bound()&&(!trial_.Bound()||owner_==h.clientKey))return false;
            reply(join_flow::Encode(join_flow::Reject{session,join_flow::Reason::Busy,0}),h.clientNonce);return true;
        };
        if(trial_.Bound()&&now>=deadline_)trial_.Forget();
        while(!challenges_.empty()&&now>=challenges_.front().at+join_flow::PendingMs)challenges_.pop_front();
        if(hello){
            const auto path=Route(hello->build);
            if(path==3||(path==2&&!Local(from))||!listeners_[path]||busy(*hello,0))return;
            for(const auto& c:challenges_)if(c.from==from&&c.hello.build==hello->build&&
                c.hello.bridgePort==hello->bridgePort&&c.hello.clientNonce==hello->clientNonce&&c.hello.clientKey==hello->clientKey){
                send(from,join_flow::Encode(c.challenge));return;
            }
            auto& host=*listeners_[path];
            if(auto response=host.OnDatagram(now,from,wire)){
                if(auto c=host.TakePending()){
                    if(challenges_.size()==4)challenges_.pop_front();
                    challenges_.push_back(*c);
                }
                reply(std::move(*response),hello->clientNonce);
            }
            return;
        }
        const auto* proof=std::get_if<join_flow::Proof>(&*decoded);
        if(!proof)return;
        if(trial_.Bound()&&trial_.peer==from&&accepted_==proof->session){send(from,accept_);return;}
        for(auto it=challenges_.begin();it!=challenges_.end();++it){
            if(it->from!=from||it->challenge.session!=proof->session)continue;
            const auto h=it->hello;
            if(busy(h,proof->session))return;
            const auto path=Route(h.build);
            if(path==3||!listeners_[path])return;
            auto& host=*listeners_[path];
            auto response=host.Resume(now,*it,*proof);
            Bytes32 key{};
            const auto end=it+1;
            if(response&&host.SessionKey(key)){
                // A proved retry retires only older attempts by this guest, in issue order.
                owner_=h.clientKey;accepted_=proof->session;accept_=*response;deadline_=now+PeerTimeoutMs;
                trial_.Forget();trial_.Bind(false,from,host.PeerBridgePort(),key,now);
                SecureZeroMemory(key.data(),key.size());
                host.Start(now,path==2?join_flow::OpenCode:code);
                it=std::remove_if(challenges_.begin(),end,[&](const auto& c){return c.hello.clientKey==owner_;});
            }
            challenges_.erase(it,end);
            if(response)reply(std::move(*response),h.clientNonce);
            return;
        }
    }
public:
    Hub firstHub=Hub::Unknown;
    Tick ticket{},loadBy{};
    std::uint16_t base{};
    bool guest{},hostPage{},guestPage{},confirmPending{},hostArrived{},blockedStart{};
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
        listeners_={};challenges_.clear();trial_.Forget();accept_.clear();
        firstHub=Hub::Unknown;link.Forget();client_.reset();warning_=Failure::None;nonce_=retry_=expires_=loadBy=ticket=0;
        guest=hostPage=guestPage=confirmPending=hostArrived=blockedStart=false;targets={};code={};tried_=Failure::NoResponse;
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
            if(!guest&&trial_.Bound()&&trial_.peer==from&&now<deadline_){
                const auto why=trial_.Receive(from,wire,now);
                if(why!=Failure::None){trial_.Forget();return why==Failure::SetupCancelled?Failure::None:why;}
                if(trial_.verified&&trial_.other.kind!=Kind::Here){link=trial_;trial_.Forget();}
            }
            return Failure::None;
        }
        if(guest)return ClientPacket(from,wire,now,send);
        HostPacket(from,wire,now,send);return Failure::None;
    }
    template<class Send> Failure Poll(Tick now,const Presence& local,bool controlSeen,Send send,bool menuReturn=false){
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
                    auto& host=listeners_[i];
                    const auto& invite=i==2?join_flow::OpenCode:code;
                    if(!host){host=std::make_unique<HostSession>(base,Capability(i),Scope);host->Start(now,invite);}
                    if(host->CurrentCode()!=invite)return Failure::WrongInvite;
                }
                if(trial_.Bound()&&now>=deadline_)trial_.Forget();
                if(trial_.Bound()&&now>=trial_.next){
                    send(trial_.peer,Encode(trial_.key,trial_.Snapshot(trial_.verified?Kind::Here:Kind::Offer)));trial_.next=now+BeatMs;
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
            const auto kind=link.Current();
            // A guest can offer Cancel in the hideout only if this host can
            // honor it even after the setup exchange has handed off to control.
            if(!guest&&menuReturn){
                link.arrivalReturn=true;
                send(link.peer,Encode(link.key,link.Snapshot(Kind::ArrivalReturn)));
            }
            if(kind==Kind::Ready)send(link.peer,Encode(link.key,link.Snapshot(Kind::ParallelLoad)));
            send(link.peer,Encode(link.key,link.Snapshot(kind)));link.next=now+BeatMs;
        }
        return Failure::None;
    }
};
}
