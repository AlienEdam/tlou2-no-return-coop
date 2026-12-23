#pragma once
#include "../src/lib/join-run/direct_service.hpp"
#include "../src/lib/join-run/direct_dns.hpp"
#include "../src/lib/join-run/network.hpp"
#include "../src/lib/join-run/hideout_paste.hpp"
#include "public_join.hpp"
#include "rendezvous.hpp"
#include "../src/status_quit.hpp"
#include <deque>

namespace direct_internet_tests {
using namespace native_join;
using direct::Code;
using direct::Path;
using join_flow::Datagram;
using join_flow::Endpoint;
using join_flow::Span;
using r258_public_join_tests::Check;
constexpr Endpoint servers[]={{0x34000001,3478},{0x35000001,19302},{0x36000001,443}};
constexpr Endpoint hostEp{0x08080801,45555},guestEp{0x09090902,65535};
inline void ListenerStartup(){
    static bool revoked{};
    join_flow::WindowConfig cfg;cfg.window=true;cfg.codeOff=true;cfg.bridgePort=28771;
    Check(!networkActivity.Idle()&&network.Configure(cfg,+[]{revoked=true;})&&network.Idle(),
          "only a configured, dormant join service can certify idle");
    struct Port {
        bool attempted{},closedBeforeBind{};
        void emplace(int){
            attempted=true;closedBeforeBind=revoked&&!networkActivity.Idle();
            throw std::runtime_error("simulated port conflict");
        }
    } port;
    Check(!network.OpenListeners(port,0)&&port.attempted&&port.closedBeforeBind&&!network.Idle(),
          "bind failure is still a terminal network start");
    for(bool first:{true,false}){
        shared.ready=true;shared.menuHooks=true;shared.addressPending=true;shared.ports.active=false;
        struct DataPort {bool fail;void emplace(int){if(fail)throw std::runtime_error("busy");}} data{first};
        bool second=false;
        Check(!network.OpenListeners(data,0,[&]{second=true;return false;})&&second!=first,"separate bind failures");
        network.LatePortFailure();
        Check(!shared.ready&&!shared.menuHooks&&!shared.addressPending&&shared.ports.active,"controls survived failed bind");
        int closed=0,shown=0;
        auto service=[&](bool address,bool modal){
            shared.ports.Service(address,modal,true,[&]{++closed;},[&]{++shown;return true;});
        };
        service(true,true);service(false,true);Check(closed==1&&!shown,"failed bind prompt order");
        service(false,false);service(false,false);Check(shown==1,"one visible port error");
    }
    namespace quit=standalone::status_quit;
    quit::drained=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    bool signaled=false;
    {
        quit::Workers workers;
        quit::requested=true;
        Check(workers.Stopping(false)&&!workers.resolver.joinable()&&!workers.lobby.joinable(),"idle quit started workers");
        workers.gateway=std::jthread([&]{signaled=WaitForSingleObject(quit::drained,1500)==WAIT_OBJECT_0;});
    }
    CloseHandle(quit::drained);quit::drained=nullptr;quit::requested=false;
    Check(signaled,"quiet exit waited behind router cleanup");
    std::puts("PASS r549 both delayed port conflicts, prompt dismissal, idle quit and completion before router cleanup");
    std::puts("PASS join service revokes idle before LAN bind and stays closed on listener failure");
}
inline std::wstring Wide(const std::string& text){return {text.begin(),text.end()};}

inline Datagram Response(const stun::Transaction& id,Endpoint mapped){
    const auto request=stun::Binding(id);
    Datagram wire(request.begin(),request.end());
    wire[0]=1;wire[3]=12;
    const auto ip=mapped.ip^stun::Cookie;
    const auto port=mapped.port^(stun::Cookie>>16);
    wire.insert(wire.end(),{0,32,0,8,0,1,static_cast<uint8_t>(port>>8),static_cast<uint8_t>(port),
        static_cast<uint8_t>(ip>>24),static_cast<uint8_t>(ip>>16),static_cast<uint8_t>(ip>>8),static_cast<uint8_t>(ip)});
    return wire;
}
inline void DiscoveryChecks(){
    stun::Discovery d;
    d.Begin({servers[0],servers[1],servers[2]},100);
    unsigned sends{};
    const auto send=[&](Endpoint,std::span<const uint8_t> wire){Check(wire.size()==20&&wire[0]==0&&wire[1]==1&&wire[3]==0,"STUN only sends a bare binding");++sends;};
    d.Tick(100,send);Check(sends==2,"independent primary STUN requests");
    auto one=Response(d.probes[0].id,guestEp);
    auto wrong=one;wrong[9]^=1;
    Check(!d.Observe(servers[1],one,101)&&!d.Observe(servers[0],wrong,101),"STUN transaction and source pinned");
    auto bad=one;bad[23]=9;Check(!stun::Mapped(bad,d.probes[0].id).port,"truncated STUN attribute padding");
    bad=one;bad[25]=2;Check(!stun::Mapped(bad,d.probes[0].id).port,"wrong STUN address family");
    for(auto ip:{0x0a000001u,0x64400001u,0x647fffffu,0xac100001u,0xc0a80101u,0x7f000001u,0xe0000001u,0xc6120001u})
        Check(!stun::Mapped(Response(d.probes[0].id,{ip,5000}),d.probes[0].id).port,"nonpublic STUN candidate");
    Check(d.Observe(servers[0],one,102)&&d.First()==guestEp&&!d.Observe(servers[0],one,103),"XOR public endpoint up to port 65535");
    Check(d.Count()==1&&std::string_view(d.Mapping())=="unknown","one observer is inconclusive");
    d.Tick(2200,send);
    Check(d.probes[2].sent&&d.Observe(servers[2],Response(d.probes[2].id,guestEp),2201)&&d.Finished(2201)&&
        std::string_view(d.Mapping())=="endpoint_independent_observed","fallback independent observer with stable endpoint");
    Check(std::string_view(d.Upstream(0x64400001))=="shared_carrier_range"&&std::string_view(d.Upstream(0xc0a80001))=="private_router_wan"&&
        std::string_view(d.Upstream(hostEp.ip))=="router_stun_ip_mismatch"&&std::string_view(d.Upstream(guestEp.ip))=="router_stun_ip_agree","upstream evidence");
    d.Begin({servers[0],{servers[0].ip,4000},servers[2]},5000);d.Tick(5000,send);
    for(unsigned i=0;i<2;++i)Check(d.Observe(d.probes[i].server,Response(d.probes[i].id,hostEp),5001),"same-IP STUN accepted");
    Check(d.Count()==1&&!d.Finished(5001),"two ports of one observer are not two independent observers");
    d.Tick(7500,send);d.Observe(servers[2],Response(d.probes[2].id,{hostEp.ip,50001}),7501);
    Check(std::string_view(d.Mapping())=="destination_dependent_observed","destination-specific mapping evidence");
    d.Begin({servers[0],servers[1],servers[2]},10000);d.Tick(10000,send);d.Tick(17500,send);
    Check(d.Finished(17500)&&!d.First().port&&!d.Observe(servers[0],Response(d.probes[0].id,hostEp),17501),"STUN timeout rejects stale replies");
}

enum class Mapping { Independent,Address,Symmetric };
enum class Filter { Any,Address,Exact };
struct Nat {
    struct Entry {Endpoint key{},external{};std::vector<Endpoint> sent;};
    Mapping mapping;Filter filter;uint32_t ip;std::vector<Entry> entries;
    Endpoint Send(Endpoint to){
        Endpoint key=mapping==Mapping::Independent?Endpoint{}:mapping==Mapping::Address?Endpoint{to.ip,0}:to;
        auto iter=std::find_if(entries.begin(),entries.end(),[&](const Entry& e){return e.key==key;});
        if(iter==entries.end()){
            entries.push_back({key,{ip,static_cast<uint16_t>(45001+entries.size()*571)},{}});
            iter=std::prev(entries.end());
        }
        if(std::find(iter->sent.begin(),iter->sent.end(),to)==iter->sent.end())iter->sent.push_back(to);
        return iter->external;
    }
    bool Admits(Endpoint to,Endpoint from)const{
        for(const auto& e:entries)if(e.external==to){
            if(filter==Filter::Any)return true;
            for(auto dest:e.sent)if(dest.ip==from.ip&&(filter==Filter::Address||dest.port==from.port))return true;
        }
        return false;
    }
};
struct Flight {unsigned sender;Endpoint from,to;Datagram wire;};
inline bool Trial(Mapping a,Filter af,Mapping b,Filter bf,unsigned delay,unsigned loss,bool manual=true,bool automaticFallback=false,bool* shown=nullptr,bool shortJoin=false,unsigned fault=0){
    Nat nat[]={{a,af,hostEp.ip,{}},{b,bf,guestEp.ip,{}}};
    direct::Service seats[2];
    bool offered=false;
    join_flow::Nonce secret{};secret[5]=13;
    std::array<Endpoint,2> advertised{};
    for(unsigned seat=0;seat<2;++seat){
        stun::Discovery d;d.Begin({servers[0],servers[1],servers[2]},100);
        d.Tick(100,[&](Endpoint server,Span){nat[seat].Send(server);});
        for(unsigned i=0;i<2;++i)d.Observe(servers[i],Response(d.probes[i].id,nat[seat].Send(servers[i])),101);
        advertised[seat]=d.First();Check(advertised[seat].port!=0,"fixture STUN observation");
        seats[seat].path.Begin(seat==1,secret,110);
    }
    const Code offer{false,advertised[0],secret};
    auto parsed=Code::Read(Wide(offer.Text()));Check(parsed&&parsed->endpoint==advertised[0],"host code round trip");
    seats[1].path.Target(parsed->endpoint,110);
    auto answer=Code::Read(Wide(Code{true,advertised[1],direct::ReplyTag(secret,advertised[1])}.Text()));
    Check(answer.has_value(),"guest reply round trip");
    std::deque<Flight> queue;unsigned dropped{};
    if(shortJoin)rendezvous_tests::ExchangeCodes(seats[0],seats[1],advertised[0],advertised[1]);
    uint64_t first=shortJoin?10500:110;
    if(fault)first=rendezvous_tests::RecoverLeg(seats[0],seats[1],advertised[0],advertised[1],fault);
    for(uint64_t at=first;at<=first+20000;at+=50){
        if(manual&&at==110+delay*100)Check(seats[0].path.Answer(*answer,at),"manual answer authenticated");
        if(automaticFallback&&!offered&&seats[1].path.NeedsReply(at)){
            Check(at==6110,"fallback first offered six seconds after the guest pastes");
            offered=true;if(shown)*shown=true;
            Check(seats[0].HideoutReply(true,true,Wide(answer->Text()),at),"host accepts reply in hideout");
        }
        const auto send=[&](unsigned seat,Endpoint to,Span bytes){
            const auto from=nat[seat].Send(to);
            if(dropped<loss){++dropped;return;}
            queue.push_back({seat,from,to,{bytes.begin(),bytes.end()}});
        };
        for(unsigned i=0;i<2;++i)seats[i].path.Tick(at,[&](Endpoint to,Span bytes){send(i,to,bytes);});
        const auto count=queue.size();
        for(std::size_t i=0;i<count;++i){
            auto f=std::move(queue.front());queue.pop_front();const unsigned seat=1-f.sender;
            if(nat[seat].Admits(f.to,f.from))
                seats[seat].path.Receive(f.from,f.wire,at,[&](Endpoint to,Span bytes){send(seat,to,bytes);});
        }
        if(seats[0].path.peer.port&&seats[1].path.peer.port)
            return seats[0].path.peer==nat[1].Send(seats[1].path.peer)&&seats[1].path.peer==nat[0].Send(seats[0].path.peer);
    }
    return false;
}
inline void NatMatrix(){
    using M=Mapping;using F=Filter;
    struct Scenario{const char* name;M a;F af;M b;F bf;bool manual,works;};
    const Scenario cases[]={
        {"stable mapping, exact filtering on both",M::Independent,F::Exact,M::Independent,F::Exact,true,true},
        {"stable address filter, address-dependent guest",M::Independent,F::Address,M::Address,F::Exact,true,true},
        {"stable address filter, symmetric guest",M::Independent,F::Address,M::Symmetric,F::Exact,true,true},
        {"stable exact filter, symmetric guest",M::Independent,F::Exact,M::Symmetric,F::Exact,true,false},
        {"address-dependent and symmetric, exact filters",M::Address,F::Exact,M::Symmetric,F::Exact,true,false},
        {"two symmetric mappings, exact filters",M::Symmetric,F::Exact,M::Symmetric,F::Exact,true,false},
        {"one code, reachable host",M::Independent,F::Any,M::Symmetric,F::Exact,false,true},
        {"one code, both exact filters",M::Independent,F::Exact,M::Independent,F::Exact,false,false}};
    for(const auto& c:cases){
        unsigned successes{};
        for(unsigned skew=0;skew<=12;++skew)for(unsigned loss=0;loss<=2;++loss)
            if(Trial(c.a,c.af,c.b,c.bf,skew,loss,c.manual))++successes;
        std::printf("NAT fixture %s | %u/39\n",c.name,successes);
        Check(successes==(c.works?39u:0u),c.name);
    }
}

inline void HideoutClipboard(){
    struct Clipboard {
        std::wstring text;
        unsigned reads{};
        bool readable=true;
        bool Read(std::wstring& value){++reads;if(readable)value=text;return readable;}
    } clipboard;
    auto session=std::make_unique<Shared>();
    direct::Service host;
    join_flow::Nonce secret{};secret[0]=42;
    host.path.Begin(false,secret,100);
    const HWND game=reinterpret_cast<HWND>(&host),other=reinterpret_cast<HWND>(&clipboard);
    ui::PasteWindow window{game,other,false};
    unsigned hints{};
    const auto paste=[&]{
        if(ui::HideoutPasteNeedsHint(*session,host,[&]{return window;},clipboard,200))++hints;
    };
    clipboard.text=L"DR1-bad";
    paste();window.foreground=game;window.minimized=true;paste();
    Check(!clipboard.reads&&!hints,"background and minimized hideouts never read or prompt");
    window.minimized=false;
    clipboard.text=L" ordinary message ";paste();
    clipboard.text=L"  ";paste();
    clipboard.text=L"DR1-bad";clipboard.readable=false;paste();clipboard.readable=true;
    Check(clipboard.reads==3&&!hints,"unrelated, blank and unavailable clipboard contents are silent");
    clipboard.text=L"  dR1-bad  ";paste();
    clipboard.text=L"\tdH1-wrong role\n";paste();
    clipboard.text=L" "+std::wstring(51,L'X')+L" ";paste();
    Check(hints==3,"trimmed reply prefix, invite prefix and 51-character attempts get a hint");
    clipboard.text=L" "+Wide(Code{true,guestEp,direct::ReplyTag(secret,guestEp)}.Text())+L"\r\n";
    paste();
    Check(host.path.candidate==guestEp&&hints==3,"padded authenticated reply is accepted silently");
    host.path.Bind(join_flow::Bytes32{},201);
    Check(session->flow.CanHost()&&host.path.paired,"fixture isolates the paired path guard");
    const auto reads=clipboard.reads;
    clipboard.text=L"DR1-bad";paste();
    Check(clipboard.reads==reads&&hints==3,"paired foreground host never reads or prompts");
    std::puts("PASS hideout paste guards the clipboard and limits hints to attempted codes");
}
inline void OneCode(){
    using M=Mapping;using F=Filter;
    bool shown=false;
    Check(Trial(M::Independent,F::Any,M::Symmetric,F::Exact,0,2,false,true,&shown)&&!shown,
          "reachable host connects before any reply is shown");
    Check(Trial(M::Independent,F::Exact,M::Independent,F::Exact,0,2,false,true,&shown)&&shown,
          "two blocked filters connect through the delayed hideout fallback");
    direct::Service host,guest;
    host.Begin(false,{},0,100);host.path.advertised=hostEp;
    const auto invite=host.LocalCode();const auto offer=Code::Read(Wide(invite));Check(bool(offer),"host invitation");
    host.HostScene(true,false);host.HostScene(false,false);
    auto noSend=[](Endpoint,Span){throw std::runtime_error("invalid or expired proof produced a response");};
    host.path.Tick(900000,noSend);Check(host.LocalCode()==invite,"host offer outlives ten minutes and loading");
    const auto answer=Code{true,guestEp,direct::ReplyTag(offer->value,guestEp)};
    auto forged=answer;forged.value[0]^=1;
    Check(!host.HideoutReply(true,true,Wide(forged.Text()),900001)&&!host.HideoutReply(false,true,Wide(answer.Text()),900001)&&
          !host.HideoutReply(true,false,Wide(answer.Text()),900001),"hideout paste checks role, scene and invitation MAC");
    Check(host.HideoutReply(true,true,Wide(answer.Text()),900002),"valid manual fallback accepted");
    host.path.Tick(990002,noSend);Check(host.LocalCode()==invite&&!host.path.candidate.port,"expired punch rearms same host invite");
    Datagram staleConfirmation,oldSessionProbe;
    for(unsigned attempt=1;attempt<=2;++attempt){
        const uint64_t start=1000000+attempt*100000;
        guest.Begin(true,*offer,attempt,start);
        Check(guest.guestTicket==attempt&&guest.path.punchUntil==start+90000&&!guest.path.NeedsReply(start+5999),"fresh guest attempt budget");
        if(attempt==2){
            host.path.Receive(guestEp,staleConfirmation,start,noSend);
            host.path.Receive(guestEp,oldSessionProbe,start,noSend);
            Check(!host.path.peer.port,"departed guest's old proof and session key cannot rejoin");
        }
        Datagram challenge,proof;
        host.path.Receive(guestEp,guest.path.Packet(1,{}),start,[&](Endpoint,Span d){challenge.assign(d.begin(),d.end());});
        if(attempt==2){
            host.path.Receive(guestEp,staleConfirmation,start+1,noSend);Check(!host.path.peer.port,"old proof cannot solve the new challenge");
        }
        guest.path.Receive(hostEp,challenge,start+1,[&](Endpoint,Span d){if(d[5]==3)proof.assign(d.begin(),d.end());});
        host.path.Receive(guestEp,proof,start+2,noSend);
        Check(host.path.peer==guestEp,"same DH1 nominates the guest after a fresh exchange");
        staleConfirmation=proof;
        join_flow::Bytes32 exchange{};exchange[0]=static_cast<uint8_t>(attempt);
        host.path.Bind(host.path.AppKey(exchange),start+3);guest.path.Bind(guest.path.AppKey(exchange),start+3);
        oldSessionProbe=guest.path.Packet(1,{});
        host.EndConnection(false,start+5);
        Check(host.LocalCode()==invite&&!host.path.peer.port&&!host.path.paired,"guest leave retains only host offer");
    }
    host.HostScene(false,true);Check(!host.Hosting()&&!host.HideoutReply(true,true,Wide(answer.Text()),1500000),"leaving the run revokes invite");
    host.Begin(false,{},0,1600000);host.path.Receive(guestEp,guest.path.Packet(1,{}),1600001,noSend);
    Check(!host.HideoutReply(true,true,Wide(answer.Text()),1600002),"reply from a previous hosting session refused");
    host.Clear();Check(!host.path.active,"explicit host cancel revokes invitation");
    std::puts("PASS one-code direct join, delayed hideout reply, reusable hosting and expired proof rejection");
}
inline void WireChecks(){
    using namespace r258_public_join_tests;
    Winsock winsock;
    ej::Udp hostSocket(Address(Loopback,0)),guestSocket(Address(Loopback,0));
    Path h,g;join_flow::Nonce secret{};secret[0]=23;
    h.Begin(false,secret,100);g.Begin(true,secret,100);
    auto offer=Code::Read(Wide(Code{false,hostEp,secret}.Text()));
    auto reply=Code::Read(Wide(Code{true,guestEp,direct::ReplyTag(secret,guestEp)}.Text()));
    Check(offer&&reply&&reply->endpoint==guestEp,"direct codes support an arbitrary translated port");
    address_entry::Attempt input;input.ticket=9;input.port=28775;
    Check(input.Accept(9,Wide(offer->Text()))&&input.directCode&&!input.directCode->reply,"JOIN RUN accepts an invitation");
    auto altered=*reply;altered.endpoint.port--;
    Check(!h.Answer(altered,200)&&h.Answer(*reply,200),"modified reply cannot select an endpoint");
    g.Target(offer->endpoint,200);
    auto noSend=[](Endpoint,Span){throw std::runtime_error("unexpected UDP response");};
    h.Receive(guestEp,h.Packet(1,{}),201,noSend);
    auto fake=g.Packet(1,{});fake.back()^=1;h.Receive(guestEp,fake,202,noSend);
    auto wrongRole=g.Wrap(Datagram{'N','R','J','P',1});Check(h.Unwrap(guestEp,wrongRole).empty(),"unverified peer cannot supply setup data");
    Datagram challenge,confirmation;
    h.Receive(guestEp,g.Packet(1,{}),203,[&](Endpoint,Span d){challenge.assign(d.begin(),d.end());});
    g.Receive(hostEp,challenge,204,[&](Endpoint,Span d){if(d[5]==3)confirmation.assign(d.begin(),d.end());});
    Check(!confirmation.empty(),"peer answers a fresh challenge");
    h.Receive({guestEp.ip,44001},confirmation,205,noSend);Check(!h.peer.port,"proof bound to source");
    h.Receive(guestEp,confirmation,4000,noSend);Check(!h.peer.port,"late confirmation cannot nominate");
    h.Receive(guestEp,g.Packet(1,{}),4100,[&](Endpoint,Span d){challenge.assign(d.begin(),d.end());});
    g.Receive(hostEp,challenge,4101,[&](Endpoint,Span d){if(d[5]==3)confirmation.assign(d.begin(),d.end());else h.Receive(guestEp,d,4101,[&](Endpoint,Span back){if(back[5]==3)g.Receive(hostEp,back,4102,noSend);});});
    h.Receive(guestEp,confirmation,4102,noSend);
    Check(h.peer==guestEp&&g.peer==hostEp,"mutual return reachability");
    auto setup=[&](bool guest,Span payload){
        auto& sender=guest?g:h;auto& receiver=guest?h:g;
        auto wrapped=sender.Wrap(payload);auto corrupt=wrapped;corrupt.back()^=1;
        const auto from=guest?guestEp:hostEp;
        Check(receiver.Unwrap(from,corrupt).empty(),"invite MAC covers setup payload");
        const auto packet=guest?Deliver(guestSocket,hostSocket,wrapped):Deliver(hostSocket,guestSocket,wrapped);
        const auto plain=receiver.Unwrap(from,packet);Check(!plain.empty(),"paired handshake envelope accepted");
        return Datagram(plain.begin(),plain.end());
    };
    Availability request{};
    Check(ReadProbe(setup(true,ProbeWire({false,false,ActiveHandshakeBuild(),731})),request)&&
          !request.reply&&request.nonce==731,"normal availability request follows nominated route");
    Check(ReadProbe(setup(false,ProbeWire({true,true,ActiveHandshakeBuild(),731})),request)&&
          request.reply&&request.available,"normal availability answer follows nominated route");
    join_flow::HostSession host(28775,ActiveHandshakeBuild(),join_flow::PeerScope::DirectUnicast);
    join_flow::ClientSession guest(28775,ActiveHandshakeBuild());host.UseOpenCode(true);host.Start(5000);
    const auto hello=setup(true,guest.Start(5000,hostEp,join_flow::OpenCode));
    const auto ch=host.OnDatagram(5001,guestEp,hello);Check(ch.has_value(),"ECDH host challenge over direct socket");
    const auto proof=guest.OnDatagram(5002,hostEp,setup(false,*ch));Check(proof.has_value(),"ECDH client proof");
    const auto accept=host.OnDatagram(5003,guestEp,setup(true,*proof));Check(accept.has_value(),"ECDH host accepts");
    guest.OnDatagram(5004,hostEp,setup(false,*accept));
    join_flow::Bytes32 hk{},gk{};Check(host.SessionKey(hk)&&guest.SessionKey(gk)&&h.AppKey(hk)==g.AppKey(gk),"matched invite-bound session keys");
    const auto key=h.AppKey(hk);Check(key!=hk,"legacy open handshake key is separate");
    const auto oldProbe=g.Packet(1,{});h.Bind(key,5005);g.Bind(key,5005);
    Control hc,gc;hc.Start(key,false);gc.Start(key,true);Presence p{};p.client=true;p.scene=Scene::Hub;p.look=123;
    auto packet=Deliver(guestSocket,hostSocket,g.Wrap(gc.Encode(ControlKind::State,p)));
    auto forged=packet;forged.back()^=4;ControlMessage msg{};
    Check(!hc.Receive(h.Unwrap(guestEp,forged),5007,msg)&&hc.Receive(h.Unwrap(guestEp,packet),5008,msg)&&
        msg.presence.look==123&&!hc.Receive(h.Unwrap(guestEp,packet),5009,msg),"native control MAC and replay protection");
    ej::Signer signer(key);ej::Message movement{};movement.role=ej::Role::Join;movement.sender=132;
    const auto signedGame=signer.Sign(movement);
    const auto raw=Deliver(guestSocket,hostSocket,signedGame);
    ej::PairedRunAddress route;ej::Session encounter(ej::Role::Host,15);
    Check(route.Configure(guestEp.ip,28775,ej::Role::Host)&&route.Accept(Address(guestEp.ip,guestEp.port).value,raw,signer,encounter),"same two UDP sockets carry native signed gameplay");
    const Endpoint rebound{guestEp.ip,53777};
    h.Receive(rebound,oldProbe,5010,noSend);h.Receive(rebound,confirmation,5010,noSend);
    Check(h.peer==guestEp&&h.Unwrap(rebound,packet).empty(),"invitation key and earlier confirmation cannot rebind");
    h.Receive(rebound,g.Packet(1,{}),5011,[&](Endpoint,Span d){challenge.assign(d.begin(),d.end());});
    g.Receive(hostEp,challenge,5012,[&](Endpoint,Span d){if(d[5]==3)confirmation.assign(d.begin(),d.end());});
    h.Receive(rebound,confirmation,5013,noSend);
    Check(h.peer==rebound&&h.Unwrap(guestEp,packet).empty(),"fresh session-key return proof switches exact endpoint");
    unsigned keep=0;auto count=[&](Endpoint to,Span){Check(to==rebound,"keepalive destination");++keep;};
    h.Tick(5015,count);h.Tick(20014,count);h.Tick(20015,count);Check(keep==2,"15 second path keepalive");
    Path expired;expired.Begin(true,secret,1);expired.Target(guestEp,2);expired.Tick(90002,noSend);
    Check(!expired.active&&!expired.Answer(*reply,90003),"90 second timeout and stale answer");
    direct::Diagnostics report;report.mapping="destination_dependent_observed";report.upstream="router_stun_ip_mismatch";report.observers=2;
    Check(report.UI().find("differ")!=std::string::npos&&report.Json().find("stunObservers\":2")!=std::string::npos&&
        report.Json().find(offer->Text())==std::string::npos,"redacted UI and machine-readable diagnosis");
}
// Only the loopback boundary translates source addresses. ReceiveNow, ingress, STUN and
// signed native gameplay use the same implementations and UDP sockets as the runtime.
inline Endpoint filterSender{};
inline std::size_t consumedControl{};
inline stun::Discovery* localDiscovery{};
inline bool FilterLocal(const sockaddr_in& source,Span wire,std::uint64_t){
    if(ntohs(source.sin_port)!=filterSender.port)return false;
    if(stun::Marker(wire))return localDiscovery->Observe(servers[0],wire,101);
    if(direct::Prefix(wire,"NDJ1")){consumedControl=wire.size();return true;}
    return false;
}
inline void SameSocketIngress(){
    using namespace r258_public_join_tests;
    Winsock winsock;
    // A numeric literal exercises Winsock's real overlapped API without contacting any provider.
    Check(direct::ResolveStunServer(L"8.8.8.1",hostEp.port,{})==hostEp,"bounded Winsock resolver accepts a public IPv4 literal");
    std::stop_source stopped;stopped.request_stop();
    Check(!direct::ResolveStunServer(L"8.8.8.1",3478,stopped.get_token()).port&&
          !direct::ResolveStunServer(L"127.0.0.1",3478,{}).port,"resolver cancellation and private-address rejection");
    ej::Udp listener(Address(Loopback,0)),remote(Address(Loopback,0));
    const auto dest=Address(Loopback,listener.Port()),src=Address(Loopback,remote.Port());
    // The existing co-op death scene must reach the signed gameplay decoder.
    const Datagram deathScene{'N','D','C','1',1,0,0,0,0};
    Check(!network.DirectDatagram(src.value,deathScene,101),"death scene bypasses direct control filter");
    stun::Discovery d;localDiscovery=&d;filterSender={Loopback,remote.Port()};consumedControl=0;
    listener.Ingress(nullptr);listener.DirectFilterForSocket(&FilterLocal);
    d.Begin({servers[0],{},{}},100);
    d.Tick(100,[&](Endpoint,Span request){
        const auto received=Deliver(listener,remote,request);
        stun::Transaction tx{};std::copy_n(received.begin()+8,tx.size(),tx.begin());
        Check(remote.Send(dest,Response(tx,guestEp)),"return STUN on the same socket");
    });
    std::array<uint8_t,128> data{};sockaddr_in from{};
    const auto wait=[&](auto done){
        const auto end=GetTickCount64()+2000;
        do{const int count=listener.ReceiveNow(from,data);if(done(count))return;Sleep(1);}while(GetTickCount64()<end);
        throw std::runtime_error("direct game socket demultiplex timeout");
    };
    wait([&](int){return d.Count()==1;});Check(d.First()==guestEp,"STUN reaches its observer before pairing");
    Datagram large(4210,1);std::memcpy(large.data(),"NDJ1",4);
    Check(remote.Send(dest,large),"send full-size direct control datagram");
    wait([&](int){return consumedControl==large.size();});
    const Datagram ordinary{'N','R','P','L',4};Check(remote.Send(dest,ordinary),"send unpaired gameplay");
    wait([](int n){return n==0;});
    listener.Ingress(&src);Check(remote.Send(dest,ordinary),"send paired gameplay through same socket");
    wait([&](int n){return n==int(ordinary.size())&&std::equal(ordinary.begin(),ordinary.end(),data.begin());});
    Check(remote.Send(dest,deathScene),"send co-op death scene on the paired socket");
    wait([&](int size){return size==int(deathScene.size())&&std::equal(deathScene.begin(),deathScene.end(),data.begin());});
    std::puts("PASS direct join control and co-op death scenes have distinct wire markers");
    listener.DirectFilterForSocket(nullptr);localDiscovery=nullptr;
}
// Run the HTTP and UDP paths together. Neither NAT accepts a source until
// that exact address and port has received an outbound packet.
inline void HideoutReset(){
    using namespace rendezvous_tests;
    for(bool race:{false,true}){
        Nat nat[]={{Mapping::Independent,Filter::Exact,hostEp.ip,{}},{Mapping::Independent,Filter::Exact,guestEp.ip,{}}};
        const auto a=nat[0].Send(servers[0]),b=nat[1].Send(servers[0]);
        Room room(a);auto& host=room.svc;
        Visitor guest(host.lobby.code,100);
        Route hostRoute(room.bus,true),guestRoute(room.bus,false);
        hostRoute.failB=!race;
        std::deque<Flight> queue;
        bool entered=false,connected=false;
        const auto original=host.lobby;
        for(std::uint64_t now=100;now<35000;now+=250){
            if(!guest.svc.path.peer.port&&guest.Poll(guestRoute,now).remote)guest.svc.path.advertised=b;
            if(!entered&&race){
                auto result=room.server->Step(hostRoute,original,host.LocalCode(),now,100000+now/1000);
                if(result.remote){
                    room.menu->NewRun();
                    lobby::Apply(original,result,host,*room.menu,now,room.server.get());
                    Check(!host.path.candidate.port,"reset raced Apply");
                    for(auto& topics:room.bus.topics)topics.clear();
                    Pump(*room.server,hostRoute,host,*room.menu,now);
                    host.EndConnection(false,now);room.menu->resetPending=false;
                    host.HostScene(true,false);room.menu->local.scene=Scene::Hub;
                    entered=true;
                    Pump(*room.server,hostRoute,host,*room.menu,now);
                    Check(host.path.candidate==b,"worker applies retained reply without provider replay");
                }
            }else{
                Pump(*room.server,hostRoute,host,*room.menu,now);
                if(!entered&&!hostRoute.lost.empty()){
                    room.Reset(now);entered=true;
                }
            }
            auto& client=guest.svc.path;
            const auto send=[&](unsigned seat,Endpoint to,Span bytes){
                queue.push_back({seat,nat[seat].Send(to),to,{bytes.begin(),bytes.end()}});
            };
            host.path.Tick(now,[&](Endpoint to,Span d){send(0,to,d);});
            client.Tick(now,[&](Endpoint to,Span d){send(1,to,d);});
            for(auto count=queue.size();count;--count){
                auto f=std::move(queue.front());queue.pop_front();
                const auto seat=1-f.sender;
                if(nat[seat].Admits(f.to,f.from))
                    (seat?client:host.path).Receive(f.from,f.wire,now,[&](Endpoint to,Span d){send(seat,to,d);});
            }
            if(host.path.Verified(b)&&client.Verified(a)){connected=true;break;}
        }
        Check(entered&&connected&&host.HostEnteredRun()&&host.lobby.generation==original.generation&&
              host.lobby.code==original.code&&(race||hostRoute.retries==1),"same request punched through both exact filters");
    }
    std::puts("PASS strict filters survive hideout reset during failed offer delivery and between validation and Apply");
}

inline void MultipleRoutes(){
    using namespace rendezvous_tests;
    const Endpoint old{guestEp.ip,45002},fresh{guestEp.ip,45003};
    for(unsigned order=0;order<3;++order){
        Room room(hostEp);
        auto& host=room.svc.path;
        Visitor a(room.svc.lobby.code,100),b(room.svc.lobby.code,3200);
        a.Poll(room.bus,100);room.Poll(1100);
        Check(a.Poll(room.bus,2000).remote.has_value(),"A gets offer");
        a.svc.path.advertised=old;
        if(!order){
            a.Poll(room.bus,2100);
            Check(room.Poll(2200).remote.has_value(),"A completes its exchange before B arrives");
        }
        b.Poll(room.bus,3200);room.Poll(3300);
        Check(b.Poll(room.bus,5000).remote.has_value(),"B gets offer");
        b.svc.path.advertised=fresh;
        const auto prove=[&](Visitor& guest,Endpoint from,std::uint64_t now){
            Datagram challenge;
            host.Receive(from,guest.svc.path.Packet(1,{}),now,[&](Endpoint to,Span data){
                Check(to==from,"challenge to original source");challenge.assign(data.begin(),data.end());
            });
            Check(!challenge.empty(),"candidate receives its own challenge");
            guest.svc.path.Receive(hostEp,challenge,now+1,[&](Endpoint,Span data){
                if(data[5]==3)host.Receive(from,data,now+2,[](Endpoint,Span){});
            });
            Check(host.Verified(from),"independent proof");
        };
        if(!order){
            prove(a,old,5100);
            Check(lobby::CancelJoin(a.svc,*a.menu),"A backs out before pairing");
        }else if(order==1){
            // The stale reply precedes the current one in the same feed.
            a.Poll(room.bus,5100);
        }
        b.Poll(room.bus,5200);
        Check(room.Poll(5300).remote&&host.candidate==fresh,"only current reply accepted");
        if(order==2){
            a.Poll(room.bus,5400);
            Check(!room.Poll(5500).remote,"retired reply after B ignored");
        }
        std::vector<Endpoint> probes;
        host.Tick(5600,[&](Endpoint to,Span d){if(d[5]==1)probes.push_back(to);});
        Check(std::count(probes.begin(),probes.end(),old)==(order?0:1)&&std::count(probes.begin(),probes.end(),fresh)==1,
              "only completed exchanges receive probes");
        prove(b,fresh,5700);
        if(order)prove(a,old,5800);
        const auto setup=b.svc.path.Wrap(ProbeWire({false,false,ActiveHandshakeBuild(),19}));
        Check(!host.Unwrap(fresh,setup).empty(),"verified B remains eligible after A proof");
        host.Bind({},6000,fresh);
        Check(host.peer==fresh&&!host.Verified(old)&&!host.Answer({true,old,direct::ReplyTag(host.secret,old)},6100),
              "pair is pinned to the completing guest");
        probes.clear();host.Tick(6200,[&](Endpoint to,Span){probes.push_back(to);});
        Check(probes.size()==1&&probes.front()==fresh,"only paired peer is probed");
    }
    Path expiry;expiry.Begin(false,{},10);
    for(auto ep:{old,fresh})Check(expiry.Answer({true,ep,direct::ReplyTag(expiry.secret,ep)},ep==old?100:500),"timed reply");
    unsigned count{};
    expiry.Tick(90100,[&](Endpoint to,Span){Check(to==fresh,"old candidate expired independently");++count;});
    Check(count==1,"later route still active");
    std::puts("PASS verified guest departure and both reply orders preserve independent probes, expiry and paired routing");
}
inline void ShortJoin(){
    using M=Mapping;using F=Filter;
    Check(Trial(M::Independent,F::Any,M::Symmetric,F::Exact,0,2,false,false,nullptr,true),"short code reachable host");
    Check(Trial(M::Independent,F::Exact,M::Independent,F::Exact,0,2,false,false,nullptr,true),"short code two exact filters");
    Check(!Trial(M::Symmetric,F::Exact,M::Symmetric,F::Exact,0,0,false,false,nullptr,true),"unsupported pair stays direct only");
    for(unsigned failure=1;failure<=6;++failure)
        Check(Trial(M::Independent,F::Exact,M::Independent,F::Exact,0,2,false,false,nullptr,false,failure),
              "each asymmetric retry reaches strict UDP peers");
    std::puts("PASS strict filters recover request, offer and reply on asymmetric providers after failed and silently dropped posts");
    std::puts("PASS short invite connects reachable and strict-filter peers without a manual reply");
}
inline void Run(){rendezvous_tests::Run();HideoutReset();MultipleRoutes();ShortJoin();HideoutClipboard();OneCode();DiscoveryChecks();NatMatrix();WireChecks();SameSocketIngress();std::puts("PASS direct internet STUN, NAT matrix, authenticated join, shared socket and rebinding");}
}
