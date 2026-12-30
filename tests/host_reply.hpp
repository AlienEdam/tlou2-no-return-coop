#pragma once
#include <bit>
#include "direct_internet.hpp"

namespace host_reply_tests {
using namespace native_join;
using join_flow::Endpoint;
using join_flow::Datagram;
using join_flow::Span;
namespace obs=join_observation;

// A router's permission to receive is independent of its source translation.
// The model knows only the sender, the endpoint contacted and packet losses.
struct Filter {
    bool exact{};
    Endpoint opened{};
    bool Admits(Endpoint source)const{return !exact||source==opened;}
};
constexpr Endpoint PublicHost{0x08080801,28772},PublicGuest{0x09090902,51115};
constexpr Endpoint LocalHost{0x0a000003,28773},LocalGuest{0x0a000001,49871};
constexpr Endpoint Server{0x34000001,3478};

inline void Schedules(){
    unsigned cases{},sent{},delivered{};
    direct::Path guest;
    guest.Begin(true,{},1);
    const auto request=guest.Packet(1,{});
    setup::Session host;
    host.Host(1,28771);
    // Four sends, each independently lost on the way in and on the way out.
    // Vary the host filter's previous opening and the router's external reply.
    for(unsigned route=0;route<4;++route){
        const bool punch=route==3,lan=route==0||route==2;
        const auto lane=punch?obs::Punch:lan?obs::Local:obs::Public;
        const Endpoint target=lan?LocalHost:punch?PublicHost:Endpoint{PublicHost.ip,45017};
        const Endpoint source=lan?LocalGuest:PublicGuest;
        const auto probe=ProbeWire({false,false,setup::PathBuild(route==2,route==1),19});
        for(bool exactHost:{false,true})for(bool exactGuest:{false,true})
        for(unsigned opening=0;opening<3;++opening)for(unsigned mapping=0;mapping<3;++mapping)
        for(unsigned loss=0;loss<256;++loss){
            const Filter incoming{exactHost,opening==0?source:opening==1?Endpoint{source.ip,40101}:Server};
            const Filter returning{exactGuest,target};
            const Endpoint external=mapping==0?target:mapping==1?Endpoint{target.ip,40102}:Server;
            direct::Path path;
            if(punch){path.Begin(false,{},1);path.advertised=Server;}
            unsigned replies{},arrivals{};
            for(unsigned i=0;i<4;++i){
                const auto now=1000+250*i;
                if((loss&(1u<<i))||!incoming.Admits(source))continue;
                auto reply=[&](Endpoint to,Span bytes,obs::Route actual,bool retiring){
                    Check(!retiring&&actual==lane&&to==source,"reply changed socket or sender");
                    Availability response{};
                    Check(punch?(direct::Prefix(bytes,"NHP1")&&bytes[5]==2):
                          (ReadProbe(bytes,response)&&response.reply&&response.available&&response.nonce==19),
                          "expected challenge or availability");
                    ++replies;
                    if(!(loss&(16u<<i))&&returning.Admits(external))++arrivals;
                };
                if(punch)path.Receive(source,request,now,[&](Endpoint to,Span bytes){reply(to,bytes,obs::Punch,false);});
                else Check(host.Receive(source,probe,now,reply)==Failure::None,"control probe");
            }
            // Independent bit-set oracle, without calling either filter or the implementation.
            const unsigned seen=exactHost&&opening?0u:(~loss&15u);
            const unsigned back=exactGuest&&mapping?0u:seen&~(loss>>4);
            Check(replies==unsigned(std::popcount(seen))&&arrivals==unsigned(std::popcount(back)),
                  "NAT or loss schedule differs from model");
            ++cases;sent+=replies;delivered+=arrivals;
        }
    }
    host.Stop(Failure::None);
    Check(cases==36864&&sent==49152&&delivered==16384,"schedule coverage");
    std::cout<<"PASS r762 "<<cases<<" four-request NAT and loss schedules, "<<sent
             <<" exact replies, "<<delivered<<" returns\n";
}

// Enumerate every pair of FIFO prefixes in a receive pass. Only the first
// eligible Accept on each socket can win. Earlier packets consume turns
// even if they are stale, duplicated or not Accepts. A prefix can also
// end without an Accept, including when the other socket wins by default.
inline void RetryOrder(){
    constexpr unsigned budget=256;
    unsigned cases{},directWins{},controlWins{},undecided{};
    for(unsigned d=0;d<=budget;++d)for(unsigned c=0;c<=budget;++c){
        // Independent rank model. Each earlier direct read has a control
        // slot behind it, even if empty, up to 64 such slots. A control
        // packet after the shared slots has the entire direct FIFO ahead.
        const unsigned dRank=d?d-1+(std::min)(d-1,64u):budget;
        const unsigned cRank=c?c-1+(c<=64?(std::min)(c,d):d):budget;
        unsigned left=d,waiting=c,gotD=budget,gotC=budget;
        for(unsigned turn=0;turn<budget&&(left||waiting);++turn){
            if(TakeQueuedDirect(true,turn,left!=0)){
                Check(left!=0,"empty direct read");
                if(!--left)gotD=turn;
            }else if(waiting&&!--waiting)gotC=turn;
        }
        Check(gotD==(std::min)(dRank,budget)&&gotC==(std::min)(cRank,budget),"retry service order");
        for(unsigned mask=0;mask<4;++mask){
            const auto winner=[&](unsigned direct,unsigned control){
                if(!(mask&1))direct=budget;
                if(!(mask&2))control=budget;
                return direct<budget&&direct<control?1u:control<budget?2u:0u;
            };
            const auto chosen=winner(gotD,gotC);
            Check(chosen==winner(dRank,cRank),"retry winner");
            ++cases;
            if(chosen==1)++directWins;
            else if(chosen==2)++controlWins;
            else ++undecided;
        }
    }
    for(unsigned turn=0;turn<budget;++turn)
        Check(TakeQueuedDirect(false,turn,true)&&!TakeQueuedDirect(false,turn,false),"host queue order");
    Check(cases==264196&&directWins&&controlWins&&undecided,"retry coverage");
    std::cout<<"PASS r762 "<<cases<<" retry schedules against FIFO ranks, "<<directWins
             <<" direct, "<<controlWins<<" control, "<<undecided<<" without a winner this pass\n";
}

// Drive three simultaneous authenticated handshakes. The first delivered
// Accept wins. Use identical translated senders as well as distinct ports.
inline void Race(bool same,const std::array<unsigned,3>& order,unsigned lost){
    constexpr obs::Route lanes[]={obs::Local,obs::Public,obs::Punch};
    const Endpoint hosts[]={LocalHost,PublicHost,PublicHost};
    const Endpoint sources[]={LocalGuest,PublicGuest,same?PublicGuest:Endpoint{PublicGuest.ip,50111}};
    setup::Session host,guest;
    host.Host(3,28771);host.directStarted=true;
    auto none=[](auto,const auto&){Check(false,"unexpected send");};
    Check(host.Poll(100,{},false,none)==Failure::None,"listen on all routes");
    setup::Invite invite{{PublicHost.ip,28770},{LocalHost.ip,28771},host.code,false,PublicHost,17};
    guest.Join(5,28776,invite,100);guest.directStarted=true;guest.targets.verifiedPeer=PublicHost;
    std::array<Datagram,3> outgoing,answers;
    auto slot=[&](obs::Route lane){
        for(unsigned i=0;i<3;++i)if(lane==lanes[i])return i;
        throw std::runtime_error("unexpected discovery lane");
    };
    auto guestSend=[&](Endpoint to,const Datagram& data,obs::Route lane,bool retired){
        const auto i=slot(lane);
        Check(!retired&&to==hosts[i],"guest candidate destination");outgoing[i]=data;
    };
    auto hostSend=[&](Endpoint to,const Datagram& data,obs::Route lane,bool retired){
        const auto i=slot(lane);
        Check(!retired&&to==sources[i],"host must use observed source port");answers[i]=data;
    };
    Check(guest.Poll(100,{},false,guestSend)==Failure::None,"race started");
    auto request=[&](unsigned i,unsigned now){
        const auto data=std::move(outgoing[i]);outgoing[i].clear();
        Check(!data.empty()&&host.Receive(sources[i],data,now,hostSend,i==2)==Failure::None,"host receive");
    };
    auto response=[&](unsigned i,unsigned now){
        const auto data=std::move(answers[i]);answers[i].clear();
        Check(!data.empty()&&guest.Receive(hosts[i],data,now,guestSend,i==2)==Failure::None,"guest receive");
    };
    for(unsigned stage=0;stage<3;++stage){
        for(auto i:order)request(i,110+2*stage);
        if(stage<2)for(auto i:order)response(i,111+2*stage);
    }
    unsigned winner=3;
    for(auto i:order)if(!(lost&(1u<<i))){
        if(winner==3)winner=i;
        response(i,120);
    }
    if(winner==3){
        Check(!guest.link.Bound()&&!host.link.Bound(),"lost accepts must not select a path");
        host.Stop(Failure::None);guest.Stop(Failure::None);return;
    }
    Check(guest.link.route==lanes[winner]&&!host.link.Bound(),"first delivered accept only");
    for(unsigned round=0;round<3;++round){
        const unsigned now=250+round*150;
        Check(host.Poll(now,{},false,hostSend)==Failure::None,"trial heartbeat");
        for(auto i:order)if(!answers[i].empty())response(i,now+1);
        Check(guest.Poll(now+2,{},false,guestSend)==Failure::None,"guest confirmation");
        if(!outgoing[winner].empty())request(winner,now+3);
    }
    const auto& link=host.link;
    Check(link.verified&&guest.link.verified&&link.peer==sources[winner]&&link.route==lanes[winner]&&
          link.punched==(winner==2)&&link.key==guest.link.key,"signed selection keeps socket and source");
    const auto beat=setup::Encode(guest.link.key,guest.link.Snapshot(setup::Kind::Confirmed));
    const auto seen=link.seen;
    host.Receive(link.peer,beat,601,none,!link.punched);
    host.Receive({link.peer.ip,50112},beat,602,none,link.punched);
    Check(link.seen==seen,"same key on wrong socket or port");
    host.Receive(link.peer,beat,603,none,link.punched);
    Check(link.seen==603,"winner stays reachable");
    unsigned count{};
    Check(host.Poll(800,{},false,[&](Endpoint to,const auto&,obs::Route lane,bool){
        Check(to==sources[winner]&&lane==lanes[winner],"heartbeat changed route");++count;
    })==Failure::None&&count==1,"winner is exclusive");
    host.Stop(Failure::None);guest.Stop(Failure::None);
}

inline void Hold(){
    direct::Path host,guest;
    host.Begin(false,{},1);guest.Begin(true,{},1);
    const Endpoint alternate{PublicGuest.ip,PublicGuest.port-1};
    auto quiet=[](Endpoint,Span){Check(false,"unexpected peer response");};
    auto prove=[&](Endpoint from,unsigned now){
        Datagram response;
        host.Receive(from,guest.Packet(1,{}),now,[&](Endpoint to,Span challenge){
            Check(to==from&&challenge[5]==2,"challenge changed return endpoint");
            guest.Receive(PublicHost,challenge,now+1,[&](Endpoint dst,Span reply){
                Check(dst==PublicHost,"answer changed endpoint");
                if(reply[5]==3)response.assign(reply.begin(),reply.end());
            });
        });
        Check(!response.empty(),"proof required");host.Receive(from,response,now+2,quiet);
    };
    prove(PublicGuest,100);prove(alternate,400);
    Check(host.Verified(PublicGuest)&&host.peer==alternate,"two independently proven peers");
    setup::Session session;
    session.Host(1,28771);session.directStarted=true;
    auto& link=session.link;
    link.Bind(false,PublicGuest,28776,{},500);link.punched=true;link.route=obs::Punch;
    KeepSetupRoute(session,host,1);
    Check(host.peer==alternate,"provisional choice cannot pin");
    link.verified=true;KeepSetupRoute(session,host,2);
    Check(host.peer==alternate,"other attempt cannot pin");
    KeepSetupRoute(session,host,1);
    Check(host.peer==PublicGuest&&host.Verified(PublicGuest)&&!host.Verified(alternate),"keep only the chosen proof");
    unsigned probes{};
    for(unsigned now=1000;now<620000;now+=4000){
        host.advertised={Server.ip,static_cast<std::uint16_t>(now%60000+1)};
        host.Receive(alternate,guest.Packet(1,{}),now,quiet);
        host.Tick(now,[&](Endpoint to,Span){Check(to==PublicGuest,"stale candidate probed");++probes;});
        const auto msg=setup::Encode(link.key,setup::Message{setup::Kind::Confirmed,true,now});
        Check(session.Receive(PublicGuest,msg,now,quiet,true)==Failure::None&&link.seen==now,"fresh signed heartbeat");
        KeepSetupRoute(session,host,1);
    }
    Check(probes==155&&host.Verified(PublicGuest),"confirmed path survives expiry of punch candidates");
    auto expired=host;expired.ExpireAttempt(link.seen+PeerTimeoutMs);
    Check(!expired.active,"silent path expires");
    host.Bind(host.AppKey(link.key),620000,link.peer);
    Check(host.paired&&host.peer==PublicGuest&&!host.Verified(alternate),"promotion preserves selection");
    session.Stop(Failure::None);
}

inline void SavedAttempt(){
    setup::Session session;
    setup::Invite invite{{},{LocalHost.ip,28771},join_flow::NewCode(),false,PublicHost,13};
    session.Join(1,28771,invite,100);
    direct::Path guest,host;
    const auto secret=setup::MenuCapability(invite.secret);
    guest.Begin(true,secret,100);guest.Target(PublicHost,100);host.Begin(false,secret,100);
    unsigned local{},punch{},replies{};
    auto probe=[&](Endpoint to,const auto&,obs::Route lane,bool){
        Check(lane==obs::Local&&to==LocalHost,"saved LAN probe");++local;
    };
    for(unsigned now=100;now<10100;now+=250){
        Check(session.Poll(now,{},false,probe)==Failure::None,"one-code timeout window");
        guest.Tick(now,[&](Endpoint to,Span){Check(to==PublicHost,"saved gameplay target");++punch;});
    }
    // A network pass may run at the deadline before the menu retires JOIN.
    guest.Tick(10100,[&](Endpoint to,Span){Check(to==PublicHost,"last probe");++punch;});
    Check(local==40&&punch==26,"saved send counts");
    Check(session.Poll(100+setup::RaceMs,{},false,probe)==Failure::NoResponse,"JOIN ends");
    setup::AttemptTrace trace;
    // One possible history for the surviving aggregate, not a packet capture.
    unsigned bindings{};
    for(unsigned cycle=0;cycle<7;++cycle){
        const auto now=100+cycle*15000;
        stun::Discovery discovery;
        const auto& servers=direct_internet_tests::servers;
        discovery.Begin({servers[0],servers[1],servers[2]},now);
        discovery.Tick(now,[&](Endpoint to,Span bytes){
            Check((to==servers[0]||to==servers[1])&&stun::Marker(bytes),"binding destination");
            ++bindings;
        });
        for(unsigned i=0;i<2;++i){
            const auto data=direct_internet_tests::Response(discovery.probes[i].id,PublicHost);
            trace.DirectRead(false,stun::Marker(data));
            Check(discovery.Observe(servers[i],data,now+1),"discovery response");
        }
        Check(discovery.First()==PublicHost&&discovery.Finished(now+1),"public gameplay port observed");
    }
    Check(bindings==14&&trace.stunReads==14&&!trace.punchReads&&!trace.envelopeReads,
          "discovery alone is not guest contact");
    // Counterfactual: deliver fourteen real tagged requests instead.
    for(unsigned i=0;i<14;++i)host.Receive(PublicGuest,guest.Packet(1,{}),1000+250*i,[&](Endpoint to,Span bytes){
        Check(to==PublicGuest&&bytes[5]==2&&!stun::Marker(bytes),"answer guest, never observer");++replies;
    });
    Check(replies==14,"all fourteen admitted requests get peer challenges");
    session.Stop(Failure::None);
    std::cout<<"PASS r762 saved 40 local and 26 punch timeout, 14 discovery reads versus 14 guest challenges\n";
}
// The socket returns the read time, then the worker can stall before
// filtering, again before enqueueing, and again before the network pass.
// Only the loopback sender is translated. Direct replies have no socket.
struct ReadSchedule {
    std::uint64_t now{},filterAt{},queueAt{};
    sockaddr_in peer{};
    unsigned reads{},filters{};
};
inline ReadSchedule schedule;
inline ULONGLONG WINAPI SocketClock(){
    ++schedule.reads;
    const auto at=schedule.now;
    schedule.now=schedule.filterAt;
    return at;
}
inline bool DelayedFilter(const sockaddr_in& from,Span wire,std::uint64_t readAt){
    Check(ntohl(from.sin_addr.s_addr)==r258_public_join_tests::Loopback&&
          schedule.now==schedule.filterAt,"loopback filter stage");
    ++schedule.filters;
    schedule.now=schedule.queueAt;
    return FilterDirect(schedule.peer,wire,readAt);
}
inline void Deadlines(){
    r258_public_join_tests::Winsock winsock;
    setup::enabled=true;
    join_flow::WindowConfig cfg;cfg.window=cfg.codeOff=true;cfg.bindIp=r258_public_join_tests::Loopback;
    {encounter_join::Udp temp(r258_public_join_tests::Address(cfg.bindIp,0));
     cfg.bridgePort=static_cast<std::uint16_t>(temp.Port()-2);}
    Check(network.Start(cfg),"empty control listener");
    shared.ready=shared.menuHooks=true;
    enum Input { Beat, Ready, Cancel, Repeat, Hint, BadBody, BadEnvelope, WrongPort,
                 WrongAddress, Punch, Nothing, NewTicket, NewSocket, NewGeneration, Count };
    using Time=std::uint64_t;
    unsigned cases{},renewed{},cancelled{},expired{},waiting{};
    auto& svc=direct::service;
    auto& session=shared.preRun;
    Time start=100000;
    using r258_public_join_tests::Address;
    encounter_join::Udp listener(Address(cfg.bindIp,0),SocketClock),remote(Address(cfg.bindIp,0));
    listener.DirectFilterForSocket(DelayedFilter);
    const auto target=Address(cfg.bindIp,listener.Port());
    // The control socket reads inside Before. Give it a deliberately old
    // pass clock so a late Cancel would win if it inherited that clock.
    for(bool trace:{false,true})for(bool late:{false,true}){
        shared.flow={};session=setup::Session{};obs::enabled=trace;
        Check(shared.BeginHosting(),"control host");
        const auto anchor=GetTickCount64()-(late?5000:1000);
        auto& link=session.link;
        link.Bind(false,{cfg.bindIp,remote.Port()},28771,{},anchor);
        link.received=7;link.verified=true;
        network.Before(anchor);
        setup::Message msg{late?setup::Kind::Cancel:setup::Kind::Confirmed,true,8};
        Check(remote.Send(Address(cfg.bindIp,static_cast<std::uint16_t>(cfg.bridgePort+2)),
                          setup::Encode(link.key,msg)),"send control snapshot");
        const auto earliest=GetTickCount64();
        do{
            const auto pass=network.Before(anchor+(late?4999:1));
            if(shared.setupHistory.Current().receives)
                Check(pass>=earliest&&(late||pass==link.seen),"published time predates control read");
            if(!shared.setupHistory.Current().receives)Sleep(1);
        }while(!shared.setupHistory.Current().receives&&GetTickCount64()<earliest+2000);
        Check(shared.setupHistory.Current().receives==1,"one control read");
        if(late)Check(!session.Active()&&shared.flow.Error()==Failure::Disconnected,"late control Cancel");
        else{
            Check(session.Active()&&link.received==8&&link.seen>=earliest&&link.seen<=GetTickCount64(),
                  "control renewal from socket read");
            shared.Cancel();network.Before(GetTickCount64());
        }
    }
    std::puts("PASS r762 control reads override earlier pass for renewal and late Cancel");
    const auto run=[&](bool guest,bool trace,unsigned at,unsigned delay,unsigned kind,bool trailingPunch,
                       bool socket=false,unsigned filterLag=0,unsigned queueLag=0){
        // The oracle knows only the input, receipt time and service time.
        // A new five-second interval starts at receipt, never at service.
        const bool stop=at<5000&&kind==Cancel;
        const bool update=at<5000&&(kind==Beat||kind==Ready);
        const unsigned last=update?at:0;
        const bool timeout=!stop&&at+delay>=last+5000;
        const bool alive=!stop&&!timeout;
        ++cases;
        if(stop)++cancelled;else if(timeout)++expired;else if(update)++renewed;else ++waiting;

        start+=20000;
        shared.flow={};session=setup::Session{};
        obs::enabled=trace;
        const auto peer=guest?PublicHost:PublicGuest;
        if(guest){
            shared.Apply(shared.flow.EnterAddress(true));
            setup::Invite invite{{},{},join_flow::NewCode(),false,PublicHost,17};
            Check(shared.BeginJoining(shared.flow.Attempt(),invite,start),"guest attempt");
        }else Check(shared.BeginHosting(),"host attempt");
        svc.Begin(guest,{false,peer,{}},session.ticket,start,true);
        session.directStarted=true;
        svc.path.peer=peer;
        if(!guest)svc.path.Track(peer,start)->verified=true;
        direct::Path sender;sender.Begin(!guest,{},start);
        auto& link=session.link;
        link.Bind(guest,peer,28771,{},start);
        link.received=7;link.verified=link.punched=true;link.route=obs::Punch;
        network.Before(start);
        Check(svc.path.setupPinned&&svc.path.expires==start+5000,"initial silence deadline");
        const auto read=start+at,pass=read+delay;
        sockaddr_in src{};src.sin_family=AF_INET;
        src.sin_addr.s_addr=htonl(peer.ip+(kind==WrongAddress));
        src.sin_port=htons(static_cast<unsigned short>(peer.port+(kind==WrongPort)));
        setup::Message msg{guest?setup::Kind::Here:setup::Kind::Confirmed,!guest,8};
        if(kind==Ready){msg.kind=setup::Kind::Ready;msg.character=3;msg.look=400;}
        if(kind==Cancel)msg.kind=setup::Kind::Cancel;
        if(kind==Repeat)--msg.sequence;
        if(kind==Hint)msg.kind=guest?setup::Kind::ArrivalReturn:setup::Kind::ParallelLoad;
        auto body=setup::Encode(link.key,msg);
        if(kind==BadBody)body.back()^=1;
        auto wire=sender.Wrap(body,true);
        if(kind==BadEnvelope)wire.back()^=1;
        if(kind==Punch)wire=sender.Packet(1,{});
        if(kind==NewSocket)svc.socket=0;
        if(socket){
            schedule={read,read+filterLag,read+filterLag+queueLag,src};
            Check(remote.Send(target,wire),"send loopback setup");
            const auto end=GetTickCount64()+2000;
            std::array<std::uint8_t,2048> discard{};sockaddr_in from{};
            do{
                // The unpaired menu loop requests no timestamp output.
                Check(listener.Receive(from,discard)<0,"filter consumed setup");
                if(!schedule.filters)Sleep(1);
            }while(!schedule.filters&&GetTickCount64()<end);
            Check(schedule.reads==1&&schedule.filters==1&&schedule.now==schedule.queueAt,
                  "one stamp per read, none on empty socket");
            schedule.now=pass;
        }else if(kind!=Nothing)Check(network.DirectDatagram(src,wire,read),"direct marker");
        svc.socket=INVALID_SOCKET;
        if(trailingPunch)Check(network.DirectDatagram(src,sender.Packet(1,{}),pass),"interleaved punch");
        if(kind==NewTicket)++svc.guestTicket;
        if(kind==NewGeneration)++svc.lobby.generation;
        network.Before(socket?schedule.now:pass);
        Check(session.Active()==alive&&shared.flow.Error()==(stop?Failure::SetupCancelled:
              timeout?Failure::Disconnected:Failure::None),"queued deadline verdict");
        Check(svc.path.Verified(peer)==alive,"route lifetime");
        if(alive){
            Check(link.seen==start+last&&svc.path.expires==start+last+5000,"service delay credited as silence time");
            Check((link.other.kind==setup::Kind::Ready)==(update&&kind==Ready),"ready delivery");
            shared.Cancel();network.Before(pass+1);
        }
        const auto& totals=shared.setupHistory.Current().traffic;
        const bool signedInput=at<5000&&(update||stop||kind==Hint);
        Check(totals.setupAuthenticated==unsigned(trace&&signedInput),"signed setup count");
        Check(!totals.punchVerified&&!totals.punchReplies&&!totals.stunResponses,"unverified or failed sends credited");
        if(kind==Punch&&at<5000)Check(totals.punchReplyFailures==unsigned(trace),"failed challenge send");
    };
    for(bool guest:{false,true})for(bool trace:{false,true})
    for(unsigned at:{4970u,4984u,4985u,4990u,4992u,4999u,5000u,5001u,5016u})
    for(unsigned delay:{0u,1u,8u,15u,16u,31u,4999u,5000u,5001u})
    for(unsigned kind=0;kind<Count;++kind)for(bool trailingPunch:{false,true}){
        if(guest&&kind==Ready)continue;
        run(guest,trace,at,delay,kind,trailingPunch);
    }
    Check(cases==8748&&renewed&&expired&&cancelled&&waiting,"deadline matrix coverage");
    std::cout<<"PASS r762 "<<cases<<" queued setup schedules, "<<renewed<<" renewed, "<<cancelled
             <<" cancelled, "<<expired<<" expired, "<<waiting<<" unchanged\n";

    // Include all 630 review schedules per trace mode (zero queue lag,
    // pass lag 0/16/31). Count the crossed deadlines separately from
    // accepted renewals whose next deadline used to drift.
    for(bool trace:{false,true}){
        cases=renewed=cancelled=expired=waiting=0;
        unsigned reviewed{},crossed{},drift{};
        for(bool guest:{false,true})for(auto kind:{Beat,Ready,Cancel,BadBody}){
            if(guest&&kind==Ready)continue;
            for(unsigned at:{4960u,4984u,4992u,4999u,5000u,5001u})
            for(unsigned filterLag:{0u,1u,15u,16u,31u})
            for(unsigned queueLag:{0u,1u,15u,16u,31u})
            for(unsigned passLag:{0u,16u,31u,4999u,5000u,5001u}){
                run(guest,trace,at,filterLag+queueLag+passLag,kind,false,true,filterLag,queueLag);
                if(queueLag||passLag>31)continue;
                ++reviewed;
                if(at>=5000||kind==BadBody)continue;
                if(at+filterLag>=5000)++crossed;
                else if(filterLag&&kind!=Cancel)++drift;
            }
        }
        Check(cases==6300&&reviewed==630&&crossed==135&&drift==63,"split clock coverage");
        std::cout<<"PASS r762 "<<cases<<" socket schedules trace "<<trace<<", "<<reviewed
                 <<" review cases, "<<crossed<<" crossed deadlines, "<<drift<<" shifted renewals\n";
    }
}

inline void Run(){
    const bool enabled=setup::enabled;setup::enabled=true;
    Schedules();
    RetryOrder();
    std::array<unsigned,3> order{0,1,2};
    do{
        for(bool same:{false,true})for(unsigned lost=0;lost<8;++lost)Race(same,order,lost);
    }while(std::next_permutation(order.begin(),order.end()));
    Hold();SavedAttempt();
    setup::enabled=enabled;
    std::cout<<"PASS r762 96 route races, exact endpoint isolation, confirmed path through promotion and silence\n";
}
}
