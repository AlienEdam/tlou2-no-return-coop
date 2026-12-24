#pragma once
#include "public_join.hpp"
#include "../src/lib/join-run/lobby_worker.hpp"

namespace invite_join_tests {
using namespace native_join;
using r258_public_join_tests::Address;
using r258_public_join_tests::Loopback;
using r258_public_join_tests::Check;
using r258_public_join_tests::Winsock;
using T=encounter_join::RunSocketTrace;
namespace ej=encounter_join;

inline void EarlyRead(const join_flow::Bytes32& key){
    ej::Udp host(Address(Loopback,0)),guest(Address(Loopback,0)),late(Address(Loopback,0));
    host.DirectFilterForSocket(FilterDirect);
    ej::PairedRunAddress peer;
    Check(peer.Configure(Loopback,28771,ej::Role::Host),"host starts with no run port");
    host.Ingress(&peer);host.trace.Select(7,true);
    const auto target=Address(Loopback,host.Port());
    const auto readable=host.ReadEvent();
    ej::Signer signer(key);
    ej::Session session(ej::Role::Host,101);
    ej::Message hello{};hello.role=ej::Role::Join;hello.sender=202;
    auto wake=[&](ej::Udp& socket,auto wire){
        Check(socket.Send(target,wire)&&WaitForSingleObject(readable,2000)==WAIT_OBJECT_0,"early socket wake");
    };
    // Reproduce the old idle callback with a valid first packet. It returns
    // handled before the signer can run because the expected port is zero.
    wake(guest,signer.Sign(hello));
    Check(host.DrainFast([&](auto,const sockaddr_in& from){return !peer.Same(from);})==1&&
          !host.KeptCount()&&!peer.Ready(),"old wait discarded an authenticated Hello");
    host.trace.Select(8,true);
    unsigned fast{};
    auto drain=[&](ej::Udp& socket,auto wire){
        wake(socket,wire);
        host.DrainPaired(peer,[&](auto,const sockaddr_in&){++fast;return true;});
    };
    auto bad=signer.Sign(hello);bad.back()^=1;
    drain(late,bad);
    auto other=hello;other.receiver=12;drain(late,signer.Sign(other));
    other=hello;other.role=ej::Role::Host;drain(late,signer.Sign(other));
    other=hello;other.type=ej::Type::Reply;drain(late,signer.Sign(other));
    drain(guest,signer.Sign(hello));
    Check(host.KeptCount()==5&&!peer.Ready()&&!fast,"wait preserves candidates without pinning");
    ej::HostRules offer{};offer.mode=1;offer.preset=4;offer.seed=701251;offer.runTemplate=6767;
    session.OfferRules(ej::RulesId(offer));
    ej::NetCounters counts;ej::BoardState board{};
    auto fresh=[&]{return board;};
    auto pump=[&]{ej::Pump(host,signer,peer,session,nullptr,counts,1000,true,board,fresh,
        [&](auto wire){return host.Send(peer,wire);},{},&offer);};
    pump();
    Check(peer.Same(Address(Loopback,guest.Port()).value)&&session.PeerBoot()==202,"only signed guest pinned");
    host.Ingress(&peer);
    drain(late,signer.Sign(hello));pump();
    ej::Session client(ej::Role::Join,202);ej::NetCounters received;
    bool got=false;
    const auto end=GetTickCount64()+2000;
    do{
        ej::Pump(guest,signer,target,client,nullptr,received,1010,true,board,fresh,
            [&](auto wire){return guest.Send(target,wire);},{},nullptr,[&](const auto& rules){got=rules==offer;});
        if(!got)Sleep(1);
    }while(!got&&GetTickCount64()<end);
    const auto& window=host.trace.Current();
    const auto& h=window.rows[T::Hello];
    Check(got&&client.RulesCurrent()&&client.PeerBoot()==101&&window.learnedPort==1&&window.queuedForProof==5&&
          h.received==5&&h.accepted==1&&h.rejected==4&&h.reasons[T::Mac]==1&&h.reasons[T::Receiver]==1&&
          h.reasons[T::RoleMismatch]==1&&h.reasons[T::Port]==1&&window.rows[T::Reply].reasons[T::NeedHello]==1&&
          window.rows[T::Rules].sent==1&&guest.trace.Current().rows[T::Rules].accepted==1,"run trace and rules");
    // Isolate this pending Hello from the replies already queued by Pump.
    ej::Udp pending(Address(Loopback,0));
    pending.SelectIngress(&peer,8,true);
    const auto pendingEvent=pending.ReadEvent();
    Check(guest.Send(Address(Loopback,pending.Port()),signer.Sign(hello))&&
          WaitForSingleObject(pendingEvent,2000)==WAIT_OBJECT_0,"pending Hello arrived");
    pending.DrainPaired(peer,[](auto,const sockaddr_in&){return false;});
    Check(pending.KeptCount()==1,"one pending before reset");
    const auto& prior=pending.trace.Current().rows[T::Hello];
    pending.SelectIngress(nullptr,9,false);
    host.SelectIngress(nullptr,9,false);
    Check(!pending.KeptCount()&&prior.received==1&&prior.rejected==1&&prior.reasons[T::PairReset]==1,
          "queued Hello charged to original window on Leave");
    std::puts("PASS r588 pending Hello reset attributed before epoch change");
    std::ostringstream text;host.trace.Write(text);
    Check(text.str().find("\"epoch\":8")!=std::string::npos&&text.str().find("127.0.0.1")==std::string::npos,"private trace survives reset");
    std::cout<<"runSocket "<<text.str()<<"\n";
    std::cout<<"PASS r582 early Hello drop reproduced, deferred port proof, signed rules and rejection counters\n";
}

inline void Run(){
    Winsock winsock;
    join_flow::Bytes32 key{};key[4]=7;EarlyRead(key);
    Check(internet::InviteAddress(0xc0a82b09)=="Local IP: 192.168.43.9"&&
          internet::InviteAddress(0x0a010203)=="Local IP: 10.1.2.3"&&
          internet::InviteAddress(0xac1f0001)=="Local IP: 172.31.0.1"&&
          internet::InviteAddress(0x64400001).empty()&&internet::InviteAddress(0x08080808).empty()&&
          internet::InviteAddress(0).empty()&&internet::InviteAddress(Loopback).empty(),"only private LAN addresses shown");
    internet::RequestAddress();
    internet::RefreshAddress([]{return 0xc0a80102u;});
    Check(internet::localAddress==0xc0a80102u,"new adapter shown");
    internet::RequestAddress();
    Check(!internet::localAddress,"opening INVITE drops stale hint immediately");
    internet::RefreshAddress([]{return 0u;});
    Check(!internet::localAddress,"failed lookup clears stale hint");
    for(auto failure:{Failure::LobbyUnavailable,Failure::NoOffer,Failure::LobbyTimeout})
        Check(std::string_view(FailureText(failure)).find("Same network? Join with the host's local IP")!=std::string_view::npos,"guest LAN hint");
    std::puts("PASS r582 same-network guest hint and private host IP");
}

// Dedicated process because this exercises the production singleton and exported pairing.
inline void LiveControl(){
    Winsock winsock;
    ej::Udp guest(Address(Loopback,0));
    join_flow::WindowConfig cfg;cfg.window=true;cfg.codeOff=true;cfg.bindIp=Loopback;
    {ej::Udp available(Address(Loopback,0));cfg.bridgePort=static_cast<std::uint16_t>(available.Port()-2);}
    Check(network.Start(cfg),"loopback control listener");
    const join_flow::Endpoint target{Loopback,static_cast<std::uint16_t>(cfg.bridgePort+2)};
    const auto now=GetTickCount64();
    shared.ready=true;shared.local.scene=Scene::Hub;shared.local.canJoin=true;
    auto& svc=direct::service;
    auto open=[&]{
        svc.Begin(false,{},0,now);svc.lobby.Host(now);svc.lobby.phase=lobby::Phase::Ready;
        svc.path.advertised={0xcb007113,45001};
        Check(network.WantsDirectSocket(),"published invite arms run wait");
    };
    open();
    const auto replaced=svc.lobby;
    const join_flow::Endpoint candidate{0xc6336417,45002};
    direct::Code old{true,candidate,direct::ReplyTag(svc.path.secret,candidate)};
    open();
    Check(!lobby::Current(replaced,svc,shared,now)&&!svc.path.Answer(old,now),"replaced offer refused");
    const auto job=svc.lobby;
    direct::Code pending{true,candidate,direct::ReplyTag(svc.path.secret,candidate)};
    Check(svc.path.Answer(pending,now),"current invite reply");
    network.Before(now);
    join_flow::ClientSession client(28771,ActiveHandshakeBuild());
    auto exchange=[&](const auto& wire){
        Check(guest.Send(Address(target.ip,target.port),wire),"loopback join request");
        const auto end=GetTickCount64()+2000;
        do{
            network.Before(GetTickCount64());
            std::array<std::uint8_t,2048> data{};sockaddr_in from{};
            const int n=guest.ReceiveNow(from,data);
            if(n>0&&Address(target.ip,target.port).Same(from)&&join_flow::Decode(join_flow::Span(data.data(),n)))
                return join_flow::Datagram(data.begin(),data.begin()+n);
            Sleep(1);
        }while(GetTickCount64()<end);
        throw std::runtime_error("no control handshake response");
    };
    const auto challenge=exchange(client.Start(now,target,join_flow::OpenCode));
    const auto proof=client.OnDatagram(GetTickCount64(),target,challenge);
    Check(proof&&svc.Hosting()&&!shared.flow.Paired(),"challenge alone cannot win");
    const auto accept=exchange(*proof);
    Check(exchange(*proof)==accept,"lost Accept retransmits on winning path");
    client.OnDatagram(GetTickCount64(),target,accept);
    join_flow::Bytes32 key{};join_flow::PairingView view;
    Check(client.SessionKey(key)&&join_flow::ReadPairing(&NoReturnJoinPairing,view)&&view.paired&&view.key==key&&
          view.peerIp==Loopback&&shared.flow.Paired()&&!network.WantsDirectSocket()&&!network.DirectPeer().port&&
          !svc.path.active&&svc.path.routes.empty()&&svc.lobby.phase==lobby::Phase::Off&&
          !lobby::Current(job,svc,shared,now)&&!svc.path.Answer(pending,now),"LAN proof closes competing invite");
    EarlyRead(key);
    // Stop on the network worker while the paired control socket is still live.
    Control receiver;receiver.Start(key,true);
    Check(network.LeaveOnShutdown(),"orderly host departure sent");
    bool left=false;
    const auto deadline=GetTickCount64()+2000;
    while(!left&&GetTickCount64()<deadline){
        std::array<std::uint8_t,2048> bytes{};sockaddr_in from{};
        const int size=guest.ReceiveNow(from,bytes);
        if(size<0){Sleep(1);continue;}
        ControlMessage message;
        if(Address(target.ip,target.port).Same(from)&&
           receiver.Receive(join_flow::Span(bytes.data(),size),GetTickCount64(),message))
            left=message.kind==ControlKind::Leave;
    }
    Check(left,"authenticated Leave received on orderly host shutdown");
    std::puts("PASS r808 orderly host shutdown sends signed Leave over the live control socket");
    shared.Cancel();network.Before(GetTickCount64());
    Check(!svc.Hosting()&&!lobby::Current(job,svc,shared,now)&&!svc.path.Answer(pending,now),"late reply cannot revive after Leave");
    std::puts("PASS r582 open invite and authenticated LAN join, lost Accept, stale and replaced invites");
}
}
