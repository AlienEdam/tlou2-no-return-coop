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
    Check(session.Poll(10100,{},false,probe)==Failure::NoResponse&&local==40&&punch==26,"saved send counts");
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
inline void Run(){
    const bool enabled=setup::enabled;setup::enabled=true;
    Schedules();
    std::array<unsigned,3> order{0,1,2};
    do{
        for(bool same:{false,true})for(unsigned lost=0;lost<8;++lost)Race(same,order,lost);
    }while(std::next_permutation(order.begin(),order.end()));
    Hold();SavedAttempt();
    setup::enabled=enabled;
    std::cout<<"PASS r762 96 route races, exact endpoint isolation, confirmed path through promotion and silence\n";
}
}
