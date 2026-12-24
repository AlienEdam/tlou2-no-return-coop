#pragma once
#include "coop_time.hpp"
#include "public_join.hpp"
#include "../src/encounter_outcome.hpp"
#include "../src/hit_wire.hpp"
#include "../src/clicker_reaction_wire.hpp"
#include "../src/grapple_rescue_wire.hpp"

namespace hunted_routing_tests {
namespace hp=standalone::hunted_prep;
namespace nhp=standalone::nhp_wire;
namespace hits=standalone::hits;
namespace outcome=standalone::encounter_outcome;
using namespace native_join;
using r258_public_join_tests::Address;
using r258_public_join_tests::Loopback;
using r258_public_join_tests::Winsock;
using Wire=join_flow::Datagram;
using Trace=ej::RunSocketTrace;
using Id=std::uint64_t;
// The two different pairings both began on card one, trial one.
constexpr hp::Room rooms[]{
    {10963601800637953184ull,8671780188863148986ull,0xf249005a300e36b6ull,1,1},
    {16665665874621564175ull,11904256887776067705ull,0xd00e95b9f4b93adcull,1,1}
};
inline void WaitReadable(ej::Udp& socket){
    fd_set reads;
    FD_ZERO(&reads);
    FD_SET(socket.NativeSocket(),&reads);
    timeval timeout{2,0};
    Check(select(0,&reads,nullptr,nullptr,&timeout)==1,"expected a local UDP datagram");
}
struct Seat {
    hp::Channel channel;
    coop_time_tests::Adapter script;
    ej::Udp socket{Address(Loopback,0)};
    ej::Session session;
    ej::PairedRunAddress peer;
    ej::NetCounters net;
    hp::Link link;
    Seat(hp::Room room,bool host,bool direct):
        session(host?ej::Role::Host:ej::Role::Join,host?room.host:room.guest),
        link{room.host,room.guest,room.start,room.encounter,100,true,host,true}{
        socket.DirectFilterForSocket(direct?FilterDirect:nullptr);
        channel.Route(room,host,true,true);
        Check(script.Frame(channel,true,3,2,0.f,0,100)==(host?hp::Update:hp::Wait),"begin preparation");
    }
    void Pin(Seat& other){
        peer.value=Address(Loopback,other.socket.Port()).value;
        socket.SelectIngress(&peer,2,true);
    }
    unsigned Frame(float time,Id at){return script.Frame(channel,false,3,2,time,0,at);}
};
inline void Route(hp::Room room,bool direct,bool fast){
    auto a=std::make_unique<Seat>(room,true,direct),b=std::make_unique<Seat>(room,false,direct);
    auto& host=*a;auto& guest=*b;
    host.Pin(guest);guest.Pin(host);
    ej::Udp stranger(Address(Loopback,0));
    ej::Digest key{};key[0]=17;
    nr_enemy::Signer auth(key);
    ej::Signer signer(key);
    auto guestHits=std::make_unique<hits::Channel>(hits::Origin::Guest);
    auto hostHits=std::make_unique<hits::Channel>(hits::Origin::Host);
    Id now=100;
    auto due=[&](Seat& source){
        Wire wire;
        source.link.at=now;
        Check(source.channel.SendDue(source.link,now,[&](auto body){return auth.Mac(body);},
            [&](auto data){wire.assign(data.begin(),data.end());return true;})&&hp::Marker(wire),
            "preparation packet due with signed size");
        return wire;
    };
    auto deliver=[&](Seat& dest,const Wire& wire,bool accepted,bool foreign=false){
        auto& tx=foreign?stranger:(&dest==&host?guest.socket:host.socket);
        Check(tx.Send(Address(Loopback,dest.socket.Port()),wire),"send preparation");
        WaitReadable(dest.socket);
        unsigned seen{};
        const auto prior=dest.channel.Status().received;
        auto receive=[&](hp::Bytes bytes,const sockaddr_in& from){
            ++seen;
            Check(dest.peer.Same(from)&&hp::Marker(bytes),"only paired preparation reaches gameplay");
            dest.link.at=now;
            const bool ok=dest.channel.Receive(bytes,dest.link,now,[&](auto body,auto mac){
                const auto tag=auth.Mac(body);
                return std::ranges::equal(tag,mac);
            });
            Check(ok==accepted,"signed preparation validation");
            return true;
        };
        if(fast)dest.socket.DrainPaired(dest.peer,receive);
        else ej::Pump(dest.socket,signer,dest.peer,dest.session,nullptr,dest.net,now,true,{},[]{return ej::BoardState{};},
            [](auto){return true;},{},nullptr,ej::IgnoreRules{},nullptr,nullptr,
            [&](auto bytes,const sockaddr_in& from,Id){
                // The normal session checks the two hit queues before enemy transport.
                return guestHits->Receive(bytes,now)||hostHits->Receive(bytes,now)||receive(bytes,from);
            });
        Check(seen==unsigned(!foreign)&&dest.channel.Status().received==prior+accepted,"one validated delivery or rejection");
    };
    auto intro=due(host);
    deliver(guest,intro,false,true);
    deliver(guest,intro,true);
    Check(guest.Frame(0.f,now)==hp::Wait,"introduction alone cannot start the countdown");
    auto echo=due(guest);
    deliver(host,echo,true);deliver(host,echo,false);
    auto first=due(host);
    auto bad=first;bad.back()^=1;
    deliver(guest,bad,false);
    hp::Packet decoded{};
    Check(hp::Decode(hp::Bytes(first).first(hp::BodyBytes),decoded),"decode first decision");
    for(unsigned change=0;change<5;++change){
        auto wrong=decoded;
        if(change==0)++wrong.room.host;
        if(change==1)++wrong.room.guest;
        if(change==2)wrong.room.map=rooms[room==rooms[0]?1:0].map;
        if(change==3)++wrong.room.start;
        if(change==4)++wrong.room.encounter;
        auto data=hp::Encode(wrong);const auto tag=auth.Mac(data);
        data.insert(data.end(),tag.begin(),tag.end());
        deliver(guest,data,false);
    }
    Check(guest.Frame(0.f,now)==hp::Wait,"foreign rooms and corrupt signatures cannot advance the clock");
    deliver(guest,first,true);deliver(guest,first,false);
    Check(guest.Frame(0.f,now)==hp::Update&&guest.script.fields[0]==2,"first manager and HUD decision");
    now+=hp::Retry;
    deliver(guest,due(host),true);
    Check(guest.Frame(.125f,now)==hp::Wait,"fresh retry carries no second application");
    deliver(host,due(guest),true);
    now=1100;Check(host.Frame(1.f,now)==hp::Update,"second host decision");
    auto delayed=due(host);
    now=2100;Check(host.Frame(2.f,now)==hp::Update,"third host decision");
    deliver(guest,due(host),true);deliver(guest,delayed,false);
    Check(guest.Frame(2.f,now)==hp::Update&&!guest.script.fields[0],"late update cannot rewind");
    now=3100;Check(host.Frame(3.f,now)==hp::Complete,"host completion");
    auto done=due(host);deliver(guest,done,true);deliver(guest,done,false);
    Check(guest.Frame(3.f,now)==hp::Complete,"guest completion");
    deliver(host,due(guest),true);
    for(auto* seat:{&host,&guest}){
        auto& ch=seat->channel;
        ch.End();Check(!ch.Status().activeWaves,"preparation end alone is not an active wave");
        ch.ActiveWave();ch.ActiveWave();
        const auto totals=ch.Status();
        const auto& rows=seat->socket.trace.Current().rows;
        Check(totals.activeWaves==1&&totals.applied==(seat==&host?4u:3u)&&totals.received==(seat==&host?3u:5u)&&
              !rows[Trace::Direct].received&&rows[Trace::Preparation].received>totals.received,
              "separate socket reads, accepted messages, commits and first active loop");
    }
    // Host throws use the same four bytes. A fast read must preserve the
    // authenticated contact for the hit queue on the next ordinary pass.
    hits::Scope scope{room.host,room.guest,room.start,room.encounter};
    hits::Event impact{scope,0,{211336530113448753ULL,1,14349479277476673631ULL,14349479277476673631ULL},
                       0.f,hits::Cause::ThrownImpact};
    impact.impactGeneration=197099;impact.bullet.contact.item=16220499410559332265ULL;
    auto sender=std::make_unique<hits::Channel>(hits::Origin::Host);
    sender->Pair(key);sender->Link(scope,true,now,true,false,false,false,true,true,true);
    impact.serial=sender->QueueThrownImpact(scope,impact.target,impact.impactGeneration,now,impact.bullet.contact);
    Check(impact.serial!=0,"host throw queued");
    Wire packet;
    ++now;
    sender->Flush(now,[&](hits::Bytes bytes){
        if(hits::IsProjectile(bytes))packet.assign(bytes.begin(),bytes.end());
    });
    Check(Trace::Classify(packet)==Trace::HostProjectile&&!hp::Marker(packet),"host contact has a distinct route");
    hostHits->Pair(key);hostHits->Link(scope,false,now,true,false,false,false,true,true,true);
    unsigned applications{};
    for(bool corrupt:{true,false}){
        auto data=packet;if(corrupt)data.back()^=1;
        Check(host.socket.Send(Address(Loopback,guest.socket.Port()),data),"send host contact");
        WaitReadable(guest.socket);
        if(fast){
            guest.socket.DrainPaired(guest.peer,[](auto bytes,const sockaddr_in&){return hp::Marker(bytes);});
            Check(guest.socket.KeptCount()==1,"fast Hunted dispatch preserves host contact");
        }
        ej::Pump(guest.socket,signer,guest.peer,guest.session,nullptr,guest.net,now,true,{},[]{return ej::BoardState{};},
            [](auto){return true;},{},nullptr,ej::IgnoreRules{},nullptr,nullptr,
            [&](auto bytes,const sockaddr_in&,Id){return guestHits->Receive(bytes,now)||hostHits->Receive(bytes,now);});
        hostHits->Drain(now,[&](const hits::Event& hit,hits::Progress&){
            Check(hit==impact,"authenticated contact retains its identity");
            ++applications;return hits::Result::Applied;
        });
        Check(applications==unsigned(!corrupt),"host contact verified before application");
    }
    Check(guest.socket.trace.Current().rows[Trace::HostProjectile].routed==2,"both host contacts reached gameplay");
}
inline void Labels(){
    static_assert(nhp::PunchBytes==54&&nhp::PreparationBytes==117&&nhp::ProjectileBytes==210);
    Wire bytes(8192);std::memcpy(bytes.data(),"NHP1",4);
    sockaddr_in source=Address(Loopback,40000).value;
    for(unsigned n=4;n<=bytes.size();++n){
        auto w=hp::Bytes(bytes).first(n);
        const auto kind=n==117?Trace::Preparation:n==210?Trace::HostProjectile:Trace::Direct;
        Check(Trace::Classify(w)==kind&&hp::Marker(w)==(n==117)&&hits::IsWire(w)==(n==210),"disjoint NHP1 validators");
        if(n==54||(n>=116&&n<=118)||(n>=209&&n<=211))
            Check(FilterDirect(source,w,100)==(kind==Trace::Direct),"direct filter retains punches and malformed sizes");
    }
    for(auto label:{"NDA1","NDJ1"}){
        std::memcpy(bytes.data(),label,4);
        Check(Trace::Classify(hp::Bytes(bytes).first(nhp::PreparationBytes))==Trace::Direct,"envelopes stay direct");
    }
    std::memcpy(bytes.data(),"NGR1",4);
    for(unsigned n=4;n<=512;++n){
        auto w=hp::Bytes(bytes).first(n);
        Check(!(standalone::clicker_reaction::IsWire(w)&&standalone::grapple_rescue::Marker(w)),
              "shared reaction and rescue label has disjoint signed sizes");
    }
}
struct Visit {
    Shared join;
    outcome::Journal journal;
    unsigned calls{};
    Id ticket{};
    Place here{};
    explicit Visit(unsigned index=1,bool host=false){
        auto& flow=join.flow;
        if(index){flow.Join(true,true,10);flow.Cancel();}
        if(host){
            Check(flow.SwitchToHost()&&flow.AcceptHost(true,true,100),"host accepted");
        }else{
            flow.Join(true,true,100);
            const auto attempt=flow.Attempt();
            flow.Available(attempt,true,true);flow.CharacterConfirmed(200);flow.Connected(attempt,300);
            flow.Rules(attempt,true,true,400);Check(flow.StartRun(),"start guest run");
        }
        flow.Observe(Scene::Hub,true,true);
        Check(flow.State()==Stage::Joined&&flow.Paired(),"joined in hideout");
        ticket=flow.Attempt();
        here={hp::Mode,rooms[index].map,rooms[index].start};
        join.local.scene=Scene::Encounter;join.local.place=here;join.entryReturnSupported=true;
        journal.Begin(ticket,here.start,here.sub,{},!host);
    }
    void Mark(outcome::Event event){journal.Note(journal.Active(),event,{100,here.start});}
    void Frame(Place live){
        join.ServiceGuestExit([&]{return live;},[&](Id attempt,Place saved){
            return journal.UnfinishedGuest(attempt,saved.start,saved.sub);
        },[&]{++calls;});
    }
    void Verify(unsigned returns){
        Frame(here);Frame(here);
        Check(calls==returns&&!join.guestExitAttempt,"guest return issued exactly as expected");
    }
};
inline void Departures(){
    using Event=outcome::Event;
    ej::Udp sender(Address(Loopback,0)),receiver(Address(Loopback,0));
    join_flow::Bytes32 key{};key[2]=47;
    Control host,guest;host.Start(key,false);guest.Start(key,true);
    Presence remote;remote.scene=Scene::Hub;remote.hub=Hub::Theater;
    auto control=[&](Visit& visit,ControlKind kind,Id tick,bool corrupt=false){
        auto wire=host.Encode(kind,remote,tick);
        if(corrupt)wire.back()^=1;
        const auto data=r258_public_join_tests::Deliver(sender,receiver,wire);
        ControlMessage read;
        const bool ok=guest.Receive(data,tick,read);
        Check(ok!=corrupt,"only authenticated host control");
        if(ok&&read.Leaving())visit.join.PeerLeft(read.presence);
    };
    auto gap=[&](Visit& visit,Id elapsed){
        auto& s=visit.join;
        const auto timeout=DisconnectTimeout(s.flow.ActorAllowed(),s.local,guest.Peer(),s.pendingEntryStart);
        s.Apply(s.flow.Tick(guest.SeenAt()+elapsed,elapsed>=timeout));
    };
    {
        auto v=std::make_unique<Visit>(0);
        v->Mark(Event::RunFailed);v->Mark(Event::Score);v->Mark(Event::Statistics);v->Mark(Event::PostFlow);
        v->join.PublishFrameScene(Scene::Hub,Hub::Theater,1,347704468);
        control(*v,ControlKind::Leave,347725500);
        Check(v->ticket==1&&v->join.flow.Error()==Failure::Disconnected,"Supermarket results before Leave");
        v->Verify(0);
    }
    {
        auto v=std::make_unique<Visit>();
        remote.scene=Scene::Loading;control(*v,ControlKind::State,347969296);
        remote.scene=Scene::Hub;
        for(unsigned i=0;i<35;++i)control(*v,ControlKind::State,347974125+i*2125/34);
        gap(*v,1703);
        Check(v->ticket==3&&v->join.flow.Paired()&&guest.SeenAt()==347976250,"Motel host hideout keeps guest");
        v->Mark(Event::Score);v->Mark(Event::RunFailed);v->Mark(Event::Abandoned);
        gap(*v,2218);v->Verify(0);
        Check(v->join.flow.Paired(),"recorded close precedes timeout");
        gap(*v,5000);v->Verify(0);
    }
    for(bool leave:{false,true}){
        auto v=std::make_unique<Visit>();
        remote.scene=Scene::Encounter;remote.place=v->here;
        control(*v,ControlKind::State,400000000);
        gap(*v,89999);v->Verify(0);
        Check(v->join.flow.Paired(),"encounter gap gets full recovery");
        remote.scene=Scene::Loading;control(*v,ControlKind::State,400090000);
        gap(*v,89999);Check(v->join.flow.Paired(),"loading recovery");
        remote.scene=Scene::Hub;remote.place={};control(*v,ControlKind::State,400180000);
        control(*v,ControlKind::Leave,400180400,true);gap(*v,4999);
        Check(v->join.flow.Paired()&&guest.SeenAt()==400180000,"short gap and forged Leave ignored");
        if(leave)control(*v,ControlKind::Leave,400184999);
        else gap(*v,5000);
        Check(v->join.guestExitAttempt==v->ticket&&!v->calls&&!v->join.flow.Paired(),"worker only queues return");
        v->journal.Suspend();v->here.start=0;v->join.local.place.start=0;
        v->Verify(1);
    }
    {
        auto v=std::make_unique<Visit>();
        remote.scene=Scene::Encounter;remote.place=v->here;
        control(*v,ControlKind::State,500000000);gap(*v,90000);v->Verify(1);
    }
    for(auto result:{Event::Score,Event::Statistics,Event::Complete,Event::Credited,Event::PostFlow,
                     Event::ObjectiveFailed,Event::RunFailed,Event::Abandoned,Event::CompleteBanner,Event::FailedBanner}){
        for(bool first:{false,true}){
            auto v=std::make_unique<Visit>();
            if(first)v->Mark(result);
            v->join.PeerLeft(remote);
            if(!first)v->Mark(result);
            v->Verify(0);
        }
    }
    for(unsigned change=0;change<12;++change){
        auto v=std::make_unique<Visit>(1,change==0);
        auto& s=v->join;
        if(change==1)s.entryInProgress=true;
        if(change==2)s.entryReturnSupported=false;
        if(change==3)s.Apply(s.flow.Leave());else s.PeerLeft(remote);
        if(change==4){
            s.flow.Join(true,true,1000);const auto next=s.flow.Attempt();
            s.flow.Available(next,true,true);s.flow.CharacterConfirmed(1100);s.flow.Connected(next,1200);
            Check(s.flow.Paired(),"new pairing before frame");
        }
        if(change==5)s.flow.SwitchToHost();
        if(change==6)++v->here.start;
        if(change==7)++v->here.sub;
        if(change==8)++v->here.node;
        if(change==9){
            s.PublishFrameScene(Scene::Loading,Hub::Unknown,0,2000);
            s.PublishFrameScene(Scene::Encounter,Hub::Unknown,1,2200);
        }
        if(change==10)v->journal.Begin(v->ticket+1,1,v->here.sub,{},true);
        if(change==11){
            v->journal.Suspend();
            s.ServiceGuestExit([&]{return v->here;},[&](Id,Place){
                s.guestExitAttempt=0;return true;
            },[&]{++v->calls;});
        }
        v->Verify(0);
    }
    std::puts("PASS r808 guest return after signed Leave or expiry, both recorded exits, score and transition protection");
}
inline void Run(){
    Winsock winsock;
    Labels();
    for(auto room:rooms)for(bool direct:{false,true})for(bool fast:{false,true})Route(room,direct,fast);
    std::puts("PASS r808 signed Hunted and host projectile routing through Pump and DrainPaired on both rooms and routes");
    Departures();
}
} // namespace hunted_routing_tests
