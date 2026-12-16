#pragma once
#include "../src/lib/join-run/lobby_worker.hpp"
#include "public_join.hpp"
#include "../src/lib/join-run/lobby_request.hpp"
#include <map>

namespace rendezvous_tests {
using namespace native_join;
using join_flow::Endpoint;
using r258_public_join_tests::Check;
struct Fake {
    bool online[2]{true,true};
    bool cache=true;
    std::map<std::string,std::string> topics[2];
    unsigned reads{},posts{};
    bool Get(unsigned i,const std::string& topic,std::string& output){
        ++reads;
        if(!online[i])return false;
        output=topics[i][topic];return true;
    }
    bool Post(unsigned i,const std::string& topic,const std::string& body){
        ++posts;
        if(!online[i])return false;
        Check(topic.size()==64&&body.size()==240&&body.find("DH1-")==body.npos&&body.find("DR1-")==body.npos,
              "hashed topic and encrypted envelope");
        if(cache)topics[i][topic]+=body+"\n";return true;
    }
};
template<class Bus>
inline lobby::Result Pump(lobby::Exchange& protocol,Bus& bus,direct::Service& svc,Shared& session,std::uint64_t now){
    const auto job=svc.lobby;
    Check(lobby::Current(job,svc,session,now),"job eligible for worker");
    auto result=protocol.Step(bus,job,svc.LocalCode(),now,100000+now/1000);
    lobby::Apply(job,result,svc,session,now);
    return result;
}
inline void ExchangeCodes(direct::Service& host,direct::Service& guest,Endpoint hostEp,Endpoint guestEp,bool repeat=false){
    auto hostMenu=std::make_unique<Shared>();
    Fake bus;bus.online[0]=!repeat;
    host.Begin(false,{},0,10);host.path.advertised=hostEp;host.lobby.Host(10);
    const auto code=host.lobby.code;
    lobby::Exchange server(code);
    Pump(server,bus,host,*hostMenu,10);
    const auto shown=host.lobby.Display(host.LocalCode());
    Check(shown==join_flow::ShowCode(code)&&shown.size()==11,"short invite with one or both providers");
    for(unsigned attempt=0;attempt<(repeat?2u:1u);++attempt){
        const std::uint64_t start=100+attempt*18000;
        auto guestMenu=std::make_unique<Shared>();
        guestMenu->Apply(guestMenu->flow.EnterAddress(true));
        const auto ticket=guestMenu->flow.Attempt();
        address_entry::Attempt input;input.ticket=ticket;input.port=28775;
        Check(input.Accept(ticket,std::wstring(shown.begin(),shown.end()))&&input.lobbyCode==code,"JOIN RUN accepts typed code");
        guest.Lookup(*input.lobbyCode,ticket,start);
        lobby::Exchange client(code);
        Check(!Pump(client,bus,guest,*guestMenu,start).remote,"old offer cannot answer a fresh challenge");
        Pump(server,bus,host,*hostMenu,start+2000);
        const auto offer=Pump(client,bus,guest,*guestMenu,start+3000);
        Check(offer.remote&&guest.path.candidate==hostEp&&guest.lobby.Automatic()&&guestMenu->probePending&&
              guestMenu->lastJoinAddress.empty(),"DH1 starts direct join without saving the code");
        guest.path.advertised=guestEp;
        Pump(client,bus,guest,*guestMenu,start+3200);
        const auto reply=Pump(server,bus,host,*hostMenu,start+4000);
        Check(reply.remote&&host.path.candidate==guestEp,"DR1 delivered automatically");
        const auto before=bus.posts;
        Check(!Pump(server,bus,host,*hostMenu,start+10000).remote&&before==bus.posts,"replayed requests and answers inert");
        if(repeat&&attempt==0){
            host.path.Bind({},start+10001);
            Check(!lobby::Current(host.lobby,host,*hostMenu,start+10002),"no service traffic while paired");
            server.Suspend();
            host.EndConnection(false,start+10003);
            Check(host.lobby.Display(host.LocalCode())==shown,"same code after guest leaves");
        }
    }
}
// A and B share storage but have different reachability from each seat.
struct Route {
    Fake& bus;
    bool canUseA;
    bool failB{},silent{};
    std::string lost;
    unsigned retries{};
    Route(Fake& store,bool useA):bus(store),canUseA(useA){}
    bool Get(unsigned i,const std::string& topic,std::string& output){
        return (i||canUseA)&&bus.Get(i,topic,output);
    }
    bool Post(unsigned i,const std::string& topic,const std::string& body){
        if(!i&&!canUseA)return false;
        if(i&&failB){failB=false;lost=body;return silent;}
        if(i&&!lost.empty()&&body==lost)++retries;
        return bus.Post(i,topic,body);
    }
};

inline std::uint64_t RecoverLeg(direct::Service& host,direct::Service& guest,Endpoint hostEp,Endpoint guestEp,unsigned fault){
    const unsigned leg=(fault-1)%3;
    Fake bus;
    Route hostRoute(bus,leg==1),guestRoute(bus,leg!=1);
    hostRoute.silent=guestRoute.silent=fault>3;
    auto h=std::make_unique<Shared>(),g=std::make_unique<Shared>();
    host.Begin(false,{},0,10);host.path.advertised=hostEp;host.lobby.Host(10);
    lobby::Exchange server(host.lobby.code),client(host.lobby.code);
    Pump(server,hostRoute,host,*h,10);
    g->Apply(g->flow.EnterAddress(true));
    guest.Lookup(host.lobby.code,g->flow.Attempt(),100);
    guestRoute.failB=leg==0;
    hostRoute.failB=leg==1;
    for(std::uint64_t now=100;now<35000;now+=250){
        if(Pump(client,guestRoute,guest,*g,now).remote){
            guest.path.advertised=guestEp;
            guestRoute.failB=leg==2;
        }
        if(Pump(server,hostRoute,host,*h,now).remote){
            const auto& failed=leg==1?hostRoute:guestRoute;
            Check(failed.retries==1&&host.path.candidate==guestEp&&guest.path.candidate==hostEp,
                  "identical authenticated post recovered on only shared provider");
            return now;
        }
    }
    throw std::runtime_error("asymmetric exchange did not recover");
}

inline void OutageAndReorder(Endpoint hostEp,Endpoint guestEp){
    direct::Service host,guest;
    auto h=std::make_unique<Shared>(),g=std::make_unique<Shared>();
    Fake bus;
    host.Begin(false,{},0,1);host.path.advertised=hostEp;host.lobby.Host(1);
    const auto original=host.lobby.code;
    lobby::Exchange server(original);
    Pump(server,bus,host,*h,1);
    Check(host.lobby.Display(host.LocalCode(),true)==host.LocalCode(),"full DH1 available while short code works");
    bus.online[0]=bus.online[1]=false;
    Pump(server,bus,host,*h,1100);
    const auto reads=bus.reads;
    bus.online[0]=bus.online[1]=true; // Back one second after the outage.
    for(auto now:{2100u,6600u,12100u})Pump(server,bus,host,*h,now);
    Check(bus.reads==reads&&!host.lobby.degraded&&host.lobby.phase==lobby::Phase::Ready,
          "skipped rounds do not retire the code");
    Pump(server,bus,host,*h,17600);
    Check(bus.reads>reads&&host.lobby.code==original,"polls resume with the original code");
    bus.online[0]=bus.online[1]=false;
    Pump(server,bus,host,*h,23100);Pump(server,bus,host,*h,39600);
    Check(host.lobby.notifyHost&&host.lobby.Display(host.LocalCode())==host.LocalCode(),"continued outage exposes full fallback");
    bus.online[0]=bus.online[1]=true;
    Pump(server,bus,host,*h,56100);
    Check(!host.lobby.degraded&&host.lobby.Display(host.LocalCode())==join_flow::ShowCode(original),"issued code recovers");
    host.path.Bind({},57000);server.Suspend();host.EndConnection(false,58000);

    // A was cancelled without reaching the host. Deliver A after B's offer.
    Fake delayed;
    lobby::Exchange cancelled(original),fresh(original);
    g->Apply(g->flow.EnterAddress(true));guest.Lookup(original,g->flow.Attempt(),59000);
    Pump(cancelled,delayed,guest,*g,59000);
    Check(lobby::CancelJoin(guest,*g),"cancel during lookup");
    g=std::make_unique<Shared>();g->Apply(g->flow.EnterAddress(true));
    guest.Lookup(original,g->flow.Attempt(),60000);
    Pump(fresh,bus,guest,*g,60000);Pump(server,bus,host,*h,62000);
    Check(Pump(fresh,bus,guest,*g,64000).remote.has_value(),"rejoin uses original code");
    for(auto& [topic,body]:delayed.topics[0])bus.topics[0][topic]+=body;
    Pump(server,bus,host,*h,65000);
    guest.path.advertised=guestEp;
    Pump(fresh,bus,guest,*g,65500);
    Check(Pump(server,bus,host,*h,66500).remote.has_value(),"late A did not displace B");
    Check(!Pump(server,bus,host,*h,72500).remote,"B consumed once");
    std::puts("PASS issued code survives outages and rejoin, delayed request cannot displace a fresh reply");
}

inline void AdmissionDeadline(Endpoint hostEp,Endpoint guestEp){
    for(unsigned scenario=0;scenario<4;++scenario){
        direct::Service svc;
        svc.Begin(false,{},0,1);svc.lobby.Host(1);svc.lobby.phase=lobby::Phase::Ready;
        const auto expires=svc.lobby.deadline;
        if(scenario==3)svc.lobby.Fallback();
        join_flow::HostSession host(28775,ActiveHandshakeBuild(),join_flow::PeerScope::DirectUnicast);
        join_flow::ClientSession guest(28775,ActiveHandshakeBuild());
        host.UseOpenCode(true);host.Start(expires-500);
        const auto hello=guest.Start(expires-400,hostEp,join_flow::OpenCode);
        const auto challenge=host.OnDatagram(expires-300,guestEp,hello);
        Check(bool(challenge),"pending guest challenge");
        const auto proof=guest.OnDatagram(expires-200,hostEp,*challenge);
        Check(bool(proof),"pending final guest proof");
        // No UI frame or native pop occurs between this event and admission.
        if(scenario==2)svc.Revoke();
        const auto at=scenario==0||scenario==2?expires-1:expires;
        if(svc.Admits(at)){
            Check(bool(host.OnDatagram(at,guestEp,*proof)),"final response");
            join_flow::Bytes32 key{};
            Check(host.SessionKey(key),"completed key");
            svc.path.Bind(svc.path.AppKey(key),at);
        }
        Check(svc.path.paired==(scenario==0||scenario==3),"expiry and cancellation precede late UDP admission");
        svc.Tick(expires+1);
        if(scenario==0){
            Check(svc.path.paired,"existing pair survives expiry");
            svc.EndConnection(false,expires+2);
            Check(!svc.Hosting(),"expired pair never reopens");
        }
        if(scenario==3){
            svc.EndConnection(false,expires+2);
            Check(svc.Admits(expires+3),"fallback DH1 retains hosting lifetime");
        }
    }
    std::puts("PASS cancel and expiry fence the final proof before UI pop and preserve paired and fallback lifetimes");
}

inline void MenuChecks(Endpoint hostEp){
    for(unsigned failure=0;failure<2;++failure){
        direct::Service svc;
        auto session=std::make_unique<Shared>();
        const auto opened=lobby::OpenInvite(svc,*session,100,[&]{
            if(!failure)throw join_flow::CryptoError("direct random");
            svc.Begin(false,{},0,100);
        },[]{throw join_flow::CryptoError("short random");});
        Check(!opened&&!svc.path.active&&svc.lobby.phase==lobby::Phase::Off&&session->failurePending&&
              session->displayedError==Failure::InviteFailed,"RNG failure contained at menu boundary");
    }
    for(unsigned scenario=0;scenario<4;++scenario){
        direct::Service svc;
        auto session=std::make_unique<Shared>();
        session->Apply(session->flow.EnterAddress(true));
        const auto ticket=session->flow.Attempt();
        svc.Lookup(join_flow::NewCode(),ticket,1);
        Check(std::string_view(lobby::JoinButtonText(svc.lobby,session->flow.State()))=="CANCEL JOIN",
              "lookup uses existing button");
        if(scenario!=0){
            const auto job=svc.lobby;
            lobby::Apply(job,{false,false,direct::Code{false,hostEp,{}}},svc,*session,2);
            Check(session->flow.Client()&&session->flow.State()==Stage::CheckingHost,"punching started");
        }
        if(scenario==3){
            // A native stack that never acknowledges a progress pop cannot
            // block this flow: the button never allocates such a page.
            session->Apply(session->flow.Available(ticket,true,true));
            Check(!session->modalOpen&&lobby::SelectionReady(*session)&&!lobby::CancelJoin(svc,*session),
                  "immediate success reaches character selection without a pop");
            continue;
        }
        if(scenario==2)session->Apply(session->flow.Tick(90002,false));
        else Check(lobby::CancelJoin(svc,*session),"button cancels lookup or punch");
        svc.EndConnection(session->flow.Client(),90003);
        session->resetPending=false;
        Check(lobby::OpenInvite(svc,*session,90004,[&]{svc.Begin(false,{},0,90004);},
              [&]{svc.lobby.Host(90004);})&&session->flow.CanHost()&&svc.Hosting(),"host immediately after cancellation or timeout");
    }
    std::puts("PASS invite RNG errors, button-only progress, immediate selection and guest-to-host switching");
}

inline void SlowRequest(){
    r258_public_join_tests::Winsock winsock;
    struct Listener {
        SOCKET value=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        ~Listener(){if(value!=INVALID_SOCKET)closesocket(value);}
    } listener;
    auto address=r258_public_join_tests::Address(r258_public_join_tests::Loopback,0).value;
    int size=sizeof(address);
    Check(bind(listener.value,reinterpret_cast<sockaddr*>(&address),size)==0&&listen(listener.value,8)==0&&
          getsockname(listener.value,reinterpret_cast<sockaddr*>(&address),&size)==0,"loopback listener with no response");
    u_long nonblocking=1;
    Check(ioctlsocket(listener.value,FIONBIO,&nonblocking)==0,"nonblocking loopback listener");
    std::atomic<unsigned> received{};
    std::jthread server([&](std::stop_token stop){
        while(!stop.stop_requested()){
            SOCKET peer=accept(listener.value,nullptr,nullptr);
            if(peer==INVALID_SOCKET){Sleep(2);continue;}
            bool first=true;
            char bytes[2048]{};
            while(!stop.stop_requested()){
                const int n=recv(peer,bytes,sizeof(bytes),0);
                if(n==0||(n==SOCKET_ERROR&&WSAGetLastError()!=WSAEWOULDBLOCK))break;
                if(n>0){
                    if(first){++received;first=false;}
                    if(std::string_view(bytes,n).starts_with("GET /retry ")){
                        const char response[]="HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok";
                        send(peer,response,sizeof(response)-1,0);
                        break;
                    }
                }
                Sleep(2);
            }
            closesocket(peer);
        }
    });
    lobby::InternetHandle client(WinHttpOpen(L"Fixture",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,WINHTTP_FLAG_ASYNC));
    lobby::InternetHandle connection(WinHttpConnect(client.value,L"127.0.0.1",ntohs(address.sin_port),0));
    Check(connection.value!=nullptr,"open local WinHTTP connection");
    for(unsigned action=0;action<3;++action){
        auto session=std::make_unique<Shared>();
        direct::Service svc;
        svc.Begin(false,{},0,1);svc.lobby.Host(1);
        const auto old=svc.lobby;
        const auto before=received.load();
        auto pending=std::make_shared<lobby::RequestContext>();
        auto request=std::make_unique<lobby::InternetHandle>(WinHttpOpenRequest(connection.value,L"POST",L"/",nullptr,nullptr,nullptr,0));
        pending->body="local fixture";
        DWORD disabled=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_AUTHENTICATION;
        Check(WinHttpSetOption(request->value,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled))!=FALSE,"disable WinHTTP defaults");
        Check(request->value!=nullptr,"open loopback request");
        if(!lobby::StartRequest(request->value,pending))
            throw std::runtime_error("loopback send "+std::to_string(GetLastError()));
        std::atomic<bool> waiting{},finished{};
        std::jthread worker([&](std::stop_token stop){
            const auto active=[&]{
                std::lock_guard guard(session->mutex);
                waiting=true;
                return !stop.stop_requested()&&lobby::Current(old,svc,*session,100);
            };
            const auto deadline=GetTickCount64()+4000;
            const bool sent=pending->Await(WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE,deadline,active);
            if(sent&&WinHttpReceiveResponse(request->value,nullptr))
                pending->Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,deadline,active);
            finished=!active();
        });
        const auto limit=GetTickCount64()+3000;
        while((!waiting||received.load()==before)&&GetTickCount64()<limit)Sleep(1);
        Check(waiting&&received.load()>before,"the loopback server received a request and withheld its response");
        const auto start=GetTickCount64();
        if(action==2)worker.request_stop();
        else {
            std::lock_guard guard(session->mutex);
            if(action==0){
                svc.Revoke();svc.Begin(false,{},0,101);svc.lobby.Host(101);
            }else svc.path.Bind({},101);
        }
        worker.join();
        std::weak_ptr<lobby::RequestContext> callbacks=pending;
        pending.reset();
        request.reset();
        while(!callbacks.expired()&&GetTickCount64()-start<1500)Sleep(1);
        Check(callbacks.expired(),"WinHTTP closed request and released pending callback buffers");
        Check(finished&&GetTickCount64()-start<1500,"pending headers interrupted by cancel, pair or shutdown");
        if(action==0){
            lobby::Apply(old,{true,false,{}},svc,*session,102);
            Check(svc.lobby.phase==lobby::Phase::Publishing,"late HTTP success fenced from retry");
            lobby::InternetHandle retry(WinHttpOpenRequest(connection.value,L"GET",L"/retry",nullptr,nullptr,nullptr,0));
            auto fresh=std::make_shared<lobby::RequestContext>();
            const auto deadline=GetTickCount64()+3000;
            Check(retry.value&&lobby::StartRequest(retry.value,fresh)&&
                  fresh->Await(WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE,deadline,[]{return true;})&&
                  WinHttpReceiveResponse(retry.value,nullptr)&&
                  fresh->Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,deadline,[]{return true;})&&
                  WinHttpReadData(retry.value,fresh->buffer,sizeof(fresh->buffer),nullptr)&&
                  fresh->Await(WINHTTP_CALLBACK_STATUS_READ_COMPLETE,deadline,[]{return true;})&&
                  fresh->length==2,"a real retry receives the response immediately");
        }
    }
    lobby::RequestContext stalled;
    Check(!stalled.Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,GetTickCount64()+20,[]{return true;}),
          "overall deadline covers missing headers");
    std::puts("PASS delayed HTTP wait interrupted by cancel, rejoin, pairing and network shutdown");
}

inline void Run(){
    constexpr Endpoint hostEp{0x08080801,45555},guestEp{0x09090902,45556};
    direct::Service host,guest;
    AdmissionDeadline(hostEp,guestEp);MenuChecks(hostEp);SlowRequest();
    OutageAndReorder(hostEp,guestEp);
    ExchangeCodes(host,guest,hostEp,guestEp,true);
    const auto job=host.lobby;
    auto session=std::make_unique<Shared>();
    Check(!lobby::Current(job,host,*session,job.deadline),"four-hour expiry");
    host.Clear();
    Check(!lobby::Current(job,host,*session,50000),"cancel fences late results");
    host.Begin(false,{},0,100);host.path.advertised=hostEp;host.lobby.Host(100);
    lobby::Exchange server(host.lobby.code);
    Fake down;down.online[0]=down.online[1]=false;
    Pump(server,down,host,*session,100);
    Check(host.lobby.phase==lobby::Phase::Fallback&&host.lobby.Display(host.LocalCode()).starts_with("DH1-"),
          "both services down restores full invite");
    Fake noCache;noCache.cache=false;
    host.lobby.Host(200);
    lobby::Exchange uncached(host.lobby.code);
    Pump(uncached,noCache,host,*session,200);
    Check(host.lobby.phase==lobby::Phase::Fallback,"HTTP success without cached delivery restores full invite");
    Check(lobby::Typed("k7qmx-3xpa9")&&!lobby::Typed("K7QMX3XPA9")&&!lobby::Typed("K7QM-X3XP-A"),
          "typed format auto-joins without taking a legacy prefix");
    lobby::AttemptLimit attempts;
    for(unsigned i=0;i<6;++i)Check(attempts.Allow(1000),"six local attempts permitted");
    Check(!attempts.Allow(60999)&&attempts.Allow(61000),"fresh code attempts limited per minute");
    const auto code=join_flow::NewCode();
    auto wrong=code;wrong[0]=wrong[0]=='A'?'B':'A';
    lobby::Cipher sender(code),other(wrong);
    const auto sealed=sender.Seal({lobby::Kind::Offer,{},{},host.LocalCode()},100);
    auto forged=sealed;forged[52]=forged[52]=='0'?'1':'0';
    Check(sender.Open(sealed,100)&&!sender.Open(forged,100)&&!sender.Open(sealed,191)&&
          !other.Open(sealed,100)&&sender.topic!=other.topic,"wrong key, expired and forged posts rejected");
    Fake bus;guest.Lookup(wrong,3,500);
    lobby::Exchange client(wrong);
    bus.topics[0][sender.topic]=sealed+"\n";
    Check(!client.Step(bus,guest.lobby,{},500,100).remote,"wrong code cannot obtain an offer");
    const auto count=bus.reads+bus.posts;
    client.Step(bus,guest.lobby,{},501,100);
    Check(bus.reads+bus.posts==count,"rate-limited polling");
    std::puts("PASS encrypted lobby exchange, fallback, wrong code, expiry, forgery, replay and rejoin");
}
}
