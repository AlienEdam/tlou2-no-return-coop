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
struct LookupStart {std::uint64_t generation{},at{};};
struct Resolver {
    std::atomic<LookupStart> started{};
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
    bool discovering_{},initialCheckDone_{},hostEnteredRun_{},hostEnded_{},menu_{};
    ingress::SourceRate setupRate_;
    Endpoint observedBy_{};
    void RefreshMapping(){
        const auto* update=discovery_.Refresh(observedBy_);
        if(!update||update->mapped==path.advertised)return;
        path.advertised=update->mapped;
        observedBy_=update->server;
        join_observation::Note(join_observation::Stun,"remapped",path.advertised.ip,path.advertised.port);
    }
public:
    Resolver dns;
    lobby::State lobby;
    std::condition_variable replyWake;
    bool replyPending{}; // Protected by the join mutex, like the path.
    void CheckMenuReply(){
        if(lobby.menuTag&&lobby.phase==lobby::Phase::Joining&&path.advertised.port){
            replyPending=true;
            replyWake.notify_one();
        }
    }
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
        replyPending=punchLogged=menu_=initialCheckDone_=false;observedBy_={};
        lobby.Stop();path.Clear();discovery_={};guestTicket=0;hostEnteredRun_=false;hostEnded_=false;discovering_=false;dnsGeneration_=0;retryStun_=0;diag={};
    }
    void Begin(bool guest,const Code& code,std::uint64_t ticket,std::uint64_t now,bool menu=false){
        networkActivity.Begin(); // Before DNS, discovery or any pre-pair probe.
        Clear();menu_=menu;Nonce capability=code.value;
        if(!guest&&!menu)join_flow::Random(capability.data(),capability.size());
        path.Begin(guest,capability,now);
        if(guest&&code.endpoint.port)path.Target(code.endpoint,now);
        guestTicket=ticket;
        dns.Request();dnsGeneration_=dns.generation.load();diag.reach="discovering";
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
    // A cancelled request may still be inside a lookup. Give this generation
    // its own DNS budget from pickup, then a separate first binding cycle.
    bool InitialCheckPending(std::uint64_t requestedAt,std::uint64_t now) const {
        if(path.advertised.port||initialCheckDone_||dns.unavailable)return false;
        if(discovering_)return now<discovery_.began||!discovery_.Finished(now);
        constexpr std::uint64_t pickupMs=7500,lookupMs=7500;
        const auto start=dns.started.load();
        const bool pickedUp=dnsGeneration_&&start.generation==dnsGeneration_&&
                            start.at>=requestedAt&&start.at<=requestedAt+pickupMs;
        const auto deadline=pickedUp?start.at+lookupMs:requestedAt+pickupMs;
        if(now<deadline)return true;
        // Allow a published batch to reach the network worker, also bounded
        // if that worker stalls before starting the probes.
        const auto batch=dns.result.load();
        return batch&&batch->generation==dnsGeneration_&&now<deadline+pickupMs;
    }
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
        auto result=[&](bool ok,int error){
            if(join_observation::attempt){
                const bool reply=standalone::nhp_wire::Classify(bytes)==standalone::nhp_wire::Kind::Punch&&bytes[5]!=1;
                join_observation::Note(stun::Marker(bytes)?join_observation::Stun:join_observation::Punch,
                    reply?"reply":"send",to.ip,to.port,unsigned(bytes.size()),error);
            }
            return ok;
        };
        if(socket==INVALID_SOCKET||!stun::Public(to))return result(false,WSAEDESTADDRREQ);
        sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(to.port);a.sin_addr.s_addr=htonl(to.ip);
        const bool sent=sendto(socket,reinterpret_cast<const char*>(bytes.data()),static_cast<int>(bytes.size()),0,
            reinterpret_cast<const sockaddr*>(&a),sizeof(a))==static_cast<int>(bytes.size());
        return result(sent,sent?0:WSAGetLastError());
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
        if(path.paired||path.setupPinned){discovering_=false;diag.reach="authenticated direct";return;}
        if(menu_&&path.guest&&path.peer.port){discovering_=false;diag.reach="peer reachable";return;}
        if(dns.unavailable){diag.reach="STUN unavailable";return;}
        if(menu_||!path.peer.port||!path.advertised.port){
            const auto res=dns.result.load();
            if(res&&res->generation==dnsGeneration_&&(!retryStun_||now>=retryStun_)){
                if(menu_)join_observation::Note(join_observation::Stun,path.advertised.port?"keepalive":"discovery");
                discovery_.Begin(res->endpoints,now);discovering_=true;retryStun_=now+15000;
            }
        }
        if(discovering_){
            discovery_.Tick(now,send);
            if(discovery_.Finished(now)){
                discovering_=false;
                initialCheckDone_=true;
                if(menu_&&discovery_.Count()==1)RefreshMapping();
                if(!discovery_.First().port&&!path.peer.port){
                    if(menu_)join_observation::Note(join_observation::Stun,"timeout");
                    if(!path.advertised.port)diag.reach="STUN unavailable";
                    dns.Request();dnsGeneration_=dns.generation.load();
                }
            }
        }
        if(path.peer.port)diag.reach="peer reachable";
        else if(path.advertised.port)diag.reach=path.candidate.port?"punching":"waiting for guest";
    }
    // Called only for STUN or fixed-size punch markers, before the game's usual source gate.
    void Observe(Endpoint from,Span wire,std::uint64_t now,join_observation::SetupTraffic* traffic=nullptr){
        if(!path.active||(Hosting()&&!path.paired&&!Admits(now)))
            return join_observation::Drop(join_observation::Punch,"drop_inactive",from.ip,from.port);
        if(stun::Marker(wire)){
            if(!path.setupPinned&&discovering_&&discovery_.Observe(from,wire,now)){
                if(traffic)++traffic->stunResponses;
                Endpoint observed{};
                for(const auto& p:discovery_.probes)if(p.server==from&&p.mapped.port){observed=p.mapped;break;}
                if(!menu_)path.advertised=discovery_.First();
                else{
                    if(!path.advertised.port){
                        path.advertised=observed;observedBy_=from;
                        CheckMenuReply();
                    }
                    else if(observed!=path.advertised)
                        join_observation::Note(join_observation::Stun,"different_endpoint",observed.ip,observed.port);
                    if(discovery_.Count()>=2)RefreshMapping();
                }
                diag.observers=discovery_.Count();diag.mapping=discovery_.Mapping();
                diag.upstream=discovery_.Upstream(internet::Current().routerWan);
                if(join_observation::attempt)join_observation::Note(join_observation::Stun,"observed",
                    observed.ip,observed.port,diag.observers);
            }else join_observation::Drop(join_observation::Stun,"drop_stun_response",from.ip,from.port);
        }else if(setupRate_.Allow(from.ip,now,from==path.peer)){
            path.Receive(from,wire,now,[this,traffic](Endpoint to,Span data){
                const bool ok=Send(to,data);
                if(traffic)++(ok?traffic->punchReplies:traffic->punchReplyFailures);
                return ok;
            },traffic);
        }else join_observation::Drop(join_observation::Punch,"drop_rate",from.ip,from.port);
    }
    std::string LocalCode() const {
        if(!path.active||!path.advertised.port||path.paired)return {};
        return Code{path.guest,path.advertised,path.guest?ReplyTag(path.secret,path.advertised):path.secret}.Text();
    }
};
inline Service service;
}
