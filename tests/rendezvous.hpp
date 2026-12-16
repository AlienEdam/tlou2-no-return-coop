#pragma once
#include "../src/lib/join-run/lobby_worker.hpp"
#include "public_join.hpp"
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
inline lobby::Result Pump(lobby::Exchange& protocol,Fake& bus,direct::Service& svc,Shared& session,std::uint64_t now){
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
inline void Run(){
    constexpr Endpoint hostEp{0x08080801,45555},guestEp{0x09090902,45556};
    direct::Service host,guest;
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
