#pragma once
#include "lobby.hpp"
#include "network_activity.hpp"
#include "direct_path.hpp"
#include "source_rate.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>

namespace native_join::direct {
// The socket and all path state belong to the existing network worker. UI changes
// are serialized with the existing join mutex. Only DNS runs on the resolver.
struct Resolution {std::uint64_t generation{};std::array<Endpoint,3> endpoints{};};
struct Resolver {
    std::atomic<std::uint64_t> generation{};
    std::atomic<bool> unavailable{};
    std::atomic<std::shared_ptr<const Resolution>> result{};
    std::condition_variable_any wake;
    std::mutex mutex;
    void Request(){std::lock_guard guard(mutex);++generation;wake.notify_all();}
    void Run(std::stop_token stop);
};
struct Diagnostics {
    const char* mapping="unknown";
    const char* upstream="unknown";
    const char* reach="untested";
    unsigned observers{};
    std::string Json() const {
        return std::string("{\"mapping\":\"")+mapping+"\",\"upstream\":\""+upstream+"\",\"peer\":\""+reach+
               "\",\"stunObservers\":"+std::to_string(observers)+"}";
    }
    std::string UI() const {
        const std::string_view u=upstream,m=mapping;
        const auto router=u=="shared_carrier_range"?"Router WAN in carrier shared range.":
            u=="private_router_wan"?"Private router WAN. Upstream NAT likely.":
            u=="router_stun_ip_mismatch"?"Router and STUN IPs differ. Check upstream NAT.":
            u=="router_stun_ip_agree"?"Router and STUN IPs agree.":"Upstream NAT untested.";
        const auto behavior=m=="endpoint_independent_observed"?"Same endpoint at two STUN servers.":
            m=="destination_dependent_observed"?"Endpoint changes by destination.":"Mapping behavior unknown.";
        return std::string(router)+"<br>"+behavior+"<br>Peer path "+reach+".";
    }
};
class Service {
    stun::Discovery discovery_;
    std::uint64_t dnsGeneration_{},retryStun_{};
    bool discovering_{},hostEnteredRun_{},hostEnded_{};
    ingress::SourceRate setupRate_;
public:
    Resolver dns;
    lobby::State lobby;
    Path path;
    Diagnostics diag;
    std::uint64_t guestTicket{};
    SOCKET socket=INVALID_SOCKET; // Borrowed game socket. Never opened or closed here.
    bool punchLogged{};
    void TracePair(Endpoint endpoint,std::uint64_t now){
        if(path.guest&&lobby.Automatic())lobby::trace::Record(lobby.Trace(),now,"paired");
        else if(!path.guest&&lobby.phase==lobby::Phase::Ready){
            auto* route=path.Find(endpoint);
            lobby::trace::Record(lobby.Trace(),now,"paired",route&&route->shortReply?"ok":"invite_format_unknown",
                                 0,route?route->shortAttempt:0);
        }
    }
    void Clear(){
        punchLogged=false;
        lobby.Stop();path.Clear();discovery_={};guestTicket=0;hostEnteredRun_=false;hostEnded_=false;discovering_=false;dnsGeneration_=0;retryStun_=0;diag={};
    }
    void Begin(bool guest,const Code& code,std::uint64_t ticket,std::uint64_t now){
        networkActivity.Begin(); // Before DNS, discovery or any pre-pair probe.
        Clear();Nonce capability=code.value;
        if(!guest)join_flow::Random(capability.data(),capability.size());
        path.Begin(guest,capability,now);
        if(guest)path.Target(code.endpoint,now);
        guestTicket=ticket;dns.Request();dnsGeneration_=dns.generation.load();diag.reach="discovering";
    }
    void Lookup(join_flow::Code code,std::uint64_t ticket,std::uint64_t now){
        Clear();lobby.Lookup(code,ticket,now);
    }
    void Found(const Code& offer,std::uint64_t now){
        const auto lookup=lobby;
        Begin(true,offer,lookup.ticket,now);
        lobby=lookup;lobby.phase=lobby::Phase::Joining;lobby.deadline=now+90000;
    }
    bool Hosting() const {return path.active&&!path.guest;}
    bool Admits(std::uint64_t now) const {
        return Hosting()&&!hostEnded_&&!path.paired&&!lobby.Expired(now);
    }
    void Revoke(){
        if(!Hosting()||hostEnded_)return;
        if(!path.paired&&lobby.phase!=lobby::Phase::Off)
            lobby::trace::Record(lobby.Trace(),GetTickCount64(),"invite","revoked");
        if(path.paired){hostEnded_=true;lobby.Stop();}
        else Clear();
    }
    bool HostEnteredRun() const {return hostEnteredRun_;}
    void HostScene(bool inRun,bool returnedToMenu){
        if(!Hosting())return;
        if(hostEnteredRun_&&returnedToMenu){
            Revoke();
        }
        else if(inRun)hostEnteredRun_=true;
    }
    bool HideoutReply(bool inHideout,bool canHost,std::wstring_view clipboard,std::uint64_t now){
        if(!inHideout||!canHost||!Admits(now))return false;
        const auto code=Code::Read(clipboard);
        return code&&path.Answer(*code,now);
    }
    // Record even a pair that ends entirely between two lobby worker passes.
    void PairedHost(std::uint64_t now){
        if(!Hosting())return;
        ++lobby.pairEpoch;
        if(!path.paired)path.Listen(now);
    }
    void EndConnection(bool localExit,std::uint64_t now){
        if(!Hosting()||localExit||hostEnded_)Clear();
        else if(path.paired){
            if(lobby.Expired(now))Clear();
            else path.Listen(now);
        }
    }
    bool Send(Endpoint to,Span bytes) const {
        if(socket==INVALID_SOCKET||!stun::Public(to))return false;
        sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(to.port);a.sin_addr.s_addr=htonl(to.ip);
        return sendto(socket,reinterpret_cast<const char*>(bytes.data()),static_cast<int>(bytes.size()),0,
            reinterpret_cast<const sockaddr*>(&a),sizeof(a))==static_cast<int>(bytes.size());
    }
    void Tick(std::uint64_t now){
        if(Hosting()&&!path.paired&&!Admits(now))Clear();
        if(!path.active)return;
        // The IGD can finish after STUN or report a private WAN even if all probes time out.
        if(const auto router=internet::published.load();router&&(discovery_.First().port||internet::ProviderShared(router->routerWan)))
            diag.upstream=discovery_.Upstream(router->routerWan);
        const auto send=[this,now](Endpoint to,Span d){
            const bool sent=Send(to,d);
            if(!path.paired){
                auto* route=path.guest?nullptr:path.Find(to);
                if((path.guest&&lobby.Automatic()&&!punchLogged)||(route&&route->shortReply&&!route->punchLogged)){
                    lobby::trace::Record(lobby.Trace(),now,"punching",sent?"ok":"send_failed",0,route?route->shortAttempt:0);
                    (route?route->punchLogged:punchLogged)=true;
                }
            }
            return sent;
        };
        if(!path.guest&&!path.paired)for(const auto& route:path.routes)
            if(route.shortReply&&now>=route.until)lobby::trace::Record(lobby.Trace(),now,"punching","route_expired",0,route.shortAttempt);
        path.Tick(now,send);
        if(!path.active){if(lobby.Automatic())lobby::trace::Record(lobby.Trace(),now,"punching","timeout");diag.reach="expired";return;}
        if(path.paired){discovering_=false;diag.reach="authenticated direct";return;}
        if(dns.unavailable){diag.reach="STUN unavailable";return;}
        if(!path.peer.port||!path.advertised.port){
            const auto res=dns.result.load();
            if(res&&res->generation==dnsGeneration_&&(!retryStun_||now>=retryStun_)){
                discovery_.Begin(res->endpoints,now);discovering_=true;retryStun_=now+15000;
            }
        }
        if(discovering_){
            discovery_.Tick(now,send);
            if(discovery_.Finished(now)){
                discovering_=false;
                if(!discovery_.First().port&&!path.peer.port){
                    if(!path.advertised.port)diag.reach="STUN unavailable";
                    dns.Request();dnsGeneration_=dns.generation.load();
                }
            }
        }
        if(path.peer.port)diag.reach="peer reachable";
        else if(path.advertised.port)diag.reach=path.candidate.port?"punching":"waiting for guest";
    }
    // Called only for STUN or fixed-size punch markers, before the game's usual source gate.
    void Observe(Endpoint from,Span wire,std::uint64_t now){
        if(!path.active||(Hosting()&&!path.paired&&!Admits(now)))return;
        if(stun::Marker(wire)){
            if(discovering_&&discovery_.Observe(from,wire,now)){
                path.advertised=discovery_.First();diag.observers=discovery_.Count();diag.mapping=discovery_.Mapping();
                diag.upstream=discovery_.Upstream(internet::Current().routerWan);
            }
        }else if(setupRate_.Allow(from.ip,now,from==path.peer)){
            path.Receive(from,wire,now,[this](Endpoint to,Span data){return Send(to,data);});
        }
    }
    std::string LocalCode() const {
        if(!path.active||!path.advertised.port||path.paired)return {};
        return Code{path.guest,path.advertised,path.guest?ReplyTag(path.secret,path.advertised):path.secret}.Text();
    }
};
inline Service service;
}
