// Replay the same input stream against either network implementation.
// Only the socket boundary and clock are simulated. Run this separately
// from main.cpp so the substitutions cannot leak into other tests.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstring>
#include <deque>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace sim {
using Time=std::uint64_t;
using Wire=std::vector<unsigned char>;
Time now{},readAt{};
sockaddr_in from{};
Wire pending,expectedPong;
std::deque<Wire> following;
unsigned pongs{};
Time Now(){return now;}
int Send(SOCKET,const char* data,int n,int,const sockaddr*,int){
    if(!expectedPong.empty()&&n==int(expectedPong.size())&&!std::memcmp(data,expectedPong.data(),n))++pongs;
    return n;
}
int Read(SOCKET,char* data,int capacity,int,sockaddr* addr,int* len){
    if(pending.empty()){WSASetLastError(WSAEWOULDBLOCK);return -1;}
    const auto n=int(pending.size());
    if(capacity<n||*len<int(sizeof(from)))throw std::runtime_error("receive capacity");
    *len=sizeof(from);std::memcpy(addr,&from,sizeof(from));std::memcpy(data,pending.data(),n);
    pending.clear();
    if(!following.empty()){pending=std::move(following.front());following.pop_front();}
    now=readAt;return n;
}
}
#define GetTickCount64 sim::Now
#define sendto sim::Send
#define recvfrom sim::Read
#include "lib/run-join/encounter-join/join_net.hpp"
#include "lib/join-run/network.hpp"
#undef recvfrom
#undef sendto
#undef GetTickCount64
#include <player_shot_pressure.hpp>
#include <direct_internet.hpp>

namespace queue_test {
using namespace native_join;
using shot_pressure_tests::Need;
using join_flow::Endpoint;
using join_flow::Datagram;
using sim::Time;
namespace obs=join_observation;
namespace fx=standalone::player_shots;
namespace move_wire=standalone::tw_state;

Time Pass(Time entered){
    sim::now=entered;
#ifdef NR_UNSTAMPED_JOIN
    network.Before(entered);
    return entered;
#else
    return network.Before(entered);
#endif
}
sockaddr_in Address(Endpoint peer){
    sockaddr_in src{};src.sin_family=AF_INET;
    src.sin_addr.s_addr=htonl(peer.ip);src.sin_port=htons(peer.port);
    return src;
}
Time Input(Endpoint peer,Datagram wire,Time entered,Time read){
    sim::from=Address(peer);sim::pending=std::move(wire);sim::readAt=read;
    const auto at=Pass(entered);
    Need(sim::pending.empty(),"unconsumed control message");
#ifdef NR_UNSTAMPED_JOIN
    Need(at==entered,"baseline pass time");
#else
    Need(at==(std::max)(entered,read),"wrong consumer time");
#endif
    return at;
}
void Reset(Time at,bool trace){
    sim::now=at;obs::enabled=trace;
    shared.flow={};shared.preRun=setup::Session{};shared.local={};shared.resetPending=false;
    shared.ready=shared.menuHooks=true;direct::service.Clear();direct::service.socket=INVALID_SOCKET;
}

// H = signed heartbeat, F = gunfire, S = sound, C = control ping,
// A = signed readyStart confirmation. Trial confirmations run separately
// because a pending join cannot have two paired player bodies.
void Paired(bool guest,bool trace,bool hub,unsigned gap,Time t){
    Reset(t,trace);
    const Endpoint peer{INADDR_LOOPBACK,43124};
    auto& a=shared.preRun;
    if(guest){
        shared.Apply(shared.flow.EnterAddress(true));
        setup::Invite invite{{},{peer.ip,static_cast<unsigned short>(peer.port-2)},join_flow::NewCode()};
        Need(shared.BeginJoining(shared.flow.Attempt(),invite,t),"guest");
    }else Need(shared.BeginHosting(),"host");
    join_flow::Bytes32 key{};key[0]=43;
    auto& x=a.link;
    x.Bind(guest,peer,43122,key,t);x.received=7;x.verified=true;x.route=obs::Local;
    x.other={guest?setup::Kind::Here:setup::Kind::Ready,!guest,7};
    x.Choose(3,202);
    setup::Settings play{0,23,{}};play.board[0]=29;
    if(!guest){x.other.character=4;x.other.look=303;x.settings=play;x.started=true;}
    Pass(t);
    if(guest)Need(shared.flow.WaitForHost(),"selector");
    Input(peer,setup::Encode(key,{guest?setup::Kind::Start:setup::Kind::Ack,!guest,8,4,303,play}),t+5,t+5);
    Need(x.promoted&&shared.flow.Paired(),"start");
    if(guest){
        Need(shared.flow.Rules(a.ticket,true,true,t+6).continueRun,"rules");
        Need(shared.flow.StartRun(),"enter");
    }
    Control sender;sender.Start(key,!guest);
    auto& local=shared.local;
    local.scene=Scene::Hub;local.hub=Hub::Theater;local.place={HubNode,TheaterTask,0};
    local.bodyReady=local.boardKnown=true;local.body.v[7]=1;
    local.look=guest?303:202;local.rules=23;local.board=play.board;
    Presence remote=local;remote.look=guest?202:303;remote.fxIncarnation=7;
    auto state=[&](Time at){return sender.Encode(ControlKind::State,remote,at);};
    auto after=[&](Time at){
        network.After(at,true,true,0,23,true,play.board,true,"");
        Need(shared.peerFresh&&shared.flow.ActorAllowed()&&shared.flow.Paired(),"lost fresh peer");
        Need(guest||!hub||!shared.BlockBoardStart(2),"board blocked");
    };
    after(Input(peer,state(t+10),t+10,t+10));
    if(!hub){
        local.scene=remote.scene=Scene::Encounter;
        local.place=remote.place={1234,1536,2};
    }
    auto context=[&](Time at){return network.PlayerShotContext(77,98,!guest,at);};
    // Enumerate words, not just permutations. Keep each position distinct
    // so a duplicate cannot stand in for a missing earlier message.
    unsigned rows{};
    for(unsigned length=0,width=1;length<=5;++length,width*=5)for(unsigned i=0;i<width;++i){
        t+=1000;
        remote.readyStart=0;remote.character=0;
        after(Input(peer,state(t),t,t));
        shot_pressure_tests::Node node(!guest);
        auto& ch=node.ch;
        ch.SetContext(context(t),t,true);ch.SetBodies(node.bodies,t);
        const auto binding=ch.AdvertisedIncarnation(t);
        Need(binding!=0,"unbound at start");
        unsigned word=i;
        std::string inputs,observed(length,'-');
        std::vector<unsigned> queued;
        Time now=t;
        for(unsigned n=0;n<length;++n,word/=5){
            const char kind="HFSCA"[word%5];
            inputs+=kind;
            ++now;
            if(kind=='F'||kind=='S'){
                auto event=shot_pressure_tests::Sound();
                if(kind=='F'){event.kind=fx::Kind::Fire;event.origin=1;}
                event.objectId=n+1;
                Need(node.Add(event,now),"publish shot or sound");
                queued.push_back(n);
                continue;
            }
            if(kind=='C'){
                const double echo=double(now);
                const join_flow::Span payload{reinterpret_cast<const std::uint8_t*>(&echo),sizeof(echo)};
                auto wrap=[&](move_wire::Kind k,bool client){
                    return move_wire::Wrap(move_wire::ClockHeader(k),client,key,payload);
                };
                sim::expectedPong=wrap(move_wire::Kind::Pong,guest);sim::pongs=0;
                now=Input(peer,wrap(move_wire::Kind::Ping,!guest),now,now+gap);
                Need(sim::pongs==1,"missing or repeated control reply");
                sim::expectedPong.clear();
            }else{
                remote.character=n+1;remote.readyStart=kind=='A'?n+1:0;
                now=Input(peer,state(now),now,now+gap);
            }
            ch.SetContext(context(now),now,true);
            Need(ch.AdvertisedIncarnation(now)==binding&&ch.Bodies(now)==node.bodies,"changed shot binding");
            after(now);
            if(kind!='C')Need(shared.otherAt==now&&shared.other.character==n+1&&
                              shared.other.readyStart==remote.readyStart,"signed presence order");
            observed[n]=kind;
            now=sim::now;
        }
        auto sent=node.Send(now);
        Need(sent.size()==queued.size(),"queued count");
        for(unsigned j=0;j<sent.size();++j){
            fx::Packet packet{};
            Need(fx::Decode(fx::Span(sent[j]).first(fx::Payload),packet),"decode shot");
            auto n=queued[j];
            Need(packet.serial==j+1&&packet.event.objectId==n+1,"missing, duplicated or reordered shot");
            observed[n]=packet.event.kind==fx::Kind::Fire?'F':packet.event.kind==fx::Kind::Sound?'S':'?';
        }
        Need(observed==inputs,"processed set");
        std::cout<<"P "<<guest<<' '<<trace<<' '<<hub<<' '<<gap<<' '<<length<<' '<<i<<' '<<observed<<'\n';
        ++rows;
    }
    Need(rows==3906,"word count");
    shared.Cancel();Pass(t+200);
}

// Both routes belong to one guest. Delay its control Hello while it
// proves the direct route, then queue the first confirmation behind a hint.
void Pending(Time t,bool trace,unsigned control,unsigned prefix,unsigned read,unsigned lag,bool confirm){
    using direct_internet_tests::hostEp;
    using direct_internet_tests::guestEp;
    Reset(t,trace);
    auto& h=shared.preRun;setup::Session guest;auto& svc=direct::service;
    Need(shared.BeginHosting(),"host");
    auto none=[](auto,const auto&){throw std::runtime_error("unexpected send");};
    h.directStarted=true;
    Need(h.Poll(t,{},false,none)==Failure::None,"listen");
    const auto key=setup::MenuCapability(h.code);
    svc.Begin(false,{false,{},key},h.ticket,t,true);svc.path.peer=guestEp;svc.path.Track(guestEp,t)->verified=true;
    direct::Path remote;remote.Begin(true,key,t);
    const Endpoint controlHost{hostEp.ip,28771},controlGuest{guestEp.ip,28778};
    setup::Invite invite{controlHost,{},h.code,false,hostEp,17};
    guest.Join(7,28776,invite,t+1);guest.directStarted=true;guest.targets.verifiedPeer=hostEp;
    Datagram g,p,reply,other,hint;
    auto gs=[&](Endpoint,const Datagram& bytes,obs::Route lane,bool){
        if(lane==obs::Punch){
            if(direct::Prefix(bytes,"NRJS")&&bytes[5]==unsigned(setup::Kind::ParallelLoad))hint=bytes;
            else g=bytes;
        }else p=bytes;
    };
    auto hs=[&](Endpoint,const Datagram& bytes,obs::Route lane,bool){(lane==obs::Punch?reply:other)=bytes;};
    auto receive=[&](Time when){Need(h.Receive(guestEp,g,when,hs,true)==Failure::None,"guest to host");};
    auto answer=[&](Time when){Need(guest.Receive(hostEp,reply,when,gs,true)==Failure::None,"host to guest");};
    Need(guest.Poll(t+2,{},false,gs)==Failure::None&&!p.empty()&&!g.empty(),"parallel probes");
    const auto probe=p;
    Need(h.Receive(controlGuest,p,t+3,hs,false)==Failure::None,"control probe");
    Need(guest.Receive(controlHost.ControlEndpoint(),other,t+4,gs,false)==Failure::None,"control available");
    const auto hello=p;
    Need(direct::Prefix(hello,"NRJP"),"control hello");
    for(unsigned i=0;i<3;++i){receive(t+5+2*i);answer(t+6+2*i);}
    const Time anchor=t+9;
    Need(guest.link.Bound()&&!guest.link.verified&&!h.link.Bound(),"trial");
    Need(h.Poll(t+150,{},false,hs)==Failure::None,"offer");answer(t+151);
    Need(guest.Poll(t+152,{},false,gs)==Failure::None,"here");receive(t+153);
    Need(h.Poll(t+300,{},false,hs)==Failure::None,"here reply");answer(t+301);
    Need(guest.link.verified&&!h.link.Bound(),"provisional");
    const auto confirmed=g;
    Need(confirmed[5]==unsigned(setup::Kind::Confirmed),"confirmation");
    guest.link.Choose(3,101);
    Need(guest.Poll(t+440,{},false,gs)==Failure::None&&!hint.empty()&&g[5]==unsigned(setup::Kind::Ready),"ready sequence");
    const auto at=anchor+read;
    Pass(at-16);
    Need(!h.link.Bound()&&h.Active(),"trial still waiting");
    auto queue=[&](const Datagram& message,Time stamp){
        sim::now=stamp;
        const auto wire=remote.Wrap(message,true);
#ifdef NR_UNSTAMPED_JOIN
        Need(network.DirectDatagram(Address(guestEp),wire),"direct packet");
#else
        Need(network.DirectDatagram(Address(guestEp),wire,stamp),"direct packet");
#endif
    };
    for(unsigned i=0;i<prefix;++i)queue(hint,at);
    queue(confirm?confirmed:g,at);
    if(control)Input(controlGuest,control==1?hello:probe,at,at+lag);
    else Pass(at);
    const bool timely=read<5000;
    const auto kind=confirm?setup::Kind::Confirmed:setup::Kind::Ready;
    Need(h.link.verified==timely,"confirmation deadline");
    if(timely)Need(h.link.other.kind==kind&&h.link.seen==at&&h.link.punched&&h.link.peer==guestEp,
                   "confirmation or route changed");
    const auto retry=at+lag+125;
    const auto before=h.link.verified?unsigned(h.link.other.kind):0u;
    queue(setup::Encode(guest.link.key,guest.link.Snapshot(setup::Kind::Ready)),retry);
    Pass(retry);
    Need(h.link.verified==timely&&(!timely||(h.link.seen==retry&&h.link.other.kind==setup::Kind::Ready)),
         "retry admission");
    std::cout<<"R "<<trace<<' '<<control<<' '<<prefix<<' '<<read<<' '<<lag<<' '<<confirm
             <<' '<<before<<' '<<h.link.verified<<'\n';
    shared.Cancel();Pass(retry+1);guest.Stop(Failure::None);
}

// Real competing trials on one invitation. Both paths have the same source
// IP, so a clock step between sockets must not buy extra admission credits.
void Compete(Time t,bool trace,unsigned d,unsigned c,unsigned mask,unsigned gap){
    using direct_internet_tests::hostEp;
    using direct_internet_tests::guestEp;
    Reset(t,trace);
    setup::Session host;
    host.Host(7,28771);host.directStarted=true;
    auto none=[](auto,const auto&){throw std::runtime_error("unexpected send");};
    Need(host.Poll(t,{},false,none)==Failure::None,"listen");
    const Endpoint pub{hostEp.ip,28771};
    const Endpoint hosts[]={pub.ControlEndpoint(),hostEp},guests[]={{guestEp.ip,28778},guestEp};
    setup::Invite invite{pub,{},host.code,false,hostEp,13};
    shared.Apply(shared.flow.EnterAddress(true));
    setup::internetAllowed=true;
    Need(shared.BeginJoining(shared.flow.Attempt(),invite,t+1),"guest");
    auto& guest=shared.preRun;
    auto& svc=direct::service;
    const auto key=setup::MenuCapability(host.code);
    svc.Begin(true,{false,hostEp,key},guest.ticket,t+1,true);
    svc.path.peer=hostEp;guest.directStarted=true;guest.targets.verifiedPeer=hostEp;
    direct::Path remote;remote.Begin(false,key,t+1);
    Datagram sent[2],reply[2],accept[2];
    auto gs=[&](Endpoint,const Datagram& b,obs::Route lane,bool){sent[lane==obs::Punch]=b;};
    auto hs=[&](Endpoint,const Datagram& b,obs::Route lane,bool){reply[lane==obs::Punch]=b;};
    Need(guest.Poll(t+10,{},false,gs)==Failure::None,"probe");
    for(unsigned stage=0;stage<3;++stage)for(unsigned i=0;i<2;++i){
        const auto at=t+20+stage*10;
        Need(host.Receive(guests[i],sent[i],at,hs,i!=0)==Failure::None,"host handshake");
        if(stage<2)Need(guest.Receive(hosts[i],reply[i],at+1,gs,i!=0)==Failure::None,"guest handshake");
        else accept[i]=reply[i];
    }
    Need(host.Poll(t+50,{},false,hs)==Failure::None,"offers");
    for(unsigned i=0;i<2;++i)Need(accept[i].at(5)==unsigned(join_flow::Type::Accept)&&
        reply[i].at(5)==unsigned(setup::Kind::Offer),"competing trials");
    const Time entered=t+200;
    sim::now=entered-gap;
    auto queue=[&](const Datagram& message){
        const auto wire=remote.Wrap(message,true);
#ifdef NR_UNSTAMPED_JOIN
        Need(network.DirectDatagram(Address(hostEp),wire),"queue guest");
#else
        Need(network.DirectDatagram(Address(hostEp),wire,sim::now),"queue guest");
#endif
    };
    for(unsigned i=0;i<d;++i)queue(reply[1]);
    if(mask&1)queue(accept[1]);
    sim::from=Address(hosts[0]);sim::readAt=entered+gap;
    auto control=[](const Datagram& b){
        if(sim::pending.empty())sim::pending=b;
        else sim::following.push_back(b);
    };
    for(unsigned i=0;i<c;++i)control(reply[0]);
    if(mask&2)control(accept[0]);
    Pass(entered);
    Need(sim::pending.empty()&&sim::following.empty(),"control backlog");
    // Count actual datagrams before each Accept, excluding empty reads.
    // The first 16 consume the shared burst allowance at pass entry.
    const unsigned rankD=mask&1?d+(std::min)(d,c+((mask>>1)&1)):16;
    const unsigned rankC=mask&2?c+(std::min)(c+1,d+(mask&1)):16;
    const bool bound=(std::min)(rankD,rankC)<16;
    Need(guest.link.Bound()==bound,"retry admission");
    if(bound){
        const bool direct=rankD<rankC;
        Need(guest.link.punched==direct&&guest.link.peer==hosts[direct],"retry selection");
#ifndef NR_UNSTAMPED_JOIN
        Need(guest.link.seen==(direct?entered-gap:entered+gap),"winning read time");
#endif
    }
    shared.Cancel();Pass(entered+gap+1);host.Stop(Failure::None);
    setup::internetAllowed=false;
}

void Run(){
    WSADATA ws{};Need(!WSAStartup(MAKEWORD(2,2),&ws),"startup");
    setup::enabled=true;setup::internetAllowed=false;
    join_flow::WindowConfig cfg;cfg.window=cfg.codeOff=true;cfg.bindIp=INADDR_LOOPBACK;
    cfg.bridgePort=46871;
    Need(network.Start(cfg),"listener");
    Time t=900000;
    for(bool guest:{false,true})for(bool trace:{false,true})for(bool hub:{false,true})
    for(unsigned gap:{0u,16u}){
        Paired(guest,trace,hub,gap,t);
        t+=4000000;
    }
    for(bool trace:{false,true})for(unsigned control:{0u,1u,2u})for(unsigned prefix:{0u,1u,2u,5u,12u})
    for(unsigned at:{4960u,4984u,4992u,4999u,5000u,5001u})for(unsigned lag:{0u,1u,15u,16u,31u})
    for(bool confirm:{false,true}){
        Pending(t,trace,control,prefix,at,lag,confirm);
        t+=30000;
    }
    std::cout<<"PASS r762 62496 ordered mixes and 1800 provisional joins with retries\n";
    unsigned races{};
    for(bool trace:{false,true})for(unsigned d=0;d<=16;++d)for(unsigned c=0;c<=16;++c)
    for(unsigned mask=0;mask<4;++mask)for(unsigned gap:{0u,16u,100u}){
        Compete(t,trace,d,c,mask,gap);t+=30000;++races;
    }
    std::cout<<"PASS r762 "<<races<<" guest retry batches with competing Accepts, losses and shared source budgets\n";
}
}
int main(){
    try{queue_test::Run();}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    return 0;
}
