#pragma once
#include "setup_exchange.hpp"
#include "join_observation.hpp"

namespace native_join::setup {
namespace record=join_observation;
inline join_flow::Nonce MenuCapability(const Code& code){
    const auto mac=join_flow::Sha(join_flow::Text(std::string_view(code.data(),code.size())),
                                  {join_flow::Text("menu-direct-v1")});
    join_flow::Nonce value{};std::copy_n(mac.begin(),value.size(),value.begin());return value;
}
inline std::uint32_t PathBuild(bool typed,bool outside){
    return Build(typed)^(outside?0x00010000u:0u);
}
inline Failure Compatibility(std::uint32_t build){
    if((build^ActiveHandshakeBuild())==0x80000000u)return Failure::ProfileMismatch;
    // The same version with the other setting of JoinFlow (2 or 3), on any route.
    const auto mode=(build^ActiveHandshakeBuild())&~(LobbyBuild|0x00030000u);
    if(mode==0x00500301u||mode==0x00500302u)return Failure::JoinMode;
    return build==ActiveHandshakeBuild()?Failure::JoinMode:Failure::UpdateNeeded;
}

// All methods are serialized with Shared::mutex. The UI declares intent.
// Only the network thread runs the handshake, timers and sends.
class Session {
    using HostSession=join_flow::HostSession;
    std::array<std::unique_ptr<HostSession>,4> listeners_;
    std::deque<HostSession::Pending> challenges_;
    struct Trial {
        Exchange exchange;
        Datagram accept;
        Tick accepted{},deadline{};
        void Reset(){exchange.Forget();accept.clear();accepted=deadline=0;}
    };
    std::array<Trial,4> trials_;
    join_flow::PublicKey owner_{};
    struct Candidate {
        std::unique_ptr<join_flow::ClientSession> client;
        join_flow::Nonce attempt{};
        Tick nonce{},retry{};
        bool live{};
    };
    std::array<Candidate,4> candidates_;
    std::shared_ptr<join_flow::Ephemeral> identity_;
    Tick expires_{},retireUntil_{},retireNext_{};
    Exchange retiring_;
    Kind retireKind_=Kind::Cancel;
    Failure tried_=Failure::NoResponse;
    Failure warning_{};
    static constexpr auto Scope=join_flow::PeerScope::DirectUnicast;
    unsigned Path()const{return targets.direct?3u:targets.invite.typed?2u:targets.Outside()?1u:0u;}
    static std::uint32_t Capability(unsigned path){return path==3?(Build(false)^0x00020000u):PathBuild(path==2,path==1);}
    static unsigned Route(std::uint32_t build){
        unsigned path=0;
        while(path<4&&build!=Capability(path))++path;
        return path;
    }
    static record::Route Lane(unsigned path){
        return path==3?record::Punch:path==1?record::Public:record::Local;
    }
    template<class Send> static void Deliver(Send& send,Endpoint to,const Datagram& data,record::Route lane,bool retiring=false){
        if constexpr(requires{send(to,data,lane,retiring);})send(to,data,lane,retiring);
        else send(to,data);
    }
    bool Reserved(Tick now){
        bool reserved=false;
        for(auto& t:trials_)if(t.exchange.Bound()){
            if(now>=t.deadline)t.Reset();
            else reserved=true;
        }
        return reserved;
    }
    Failure Retire(unsigned path,Failure reason){
        if(record::attempt)record::Note(Lane(path),"route_ended",0,0,unsigned(reason));
        if(reason!=Failure::NoResponse&&tried_!=Failure::UpdateNeeded)tried_=reason;
        candidates_[path]={};
        for(const auto& c:candidates_)if(c.live)return Failure::None;
        return tried_;
    }
    template<class Send> Failure ClientPacket(Endpoint from,Span wire,Tick now,Send& transport,bool punched,record::SetupTraffic* traffic){
        const unsigned path=punched?3u:from==targets.Destination(1)?1u:targets.invite.typed?2u:0u;
        const auto lane=Lane(path);
        const auto drop=[&](const char* why){record::Drop(lane,why,from.ip,from.port);return Failure::None;};
        if(link.Bound())return drop("drop_bound");
        if(now>=targets.until)return drop("drop_deadline");
        if(!from.port||from!=targets.Destination(path))return drop("drop_source");
        auto& c=candidates_[path];
        if(!c.live)return drop("drop_retired");
        auto send=[&](const Datagram& bytes){Deliver(transport,from,bytes,lane);};
        Availability p;
        if(ReadProbe(wire,p)){
            if(c.client)return drop("drop_handshake_started");
            if(!p.reply)return drop("drop_not_reply");
            if(!c.nonce||p.nonce!=c.nonce)return drop("drop_nonce");
            if(p.build!=Capability(path)){
                drop("drop_build");
                return Retire(path,(p.build^Capability(path))==0x80000000u?Failure::ProfileMismatch:Compatibility(p.build));
            }
            if(!p.available){drop("drop_full");return Retire(path,Failure::Full);}
            if(record::attempt)record::Note(lane,"available",from.ip,from.port);
            c.client=std::make_unique<join_flow::ClientSession>(base,p.build);
            join_flow::Random(c.attempt.data(),c.attempt.size());
            send(c.client->Start(now,from,targets.invite.secret,&c.attempt,identity_));
        }else if(c.client){
            if(wire.size()>5&&wire[5]==static_cast<unsigned>(join_flow::Type::Reject)){
                constexpr auto size=join_flow::wire::RejectSize;
                if(wire.size()!=size+c.attempt.size()||!std::equal(c.attempt.begin(),c.attempt.end(),wire.begin()+size)||
                   (Get(wire.data()+8,8)==0)!=(c.client->Status().state==join_flow::ClientSession::State::Hello))return drop("drop_reject_attempt");
                wire=wire.first(size);
            }
            if(auto response=c.client->OnDatagram(now,from,wire))send(*response);
            else if(c.client->Status().state!=join_flow::ClientSession::State::Connected)drop("drop_handshake");
            if(c.client->Status().state==join_flow::ClientSession::State::Failed){
                switch(c.client->LastReason()){
                case join_flow::Reason::BuildMismatch:return Retire(path,Failure::UpdateNeeded);
                case join_flow::Reason::Busy:return Retire(path,Failure::Full);
                default:return Retire(path,Failure::WrongInvite);
                }
            }
            Bytes32 key{};
            if(c.client->SessionKey(key)){
                if(traffic)++traffic->handshakeAuthenticated;
                targets.direct=punched;
                targets.target=punched?Endpoint{}:path==1?targets.invite.outside:targets.invite.inside;
                targets.confirmBy=now+AddressMs;
                link.Bind(true,from,punched?c.client->PeerBridgePort():targets.target.port,key,now);
                link.punched=punched;link.route=lane;
                SecureZeroMemory(key.data(),key.size());
                if(record::attempt)record::Note(lane,"guest_selected",from.ip,from.port);
            }
        }else return drop("drop_no_handshake");
        return Failure::None;
    }
    template<class Send> void HostPacket(Endpoint from,Span wire,Tick now,Send& send,bool punched,record::Route& lane,record::SetupTraffic* traffic){
        const auto drop=[&](const char* why){record::Drop(lane,why,from.ip,from.port);};
        Availability p;
        if(ReadProbe(wire,p)){
            if(p.reply){drop("drop_unexpected_reply");return;}
            const auto path=Route(p.build);
            if(path<4&&(path==3)==punched)lane=Lane(path);
            if(path!=4&&(path==3)!=punched){drop("drop_other_route");return;}
            if(path==4){
                drop("drop_build");
                auto build=Capability(0);bool profile{};
                for(unsigned i=0;i<4;++i)if((p.build^Capability(i))==0x80000000u){build=Capability(i);profile=true;}
                warning_=profile?Failure::ProfileMismatch:Compatibility(p.build);
                send(ProbeWire({true,false,build,p.nonce}));
            }else if(path!=2||Local(from)){
                if(record::attempt)record::Note(Lane(path),"probe_accepted",from.ip,from.port,unsigned(!link.Bound()));
                send(ProbeWire({true,!link.Bound(),p.build,p.nonce}));
            }else drop("drop_nonlocal");
            return;
        }
        const auto decoded=join_flow::Decode(wire);
        if(!decoded){drop("drop_decode");return;}
        const auto* hello=std::get_if<join_flow::Hello>(&*decoded);
        // Only setup extends Reject. Legacy peers keep their original wire.
        auto reply=[&](Datagram bytes,const join_flow::Nonce& nonce){
            if(bytes[5]==static_cast<unsigned>(join_flow::Type::Reject))bytes.insert(bytes.end(),nonce.begin(),nonce.end());
            send(bytes);
        };
        auto busy=[&](const join_flow::Hello& h,Tick session){
            if(!link.Bound()&&(!Reserved(now)||owner_==h.clientKey))return false;
            drop("drop_busy");reply(join_flow::Encode(join_flow::Reject{session,join_flow::Reason::Busy,0}),h.clientNonce);return true;
        };
        (void)Reserved(now);
        while(!challenges_.empty()&&now>=challenges_.front().at+join_flow::PendingMs)challenges_.pop_front();
        if(hello){
            const auto path=Route(hello->build);
            if(path==4||(path==3)!=punched||(path==2&&!Local(from))||!listeners_[path]){drop("drop_listener");return;}
            lane=Lane(path);
            if(busy(*hello,0))return;
            for(const auto& c:challenges_)if(c.from==from&&c.hello.build==hello->build&&
                c.hello.bridgePort==hello->bridgePort&&c.hello.clientNonce==hello->clientNonce&&c.hello.clientKey==hello->clientKey){
                send(join_flow::Encode(c.challenge));return;
            }
            auto& host=*listeners_[path];
            if(auto response=host.OnDatagram(now,from,wire)){
                if(auto c=host.TakePending()){
                    if(challenges_.size()==4){
                        drop("drop_oldest_challenge");challenges_.pop_front();
                    }
                    challenges_.push_back(*c);
                }
                reply(std::move(*response),hello->clientNonce);
            }else drop("drop_hello");
            return;
        }
        const auto* proof=std::get_if<join_flow::Proof>(&*decoded);
        if(!proof){drop("drop_not_proof");return;}
        for(const auto& t:trials_)if(t.exchange.Bound()&&t.exchange.punched==punched&&
            t.exchange.peer==from&&t.accepted==proof->session){lane=t.exchange.route;send(t.accept);return;}
        for(auto it=challenges_.begin();it!=challenges_.end();++it){
            if(it->from!=from||it->challenge.session!=proof->session)continue;
            const auto h=it->hello;
            const auto path=Route(h.build);
            if(path==4||(path==3)!=punched||!listeners_[path]){drop("drop_proof_route");return;}
            lane=Lane(path);
            if(busy(h,proof->session))return;
            auto& host=*listeners_[path];
            auto response=host.Resume(now,*it,*proof);
            Bytes32 key{};
            const auto end=it+1;
            if(response&&host.SessionKey(key)){
                if(traffic)++traffic->handshakeAuthenticated;
                // The same guest can prove more than one address concurrently.
                // A retry supersedes older challenges on its own route only.
                auto& t=trials_[path];
                owner_=h.clientKey;t.accepted=proof->session;t.accept=*response;t.deadline=now+PeerTimeoutMs;
                t.exchange.Forget();t.exchange.Bind(false,from,host.PeerBridgePort(),key,now);t.exchange.punched=punched;t.exchange.route=lane;
                SecureZeroMemory(key.data(),key.size());
                host.Start(now,path==2?join_flow::OpenCode:code);
                it=std::remove_if(challenges_.begin(),end,[&](const auto& c){
                    return c.hello.clientKey==owner_&&c.hello.build==h.build;
                });
            }
            if(!response||(*response)[5]!=unsigned(join_flow::Type::Accept))drop("drop_proof");
            challenges_.erase(it,end);
            if(response)reply(std::move(*response),h.clientNonce);
            return;
        }
        drop("drop_challenge");
    }
public:
    unsigned tag{};
    Tick discoveryAt{};
    bool directStarted{};
    Hub firstHub=Hub::Unknown;
    Tick ticket{},loadBy{};
    std::uint16_t base{};
    bool guest{},hostPage{},guestPage{},confirmPending{},hostArrived{},blockedStart{};
    Targets targets;
    Exchange link;
    Seat seat; // This player's own choice. It outlives the link: a host can choose before anyone joins.
    void SetSeat(const Seat& value){if(!(seat==value)){seat=value;link.next=0;}}
    Code code{};
    Failure Warning()const{return warning_;}
    bool Active()const{return ticket!=0;}
    Tick InviteDeadline()const{return guest?targets.until:expires_;}
    void Host(Tick attempt,std::uint16_t port){
        ticket=attempt;base=port;guest=false;requested.store(ticket);
    }
    void Join(Tick attempt,std::uint16_t port,const Invite& invite,Tick now){
        ticket=attempt;base=port;guest=true;targets.Begin(invite,now);tag=invite.tag;
        if(!identity_)identity_=std::make_shared<join_flow::Ephemeral>();
        candidates_[invite.typed?2:0].live=invite.inside.port!=0;
        candidates_[1].live=invite.outside.port!=0;
        candidates_[3].live=invite.observed.port!=0||invite.MenuExchange();
    }
    void Stop(Failure why){
        if(!Active())return;
        if(!guest)requested.store(0);
        if(link.Bound()&&!link.finished){
            retiring_=link;retireUntil_=retireNext_=0;
            retireKind_=why==Failure::UnsupportedRun&&!guest?Kind::Unsupported:Kind::Cancel;
        }
        listeners_={};challenges_.clear();candidates_={};
        for(auto& t:trials_)t.Reset();
        discoveryAt=0;tag=0;directStarted=false;
        firstHub=Hub::Unknown;link.Forget();warning_=Failure::None;expires_=loadBy=ticket=0;
        guest=hostPage=guestPage=confirmPending=hostArrived=blockedStart=false;targets={};code={};seat={};tried_=Failure::NoResponse;
    }
    // The signed peer of this setup must not share the small budget for strangers.
    // Its start hint alone passes that limit, and losing its beats ends the join.
    bool FromPeer(Endpoint from,bool punched)const{
        return Active()&&link.verified&&!link.promoted&&link.peer==from&&link.punched==punched;
    }
    template<class Send> Failure Receive(Endpoint from,Span wire,Tick now,Send transport,bool punched=false,
                                         record::SetupTraffic* traffic=nullptr){
        auto lane=punched?record::Punch:guest?Lane(Path()):record::Control;
        const auto drop=[&](const char* why){record::Drop(lane,why,from.ip,from.port);return Failure::None;};
        if(!Active()||wire.size()<4)return drop("drop_inactive");
        // For queued setup packets now is the socket read time. Recheck
        // against each newly accepted snapshot, even within a single batch.
        if(link.verified&&!link.promoted&&now>=link.seen+PeerTimeoutMs)
            return drop("drop_deadline");
        // The recvfrom source and socket are immutable for this response.
        // The build discriminator only labels control packets as local or public.
        auto send=[&](const Datagram& bytes){
            const auto socketLane=punched?record::Punch:(lane==record::Punch?record::Control:lane);
            Deliver(transport,from,bytes,socketLane);
        };
        if(!std::memcmp(wire.data(),"NRJS",4)){
            if(link.Bound()){
                const bool pending=guest&&!link.verified;
                if(link.punched!=punched||link.peer!=from)return drop("drop_bound_source");
                lane=link.route;
                if(pending&&now>=targets.confirmBy)return drop("drop_deadline");
                const auto why=link.Receive(from,wire,now,traffic);
                if(why!=Failure::None)drop("drop_state");
                if(pending&&link.verified){
                    candidates_={};
                    send(Encode(link.key,link.Snapshot(Kind::Confirmed)));
                }
                return why;
            }
            if(!guest)for(auto& t:trials_){
                auto& x=t.exchange;
                if(!x.Bound()||x.punched!=punched||x.peer!=from||now>=t.deadline)continue;
                // Two forwards can present the same translated sender. A signed
                // message must select its own trial before it can change state.
                Message m;
                if(!Decode(x.key,wire,false,x.received,m))continue;
                const auto why=x.Receive(from,wire,now,traffic);
                if(why!=Failure::None){t.Reset();return why==Failure::SetupCancelled?Failure::None:why;}
                if(x.verified&&x.other.kind!=Kind::Here){
                    link=x;
                    for(auto& pending:trials_)pending.Reset();
                    challenges_.clear();
                }
                return Failure::None;
            }
            return drop("drop_trial_source_or_tag");
        }
        if(guest)return ClientPacket(from,wire,now,transport,punched,traffic);
        HostPacket(from,wire,now,send,punched,lane,traffic);return Failure::None;
    }
    template<class Send> Failure Poll(Tick now,const Presence& local,bool controlSeen,Send transport,bool menuReturn=false){
        auto send=[&](Endpoint to,const Datagram& bytes){
            Deliver(transport,to,bytes,link.route);
        };
        if(retiring_.Bound()){
            if(!retireUntil_)retireUntil_=now+2000;
            if(now>=retireUntil_)retiring_.Forget();
            else if(now>=retireNext_){
                Deliver(transport,retiring_.peer,Encode(retiring_.key,retiring_.Snapshot(retireKind_)),
                        retiring_.route,true);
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
                    if(enabled&&internetAllowed){join_flow::Random(&tag,sizeof(tag));tag&=32767;if(!tag)tag=1;}
                }
                if(now>=expires_)return Failure::WrongInvite;
                for(unsigned i=0;i<(directStarted?4u:3u);++i){
                    auto& host=listeners_[i];
                    const auto& invite=i==2?join_flow::OpenCode:code;
                    if(!host){host=std::make_unique<HostSession>(base,Capability(i),Scope);host->Start(now,invite);}
                    if(host->CurrentCode()!=invite)return Failure::WrongInvite;
                }
                if(Reserved(now))for(auto& pending:trials_){
                    auto& trial=pending.exchange;
                    if(trial.Bound()&&now>=trial.next){
                        Deliver(transport,trial.peer,Encode(trial.key,trial.Snapshot(trial.verified?Kind::Here:Kind::Offer)),trial.route);
                        trial.next=now+BeatMs;
                    }
                }
            }else{
                if(now>=targets.until)return tried_;
                for(const unsigned path:{1u,0u,2u,3u}){
                    auto& c=candidates_[path];
                    const auto to=targets.Destination(path);
                    if(!c.live||!to.port)continue;
                    if(c.client){
                        if(auto retry=c.client->Poll(now))Deliver(transport,to,*retry,Lane(path));
                        else if(c.client->Status().state==join_flow::ClientSession::State::Failed){
                            if(auto why=Retire(path,Failure::NoResponse);why!=Failure::None)return why;
                        }
                    }else if(now>=c.retry){
                        if(!c.nonce){
                            join_flow::Random(&c.nonce,sizeof(c.nonce));
                            if(!c.nonce)c.nonce=1;
                        }
                        Deliver(transport,to,ProbeWire({false,false,Capability(path),c.nonce}),Lane(path));
                        c.retry=now+RetryMs;
                    }
                }
            }
            return Failure::None;
        }
        if(guest&&!link.verified&&now>=targets.confirmBy){
            send(link.peer,Encode(link.key,link.Snapshot(Kind::Cancel)));
            link.Forget();
            return now>=targets.until?tried_:Retire(Path(),Failure::NoResponse);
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
            link.mine=seat;
            if(!guest)link.mine.launched=link.started;
            const auto kind=link.Current();
            // A guest can offer Cancel in the hideout only if this host can
            // honor it even after the setup exchange has handed off to control.
            if(!guest&&menuReturn){
                link.arrivalReturn=true;
                send(link.peer,Encode(link.key,link.Snapshot(Kind::ArrivalReturn)));
            }
            if(!guest&&link.started&&!link.settings.rules&&link.departure.Valid())
                send(link.peer,Encode(link.key,link.Snapshot(Kind::Go)));
            if(kind==Kind::Ready)send(link.peer,Encode(link.key,link.Snapshot(Kind::ParallelLoad)));
            send(link.peer,Encode(link.key,link.Snapshot(kind)));link.next=now+BeatMs;
        }
        return Failure::None;
    }
};
}
