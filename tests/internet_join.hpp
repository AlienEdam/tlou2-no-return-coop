#pragma once
#include "../src/lib/join-run/internet_join.hpp"
#include "../src/lib/join-run/internet_ssdp.hpp"
#include "../src/lib/join-run/address_editor.hpp"
#include "../src/lib/join-run/source_rate.hpp"
#include "../src/lib/run-join/encounter-join/join_net.hpp"
#include "../src/lib/join-run/menu_document.hpp"
#include "../src/lib/join-run/control.hpp"
#include "../src/lib/join-run/network.hpp"
#include "../src/lib/join-run/ui.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
#include <thread>
#include <vector>

namespace r270_tests {
namespace ij = native_join::internet;
inline void Require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Router {
    std::uint32_t wan=0xcb007163;
    std::map<unsigned,unsigned> ports;
    unsigned discoveries{},externalReads{},adds{},deletes{};
    bool discover=true,refuse=false;
    std::uint32_t Lan(){return 0xc0a80107;}
    bool Discover(std::uint32_t){++discoveries;return discover;}
    std::uint32_t External(){++externalReads;return wan;}
    bool Stopping()const{return false;}
    ij::AddResult Add(unsigned ext,unsigned internal,unsigned lease){
        ++adds;
        Require(lease==3600,"one hour lease");
        if(refuse)return ij::AddResult::Refused;
        if(ports.contains(ext)&&ports[ext]!=internal)return ij::AddResult::Conflict;
        ports[ext]=internal;return ij::AddResult::Ok;
    }
    bool Remove(unsigned ext){Require(ports.at(ext)!=1,"foreign port removed");ports.erase(ext);++deletes;return true;}
    bool Remember(unsigned){return true;}
    void Forget(){}
    void Close(){}
};
inline void States(){
    using enum ij::State;
    for(const auto ip:{0x0a000000u,0x0affffffu,0xac100000u,0xac1fffffu,0xc0a80000u,0xc0a8ffffu,0x64400000u,0x647fffffu})
        Require(ij::ProviderShared(ip),"private/CGNAT class boundary");
    for(const auto ip:{0x09ffffffu,0x0b000000u,0xac0fffffu,0xac200000u,0xc0a7ffffu,0xc0a90000u,0x643fffffu,0x64800000u})
        Require(!ij::ProviderShared(ip),"public class boundary");
    const auto text=ij::Code(0xcb007163,65533);std::wstring wide(text.begin(),text.end());
    Require(text.size()==14&&native_join::address_editor::ClipboardText(wide)==text&&
        !native_join::address_editor::ClipboardText(std::wstring(native_join::address_editor::MaxLength+1,L'A'))&&ij::Code(0xcb007163,65534).empty(),"join code and field limits");
    Require(ij::Snapshot{}.Message()=="Opening your router port...","waiting copy text");
    auto& presence=native_join::shared.local;
    const auto savedScene=presence.scene;
    const auto savedJoin=presence.canJoin;
    const auto savedMenu=ij::menuOpen.exchange(false);
    presence.scene=native_join::Scene::Menu;
    Require(!native_join::network.HostingBoardOpen(),"closed No Return menu");
    ij::menuOpen=true;
    Require(native_join::network.HostingBoardOpen(),"open No Return menu");
    presence.scene=native_join::Scene::Hub; presence.canJoin=false;
    Require(!native_join::network.HostingBoardOpen(),"hideout with no joinable board");
    presence.canJoin=true;
    Require(native_join::network.HostingBoardOpen(),"joinable hideout board");
    presence.scene=native_join::Scene::Encounter;
    Require(!native_join::network.HostingBoardOpen(),"encounter cannot start discovery");
    presence.scene=savedScene; presence.canJoin=savedJoin; ij::menuOpen=savedMenu;
    Router router;router.ports[28773]=1;
    {
        ij::Mapping map(router,28771,true);
        Require(!map.Tick(0,false)&&!router.discoveries,"closed board should not discover");
        Require(map.Tick(1,true)&&map.Get().state==Ready&&map.Get().field==ij::Code(router.wan,28773),"next free adjacent pair");
        Require(router.ports.size()==3&&router.ports.at(28774)==28772&&router.ports.at(28775)==28773,"mapped both original listeners");
        // Without STUN, the old mapped code and a manually shared base address
        // still describe the same pair of reachable ports.
        if(!native_join::setup::enabled){
            native_join::address_entry::Attempt typed,encoded;
            typed.port=encoded.port=28771;
            const auto field=map.Get().field;
            Require(typed.Accept(0,L"203.0.113.99:28773")&&encoded.Accept(0,std::wstring(field.begin(),field.end()))&&
                    typed.destination==encoded.destination&&typed.destination.ip==router.wan&&typed.destination.port==28773,
                    "typed public address and saved mapped code use the same base port");
        }
        Require(map.Get().Message()=="Join code copied!"&&map.Get().Message(false)=="Press Ctrl+C to copy the join code.","ready copy text");
        Require(map.Get().Status()=="{\"state\":\"ready\",\"externalPort\":28773,\"leaseSeconds\":3600}"&&
            map.Get().Status().find("203.0.113.99")==std::string::npos,"redacted status");
        const auto previous=ij::published.exchange(std::make_shared<const ij::Snapshot>(map.Get()));
        const auto status=native_join::network.Status();ij::published.store(previous);
        Require(status.find("\"internetJoin\":"+map.Get().Status())!=status.npos&&
            status.find("203.0.113.99")==status.npos&&status.find(map.Get().field)==status.npos,"whole native join status excludes address and code");
        const auto adds=router.adds;
        Require(!map.Tick(1800000,false)&&map.Tick(1800001,false)&&router.adds==adds+2,"renewal at 30 minutes during play");
    }
    Require(router.ports.size()==1&&router.ports.at(28773)==1,"teardown and conflict rollback");
    // An early renewal can only lose a working invite. HOST and COPY both wait half an hour.
    for(bool verify:{false,true}){
        Router host;
        ij::Mapping m(host,28771,true,verify);
        Require(m.Tick(0,true)&&m.Get().lease==3600&&host.adds==2,"one-hour lease");
        const auto first=m.Get().port;
        for(std::uint64_t at=100;at<1800000;at+=100)
            Require(!m.Tick(at,true)&&m.Get().state==Ready&&m.Get().port==first,"invite route changed before 30 minutes");
        Require(host.adds==2&&!host.deletes,"router touched before 30 minutes");
        Require(m.Tick(1800000,true)&&host.adds==4&&m.Get().port==first,"renewal keeps the ports");
        host.refuse=true;
        Require(m.Tick(3600000,true)&&m.Get().state==Ready&&host.adds==5,"previous renewal survives refusal");
        Require(!m.Tick(3659999,true)&&m.Tick(3660000,true)&&host.adds==6,"retry in one minute");
        Require(m.Tick(5399999,false)&&m.Get().state==Ready,"lease retired early");
        Require(m.Tick(5400000,false)&&m.Get().state==Waiting&&host.ports.empty(),"expired route still published");
    }
    std::cout<<"PASS r804 HOST and COPY leave a working pair alone for 30 minutes, then renew, retry and expire\n";
    Router switchRole;
    {ij::Mapping m(switchRole,28771,true);m.Tick(10,true);
     Require(m.Tick(11,false,false)&&switchRole.ports.empty()&&m.Get().field.empty(),"guest releases its hosting lease");
     Require(!m.Tick(60010,true)&&m.Tick(60011,true),"switching seats preserves retry bound");}
    const std::string fallback="UPnP is off. This code works on LAN only.";
    Router disabled;{ij::Mapping m(disabled,28771,false);m.Tick(0,true);m.Tick(999999,true);
        Require(!disabled.discoveries&&!disabled.externalReads&&!disabled.adds&&m.Get().state==Unavailable&&
            m.Get().field==ij::Code(disabled.Lan(),28771)&&m.Get().Message()==fallback&&
            m.Get().Message(false)==fallback,"disabled UPnP and LAN fallback");}
    Router retry;retry.discover=false;
    {ij::Mapping m(retry,28771,true);m.Tick(0,true);Require(m.Get().Message()==fallback,"unavailable message");
     Require(!m.Tick(59999,true)&&!m.Tick(60000,false)&&retry.discoveries==1,"60-second board-only retry");retry.discover=true;
     retry.refuse=true;m.Tick(60001,true);Require(m.Get().state==Refused&&m.Get().field==ij::Code(retry.Lan(),28771)&&
         m.Get().routerWan==retry.wan&&m.Get().refusedPort==28772&&m.Get().Message()=="Router refused the port. LAN code only.","refused UDP port");
     retry.wan=0x64400000;m.Tick(120001,true);Require(m.Get().state==Shared&&m.Get().field.empty()&&
         m.Get().Message()=="Shared IP. Try INVITE.","provider-shared message");}
    std::cout<<"PASS r270 join code field, router states, lease lifecycle and redacted status\n";
}
inline void CopyDialogMessageLength() {
    using enum ij::State;
    for(const auto state : {Waiting, Ready, Unavailable, Refused, Shared}){
        ij::Snapshot snapshot{state};
        for(const auto& field : {std::string{}, ij::Code(0xcb007163, 28773)}){
            snapshot.field=field;
            for(bool copied : {false, true}){
                const auto message=snapshot.Message(copied);
                Require(!message.empty()&&message.size()<=45&&message.find_first_of("\r\n<")==message.npos,
                        "copy dialog status must fit one line of at most 45 characters");
            }
        }
    }
    std::cout<<"PASS r278 every copy dialog message is one line of at most 45 characters\n";
}
inline void Ingress() {
    native_join::ingress::SourceRate limit;
    for(unsigned i=0;i<16;++i)Require(limit.Allow(1,0,false),"unpaired burst");
    Require(!limit.Allow(1,0,false)&&limit.Allow(2,0,false)&&limit.Allow(1,84,false),"per-source rate isolation and refill");
    for(unsigned i=3;i<=128;++i)Require(limit.Allow(i,100,false),"source table");
    Require(!limit.Allow(129,100,false)&&limit.Allow(129,100,true)&&limit.Allow(129,60100,false),"bounded table and paired budget");
    WSADATA wsa{};Require(WSAStartup(MAKEWORD(2,2),&wsa)==0,"fixture sockets");
    struct End {~End(){WSACleanup();}} end;
    namespace ej=encounter_join;
    ej::Address loop{};loop.value.sin_family=AF_INET;loop.value.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    ej::Udp listener(loop),known(loop),outsider(loop);ej::Address target=loop,accepted=loop;
    target.value.sin_port=htons(listener.Port());accepted.value.sin_port=htons(known.Port());
    const std::array<std::uint8_t,4> data{'N','P','L','R'};
    auto send=[&](ej::Udp& source,auto& bytes){Require(source.Send(target,bytes),"fixture send");};
    auto receive=[&](std::span<std::uint8_t> out){sockaddr_in from{};int count=-1;
        for(unsigned i=0;i<250&&count<0;++i){count=listener.ReceiveNow(from,out);if(count<0)Sleep(1);}return count;};
    std::array<std::uint8_t,1280> buffer{};
    listener.Ingress(nullptr);send(outsider,data);Require(receive(buffer)==0,"pre-pair drop");
    nr_netsim::Queue delayed;unsigned reads{};sockaddr_in ignored{};
    Require(delayed.Receive(ignored,buffer,[&](auto&,auto){return reads++==0?0:-1;},1000)<0&&
            delayed.Size()==0,"rejected datagram never enters simulated delay queue");
    {
        // Both receive routes must wait for the simulated trip and report the delayed arrival.
        struct Off {~Off(){nr_netsim::Configure(0,0,0);}} off;
        listener.Ingress(&accepted);
        for(const bool fast:{false,true}){
            nr_netsim::Configure(80,0,0);
            const auto sent=GetTickCount64();std::uint64_t at{};sockaddr_in from{};unsigned handled=0;
            send(known,data);
            while(!handled&&GetTickCount64()-sent<1000){
                if(fast)handled=listener.DrainFast([](auto,const sockaddr_in&){return true;});
                else handled=listener.Receive(from,buffer,&at)==4;
                if(!handled)Sleep(1);
            }
            const auto took=GetTickCount64()-sent;
            Require(handled==1&&took>=60&&took<400,"simulated trip on every receive route");
            Require(fast||(at>=sent+60&&at<=GetTickCount64()),"simulated trip counts as travel");
        }
        nr_netsim::Queue burst;unsigned fed{};std::vector<unsigned> order;std::uint64_t burstAt{};
        nr_netsim::Configure(50,0,0);
        for(unsigned i=0;i<13;++i){
            auto one=[&](auto&,auto b){if(fed>=13)return -1;b[0]=static_cast<std::uint8_t>(fed++);return 1;};
            sockaddr_in f{};Require(i||burst.Receive(f,buffer,one,1000,&burstAt)<0,"burst waits for its trip");
            if(burst.Receive(f,buffer,one,51000,&burstAt)==1)order.push_back(buffer[0]);
        }
        Require(order.size()==13&&std::is_sorted(order.begin(),order.end()),"a burst keeps its order");
        nr_netsim::Configure(0,0,100);const auto lost=nr_netsim::dropped.load();sockaddr_in from{};
        // Loss is capped at 90 percent, so send enough to see some of it.
        for(unsigned i=0;i<100;++i)send(known,data);
        for(unsigned i=0;i<200;++i){listener.Receive(from,buffer);if(i%20==0)Sleep(1);}
        Require(nr_netsim::dropped.load()-lost>=60,"simulated loss");
        nr_netsim::Configure(80,0,0);
        join_flow::HandshakeUdp movement;Require(movement.Open(INADDR_LOOPBACK,0),"movement socket");
        ej::Udp mover(loop);
        std::uint16_t port{};for(std::uint16_t p=39120;p<39160&&!port;++p){movement.Close();if(movement.Open(INADDR_LOOPBACK,p))port=p;}
        Require(port!=0,"movement port");
        auto there=loop;there.value.sin_port=htons(port);
        std::array<std::uint8_t,1400> large{};large[0]=7;
        const auto sent=GetTickCount64();Require(mover.Send(there,large),"movement send");
        join_flow::Endpoint who{};std::vector<std::uint8_t> got;std::uint64_t at{};bool came=false;
        while(!came&&GetTickCount64()-sent<1000){came=movement.Receive(who,got,at,2048);if(!came)Sleep(1);}
        Require(came&&got.size()==large.size()&&got[0]==7&&at>=sent+60&&GetTickCount64()-sent<400,"simulated trip on the movement socket");
        std::cout<<"PASS r822 simulated delay and loss on both sockets and receive routes\n";
    }
    listener.Ingress(&accepted);send(outsider,data);send(known,data);
    unsigned dispatched=0;listener.DrainFast([&](auto b,const sockaddr_in& from){
        Require(accepted.Same(from)&&b.size()==data.size(),"foreign fast-lane data");++dispatched;return true;});
    Require(dispatched==1&&!listener.KeptCount(),"foreign fast datagram neither queued nor dispatched");
    std::array<std::uint8_t,1600> over{};send(known,over);Require(receive(buffer)==0,"truncated datagram discarded");
    ej::Digest key{};key[0]=1;ej::Signer signer(key);ej::Session host(ej::Role::Host,101);
    ej::PairedRunAddress route{};Require(route.Configure(INADDR_LOOPBACK,28771,ej::Role::Host),"pair route");
    listener.Ingress(&route);send(outsider,data);Require(receive(buffer)==0,"unpinned unsigned gameplay");
    native_join::Availability request{false,false,native_join::ActiveHandshakeBuild(),1234},parsed{};
    const auto probe=native_join::ProbeWire(request);
    for(std::size_t size=0;size<probe.size();++size){
        auto truncated=join_flow::Span(probe).first(size);
        Require(!native_join::ReadProbe(truncated,parsed)&&!join_flow::Decode(truncated),"truncated pre-pair parser");
    }
    Require(native_join::ReadProbe(probe,parsed)&&parsed.nonce==1234,"availability handshake");
    const auto hello=signer.Sign(ej::Message{});
    for(std::size_t size=0;size<hello.size();++size)
        Require(!route.Accept(accepted.value,std::span(hello).first(size),signer,host),"short Hello opened gameplay");
    Require(!route.Ready()&&!host.PeerBoot(),"no gameplay state after rejected input");
    std::cout<<"PASS r270 bounded per-source ingress and inert malformed or unpaired UDP traffic\n";
}
inline void Menu() {
    using namespace native_join::menu;
    struct Object {
        std::vector<std::uint64_t> keys,values;std::vector<std::uint8_t> types;Container node{};
        void Put(std::uint64_t k,std::uint8_t t,std::uint64_t v){keys.push_back(k);values.push_back(v);types.push_back(t);
            node.kind=6;node.count=static_cast<std::uint32_t>(keys.size());node.keys=keys.data();node.values=values.data();node.types=types.data();}
        void Text(std::uint64_t k,const char* v){Put(k,4,reinterpret_cast<std::uint64_t>(v));}
        void Number(std::uint64_t k,float v){Put(k,2,std::bit_cast<std::uint32_t>(v));}
    };
    Object page,group,source,over,after,empty;
    group.Text(Sid("name"),"otherFlow");group.Text(Sid("guid"),"c97e6db599e3b54e999539b30a61f82b");
    group.Number(HeightKey,434);group.Number(Sid("flowSpacing"),70);
    source.Text(Sid("name"),"buttonNewRun");source.Text(Sid("guid"),"7a47231396d5484c8eb485abea428cba");
    source.Text(Sid("class"),"Reference");source.Text(Sid("source"),"menu/components/button-default_autobright_lock.widget");
    source.Text(Sid("parent"),"c97e6db599e3b54e999539b30a61f82b");
    source.Text(LabelKey,"NEW");source.Number(HeightKey,56);source.Number(OffsetYKey,0);
    over.Text(Sid("dataSource"),"New Run");source.Put(OverrideKey,6,reinterpret_cast<std::uint64_t>(&over.node));
    after.Text(Sid("parent"),"c97e6db599e3b54e999539b30a61f82b");after.Number(OffsetYKey,126);
    std::array<std::uint64_t,29> entries;entries.fill(reinterpret_cast<std::uint64_t>(&empty.node));
    std::array<std::uint8_t,29> types;types.fill(6);entries[11]=reinterpret_cast<std::uint64_t>(&group.node);
    entries[24]=reinterpret_cast<std::uint64_t>(&source.node);entries[25]=reinterpret_cast<std::uint64_t>(&after.node);
    Container nodes{};nodes.kind=5;nodes.count=29;nodes.values=entries.data();nodes.types=types.data();
    page.Put(NodesKey,5,reinterpret_cast<std::uint64_t>(&nodes));std::uint64_t root=reinterpret_cast<std::uint64_t>(&page.node);std::uint8_t type=6;
    Container doc{};doc.kind=5;doc.count=1;doc.values=&root;doc.types=&type;
    using namespace native_join;
    const bool previous=setup::enabled;
    const auto stock=ui::originalMessage;
    static unsigned forwarded;
    ui::originalMessage=[](void*,const void*){++forwarded;};
    const bool active=shared.ports.active,pending=shared.ports.pending;
    auto node=[&](int i){return reinterpret_cast<Container*>(nodes.values[i]);};
    for(bool paired:{false,true}){
        setup::enabled=paired;
        PagePatch patch;
        Require(ui::InstallDocument(&patch,&doc)&&nodes.count==31&&node(24)==&source.node,"solo plus two co-op rows");
        Require(IsString(node(25),Sid("name"),paired?"buttonCopyJoinCode":"buttonDirectInternet")&&
                IsString(node(25),LabelKey,paired?"NATIVE_COOP_COPY_JOIN_CODE":"NATIVE_COOP_DIRECT_INTERNET")&&
                IsString(node(26),Sid("name"),"buttonJoinRun")&&IsString(node(26),LabelKey,"NATIVE_COOP_JOIN_RUN"),"menu order");
        for(unsigned i=0;i<nodes.count;++i)
            Require(!IsString(node(i),Sid("name"),paired?"buttonDirectInternet":"buttonCopyJoinCode"),"absent action");
        for(int i:{25,26}){
            Require(IsString(node(i),Sid("parent"),"c97e6db599e3b54e999539b30a61f82b")&&
                    IsString(node(i),Sid("source"),"menu/components/button-default_autobright_lock.widget")&&
                    IsString(reinterpret_cast<Container*>(node(i)->values[Field(node(i),OverrideKey)]),Sid("dataSource"),""),
                    "native focus group and detached override");
        }
        for(int i=24;i<=27;++i)
            Require(node(i)->values[Field(node(i),OffsetYKey)]==std::bit_cast<std::uint32_t>(126.f*static_cast<float>(i-24)),"continuous rows");
        Require(node(11)->values[Field(node(11),HeightKey)]==std::bit_cast<std::uint32_t>(686.f),"two-row height");
        bool found{};
        Require(std::string_view(ui::LocalizeHook(nullptr,paired?CopyLabel:DirectLabel,&found))==(paired?"HOST":"INVITE")&&found&&
                std::string_view(ui::LocalizeHook(nullptr,JoinLabel,&found))==(paired?"JOIN":"JOIN RUN"),"visible labels");
        std::array<std::uint64_t,40> msg{CopyButton};
        forwarded=0;shared.ports.active=true;shared.ports.pending=false;
        ui::MessageHook(&doc,msg.data());
        Require(shared.ports.pending==paired&&!forwarded,"only HOST can use the COPY slot");
        shared.ports.active=false;
        if(!paired){
            ui::MessageHook(&doc,msg.data());
            Require(!forwarded&&!ui::modal.page,"retired click consumed");
        }
        msg[0]=Sid("messageBoxCancel");
        ui::MessageHook(&doc,msg.data());
        Require(forwarded==1,"ordinary Back reaches stock once");
        patch.Restore();
        Require(nodes.count==29&&nodes.values==entries.data()&&nodes.types==types.data()&&IsString(&over.node,Sid("dataSource"),"New Run"),"native document restored");
    }
    shared.ports.active=active;shared.ports.pending=pending;
    ui::originalMessage=stock;setup::enabled=previous;
    struct Focus {
        std::array<std::uint64_t,40> widget{};
        std::uintptr_t focus{};
        std::uintptr_t Find(std::uintptr_t){return reinterpret_cast<std::uintptr_t>(widget.data());}
        bool Within(std::uintptr_t child,std::uintptr_t){return child==Find(0);}
        std::uintptr_t Focused(){return focus;}
        void Take(std::uintptr_t target){focus=target;}
    } ops;
    ui::FocusReturn back;back.Request(&doc,7,10);
    auto step=[&](unsigned frame,bool busy){
        return back.Step(7,frame,true,true,busy,[](void*){return true;},[&](void* p){return ui::RestoreJoinFocusWith(p,ops);});
    };
    ops.widget[0x128/8]=JoinButton;
    Require(!step(11,true)&&!step(12,false)&&!ops.focus&&step(13,false)==1&&ops.focus==ops.Find(0)&&!back.page,
            "focus returns to JOIN RUN after the dialog settles");
    std::cout<<"PASS r674 HOST then JOIN rows, solo retained and menu document restored\n";
    std::cout<<"PASS r799 INVITE then JOIN RUN, no COPY action, native spacing, Back and focus return\n";
}
inline void Discovery() {
    WSADATA data{};Require(WSAStartup(MAKEWORD(2,2),&data)==0,"SSDP fixture sockets");
    struct End{~End(){WSACleanup();}} end;
    const auto ip=INADDR_LOOPBACK;
    Require(!ij::RouterURL("http://example.invalid/a",ip)&&!ij::RouterURL("http://127.0.0.2/a",ip)&&
        !ij::RouterURL("http://127.0.0.1:65536/a",ip)&&!ij::RouterURL("http://127.0.0.1@other.invalid/a",ip),"off-gateway URL rejected");
    struct Socket{SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);~Socket(){if(s!=INVALID_SOCKET)closesocket(s);}} server;
    sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(ip);
    Require(server.s!=INVALID_SOCKET&&bind(server.s,reinterpret_cast<const sockaddr*>(&addr),sizeof(addr))==0,"loopback responder bind");
    int size=sizeof(addr);Require(!getsockname(server.s,reinterpret_cast<sockaddr*>(&addr),&size),"responder port");
    const DWORD timeout=3000;Require(!setsockopt(server.s,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&timeout),sizeof(timeout)),"responder timeout");
    bool observed{};
    std::jthread reply([&]{
        char query[512]{};sockaddr_in from{};int bytes=sizeof(from);
        const int n=recvfrom(server.s,query,sizeof(query),0,reinterpret_cast<sockaddr*>(&from),&bytes);
        if(n<=0||from.sin_addr.s_addr!=htonl(ip)||!std::string_view(query,n).starts_with("M-SEARCH * HTTP/1.1\r\n"))return;
        constexpr std::string_view packet="HTTP/1.1 200 OK\r\nLOCATION: http://127.0.0.1:1234/root.xml\r\n\r\n";
        observed=sendto(server.s,packet.data(),static_cast<int>(packet.size()),0,reinterpret_cast<sockaddr*>(&from),bytes)==static_cast<int>(packet.size());
    });
    const auto url=ij::DiscoverURL({ip,ip},ip,ntohs(addr.sin_port),{});reply.join();
    Require(observed&&url=="http://127.0.0.1:1234/root.xml","actual SSDP request and reply");
    const auto before=GetTickCount64();
    Require(ij::DiscoverURL({ip,ip},ip,ntohs(addr.sin_port),{}).empty(),"absent SSDP response");
    const auto elapsed=GetTickCount64()-before;
    Require(elapsed>=1900&&elapsed<=2250,"absolute two-second discovery deadline");
    std::cout<<"PASS r270 loopback SSDP request, gateway-only locations and discovery deadline\n";
}
inline void Run(){States();CopyDialogMessageLength();Menu();Ingress();Discovery();}
}
