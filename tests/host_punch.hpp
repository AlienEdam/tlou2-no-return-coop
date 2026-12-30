#pragma once
#include "direct_internet.hpp"

namespace host_punch_tests {
using namespace native_join;
namespace net=direct_internet_tests;
namespace rv=rendezvous_tests;
using r258_public_join_tests::Check;
using join_flow::Endpoint;
using join_flow::Span;
using join_flow::Datagram;
using Time=std::uint64_t;
using M=net::Mapping;
using F=net::Filter;
inline constexpr Endpoint lan{0x0a000003,28771},outside{net::hostEp.ip,28775};
inline constexpr Time start=200;
// These replays were recorded with a ten-second JOIN. What happens near its end moves with it.
inline constexpr Time Later=setup::RaceMs-10000;
struct Pair {
    std::unique_ptr<Shared> host=std::make_unique<Shared>(),guest=std::make_unique<Shared>();
    direct::Service h,g;
    rv::Fake bus;
    std::unique_ptr<lobby::Exchange> server,client;
    setup::Invite invite;
    static void Listen(setup::Session& s,Time at){
        Check(s.Poll(at,{},false,[](auto,const auto&){})==Failure::None,"HOST listeners");
    }
    Pair(Endpoint hostEp,Endpoint guestEp,bool early=false){
        host->ready=host->menuHooks=true;
        Check(host->BeginHosting(),"HOST menu");
        auto& s=host->preRun;
        Listen(s,100);
        BeginMenuDirect(s,h,110);
        Listen(s,120);
        h.path.advertised=hostEp;
        invite={outside,lan,s.code,false,early?Endpoint{}:hostEp,s.tag};
        const auto code=invite.Text();
        auto pasted=setup::Invite::Read(net::Wide(code));
        Check(pasted&&*pasted==invite&&code.size()==(early?39u:51u),"single compact paste");
        guest->Apply(guest->flow.EnterAddress(true));
        Check(guest->BeginJoining(guest->flow.Attempt(),*pasted,start),"JOIN menu");
        BeginMenuDirect(guest->preRun,g,start);
        Check(h.lobby.phase==lobby::Phase::Ready&&g.lobby.phase==lobby::Phase::Lookup&&
              h.dns.generation&&g.dns.generation&&h.path.secret==g.path.secret&&
              g.lobby.deadline==start+setup::RaceMs&&h.lobby.deadline==100+join_flow::CodeLifetimeMs,
              "discovery on both gameplay sockets with original menu keys and deadlines");
        g.path.advertised=guestEp;
    }
    lobby::Result Pump(bool joining,Time now){
        auto& svc=joining?g:h;
        auto& menu=joining?*guest:*host;
        auto& exchange=joining?client:server;
        const auto& job=svc.lobby;
        if(!lobby::Current(job,svc,menu,now))return {};
        if(!exchange)exchange=std::make_unique<lobby::Exchange>(job.code,job.menuTag);
        return rv::Pump(*exchange,bus,svc,menu,now);
    }
    void Offer(){
        Pump(true,500);Pump(false,600);
        const auto result=Pump(true,1300);
        Check(result.remote&&g.lobby.phase==lobby::Phase::Joining&&g.path.candidate==h.path.advertised&&
            !guest->probePending&&!guest->connectPending&&guest->flow.State()==Stage::CheckingHost,
            "encrypted menu offer preserves the existing setup");
    }
};

// Use the same translators and delivery rules as the INVITE matrix. Only
// gameplay packets can get through. The LAN and mapped routes are black holes.
inline bool MenuTrial(M a,F af,M b,F bf,unsigned skew,unsigned loss,bool online){
    net::Nat nat[]={{a,af,net::hostEp.ip,{}},{b,bf,net::guestEp.ip,{}}};
    Endpoint observed[2]{};
    for(unsigned seat=0;seat<2;++seat){
        stun::Discovery d;
        d.Begin({net::servers[0],net::servers[1],net::servers[2]},100);
        d.Tick(100,[&](Endpoint to,Span){nat[seat].Send(to);});
        for(unsigned i=0;i<2;++i)Check(d.Observe(net::servers[i],
            net::Response(d.probes[i].id,nat[seat].Send(net::servers[i])),101),"gameplay STUN observation");
        observed[seat]=d.First();
    }
    Pair p(observed[0],observed[1]);
    p.bus.online[0]=p.bus.online[1]=online;
    direct::Service* services[]{&p.h,&p.g};
    setup::Session* menus[]{&p.host->preRun,&p.guest->preRun};
    std::deque<net::Flight> queue;
    unsigned dropped{},first{},probes{};
    const auto send=[&](unsigned seat,Endpoint to,Span bytes){
        const auto from=nat[seat].Send(to);
        if(direct::Prefix(bytes,"NHP1")&&bytes[5]==1){
            ++probes;
            if(probes==1)Check(seat==1&&to==observed[0]&&!p.bus.posts,"guest punches before lookup");
        }
        if(dropped<loss){++dropped;return;}
        queue.push_back({seat,from,to,{bytes.begin(),bytes.end()}});
    };
    Time postAt{};
    for(Time now=start;now<start+setup::RaceMs;now+=50){
        if((now-start)%150==0){
            p.Pump(false,now);
            if(!postAt||now>=postAt)p.Pump(true,now);
            if(!postAt&&p.g.lobby.phase==lobby::Phase::Joining)postAt=now+skew*100;
        }
        for(unsigned seat=0;seat<2;++seat){
            auto& svc=*services[seat];auto& s=*menus[seat];auto& path=svc.path;
            auto wire=[&](Endpoint to,Span bytes){send(seat,to,bytes);};
            auto transport=[&](Endpoint to,const Datagram& bytes,join_observation::Route lane,bool){
                if(lane==join_observation::Punch){
                    Check(path.Verified(to),"only challenge-proved endpoints receive setup");
                    send(seat,to,path.Wrap(bytes,true));
                }else if(now==start&&seat==1){
                    Check(to==outside.ControlEndpoint()||to==lan.ControlEndpoint(),"original direct control targets");
                    ++first;
                }
            };
            path.Tick(now,wire);
            if(seat&&!s.link.Bound())s.targets.verifiedPeer=path.peer;
            for(auto n=queue.size();n;--n){
                auto f=std::move(queue.front());queue.pop_front();
                if(f.sender==seat){queue.push_back(std::move(f));continue;}
                if(!nat[seat].Admits(f.to,f.from))continue;
                if(direct::Prefix(f.wire,"NHP1"))path.Receive(f.from,f.wire,now,wire);
                else if(auto data=path.Unwrap(f.from,f.wire,true);!data.empty())
                    Check(s.Receive(f.from,data,now,transport,true)==Failure::None,"signed menu receive");
            }
            Check(s.Poll(now,{},false,transport)==Failure::None,"live menu race");
            KeepSetupRoute(s,path,svc.guestTicket);
        }
        if(now==start)Check(first==2&&probes==1&&!p.client,"no delay to any direct candidate");
        if(menus[0]->link.verified&&menus[1]->link.verified){
            Check(menus[0]->link.key==menus[1]->link.key&&p.h.path.setupPinned&&p.g.path.setupPinned&&
                p.h.path.peer==nat[1].Send(p.g.path.peer)&&p.g.path.peer==nat[0].Send(p.h.path.peer),
                "same signed setup and actual gameplay peers");
            if(af==F::Exact&&bf==F::Exact)Check(postAt&&p.bus.posts>=3,"strict pair needed automatic reply");
            return true;
        }
    }
    Check(!menus[0]->link.verified&&!menus[1]->link.verified,"no split selection");
    if(!online)Check(p.h.lobby.MenuUnavailable()&&p.g.lobby.MenuUnavailable(),"offline fallback visible");
    return false;
}

inline void Matrix(){
    struct Row {const char* name;M a;F af;M b;F bf;bool online,works;};
    const Row rows[]={
        {"stable exact, both know",M::Independent,F::Exact,M::Independent,F::Exact,true,true},
        {"address filter, address-dependent guest",M::Independent,F::Address,M::Address,F::Exact,true,true},
        {"address filter, symmetric guest",M::Independent,F::Address,M::Symmetric,F::Exact,true,true},
        {"exact filter, symmetric guest",M::Independent,F::Exact,M::Symmetric,F::Exact,true,false},
        {"address-dependent and symmetric, exact",M::Address,F::Exact,M::Symmetric,F::Exact,true,false},
        {"two symmetric, exact",M::Symmetric,F::Exact,M::Symmetric,F::Exact,true,false},
        {"reachable host, offline",M::Independent,F::Any,M::Symmetric,F::Exact,false,true},
        {"stable exact, guest alone knows",M::Independent,F::Exact,M::Independent,F::Exact,false,false}};
    for(const auto& row:rows){
        unsigned connected{};
        for(unsigned delay=0;delay<=12;++delay)for(unsigned loss=0;loss<=2;++loss)
            if(MenuTrial(row.a,row.af,row.b,row.bf,delay,loss,row.online))++connected;
        std::printf("Menu NAT %s | %u/39\n",row.name,connected);
        Check(connected==(row.works?39u:0u),row.name);
    }
    std::puts("PASS r804 all 312 menu NAT schedules through encrypted exchange, UDP proof and signed setup");
}

// Advance the guest's HTTP clock without sleeping or using the network.
// HOST has independent access to the same two in-memory feeds.
struct TimedGuest {
    rv::Fake& bus;
    Time now{};
    struct Call {unsigned provider;bool post;Time begin,end,limit;};
    std::vector<Call> calls;
    bool online[2]{};
    Time nextReadMs{50};
    bool host{};
    direct::Service* observe{};
    explicit TimedGuest(rv::Fake& b):bus(b){}
    Time Now()const{return now;}
    bool Advance(unsigned i,bool post,Time until){
        Check(now<until&&until-now<=1500&&(host||until<=start+Later+9850),"bounded menu operation");
        const auto begin=now;
        const auto duration=post?50:std::exchange(nextReadMs,Time{50});
        const bool ok=online[i]&&now+duration<until;
        now=ok?now+duration:until;
        if(observe&&!observe->path.advertised.port&&now>=start+Later+7200){
            observe->path.advertised=net::guestEp;
            observe->CheckMenuReply();
        }
        calls.push_back({i,post,begin-start,now-start,until-start});
        return ok;
    }
    bool PostUntil(unsigned i,const std::string& topic,const std::string& body,Time until){
        return Advance(i,true,until)&&bus.Post(i,topic,body);
    }
    bool GetUntil(unsigned i,const std::string& topic,std::string& body,Time until){
        return Advance(i,false,until)&&bus.Get(i,topic,body);
    }
};
enum class Return {Offering,Backup,Neither};
inline void LateReply(unsigned provider,Return service,Time sendAt,bool lastPoll=false){
    Pair p(net::hostEp,lastPoll?net::guestEp:Endpoint{});
    TimedGuest guest(p.bus);
    guest.online[provider]=true;
    const auto& job=p.g.lobby;
    lobby::Exchange exchange(job.code,job.menuTag);
    auto pump=[&](Time elapsed){
        guest.now=start+elapsed;
        return rv::Pump(exchange,guest,p.g,*p.guest,guest.now);
    };
    Check(!pump(400).remote&&guest.now==start+2000&&guest.calls.size()==3,"one full request timeout");
    const auto& lost=guest.calls[provider?0:2];
    Check(lost.provider!=provider&&lost.post&&lost.end-lost.begin==1500,"failed provider consumed 1500 ms");
    Check(!pump(2150).remote,"guest checks just before HOST publishes");
    if(provider)p.Pump(false,start+750); // HOST asks the servers in turn. This makes it the second one's.
    p.Pump(false,start+2250);
    const Time offered=lastPoll?Later+8199:2950;
    Check(pump(offered-50).remote&&guest.now==start+offered&&job.phase==lobby::Phase::Joining&&
          guest.calls.back().provider==provider,"offer accepted from the reachable provider");
    if(lastPoll){
        Check(guest.calls.back().limit==Later+9649&&p.g.replyPending,"late lookup preserves a complete return attempt");
    }else{
        const auto n=guest.calls.size();
        for(Time t=3100;t<=Later+7150;t+=150)pump(t);
        Check(!p.g.replyPending&&guest.calls.size()==n,"no blind return or extra lookup while waiting for STUN");
        guest.now=start+Later+7200;
        p.g.path.advertised=net::guestEp;
        p.g.CheckMenuReply();
        Check(p.g.replyPending,"first guest observation wakes the return worker");
    }
    guest.calls.clear();
    p.g.replyPending=false;
    guest.online[provider]=service==Return::Offering;
    guest.online[1-provider]=service==Return::Backup;
    const auto result=pump(sendAt);
    const auto& calls=guest.calls;
    Check(!calls.empty()&&calls.front().post&&calls.front().provider==provider&&calls.front().begin==sendAt,
          "first send is through the provider that supplied this offer");
    if(sendAt<=Later+8350)Check(calls.front().limit==sendAt+1500,"offering provider has its full budget");
    const bool down=service==Return::Neither;
    Check(result.unavailable==down&&job.MenuUnavailable()==down&&guest.now<job.deadline&&
          job.deadline==start+setup::RaceMs&&p.guest->preRun.InviteDeadline()==job.deadline&&
          !lobby::Current(job,p.g,*p.guest,job.deadline)&&p.g.path.candidate==net::hostEp,
          "correct warning before the original deadline, direct probes still active");
    if(service==Return::Offering&&sendAt<=Later+7300){
        Check(result.ready&&calls.size()==3&&calls[0].end==sendAt+50&&!calls[1].post&&
              calls[1].provider==provider&&calls[1].end==sendAt+100&&calls[2].post&&
              calls[2].provider!=provider,"publish and confirm before touching the failed provider");
    }else if(service!=Return::Offering){
        Check(!result.ready&&calls.size()==(sendAt>=Later+8350?1u:2u),"only attempts that fit before timeout");
        if(calls.size()>1)Check(calls[1].provider!=provider&&calls[1].post,"try the other provider second");
    }
    const auto received=p.Pump(false,guest.now);
    Check(received.remote.has_value()==!down&&!p.h.path.peer.port&&!p.g.path.peer.port&&
          !p.host->preRun.link.verified&&!p.guest->preRun.link.verified,"messages alone never pair the seats");
    if(!down)Check(p.h.path.candidate==net::guestEp,"HOST learned the observed guest endpoint");
    std::printf("Menu return provider %u offer %llu send %llu operations %zu done %llu confirmed %u warning %u\n",
        provider,offered,sendAt,calls.size(),guest.now-start,unsigned(result.ready),unsigned(job.MenuUnavailable()));
}
// Replay the M2 worker schedule with independent host and guest clocks.
// Only the guest's last GET varies. The offer itself wakes the reply worker.
inline void LateOffer(Time duration,bool outage=false){
    Pair p(net::hostEp,{},true);
    TimedGuest guest(p.bus),host(p.bus);
    host.host=true;
    guest.observe=&p.g;
    host.online[0]=host.online[1]=guest.online[0]=guest.online[1]=true;
    lobby::Exchange client(p.g.lobby.code,p.g.lobby.menuTag),server(p.h.lobby.code,p.h.lobby.menuTag);
    const auto poll=[&](Time elapsed){
        guest.now=start+elapsed;
        return rv::Pump(client,guest,p.g,*p.guest,guest.now);
    };
    for(Time t=400;t<Later+8000;t=guest.now-start+lobby::WorkerIntervalMs)
        Check(!poll(t).remote,"no offer before the host observation");
    Check(guest.calls.size()==32&&guest.calls.back().end==Later+7350,"last empty feed before the offer");
    Check(p.g.path.advertised==net::guestEp&&!p.g.replyPending&&!p.g.path.candidate.port,"M2 waiting for a valid offer");
    host.now=start+Later+7500;
    Check(!rv::Pump(server,host,p.h,*p.host,host.now).remote&&host.calls.size()==5&&
          host.calls[1].post&&host.calls[1].end==Later+7600&&host.calls.back().end==Later+7750,"late host offer on both feeds");
    guest.nextReadMs=duration;
    const auto offer=poll(Later+8000);
    const auto accepted=Later+8000+duration;
    Check(offer.remote&&p.g.replyPending&&!p.g.lobby.MenuUnavailable()&&p.g.path.candidate==net::hostEp&&
          guest.calls.back().limit==Later+9500&&guest.calls.back().end==accepted,"in-flight offer survives lookup cutoff");
    p.g.replyPending=false;
    guest.online[0]=guest.online[1]=!outage;
    guest.calls.clear();
    const auto result=poll(accepted);
    Check(!guest.calls.empty()&&guest.calls.front().post&&guest.calls.front().provider==0&&
          guest.calls.front().begin==accepted&&guest.calls.front().limit==accepted+1500&&
          guest.now<=start+Later+9850&&p.g.lobby.deadline==start+setup::RaceMs&&
          result.unavailable==outage&&p.g.lobby.MenuUnavailable()==outage,"immediate full send and unchanged deadline");
    host.now=start+Later+8700;
    const auto answer=rv::Pump(server,host,p.h,*p.host,host.now);
    Check(answer.remote.has_value()==!outage&&!p.h.path.peer.port&&!p.g.path.peer.port,"UDP proof still required");
    if(!outage)Check(guest.calls.front().end==accepted+50&&host.calls.size()>5&&host.calls[5].end==Later+8750&&
                     p.h.path.candidate==net::guestEp,"host fetched the late reply at 8750 ms");
}
inline void Timing(){
    for(unsigned provider:{0u,1u}){
        LateReply(provider,Return::Offering,Later+7200);
        LateReply(provider,Return::Offering,Later+7300);
        LateReply(provider,Return::Backup,Later+7300);
        LateReply(provider,Return::Neither,Later+7300);
        LateReply(provider,Return::Neither,Later+8350);
        LateReply(provider,Return::Offering,Later+8501);
    }
    LateReply(0,Return::Offering,Later+8199,true);
    for(Time duration=200;duration<=350;++duration)LateOffer(duration);
    LateOffer(250,true);
    LateOffer(350,true);
    std::puts("PASS r804 all 151 in-flight M2 reads from 200 to 350 ms, immediate replies and late outages");
    std::puts("PASS r804 2950 ms offer, 7200 ms observation, either provider, reserved send, late outage and UDP deadline");
}

inline void Edges(){
    {
        Pair p(net::hostEp,net::guestEp,true);
        p.bus.online[0]=false;
        Check(!p.g.path.candidate.port,"early M2 has no made-up gameplay port");
        p.Offer();
        p.Pump(true,1450);
        Check(p.Pump(false,1700).remote&&p.h.path.candidate==net::guestEp&&
            !p.h.path.peer.port&&!p.h.path.Verified(net::guestEp),"second provider supplies a candidate only");
        const auto route=p.h.path.routes.front();
        Check(!p.Pump(false,3400).remote&&p.h.path.routes.front().until==route.until,"replay did not renew probe");
        auto job=p.h.lobby;
        p.host->Cancel();
        Check(!lobby::Current(job,p.h,*p.host,3500),"cancel fences in-flight host work");
    }
    {
        Pair p(net::hostEp,net::guestEp);
        const auto ticket=p.g.guestTicket;
        const auto old=p.g.lobby;
        p.Pump(true,500);p.Pump(false,600);
        const auto response=p.client->Step(p.bus,old,p.g.LocalCode(),1300,100001);
        Check(response.remote.has_value(),"captured a genuine menu offer");
        p.guest->Cancel();p.guest->resetPending=false;p.g.Clear();
        p.guest->Apply(p.guest->flow.EnterAddress(true));
        Check(p.guest->BeginJoining(p.guest->flow.Attempt(),p.invite,1400),"reuse active code after Cancel");
        BeginMenuDirect(p.guest->preRun,p.g,1400);
        p.g.path.advertised={net::guestEp.ip,41000};
        p.client.reset();
        lobby::Apply(old,response,p.g,*p.guest,1800);
        Check(ticket!=p.g.guestTicket&&!p.Pump(true,1800).remote&&p.g.lobby.phase==lobby::Phase::Lookup,
            "old ticket and cached offer cannot answer the retry");
        p.Pump(false,2700);p.Pump(true,3500);p.Pump(true,3700);
        Check(p.Pump(false,4200).remote&&p.h.path.candidate==p.g.path.advertised,"only fresh reply admitted");
        const auto job=p.h.lobby;
        Check(!lobby::Current(job,p.h,*p.host,job.deadline),"expired host code");
        p.host->preRun.link.verified=true;
        Check(!lobby::Current(job,p.h,*p.host,4300),"confirmed direct route ends exchange");
    }
    {
        Pair p(net::hostEp,net::guestEp);
        auto wrong=p.invite.secret;wrong[0]=wrong[0]=='A'?'B':'A';
        const auto tag=p.invite.tag;
        lobby::Cipher right(p.invite.secret,tag),other(wrong,tag),legacy(p.invite.secret),reused(p.invite.secret,tag+1);
        const auto wire=right.Seal(lobby::GuestRequest(),500);
        Check(right.Open(wire,590)&&!right.Open(wire,591)&&!other.Open(wire,500)&&!legacy.Open(wire,500)&&
            !reused.Open(wire,500),"freshness, wrong secret, legacy lobby and reused secret isolation");
        const auto badKey=setup::MenuCapability(wrong);
        lobby::Apply(p.g.lobby,{true,false,direct::Code{false,net::guestEp,badKey}},p.g,*p.guest,500);
        Check(p.g.lobby.phase==lobby::Phase::Lookup&&p.g.path.candidate==net::hostEp,"offer cannot change the menu capability");
        p.Offer();
        auto& feed=p.bus.topics[0][right.topic];
        const auto pos=feed.find('\n');
        Check(pos!=feed.npos,"offer feed");
        const auto offer=right.Open(std::string_view(feed).substr(pos+1,240),100001);
        Check(offer&&offer->kind==lobby::Kind::Offer,"read matching encrypted offer");
        const auto forged=direct::Code{true,net::guestEp,direct::ReplyTag(badKey,net::guestEp)};
        feed+=right.Seal({lobby::Kind::Reply,{},offer->id,forged.Text()},100001)+"\n";
        Check(!p.Pump(false,1800).remote&&p.h.path.routes.empty(),"wrong reply MAC rejected");
        p.Pump(true,1950);
        const auto job=p.h.lobby;
        const auto result=p.server->Step(p.bus,job,p.h.LocalCode(),3500,100003);
        Check(result.remote.has_value(),"valid reply queued after forgery");
        p.h.Clear();
        lobby::Apply(job,result,p.h,*p.host,3600,p.server.get());
        Check(!p.h.path.active&&p.h.path.routes.empty(),"late reply cannot reopen a cleared HOST");
    }
    {
        Pair p(net::hostEp,net::guestEp);
        const auto generation=p.g.lobby.generation;
        p.bus.online[0]=p.bus.online[1]=false;
        p.Pump(true,500);p.Pump(false,600);
        Check(p.g.lobby.MenuUnavailable()&&!p.h.lobby.MenuUnavailable(),"HOST does not report a single failure");
        p.Pump(false,2700);p.Pump(false,4800);
        Check(p.g.lobby.MenuUnavailable()&&p.h.lobby.MenuUnavailable()&&p.g.lobby.generation==generation&&
            p.g.path.candidate==net::hostEp&&p.host->preRun.Active()&&p.guest->preRun.Active(),
            "service outage leaves menu sockets and original timeout intact");
        p.bus.online[1]=true;
        p.Pump(true,5000);p.Pump(false,6900);p.Pump(true,7600);p.Pump(true,7800);
        Check(p.Pump(false,8400).remote&&!p.h.lobby.MenuUnavailable()&&!p.g.lobby.MenuUnavailable(),
            "recovery on the same code");
    }
    for(bool typed:{true,false}){
        setup::Session s;direct::Service svc;
        s.Join(1,28771,{{},lan,typed?join_flow::OpenCode:join_flow::NewCode(),typed},100);
        BeginMenuDirect(s,svc,110);
        Check(!svc.path.active&&!svc.dns.generation&&svc.lobby.phase==lobby::Phase::Off&&
            s.targets.until==100+setup::AddressMs,"typed and NR2 unchanged");
    }
    setup::internetAllowed=false;
    setup::Session s;direct::Service svc;
    s.Join(1,28771,{{},lan,join_flow::NewCode(),false,{},31},100);
    BeginMenuDirect(s,svc,110);
    Check(!svc.path.active&&!svc.dns.generation&&svc.lobby.phase==lobby::Phase::Off,"internet disabled");
    setup::internetAllowed=true;
    std::puts("PASS r804 M2, provider failure and recovery, wrong secret, replay, reuse, expiry, cancel and legacy controls");
}
inline void Run(){
    const bool enabled=std::exchange(setup::enabled,true);
    const bool allowed=std::exchange(setup::internetAllowed,true);
    const auto ticket=setup::requested.load();
    Edges();Timing();Matrix();
    setup::requested=ticket;setup::internetAllowed=allowed;setup::enabled=enabled;
}
}
