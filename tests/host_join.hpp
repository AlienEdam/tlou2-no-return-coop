#pragma once
#include "../src/lib/join-run/main_adapter.hpp"
#include "../src/lib/join-run/address_entry.hpp"
#include <filesystem>
#include <fstream>

namespace host_join_tests {
namespace v=::native_join::setup;
using namespace native_join;
constexpr std::uint32_t Lan=0xc0a82b0a,Outside=0x08080808;
constexpr join_flow::Endpoint Host{Lan,28773},Guest{0xc0a82b0c,28778};
constexpr join_flow::Code Secret{'A','B','C','D','E','F','G','H','J','K'};
inline std::wstring Wide(std::string text){return {text.begin(),text.end()};}

inline void Routes(){
    using internet::MainRoute;
    internet::Adapter wifi{{Lan,0xc0a82b01},8,3,20,true,true,true,true,true,L"Wi-Fi"};
    auto other=wifi;other.route={0x0a000009,0x0a000001};other.index=7;other.name=L"Ethernet";other.interfaceMetric=5;
    for(auto fake:{L"ZeroTier One",L"Tailscale",L"Hyper-V",L"VPN",L"vEthernet",L"VMware",L"VirtualBox",
                   L"Wintun",L"wireguard",L"OpenVPN",L"Tunnel",L"TAP-Windows"}){
        auto bad=other;bad.name=fake;bad.route.address=0x0a21c6d4;
        Check(MainRoute({bad,wifi}).address==Lan&&!MainRoute({bad}).address,"physical default wins over virtual or VPN");
    }
    for(auto flag:{&internet::Adapter::up,&internet::Adapter::hardware,&internet::Adapter::connector,
                   &internet::Adapter::ethernetOrWifi,&internet::Adapter::defaultRoute}){
        auto bad=other;bad.*flag=false;
        Check(!MainRoute({bad}).address&&MainRoute({wifi,bad}).address==Lan,"require up hardware connector and actual default");
    }
    Check(MainRoute({wifi,other}).address==other.route.address&&MainRoute({wifi,other})!=MainRoute({wifi}),"changed default");
    other.routeMetric=30;Check(MainRoute({other,wifi}).address==Lan,"sum interface and route costs");
    other.routeMetric=18;Check(MainRoute({wifi,other}).address==other.route.address&&
        MainRoute({other,wifi}).address==other.route.address,"deterministic ties");
    Check(MainRoute({other,wifi},wifi.route).address==Lan,"old gateway breaks equal cost tie");
    other.route.gateway=0;
    Check(!MainRoute({other}).address&&!MainRoute({}).address,"no guessed interface without default gateway");
    std::cout<<"PASS r674 physical default route, hotspot, multiple adapters, virtual exclusions and no route\n";
}
inline void Codes(){
    internet::Snapshot mapping;mapping.state=internet::State::Ready;mapping.routerWan=Outside;mapping.port=30222;
    const auto both=v::Advertise(Lan,28771,mapping,Secret);
    const auto code=both.Text();
    Check(code.size()==45&&code.substr(4,14)==join_code::Encode(Outside,30222)&&code.substr(19,14)==join_code::Encode(Lan,28771),
          "public port and local base port in order");
    Check(v::Invite::Read(Wide(code))==both&&v::Invite::Read(L"  "+Wide(code)+L"\r\n")==both,"two-target code round trip");
    auto lower=Wide(code);for(auto& c:lower)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c+32);
    Check(v::Invite::Read(lower)==both,"case insensitive paste");
    for(auto state:{internet::State::Shared,internet::State::Refused,internet::State::Unavailable}){
        mapping.state=state;
        const auto local=v::Advertise(Lan,28771,mapping,Secret);
        Check(local.Text().size()==30&&!local.outside.port&&v::Invite::Read(Wide(local.Text()))==local,"UPnP failure local-only");
        const auto pub=v::Advertise(Outside,28771,mapping,Secret);
        Check(pub.outside.port==28771&&!pub.inside.port&&v::Invite::Read(Wide(pub.Text()))==pub,"public adapter needs no translation");
    }
    const auto manual=v::Invite::Read(L"192.168.43.10:28771");
    Check(manual&&manual->typed&&manual->inside.ControlEndpoint()==Host&&manual->Text().empty(),"typed LAN uses port pair");
    Check(v::Invite::Read(L"127.0.0.1:65533").has_value(),"loopback high port");
    for(auto bad:{L"8.8.8.8:12",L"100.64.0.5:28771",L"192.168.1.1",L"192.168.1.1:0",L"10.1.2.3:65534",
                  L"10.1.2.3:2x",L"10.1.2.3:",L"224.0.0.1:1",L"NR1-ABC",L"10.1.2.3:1234567890"})
        Check(!v::Invite::Read(bad),"invalid local join");
    for(unsigned i=0;i<34;++i){
        auto changed=code;changed[i]=changed[i]=='A'?'B':'A';
        Check(!v::Invite::Read(Wide(changed)),"header, placement and address checksums");
    }
    auto reversed=code;reversed.replace(4,14,code.substr(19,14));reversed.replace(19,14,code.substr(4,14));
    Check(!v::Invite::Read(Wide(reversed))&&!v::Invite::Read(Wide(code+"1")),"reject reversed or extended invite");
    address_entry::Attempt entry;entry.port=28771;entry.ticket=4;
    Check(!entry.Accept(3,Wide(code))&&!entry.Accept(4,L"ABC12-34567")&&entry.otherMode,"stale address and legacy hint");
    v::enabled=false;
    Check(!entry.Submit(4,Wide(code),10)&&entry.TakeInvalid(4,11)&&entry.otherMode&&std::strstr(v::OtherMode(),"same version on both PCs"),"NR2 paste");
    v::enabled=true;
    Check(!entry.Submit(4,L"ABC12-34567",12)&&entry.TakeInvalid(4,13)&&entry.otherMode&&std::strstr(v::OtherMode(),"same version on both PCs"),"legacy paste");
    Check(entry.Accept(4,Wide(code))&&entry.invite==both&&!entry.lobbyCode&&!entry.directCode,"use native address entry");
    std::cout<<"PASS r674 one-code order, mapped and local ports, typed address, both paste warnings and malformed inputs\n";
}
inline void State(){
    for(unsigned cut=0;cut<8;++cut)for(unsigned lost=0;lost<2;++lost){
        Flow f;f.EnterAddress(true);const auto ticket=f.Attempt();
        if(cut>=1)Check(f.JoinMenu(ticket),"enter probe");
        if(cut>=2)Check(f.Available(ticket,true,true).select,"open selector");
        if(cut>=3)Check(f.WaitForHost(),"ready");
        if(cut>=4)Check(f.StartTogether(500),"pair for rules");
        if(cut>=5)Check(f.Rules(ticket,true,true,700).continueRun,"native continuation");
        if(cut>=6)Check(f.StartRun(),"native load");
        if(cut>=7)f.Observe(Scene::Hub,true,true);
        const auto effect=lost?f.Fail(ticket,Failure::Disconnected):f.Cancel();
        Check(effect.unpair&&effect.removeActor&&effect.showFailure==bool(lost)&&!f.Paired()&&!f.ActorAllowed()&&
            f.Attempt()!=ticket&&!f.Available(ticket,true,true).select&&!f.Rules(ticket,true,true,800).continueRun,
            "guest cancel or disconnect fences every stage");
    }
    for(unsigned cut=0;cut<4;++cut)for(unsigned lost=0;lost<2;++lost){
        Flow f;Check(f.HostMenu(),"host");const auto ticket=f.Attempt();
        if(cut>=1)Check(f.OpenSetup(),"host stock setup");
        if(cut>=2)Check(f.StartTogether(500),"host signed handoff");
        if(cut>=3)f.Observe(Scene::Hub,true,true);
        Check(!f.HostMenu()&&!f.AcceptHost(true,true,1),"no second seat");
        const auto effect=lost?f.Fail(ticket,Failure::Disconnected):f.Cancel();
        Check(effect.unpair&&!f.Paired()&&!f.ActorAllowed()&&f.HostMenu()&&f.Attempt()!=ticket,"host restarts after cancel");
    }
    auto local=std::make_unique<Shared>();local->ready=true;local->menuHooks=true;local->entryReturnSupported=true;
    Check(local->BeginHosting()&&local->flow.OpenSetup(),"real host flow");
    local->preRun.hostPage=true;local->preRun.link.started=true;
    local->Fail(Failure::Disconnected);
    Check(local->EntryReturnCurrent()&&!local->preRun.Active()&&!v::requested,"loss after stock start schedules existing menu return");
    std::cout<<"PASS r674 all guest and host cancel and disconnect stages, stale work, seat release and menu return\n";
}
inline void Targets(){
    const v::Invite invite{{Outside,33000},{Lan,28771},Secret};
    v::Session guest;guest.Join(1,28776,invite,100);
    std::vector<join_flow::Endpoint> addresses;
    v::Datagram probe;
    std::vector<v::Datagram> requests;
    auto send=[&](auto to,const auto& bytes){addresses.push_back(to);requests.push_back(bytes);probe=bytes;};
    auto poll=[&](v::Tick now){return guest.Poll(now,{},false,send);};
    Check(poll(100)==Failure::None&&addresses.size()==2&&addresses[0]==invite.outside.ControlEndpoint()&&
          addresses[1]==Host,"both routes on first poll");
    Availability first{},second{};
    Check(ReadProbe(requests[0],first)&&ReadProbe(requests[1],second)&&first.nonce!=second.nonce,"distinct probe nonces");
    Check(poll(349)==Failure::None&&addresses.size()==2&&poll(350)==Failure::None&&addresses.size()==4,"parallel retries");
    auto wrong=ProbeWire({true,true,first.build,first.nonce});
    Check(guest.Receive(Host,wrong,351,send)==Failure::None&&addresses.size()==4,"nonce cannot switch routes");
    Check(poll(4499)==Failure::None&&poll(4500)==Failure::NoResponse,"finite parallel timeout");
    Check(guest.Receive(invite.outside.ControlEndpoint(),wrong,4501,send)==Failure::None&&addresses.size()==6,
          "late public reply cannot start a handshake");
    guest.Stop(Failure::NoResponse);
    for(unsigned i=0;i<3;++i){
        const auto manual=*v::Invite::Read(L"192.168.43.10:28771");guest.Join(i+2,28776,manual,10);poll(10);
        Availability p;Check(ReadProbe(probe,p),"manual probe");
        p.reply=true;p.available=false;
        if(i==0)p.build=ActiveHandshakeBuild();
        if(i==2)p.build^=0x80000000u;
        const auto expected=i==0?Failure::JoinMode:i==1?Failure::Full:Failure::ProfileMismatch;
        Check(guest.Receive(Host,ProbeWire(p),25,send)==expected,"old peer, busy seat or profile mismatch");
        guest.Stop(expected);
    }
    std::cout<<"PASS r674 parallel public and local probes, stale response, timeout, busy, old build and profile mismatch\n";
}
struct Pair {
    v::Session host,guest;
    struct Packet {bool toGuest;v::Datagram wire;};
    std::deque<Packet> queue;
    v::Tick now=100;
    Failure hostResult{},guestResult{};
    Presence local{};
    auto Sender(bool toGuest){
        return [this,toGuest](join_flow::Endpoint to,const v::Datagram& wire){
            Check(to==(toGuest?Guest:Host),"paired test endpoint");
            queue.push_back({toGuest,wire});
        };
    }
    void Deliver(){
        for(unsigned n=0;!queue.empty()&&n<32;++n){
            auto p=std::move(queue.front());queue.pop_front();
            if(p.toGuest)guestResult=guest.Receive(Host,p.wire,now,Sender(false));
            else hostResult=host.Receive(Guest,p.wire,now,Sender(true));
        }
        Check(queue.empty(),"bounded handshake");
    }
    void Beat(){
        now+=125;
        hostResult=host.Poll(now,local,false,Sender(true));guestResult=guest.Poll(now,{},false,Sender(false));
        Deliver();
    }
    void Connect(bool typed){
        host.Host(1,28771);Beat();
        v::Invite invite{{},{Lan,28771},host.code};
        const auto text=typed?L"192.168.43.10:28771":Wide(invite.Text());
        const auto parsed=v::Invite::Read(text);
        Check(parsed.has_value(),"host code read");
        guest.Join(2,28776,*parsed,now);
        for(unsigned i=0;i<8&&!guest.link.verified;++i)Beat();
        Check(guest.link.verified&&host.link.verified&&guest.link.key==host.link.key&&host.link.port==28776&&guest.link.port==28771,
              "two signed setup peers before stock choice");
    }
};
// Real socket order: a small budget for strangers, a large one for the signed peer.
// The host announces its start and then loads for longer than the peer timeout.
inline void SlowHostLoad(){
    for(const bool limited:{false,true}){
        Pair pair;pair.Connect(true);
        auto& h=pair.host.link;auto& g=pair.guest.link;
        g.Choose(3,0x42);pair.Beat();
        h.departure={Hub::Aquarium,1,{2,2,2,2,2,2}};h.started=true;
        native_join::ingress::SourceRate rate;
        unsigned dropped{},beats{};
        for(;pair.guestResult==Failure::None&&beats<160;++beats){ // 20 s
            pair.now+=125;
            pair.hostResult=pair.host.Poll(pair.now,pair.local,false,pair.Sender(true),true);
            std::erase_if(pair.queue,[&](const Pair::Packet& p){
                if(!p.toGuest||rate.Allow(Host.ip,pair.now,!limited&&pair.guest.FromPeer(Host,g.punched)))return false;
                ++dropped;return true;
            });
            pair.Deliver();
            if(pair.guestResult!=Failure::None)break;
            pair.guestResult=pair.guest.Poll(pair.now,{},false,pair.Sender(false));
            const auto why=pair.guestResult;
            pair.Deliver();
            pair.guestResult=why;
        }
        Check(g.departure.Valid()||limited,"the start arrived");
        if(limited)Check(dropped&&pair.guestResult==Failure::Disconnected,"the small budget reproduces the r824 loss");
        else{
            Check(!dropped&&pair.guestResult==Failure::None&&beats==160,"a loading host stays connected");
            Check(!pair.guest.FromPeer(Guest,g.punched)&&!pair.guest.FromPeer(Host,!g.punched),"only the signed route");
        }
    }
    std::puts("PASS r825 the guest keeps a host that loads for 20 seconds, the small budget reproduces the lost join");
}
inline void OutsidePath(){
    const auto run=[](unsigned loss){
        bool cancelled{};
        v::Session guest,host;
        v::Tick now=500;
        host.Host(1,28771);
        const auto ignore=[](auto,const auto&){};
        Check(host.Poll(now,{},false,ignore)==Failure::None,"listen");
        const v::Invite invite{{Outside,30222},{Lan,28771},host.code};
        guest.Join(2,28776,*v::Invite::Read(Wide(invite.Text())),now);
        const join_flow::Endpoint mapped{0x09090909,44116};
        const auto wan=invite.outside.ControlEndpoint();
        struct Packet {bool toHost;join_flow::Endpoint from;v::Datagram bytes;};
        std::deque<Packet> packets;
        const auto guestSend=[&](auto to,const v::Datagram& bytes){
            Check(to==Host||to==wan,"only submitted targets");
            if(to==wan&&bytes.size()==v::Payload+32&&bytes[5]==static_cast<unsigned>(v::Kind::Cancel)){
                cancelled=true;if(loss==3)return;
            }
            packets.push_back({true,to==wan?mapped:Guest,bytes});
        };
        const auto hostSend=[&](auto to,const v::Datagram& bytes){
            Check(to==Guest||to==mapped,"exact return endpoint");
            if(loss&&to==mapped&&bytes.size()==v::Payload+32&&
               bytes[5]==static_cast<unsigned>(loss==1?v::Kind::Offer:v::Kind::Here))return;
            packets.push_back({false,to==mapped?wan:Host,bytes});
        };
        for(unsigned i=0;i<50&&!guest.link.verified;++i){
            now+=100;
            Check(host.Poll(now,{},false,hostSend)==Failure::None&&guest.Poll(now,{},false,guestSend)==Failure::None,
                  "bounded dual-address attempt");
            while(!packets.empty()){
                auto p=std::move(packets.front());packets.pop_front();
                const auto result=p.toHost?host.Receive(p.from,p.bytes,now,hostSend):guest.Receive(p.from,p.bytes,now,guestSend);
                Check(result==Failure::None,"authenticated public and fallback packets");
            }
        }
        Check(guest.link.verified&&host.link.verified&&guest.link.key==host.link.key&&
            guest.link.port==(loss?28771:30222)&&host.link.peer==(loss?Guest:mapped)&&
            guest.targets.Outside()==!loss&&cancelled==bool(loss),"only the working path binds and preserves the gameplay base port");
        guest.Stop(Failure::None);host.Stop(Failure::None);
    };
    for(unsigned loss=0;loss<4;++loss)run(loss);
    std::cout<<"PASS r674 public handshake and LAN retry after lost Offer, Here and Cancel\n";
}
inline void Refusals(){
    v::Session host,first,second;host.Host(1,28771);
    v::Datagram wire;
    auto send=[&](auto,const auto& bytes){wire=bytes;};
    host.Poll(1,{},false,send);
    auto start=[&](v::Session& guest,v::Tick now){
        guest.Join(now,28776,*v::Invite::Read(L"192.168.43.10:28771"),now);
        guest.Poll(now,{},false,send);host.Receive(Guest,wire,now,send);
        guest.Receive(Host,wire,now,send);host.Receive(Guest,wire,now,send);
    };
    start(first,100);first.Receive(Host,wire,100,send);
    const auto slow=wire;
    start(second,110);
    Check(wire[5]==static_cast<unsigned>(join_flow::Type::Challenge),"unanswered Hello cannot reserve");
    second.Receive(Host,wire,110,send);
    const auto fast=wire;
    host.Receive(Guest,fast,120,send);second.Receive(Host,wire,120,send);
    Check(second.link.Bound(),"first proof wins");
    host.Receive(Guest,slow,130,send);
    Check(first.Receive(Host,wire,130,send)==Failure::Full,"other proof gets busy");
    first.Stop(Failure::Full);
    start(first,150);
    const auto late=wire;
    Check(first.Receive(Host,late,150,send)==Failure::Full,"current refusal");
    first.Stop(Failure::Full);second.Stop(Failure::Cancelled);
    host.Poll(6000,{},false,send);start(first,6001);
    Check(first.Receive(Host,late,6001,send)==Failure::None,"ignore stale refusal");
    first.Receive(Host,wire,6001,send);
    Check(wire[5]==static_cast<unsigned>(join_flow::Type::Proof),"new challenge survived");
    first.Stop(Failure::Cancelled);
    host.Stop(Failure::Cancelled);
    std::cout<<"PASS r674 first valid proof wins, other proof and Hello get busy, stale busy ignored\n";
}
inline void Messages(){
    for(unsigned pick=0;pick<12;++pick){
        Pair pair;pair.Connect(pick==1);
        auto& g=pair.guest.link;auto& h=pair.host.link;
        auto tampered=v::Encode(g.key,g.Snapshot(v::Kind::Here));tampered.back()^=1;
        auto good=v::Encode(g.key,g.Snapshot(v::Kind::Here));
        const auto last=h.received;
        h.Receive(Guest,tampered,800);h.Receive(Host,good,800);
        Check(h.received==last,"reject altered tag and wrong sender");
        h.Receive(Guest,good,801);h.Receive(Guest,good,802);
        Check(h.seen==801&&h.received==last+2,"replay cannot extend liveness");
        Availability busy{};
        pair.host.Receive({Guest.ip,30000},ProbeWire({false,false,v::Build(true),22}),pair.now,
            [&](auto,const auto& data){Check(ReadProbe(data,busy)&&!busy.available&&busy.reply,"second guest busy");});
        Check(busy.nonce==22&&h.peer==Guest,"winner unchanged");
        pair.host.Receive(Guest,ProbeWire({false,false,ActiveHandshakeBuild(),23}),pair.now,
            [&](auto,const auto& data){Check(ReadProbe(data,busy)&&busy.build!=ActiveHandshakeBuild(),"old client sees incompatible build");});
        Check(pair.host.Warning()==Failure::JoinMode,"host mode notice");
        pair.host.Receive(Guest,ProbeWire({false,false,v::Build(true)^0x100u,24}),pair.now,[](auto,const auto&){});
        Check(pair.host.Warning()==Failure::UpdateNeeded&&std::strstr(FailureText(pair.host.Warning()),"versions differ")&&
              std::strstr(FailureTitle(pair.host.Warning()),"VERSION")&&v::Compatibility(0x3254464e)==Failure::UpdateNeeded,
              "both menus identify a mod version mismatch separately from join mode");
        g.Choose(pick,55);h.Choose(pick,55);
        pair.Beat();
        Check(h.parallelLoad&&h.other.kind==v::Kind::Ready&&h.other.character==pick&&!g.Handoff()&&!h.Handoff(),"same-character ready and no early start");
        {
            // The host's own start reaches the guest before any run exists.
            v::Departure go;go.hub=pick%2?Hub::Theater:Hub::Aquarium;go.mode=pick%2;
            go.difficulty=pick%3?std::array<std::int32_t,6>{2,2,2,2,2,2}:std::array<std::int32_t,6>{6,0,1,5,3,4};
            h.departure=go;pair.Beat();
            Check(!g.departure.Valid(),"no start before stock accepted the host's run");
            h.started=true;pair.Beat();
            Check(g.departure==go&&!g.settings.rules&&!g.Handoff()&&!h.Handoff(),"the start carries no run and hands nothing over");
            auto bad=go;bad.difficulty[1]=6;Check(!bad.Valid()&&v::Encode(h.key,[&]{auto keep=h.departure;h.departure=bad;auto m=h.Snapshot(v::Kind::Go);h.departure=keep;return m;}()).empty(),"an unknown difficulty is never sent");
            bad=go;bad.hub=Hub::Unknown;Check(!bad.Valid(),"the hideout must be known");
        }
        h.started=true;pair.local.mode=1;pair.local.rules=723;pair.local.board[5]=3;pair.local.boardKnown=true;
        pair.Beat();Check(!g.Handoff(),"wait for a ready hideout");
        pair.local.canJoin=true;pair.Beat();
        Check(g.Handoff()&&g.settings.Matches(pair.local)&&!h.Handoff(),"signed settings before handoff");
        g.promoted=true;pair.Beat();
        Check(h.Handoff()&&h.settings==g.settings,"guest echoed settings");
        auto changed=pair.local;changed.board[0]++;
        Check(!g.settings.Matches(changed),"never import a different board");
        h.promoted=true;
        pair.host.Poll(pair.now+1,pair.local,true,pair.Sender(true));
        pair.guest.Poll(pair.now+1,{},true,pair.Sender(false));
        Check(h.finished&&g.finished&&pair.queue.empty(),"setup stops at signed control");
        pair.host.Stop(Failure::None);pair.guest.Stop(Failure::None);
    }
    for(unsigned fromGuest=0;fromGuest<2;++fromGuest)for(unsigned ready=0;ready<2;++ready){
        Pair pair;pair.Connect(false);
        if(ready){pair.guest.link.Choose(1,55);pair.Beat();}
        auto& end=fromGuest?pair.guest:pair.host;
        end.Stop(Failure::Cancelled);
        pair.Beat();
        Check((fromGuest?pair.hostResult:pair.guestResult)==Failure::SetupCancelled,"authenticated cancellation reaches the peer");
        pair.host.Stop(Failure::Cancelled);pair.guest.Stop(Failure::Cancelled);
    }
    Pair pair;pair.Connect(false);
    const auto silent=[](auto,const auto&){};
    Check(pair.host.Poll(pair.host.link.seen+PeerTimeoutMs,{},false,silent)==Failure::Disconnected&&
          pair.guest.Poll(pair.guest.link.seen+PeerTimeoutMs,{},false,silent)==Failure::Disconnected,"both silence deadlines");
    pair.host.Stop(Failure::Disconnected);pair.guest.Stop(Failure::Disconnected);
    std::cout<<"PASS r674 signed setup, all 12 matching picks, replay, second guest, cancellation, disconnect and rules handoff\n";
}
inline void Run(){
    const bool previous=v::enabled;v::enabled=true;
    Routes();Codes();State();Targets();SlowHostLoad();OutsidePath();Refusals();Messages();
    namespace q=standalone::status_quit;
    q::drained=CreateEventW(nullptr,TRUE,FALSE,nullptr);std::atomic<bool> hosted{true};q::waitGateway=&hosted;
    bool early=true;
    {
        q::Workers workers;
        workers.gateway=std::jthread([&](std::stop_token stop){
            while(!stop.stop_requested())Sleep(1);
            early=WaitForSingleObject(q::drained,20)!=WAIT_TIMEOUT;
        });
    }
    Check(!early&&WaitForSingleObject(q::drained,0)==WAIT_OBJECT_0,"quit must join gateway before signalling");
    CloseHandle(q::drained);q::drained=nullptr;q::waitGateway=nullptr;
    std::cout<<"PASS r674 quit waits for gateway cleanup before signalling completion\n";
    v::enabled=previous;
}
}
