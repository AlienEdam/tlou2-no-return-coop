#pragma once
#include "../src/lib/join-run/address_entry.hpp"
#include "../src/lib/join-run/shared.hpp"
#include "../src/lib/run-join/encounter-join/join_net.hpp"
#include <iostream>

namespace r258_public_join_tests {
namespace ej=encounter_join;
using Endpoint=join_flow::Endpoint;
constexpr std::uint32_t Loopback=0x7f000001,HostIp=0xcb007113,GuestIp=0xc6336417;
inline void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
inline ej::Address Address(std::uint32_t ip,std::uint16_t port){
    ej::Address out;out.value.sin_family=AF_INET;
    out.value.sin_addr.s_addr=htonl(ip);out.value.sin_port=htons(port);return out;
}
struct Winsock {
    Winsock(){WSADATA data{};Check(WSAStartup(MAKEWORD(2,2),&data)==0,"r258 loopback Winsock startup");}
    ~Winsock(){WSACleanup();}
};

// All physical datagrams stay on loopback. The transport boundary supplies the logical remote
// IPv4s that a public host and its guest would see after the routers translate each socket.
inline join_flow::Datagram Deliver(ej::Udp& source,ej::Udp& destination,join_flow::Span bytes){
    Check(source.Send(Address(Loopback,destination.Port()),bytes),"r258 send local mapped datagram");
    std::array<std::uint8_t,2048> buffer{};sockaddr_in from{};
    const auto deadline=GetTickCount64()+2000;
    while(GetTickCount64()<deadline){
        const auto size=destination.ReceiveNow(from,buffer);
        if(size>=0){
            Check(Address(Loopback,source.Port()).Same(from)&&static_cast<std::size_t>(size)==bytes.size(),
                  "r258 observed independent local source mapping and complete datagram");
            return {buffer.begin(),buffer.begin()+size};
        }
        Sleep(1);
    }
    throw std::runtime_error("r258 mapped loopback receive timed out");
}

inline void CheckMenu(Endpoint& target){
    using namespace native_join;
    for(const auto text:{L"127.0.0.1",L"10.2.3.4",L"172.20.3.4",L"192.168.1.7",L"100.64.3.4",L"203.0.113.19"}){
        Endpoint parsed{};
        Check(address_entry::Parse(text,28771,parsed)&&parsed.JoinTarget()&&parsed.port==28771,"r258 local, VPN and public native menu");
    }
    for(const auto text:{L"",L"0.0.0.0",L"0.1.2.3",L"224.0.0.1",L"239.1.1.1",L"240.0.0.1",L"255.255.255.255",
                         L"256.1.2.3",L"host.invalid",L"::1",L"203.0.113.19:",L"203.0.113.19:0",L"203.0.113.19:65534"}){
        Endpoint parsed{HostIp,99};
        Check(!address_entry::Parse(text,28771,parsed)&&parsed==Endpoint{HostIp,99},"r258 invalid destination preserves prior value");
    }
    Check(!join_flow::ParseHost(L"203.0.113.19",28771,target),"r258 legacy private window retains its scope");
    Check(address_entry::Parse(L"203.0.113.19:45001",28771,target)&&target==Endpoint{HostIp,45001}&&
          target.ControlEndpoint()==Endpoint{HostIp,45003},"r258 typed external base selects control port");
    auto menu=std::make_unique<Shared>();
    menu->Apply(menu->flow.EnterAddress(true));
    Check(menu->ConfirmAddress(menu->flow.Attempt(),target,L"203.0.113.19:45001",1000)&&menu->destination==target&&
          menu->probePending&&menu->flow.State()==Stage::CheckingHost,"r258 submitted public address enters the native probe state");
}

inline join_flow::Bytes32 Pair(const Endpoint& target,ej::Udp& hostSocket,ej::Udp& guestSocket){
    using namespace native_join;
    constexpr auto now=1000ULL;
    const auto service=target.ControlEndpoint();
    const Endpoint guestSource{GuestIp,guestSocket.Port()};
    const auto query=ProbeWire({false,false,ActiveHandshakeBuild(),791});
    Availability seen{};
    Check(ReadProbe(Deliver(guestSocket,hostSocket,query),seen)&&!seen.reply,"r258 directed availability arrives");
    const auto reply=ProbeWire({true,true,ActiveHandshakeBuild(),seen.nonce});
    Check(query.size()==32&&reply.size()==query.size()&&ReadProbe(Deliver(hostSocket,guestSocket,reply),seen)&&
          seen.reply&&seen.available&&seen.nonce==791&&seen.build==ActiveHandshakeBuild(),"r258 bounded same-size availability response");
    join_flow::HostSession host(28771,ActiveHandshakeBuild(),join_flow::PeerScope::DirectUnicast);
    join_flow::HostSession legacy(28771,ActiveHandshakeBuild());
    host.UseOpenCode(true);host.Start(now);legacy.UseOpenCode(true);legacy.Start(now);
    join_flow::ClientSession guest(28771,ActiveHandshakeBuild());
    const auto hello=Deliver(guestSocket,hostSocket,guest.Start(now,service,join_flow::OpenCode));
    Check(!legacy.OnDatagram(now,guestSource,hello),"r258 legacy host cannot pair public sources");
    const auto challenge=host.OnDatagram(now,guestSource,hello);
    Check(challenge.has_value(),"r258 paired host challenges translated public control source");
    const auto offered=Deliver(hostSocket,guestSocket,*challenge);
    Check(!guest.OnDatagram(now,{service.ip,1},offered)&&!guest.OnDatagram(now,{service.ip+1,service.port},offered),
          "r258 guest refuses handshake away from the typed host service");
    const auto proof=guest.OnDatagram(now,service,offered);
    Check(proof.has_value(),"r258 typed service returns matching ephemeral challenge");
    const auto checked=Deliver(guestSocket,hostSocket,*proof);
    Check(!host.OnDatagram(now,{GuestIp,1},checked),"r258 proof cannot move control port");
    const auto accepted=host.OnDatagram(now,guestSource,checked);
    Check(accepted.has_value(),"r258 host accepted original endpoint proof");
    guest.OnDatagram(now,service,Deliver(hostSocket,guestSocket,*accepted));
    join_flow::Bytes32 hostKey{},guestKey{};
    Check(host.SessionKey(hostKey)&&guest.SessionKey(guestKey)&&hostKey==guestKey&&host.PeerEndpoint()==guestSource&&
          guest.PeerBridgePort()==28771&&target.port!=guest.PeerBridgePort(),"r258 shared key with different host internal and typed external bases");
    Control hostControl,guestControl;
    hostControl.Start(hostKey,false);guestControl.Start(guestKey,true);
    Presence state{};state.client=true;state.scene=Scene::Hub;state.look=111;
    const auto presence=Deliver(guestSocket,hostSocket,guestControl.Encode(ControlKind::State,state));
    ControlMessage packet{};
    Check(hostControl.Receive(presence,now+1,packet)&&packet.presence.look==state.look&&
          !hostControl.Receive(presence,now+2,packet),"r258 signed control presence and replay fence");
    return hostKey;
}

inline void ProveRunRoute(const join_flow::Bytes32& key,const Endpoint& host,std::uint16_t translated){
    ej::PairedRunAddress target,returnRoute;
    Check(target.Configure(host.ip,host.port,ej::Role::Join)&&target.Same(Address(host.ip,45002).value),
          "r258 guest pins host gameplay to the typed external port");
    Check(returnRoute.Configure(GuestIp,28771,ej::Role::Host)&&!returnRoute.Ready(),"r258 host sends no gameplay to the advertised guest port");
    ej::Signer auth(key);auto stale=key;stale[3]^=1;ej::Signer old(stale);
    ej::Session session(ej::Role::Host,101);
    ej::Message hello{};hello.role=ej::Role::Join;hello.sender=202;
    const auto mapped=Address(GuestIp,translated).value;
    Check(!returnRoute.Accept(mapped,old.Sign(hello),auth,session)&&
          !returnRoute.Accept(Address(GuestIp+1,translated).value,auth.Sign(hello),auth,session),"r258 previous key and foreign IP cannot pin gameplay");
    hello.type=ej::Type::Reply;
    Check(!returnRoute.Accept(mapped,auth.Sign(hello),auth,session),"r258 signed reply cannot pin gameplay");
    hello.type=ej::Type::Hello;hello.role=ej::Role::Host;
    Check(!returnRoute.Accept(mapped,auth.Sign(hello),auth,session),"r258 host reflection cannot pin gameplay");
    hello.role=ej::Role::Join;hello.receiver=700;
    Check(!returnRoute.Accept(mapped,auth.Sign(hello),auth,session)&&!returnRoute.Ready(),"r258 stale receiver cannot pin gameplay");
    hello.receiver=session.Boot();
    Check(returnRoute.Accept(mapped,auth.Sign(hello),auth,session)&&returnRoute.Same(mapped),"r258 guest Hello establishes independent gameplay return port");
    Check(!returnRoute.Accept(Address(GuestIp,1).value,auth.Sign(hello),auth,session)&&returnRoute.Same(mapped),
          "r258 valid delayed greeting cannot change the established port");
}

inline void Play(const join_flow::Bytes32& key,ej::Udp& hostSocket,ej::Udp& guestSocket){
    ej::Signer hostSigner(key),guestSigner(key);
    ej::PairedRunAddress hostPeer,guestPeer;
    Check(hostSocket.Port()>1&&hostSocket.Port()<65535&&
          guestPeer.Configure(Loopback,hostSocket.Port()-1u,ej::Role::Join)&&hostPeer.Configure(Loopback,28771,ej::Role::Host),"r258 isolated gameplay sockets");
    ej::Session host(ej::Role::Host,101),guest(ej::Role::Join,202);
    ej::HostRules offered{};offered.mode=1;offered.preset=4;offered.seed=701251;offered.runTemplate=6767;
    host.OfferRules(ej::RulesId(offered));
    bool receivedRules=false;
    auto takeRules=[&](const ej::HostRules& rules){Check(rules==offered,"r258 signed host rules arrive intact");receivedRules=true;};
    ej::BoardState board{};board.known=true;board.encounters=3;board.digest[0]=0x52;
    ej::JoinLatch latch;ej::NetCounters hostNet,guestNet;
    auto fresh=[&]{return board;};
    auto hostSend=[&](auto bytes){return hostSocket.Send(hostPeer,bytes);};
    auto guestSend=[&](auto bytes){return guestSocket.Send(guestPeer,bytes);};
    ej::Pump(hostSocket,hostSigner,hostPeer,host,nullptr,hostNet,1000,true,board,fresh,hostSend);
    Check(hostNet.sent==0&&hostNet.sendFailed==0&&!hostPeer.Ready(),"r258 no guessed host return traffic");
    bool started=false;
    const auto deadline=GetTickCount64()+2500;
    for(auto now=1010ULL;GetTickCount64()<deadline;now+=20){
        ej::Pump(guestSocket,guestSigner,guestPeer,guest,&latch,guestNet,now,true,board,fresh,guestSend,{},nullptr,takeRules);
        ej::Pump(hostSocket,hostSigner,hostPeer,host,nullptr,hostNet,now,true,board,fresh,hostSend,{},&offered);
        if(!started&&receivedRules&&guest.RulesCurrent()&&guest.PeerPresent(now)&&host.PeerPresent(now)){
            host.BeginStart(1,false,board,now);started=true;
        }
        if(started&&host.Record(0).verdict==ej::Verdict::Armed)break;
        Sleep(1);
    }
    Check(started&&host.Record(0).verdict==ej::Verdict::Armed&&latch.Now()==ej::Phase::Armed&&
          hostPeer.Same(Address(Loopback,guestSocket.Port()).value)&&hostNet.received>0&&guestNet.received>0,
          "r258 real bidirectional signed encounter start and guest acknowledgement through learned mapping");
}
inline void Run(){
    Winsock winsock;
    Endpoint host{};CheckMenu(host);
    ej::Udp hostControl(Address(Loopback,0)),guestControl(Address(Loopback,0));
    ej::Udp hostRun(Address(Loopback,0)),guestRun(Address(Loopback,0));
    Check(guestControl.Port()!=guestRun.Port(),"r258 guest gameplay has its own return mapping");
    const auto key=Pair(host,hostControl,guestControl);
    ProveRunRoute(key,host,guestRun.Port());
    // The selectable service needs room for base+2. Either ephemeral socket can play the host.
    if(hostRun.Port()==65535)Play(key,guestRun,hostRun);
    else Play(key,hostRun,guestRun);
    std::cout<<"PASS r258 directed public IPv4 pairing and independently mapped signed gameplay return\n";
}
}
