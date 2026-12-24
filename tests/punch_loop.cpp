// Two separate processes and real Winsock datagrams. Translate only at the
// test socket boundary. No packet can leave loopback, including STUN requests.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <fstream>
#include <thread>
#include <string>
#include <array>
#include <filesystem>
#include <sstream>
#include <vector>
namespace fixture {
static constexpr unsigned loop=0x7f000001,wan=0x08080808,client=0x09090909,server=0x01010101;
static unsigned base{},gameSent{},dropped{},replied{},lostAck{};
static bool guest{};
static std::string mode;
static sockaddr_in Local(unsigned port){
    sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(loop);a.sin_port=htons(static_cast<u_short>(port));return a;
}
static int Send(SOCKET sock,const char* bytes,int size,int flags,const sockaddr* dst,int){
    const auto& target=*reinterpret_cast<const sockaddr_in*>(dst);
    const auto ip=ntohl(target.sin_addr.s_addr);
    unsigned port=ntohs(target.sin_port);
    sockaddr_in here{};int n=sizeof(here);
    if(getsockname(sock,reinterpret_cast<sockaddr*>(&here),&n))return SOCKET_ERROR;
    const auto game=ntohs(here.sin_port)==base+(guest?6:1);
    if(!game&&ntohs(here.sin_port)!=base+(guest?7:2))throw std::runtime_error("unexpected sending socket");
    if(ip==server){
        if(!game||port!=3478||size!=20)throw std::runtime_error("wrong discovery socket or target");
        port=base+(guest?25:20);
    }
    else if(game){
        if(ip!=(guest?wan:client)||port!=base+(guest?71:72))throw std::runtime_error("wrong punch endpoint");
        ++gameSent;
        if(!guest&&mode=="exchange"&&gameSent==1)std::ofstream("opened")<<"host";
        if(guest&&(mode=="blocked"||mode=="forward"||mode=="lan"||
            (mode=="outage"&&gameSent<=3)||(mode=="exchange"&&!std::filesystem::exists("opened")))){++dropped;port=base+21;}
        else port=base+(guest?1:6);
        if(guest&&mode=="ack"&&!lostAck&&size>11&&!std::memcmp(bytes,"NDA1",4)&&
           !std::memcmp(bytes+5,"NRJS",4)&&bytes[10]==4){++lostAck;port=base+21;}
    }else if(guest){
        if(ip==wan&&port==base+71&&(mode=="forward"||mode=="race"||mode=="half")){
            if(mode=="half"&&size>4&&!std::memcmp(bytes,"NRJP",4)){++dropped;port=base+21;}
            else port=base+2;
        }else if(ip==0x0a000001&&port==base+2&&mode=="lan")port=base+2;
        else {++dropped;port=base+21;}
    }else if(ip==client){
        if(port!=base+73)throw std::runtime_error("control reply changed translated source port");
        port=base+7;
    }
    else throw std::runtime_error("unexpected control destination");
    const auto addr=Local(port);
    return sendto(sock,bytes,size,flags,reinterpret_cast<const sockaddr*>(&addr),sizeof(addr));
}
static int Receive(SOCKET sock,char* bytes,int size,int flags,sockaddr* sender,int* length){
    const int n=recvfrom(sock,bytes,size,flags,sender,length);
    if(n<0)return n;
    auto& a=*reinterpret_cast<sockaddr_in*>(sender);
    if(ntohl(a.sin_addr.s_addr)!=loop)throw std::runtime_error("non-loopback");
    const unsigned port=ntohs(a.sin_port);
    if(port==base+(guest?25:20)){a.sin_addr.s_addr=htonl(server);a.sin_port=htons(3478);}
    else if(port==base+(guest?1:6)){
        a.sin_addr.s_addr=htonl(guest?wan:client);a.sin_port=htons(static_cast<u_short>(base+(guest?71:72)));
    }else if(port==base+(guest?2:7)){
        a.sin_addr.s_addr=htonl(guest?(mode=="lan"?0x0a000001:wan):client);
        a.sin_port=htons(static_cast<u_short>(base+(guest?(mode=="lan"?2:71):73)));
    }
    return n;
}
static void Publish(const char* name,const std::string& text){
    const auto temp=std::string(name)+".part";
    {std::ofstream out(temp);out<<text;}
    std::filesystem::rename(temp,name);
}
static std::wstring Read(const char* name){
    std::string text;std::ifstream(name)>>text;return {text.begin(),text.end()};
}
}
#define sendto fixture::Send
#define recvfrom fixture::Receive
#include "lib/run-join/encounter-join/join_net.hpp"
#include "lib/join-run/network.hpp"
#undef recvfrom
#undef sendto
using namespace native_join;
namespace ej=encounter_join;
static void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
#include "punch_routes.hpp"
namespace fixture {
// The two processes share only the pasted code and encrypted test feeds.
// A strict host discards all guest probes until its first outgoing punch.
struct Feed {
    bool Post(unsigned i,const std::string& topic,const std::string& body){
        if(mode=="outage")return false;
        Check(topic.size()==64&&body.size()==240,"encrypted message");
        std::ofstream out(topic+std::to_string(i)+(guest?".guest":".host"),std::ios::app);
        out<<body<<"\n";return out.good();
    }
    bool Get(unsigned i,const std::string& topic,std::string& body){
        if(mode=="outage")return false;
        for(auto suffix:{".host",".guest"}){
            std::ifstream in(topic+std::to_string(i)+suffix);
            for(std::string line;std::getline(in,line);)body+=line+"\n";
        }
        return true;
    }
};
static void Respond(SOCKET sock){
    std::array<unsigned char,32> data{};
    sockaddr_in from{};int len=sizeof(from);
    const int n=recvfrom(sock,reinterpret_cast<char*>(data.data()),32,0,reinterpret_cast<sockaddr*>(&from),&len);
    if(n<0)return;
    Check(n==20&&ntohs(from.sin_port)==base+(guest?6:1)&&ntohl(from.sin_addr.s_addr)==loop,"STUN must use game socket");
    data[0]=1;data[1]=1;data[3]=12;data[21]=32;data[23]=8;data[25]=1;
    const auto port=htons(static_cast<u_short>((base+(guest?72:71))^(stun::Cookie>>16)));
    const auto ip=htonl((guest?client:wan)^stun::Cookie);
    std::memcpy(data.data()+26,&port,2);std::memcpy(data.data()+28,&ip,4);
    Check(sendto(sock,reinterpret_cast<const char*>(data.data()),32,0,reinterpret_cast<sockaddr*>(&from),len)==32,"mock STUN");
    ++replied;
}
static int Run(){
    namespace obs=join_observation;
    setup::enabled=true;
    join_flow::WindowConfig cfg;cfg.window=cfg.codeOff=true;cfg.bindIp=loop;
    cfg.bridgePort=static_cast<std::uint16_t>(base+(guest?5:0));
    ej::Udp udp({Local(cfg.bridgePort+1)}),observer({Local(base+(guest?25:20))});
    std::unique_ptr<ej::Udp> sink;
    if(!guest)sink=std::make_unique<ej::Udp>(ej::Address{Local(base+21)});
    Check(network.Start(cfg),"start control");
    shared.ready=shared.menuHooks=true;
    auto& svc=direct::service;svc.socket=udp.NativeSocket();
    udp.Ingress(nullptr);
    auto& s=shared.preRun;
    if(guest){
        const auto invite=setup::Invite::Read(Read("invite"));
        Check(invite&&invite->observed.port==base+71&&invite->outside.port==base+69,"read invite");
        shared.Apply(shared.flow.EnterAddress(true));
        Check(shared.BeginJoining(shared.flow.Attempt(),*invite,GetTickCount64()),"join");
    }else Check(shared.BeginHosting(),"host");
    const auto begin=GetTickCount64();
    bool copied{};
    setup::Invite published;
    internet::Snapshot m;m.state=internet::State::Ready;m.port=static_cast<std::uint16_t>(base+69);m.routerWan=wan;
    m.gameplay=m.control=internet::PortCheck::Match;
    std::uint64_t displayedAt{};
    unsigned drained{};
    std::uint64_t finish{};
    Feed feed;
    std::unique_ptr<lobby::Exchange> exchange;
    std::uint64_t poll{};
    bool learned{},fallback{};
    while(GetTickCount64()-begin<14500){
        const auto now=GetTickCount64();
        network.Before(now);
        if((mode=="exchange"||mode=="outage")&&now>=poll){
            poll=now+150;
            const auto job=svc.lobby;
            if(lobby::Prepare(job,svc,shared,now,exchange.get(),job.generation)==lobby::Work::Run){
                if(!exchange)exchange=std::make_unique<lobby::Exchange>(job.code,job.menuTag);
                const auto result=exchange->Step(feed,job,svc.LocalCode(),now,now/1000);
                lobby::Apply(job,result,svc,shared,GetTickCount64(),exchange.get());
                learned|=result.remote.has_value();
                fallback|=svc.lobby.MenuUnavailable();
            }
        }
        if(svc.dns.generation&&!svc.dns.result.load()){
            auto res=std::make_shared<direct::Resolution>();
            res->generation=svc.dns.generation;res->endpoints[0]={server,3478};svc.dns.result.store(res);
        }
        Respond(observer.NativeSocket());
        udp.DirectFilterForSocket(network.WantsDirectSocket()?FilterDirect:nullptr);
        std::array<std::uint8_t,2048> buf{};sockaddr_in sender{};
        for(int i=0;i<32&&udp.Receive(sender,buf)>=0;++i){}
        if(sink){
            int length=sizeof(sender);
            // The simulated router's discard socket is never a host arrival.
            while(recvfrom(sink->NativeSocket(),reinterpret_cast<char*>(buf.data()),static_cast<int>(buf.size()),0,
                  reinterpret_cast<sockaddr*>(&sender),&length)>=0)++drained;
        }
        if(!guest&&!copied&&svc.path.advertised.port){
            setup::gateway.store(std::make_shared<setup::GatewayResult>(setup::GatewayResult{s.ticket,0x0a000001,m}));
            published=setup::Advertise(0x0a000001,cfg.bridgePort,m,s.code,svc.path.advertised,s.tag);
            Check(published.Text().size()==51,"full menu invite");
            Publish("invite",published.Text());copied=true;displayedAt=now;
        }
        if(!guest&&mode=="blocked"&&copied&&replied==1){
            // Advance just the STUN timer across an idle mapping interval.
            svc.Tick(now+15001);
            Respond(observer.NativeSocket());
            Check(replied==2,"periodic STUN from advertised socket");
            int length=sizeof(sender);
            auto n=Receive(udp.NativeSocket(),reinterpret_cast<char*>(buf.data()),static_cast<int>(buf.size()),0,
                reinterpret_cast<sockaddr*>(&sender),&length);
            Check(n==32,"read keepalive");
            Check(network.DirectDatagram(sender,{buf.data(),32},now+15002),"keepalive through gameplay socket");
            const auto& row=shared.setupHistory.Current();
            const unsigned expected=obs::enabled?2u:0u;
            Check(row.stunReads==expected&&row.traffic.stunResponses==expected&&!row.punchReads&&
                  !row.traffic.punchAuthenticated&&!row.traffic.punchReplies&&!row.traffic.punchVerified,
                  "discovery counted as peer traffic");
        }
        if(mode=="blocked"&&((guest&&shared.flow.State()==Stage::Failed)||
            (!guest&&copied&&now>=displayedAt+setup::NoContactMs+500))){
            Check(!shared.flow.Paired()&&!s.link.verified,"no false success");
            if(guest)Check(shared.flow.Error()==Failure::NoResponse&&gameSent&&dropped,"no response");
            else {
                const auto body=setup::HostAdvice(m,published,cfg.bridgePort,now>=displayedAt+setup::NoContactMs);
                Check(s.Active()&&drained&&body.find("No partner connected")!=std::string::npos&&
                      body.find("forward UDP")!=std::string::npos,"actionable host warning");
                std::cout<<body<<"\n";
            }
            std::ofstream out(guest?"guest.json":"host.json");out<<"{\"paired\":false";
            shared.setupHistory.Write(out);obs::journal.Write(out);out<<"}";
            std::cout<<"PASS r741 blocked "<<(guest?"guest timed out":"host kept listening")<<"\n";
            return 0;
        }
        Check(shared.flow.State()!=Stage::Failed&&s.Active(),"setup failed");
        auto& link=s.link;
        if(shared.flow.State()==Stage::Selecting){
            shared.selectionValid=true;shared.selectedCharacter=0;shared.selectedLook=400;
            shared.selectPending=false;s.guestPage=true;Check(shared.ChooseGuest(),"choose");
        }
        if(!guest&&link.verified&&link.other.kind==setup::Kind::Ready&&!link.started){
            link.Choose(1,500);link.started=true;s.hostPage=true;
            shared.local.canJoin=true;shared.local.rules=555;shared.local.boardKnown=true;shared.local.board[0]=11;
        }
        if(link.finished&&shared.flow.Paired()){
            if(!finish)finish=now;
            if(now-finish>=300){
                if(mode=="exchange")Check(learned&&replied&&!fallback,"both observed and exchanged gameplay endpoints");
                if(mode=="outage")Check(fallback&&!learned,"service failure preserves direct UDP");
                Check(mode=="race"||link.punched==(mode!="forward"&&mode!="lan"),"wrong winner");
                if(guest&&!link.punched)Check(link.port==base+(mode=="lan"?0:69),"winning bridge port");
                Check(network.DirectPeer().port==(link.punched?base+(guest?71:72):0),"actual gameplay endpoint");
                Check((guest?gameSent:replied)&&(!link.punched||gameSent),"gameplay path");

                Check(guest?dropped:drained,"silent sink never exercised");
                Check(!guest||mode!="ack"||lostAck==1,"lost first ACK");
                std::ofstream out(guest?"guest.json":"host.json");out<<"{\"paired\":true";
                shared.setupHistory.Write(out);obs::journal.Write(out);out<<"}";
                std::cout<<"PASS r741 "<<mode<<" "<<(guest?"guest":"host")<<" verified="<<link.verified
                         <<" punched="<<link.punched<<" controlFresh="<<link.finished<<" sink="<<(guest?dropped:drained)
                         <<" ackLost="<<lostAck<<" ms="<<now-begin<<"\n";
                return 0;
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("pair timeout");
}
}
int main(int argc,char** argv){
    try{
        WSADATA w{};Check(!WSAStartup(MAKEWORD(2,2),&w),"winsock");
        if(argc==1){punch_routes::Run();return 0;}
        Check(argc==5,"seat, base, mode, recording");
        fixture::guest=std::string_view(argv[1])=="guest";fixture::base=std::stoul(argv[2]);fixture::mode=argv[3];
        join_observation::enabled=std::string_view(argv[4])=="on";
        return fixture::Run();
    }catch(const std::exception& e){
        std::cerr<<e.what()<<" stage="<<StageName(shared.flow.State())<<" failure="<<unsigned(shared.flow.Error())<<"\n";
        std::ofstream out(fixture::guest?"failed-guest.json":"failed-host.json");out<<"{\"paired\":false";
        join_observation::journal.Write(out);out<<"}";
        return 1;
    }
}
