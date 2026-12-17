#pragma once
#include "../src/lib/join-run/lobby_worker.hpp"
#include "public_join.hpp"
#include "../src/lib/join-run/lobby_request.hpp"
#include <map>
#include <random>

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
    const auto work=lobby::Prepare(job,svc,session,now,&protocol,job.generation);
    Check(work!=lobby::Work::Discard,"job belongs to worker");
    if(work==lobby::Work::Pause)return {};
    auto result=protocol.Step(bus,job,svc.LocalCode(),now,100000+now/1000);
    if constexpr(requires{bus.Now();})now=bus.Now();
    lobby::Apply(job,result,svc,session,now,&protocol);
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
            Pump(server,bus,host,*hostMenu,start+10002);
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
    host.path.Bind({},57000);host.PairedHost(57000);host.EndConnection(false,58000);

    // Observe A on B first. Its delayed copy on A must not displace a newer request.
    Fake delayed;
    lobby::Exchange cancelled(original),fresh(original);
    g->Apply(g->flow.EnterAddress(true));guest.Lookup(original,g->flow.Attempt(),59000);
    Pump(cancelled,delayed,guest,*g,59000);
    for(auto& [topic,body]:delayed.topics[1])bus.topics[1][topic]+=body;
    Pump(server,bus,host,*h,62000);
    Check(lobby::CancelJoin(guest,*g),"cancel during lookup");
    g=std::make_unique<Shared>();g->Apply(g->flow.EnterAddress(true));
    guest.Lookup(original,g->flow.Attempt(),63000);
    Pump(fresh,bus,guest,*g,63000);Pump(server,bus,host,*h,64000);
    Check(Pump(fresh,bus,guest,*g,64500).remote.has_value(),"rejoin uses original code");
    for(auto& [topic,body]:delayed.topics[0])bus.topics[0][topic]+=body;
    Pump(server,bus,host,*h,65000);
    guest.path.advertised=guestEp;
    Pump(fresh,bus,guest,*g,65500);
    Check(Pump(server,bus,host,*h,70500).remote.has_value(),"late A did not displace B");
    Check(!Pump(server,bus,host,*h,76500).remote,"B consumed once");
    std::puts("PASS issued code survives outages and rejoin, delayed duplicate cannot displace a fresh reply");
}

struct Visitor {
    direct::Service svc;
    std::unique_ptr<Shared> menu=std::make_unique<Shared>();
    lobby::Exchange client;
    Visitor(join_flow::Code code,std::uint64_t now):client(code){
        menu->Apply(menu->flow.EnterAddress(true));
        svc.Lookup(code,menu->flow.Attempt(),now);
    }
    template<class Bus> lobby::Result Poll(Bus& bus,std::uint64_t now){
        return Pump(client,bus,svc,*menu,now);
    }
};
struct Room {
    Fake bus;
    direct::Service svc;
    std::unique_ptr<Shared> menu=std::make_unique<Shared>();
    std::unique_ptr<lobby::Exchange> server;
    explicit Room(Endpoint ep){
        svc.Begin(false,{},0,1);svc.path.advertised=ep;svc.lobby.Host(1);
        server=std::make_unique<lobby::Exchange>(svc.lobby.code);
        Poll(1);
    }
    lobby::Result Poll(std::uint64_t now){return Pump(*server,bus,svc,*menu,now);}
    void Reset(std::uint64_t now){
        const auto reads=bus.reads,posts=bus.posts;
        menu->NewRun();
        Check(menu->resetPending&&!menu->leavePending&&menu->flow.CanHost(),"unpaired run reset");
        Poll(now);
        Check(bus.reads==reads&&bus.posts==posts,"reset pauses service work");
        svc.EndConnection(false,now+1);menu->resetPending=false;
        svc.HostScene(true,false);menu->local.scene=Scene::Hub;
    }
};
inline void RetireWork(Endpoint hostEp,Endpoint guestEp){
    for(unsigned action=0;action<5;++action){
        Room room(hostEp);auto& host=room.svc;
        Visitor guest(host.lobby.code,100);
        guest.Poll(room.bus,100);room.Poll(1100);
        Check(guest.Poll(room.bus,2000).remote.has_value(),"issued offer");
        guest.svc.path.advertised=guestEp;guest.Poll(room.bus,2100);
        const auto job=host.lobby;
        auto result=room.server->Step(room.bus,job,host.LocalCode(),2200,100002);
        Check(result.remote.has_value(),"pending validated reply");
        auto now=2300ull;
        if(action==0){
            host.path.Bind({},now);host.PairedHost(now);
            host.EndConnection(false,now+1); // Full pair and leave between worker passes.
        }else if(action==1)host.Revoke();
        else if(action==2){host.HostScene(true,false);host.HostScene(false,true);}
        else if(action==3)now=job.deadline;
        else now=91100; // Only the offer expired.
        lobby::Apply(job,result,host,*room.menu,now,room.server.get());
        const auto work=lobby::Prepare(host.lobby,host,*room.menu,now,room.server.get(),job.generation);
        if(action==0||action==4){
            const auto before=room.bus.posts;
            Check(work==lobby::Work::Run&&!room.Poll(now).remote&&room.bus.posts==before,
                  "paired or expired work cannot replay under surviving invite");
        }else Check(work==lobby::Work::Discard,"discard revoked or expired invite");
        Check(!host.path.candidate.port,"late reply cannot install a route");
    }
    Room waiting(hostEp);
    Visitor lost(waiting.svc.lobby.code,100);
    lost.Poll(waiting.bus,100);
    Route route(waiting.bus,true);route.failB=true;
    Pump(*waiting.server,route,waiting.svc,*waiting.menu,1100);
    Check(!route.lost.empty(),"offer still awaiting delivery");
    waiting.svc.path.Bind({},1200);
    Pump(*waiting.server,route,waiting.svc,*waiting.menu,1201);
    waiting.svc.EndConnection(false,1202);
    const auto count=waiting.bus.posts;
    Pump(*waiting.server,route,waiting.svc,*waiting.menu,20000);
    Check(!route.retries&&waiting.bus.posts==count,"actual pair retires pending delivery and retains tombstone");
    std::puts("PASS pending replies retire on pairing, cancellation, leaving and expiry");
}

inline void WriteHealth(Endpoint hostEp){
    for(bool silent:{false,true}){
        Room room(hostEp);
        Visitor guest(room.svc.lobby.code,100);
        guest.Poll(room.bus,100);
        struct Writes {
            Fake& bus;
            bool silent,down=true;
            unsigned attempts{};
            bool Get(unsigned i,const std::string& topic,std::string& output){return bus.Get(i,topic,output);}
            bool Post(unsigned i,const std::string& topic,const std::string& body){
                ++attempts;
                if(down)return silent;
                return bus.Post(i,topic,body);
            }
        } route{room.bus,silent};
        auto& host=room.svc;
        const auto poll=[&](std::uint64_t now){Pump(*room.server,route,host,*room.menu,now);};
        poll(1100);poll(2100);poll(7600);poll(13100);
        Check(route.attempts==2&&!host.lobby.degraded,"one failed write round and skipped retries");
        poll(18600);
        Check(route.attempts==4&&host.lobby.degraded&&host.lobby.notifyHost&&
              host.lobby.Display(host.LocalCode())==host.LocalCode(),"readable feeds cannot mask lost offers");
        poll(35100);
        Check(route.attempts==6&&host.lobby.degraded,"reads cannot clear write warning");
        route.down=false;poll(51600);
        Check(!host.lobby.degraded&&!host.lobby.notifyHost&&host.lobby.Display(host.LocalCode())==
              join_flow::ShowCode(host.lobby.code),"confirmed readback restores original code");
    }
    std::puts("PASS readable feeds expose refused and silently lost offers until confirmed recovery");
}

inline void CancelFive(Room& room){
    auto& host=room.svc;
    room.bus.online[1]=false;
    for(unsigned n=0;n<5;++n){
        const auto at=100u+7000*n;
        Visitor old(host.lobby.code,at);
        old.Poll(room.bus,at);room.Poll(at+1100);
        Check(lobby::CancelJoin(old.svc,*old.menu),"old guest cancels before fetching");
    }
    const auto& feed=room.bus.topics[0].begin()->second;
    Check(std::count(feed.begin(),feed.end(),'\n')==11&&room.bus.topics[1].begin()->second.size()==241,
          "five requests and offers stored only on A after the initial beacons");
    room.bus.online[1]=true;
}
inline void SlowRoute(Endpoint hostEp,Endpoint guestEp){
    Room room(hostEp);
    CancelFive(room);
    auto& host=room.svc;
    Route onlyB(room.bus,false);
    Visitor guest(host.lobby.code,52000);
    guest.Poll(onlyB,52000);
    struct Slow {
        Fake& bus;
        std::uint64_t now=53000;
        unsigned posts{};
        std::uint64_t Now()const{return now;}
        bool Get(unsigned i,const std::string& topic,std::string& output){
            if(i)now+=3600;
            return bus.Get(i,topic,output);
        }
        bool GetUntil(unsigned i,const std::string& topic,std::string& output,std::uint64_t until){
            if(i&&now+3600>until){now=until;return false;}
            return Get(i,topic,output);
        }
        bool Post(unsigned i,const std::string& topic,const std::string& body){
            if(i){++posts;now+=3600;}
            return bus.Post(i,topic,body);
        }
    } slow{room.bus};
    const auto poll=[&]{return Pump(*room.server,slow,host,*room.menu,slow.now);};
    poll();
    Check(slow.posts==1&&slow.now<87000&&guest.Poll(onlyB,slow.now).remote.has_value(),
          "fresh offer reached only shared route before lookup deadline");
    guest.svc.path.advertised=guestEp;guest.Poll(onlyB,slow.now+1);
    ++slow.now;
    const auto start=slow.now;
    Check(poll().remote&&slow.posts==1&&slow.now==start+3600&&host.path.candidate==guestEp,
          "prompt reply ahead of old retries");
    poll();
    Check(slow.posts==1,"retired offers never produce spare copies");
    Room late(hostEp);
    late.bus.online[1]=false;
    Visitor expired(late.svc.lobby.code,100);
    expired.Poll(late.bus,100);late.Poll(1100);
    late.bus.online[1]=true;
    Slow crossing{late.bus,90000};
    Pump(*late.server,crossing,late.svc,*late.menu,crossing.now);
    Check(crossing.now==91100&&!crossing.posts,"no retry begins after expiry during a slow GET");
    std::puts("PASS slow recovery prioritizes fresh offers and replies, bounds retries and checks expiry during IO");
}

inline void RequestPriority(Endpoint hostEp){
    for(bool both:{false,true})for(bool silent:{false,true}){
        Room room(hostEp);
        CancelFive(room);
        Route guestRoute(room.bus,both);
        struct Host {
            Fake& bus;
            bool silent;
            std::string lost;
            std::uint64_t now{},retried{};
            unsigned first=2;
            bool Get(unsigned i,const std::string& topic,std::string& output){return bus.Get(i,topic,output);}
            bool Post(unsigned i,const std::string& topic,const std::string& body){
                if(first==2)first=i;
                if(i&&lost.empty()){lost=body;return silent;}
                if(i&&!retried){
                    Check(body==lost,"first B retry must be the current offer, with identical sealed bytes");
                    retried=now;
                }
                return bus.Post(i,topic,body);
            }
        } provider{room.bus,silent,{}};
        Visitor guest(room.svc.lobby.code,52000);
        const auto deadline=guest.svc.lobby.deadline;
        std::uint64_t found{};
        for(auto now=52000ull;now<deadline;now+=250){
            if(guest.Poll(guestRoute,now).remote){found=now;break;}
            // Also exercise the same request on both feeds, then lose access to A.
            guestRoute.canUseA=false;
            if(now<53000)continue;
            provider.now=now;
            Pump(*room.server,provider,room.svc,*room.menu,now);
            if(now==53000){
                Check(both||provider.first==1,"requesting provider precedes a spare copy");
                const auto& a=room.bus.topics[0].begin()->second;
                Check(!provider.lost.empty()&&a.find(provider.lost)!=a.npos,"A confirms the offer B lost");
            }
        }
        Check(provider.retried==68000&&found&&found<87000&&found<deadline&&guest.svc.path.candidate==hostEp,
              "first eligible poll reaches B before original lookup deadline");
        std::printf("%s (%s) retry %llu ms, receipt %llu ms from lookup, budget %llu ms\n",
                    both?"A and B then B":"Only B",silent?"silent loss":"POST failure",provider.retried-52000,found-52000,deadline-52000);
    }
    std::puts("PASS five cancelled offers cannot delay a failed or silently lost retry on the requesting provider");
}

// Observe the encrypted offer at the service boundary. The guest stops at
// its original deadline even when the host is observed for longer.
struct OfferLog {
    Fake& bus;
    lobby::Cipher cipher;
    join_flow::Nonce current{};
    std::uint64_t now{},downUntil{},first{},sent{},lastCreated{};
    unsigned fault{},copies{};
    std::string wire;
    std::vector<std::string> offers;
    OfferLog(Fake& store,join_flow::Code code):bus(store),cipher(code){}
    void Current(std::uint64_t at){
        const auto& feed=bus.topics[1].at(cipher.topic);
        Check(feed.size()>=241,"current request present on B");
        const auto message=cipher.Open(std::string_view(feed).substr(feed.size()-241,240),100000+at/1000);
        Check(message&&message->kind==lobby::Kind::Request,"read current request ID");
        current=message->id;
    }
    bool Get(unsigned i,const std::string& topic,std::string& output){return bus.Get(i,topic,output);}
    bool Post(unsigned i,const std::string& topic,const std::string& body){
        const auto offer=cipher.Open(body,100000+now/1000);
        Check(offer&&offer->kind==lobby::Kind::Offer,"host sent valid offer");
        if(std::find(offers.begin(),offers.end(),body)==offers.end()){
            Check(!lastCreated||now>=lastCreated+2000,"one new offer per two seconds");
            offers.push_back(body);lastCreated=now;
        }
        if(!first)first=now;
        if(offer->answerTo==current){
            if(wire.empty())wire=body;
            Check(wire==body,"one sealed offer for the current request across feeds and retries");
            if(i){
                if(!sent)sent=now;
                if(++copies==1&&fault)return fault==2;
            }
        }
        if(i&&now<downUntil)return false;
        return bus.Post(i,topic,body);
    }
    void Poll(Room& room,std::uint64_t at){
        now=at;
        Pump(*room.server,*this,room.svc,*room.menu,at);
    }
};

// Advance the guest between individual host operations, not just at the
// end of a pass. Only the host experiences the slow service in this trace.
inline void SlowRetry(Endpoint hostEp,bool silent){
    Room room(hostEp);
    const auto code=room.svc.lobby.code;
    constexpr std::uint64_t start=20000;
    Visitor guest(code,start);
    Route onlyB(room.bus,true);
    struct Slow {
        Fake& bus;
        Visitor& guest;
        Route& route;
        std::uint64_t now{},next{},deadline{},received{},failed{},due{},retry{};
        unsigned retiredWrites{};
        bool silent{},crossed{};
        std::vector<std::string> old{};
        std::string current{};
        std::uint64_t Now()const{return now;}
        void Advance(std::uint64_t ms){
            now+=ms;
            while(next&&!received&&next<=now&&next<deadline){
                if(guest.Poll(route,next).remote)received=next;
                next+=150;
            }
        }
        void Operation(){
            if(!next)return;
            if(due&&!retry&&now+2250>due)crossed=true;
            Advance(2250);
        }
        bool Get(unsigned i,const std::string& topic,std::string& output){
            Operation();
            return bus.Get(i,topic,output);
        }
        bool GetUntil(unsigned i,const std::string& topic,std::string& output,std::uint64_t until){
            if(next&&now+2250>until){Advance(until-now);return false;}
            return Get(i,topic,output);
        }
        bool Post(unsigned i,const std::string& topic,const std::string& body){
            if(!next&&i){old.push_back(body);return false;}
            if(next&&std::find(old.begin(),old.end(),body)!=old.end())++retiredWrites;
            else if(next&&i){
                if(current.empty()){
                    current=body;failed=now;
                    due=now+15000+(silent?2250:0);
                    return silent;
                }
                Check(body==current&&!retry,"one byte-identical retry on B");
                retry=now;
            }
            Operation();
            return bus.Post(i,topic,body);
        }
    } host{room.bus,guest,onlyB};
    host.silent=silent;
    const auto poll=[&](std::uint64_t at){
        host.now=at;
        Pump(*room.server,host,room.svc,*room.menu,at);
    };
    for(const auto at:{5500u,12000u}){
        Visitor old(code,at-100);
        old.Poll(room.bus,at-100);
        Check(lobby::CancelJoin(old.svc,*old.menu),"cancel before host poll");
        poll(at);poll(at+1000);
    }
    poll(18500);
    Check(host.old.size()==2&&host.old.front()!=host.old.back(),"B refused two previous offers");
    host.deadline=guest.svc.lobby.deadline;
    guest.Poll(onlyB,start);onlyB.canUseA=false;
    host.next=start+150;
    host.Advance(start+4000-host.now);
    while(host.now<start+45000&&!host.received){
        poll(host.now);
        host.Advance(150);
    }
    std::printf("B6 %s first %llu due %llu retry %llu receipt %llu limit %llu ms, retired writes %u\n",
                silent?"silent":"reject",host.failed-start,host.due-start,host.retry?host.retry-start:0,
                host.received?host.received-start:0,host.deadline-start,host.retiredWrites);
    Check(host.failed==start+13000&&host.retry>=host.due&&host.retry<=host.due+150&&
          !host.crossed&&!host.retiredWrites,"only current offer may use the service and its retry window");
    Check(host.received&&host.received<start+35000&&host.received<host.deadline&&guest.svc.path.candidate==hostEp,
          "guest receives the slow retry inside the original lookup window");
}
// The same real-time clock advances during every host HTTP operation. Guest
// polling continues independently, with a different wall clock for encryption.
struct Schedule {
    Fake& bus;
    Visitor& guest;
    std::mt19937& rng;
    Endpoint guestEp;
    std::uint64_t now,next,restore;
    unsigned sharedRoute,fault;
    int skew;
    std::uint64_t found{};
    bool initial=true;
    std::string lost{};
    std::uint64_t Now()const{return now;}
    void Advance(std::uint64_t ms){
        now+=ms;
        while(next<=now&&next<guest.svc.lobby.deadline){
            const auto job=guest.svc.lobby;
            const auto wall=static_cast<std::uint64_t>(100000+static_cast<int>(next/1000)+skew);
            bus.online[1-sharedRoute]=std::exchange(initial,false);
            auto result=guest.client.Step(bus,job,guest.svc.LocalCode(),next,wall);
            lobby::Apply(job,result,guest.svc,*guest.menu,next,&guest.client);
            bus.online[1-sharedRoute]=true;
            if(result.remote){
                found=next;
                guest.svc.path.advertised=guestEp;
            }
            next+=150+rng()%151;
        }
    }
    bool GetUntil(unsigned i,const std::string& topic,std::string& output,std::uint64_t until){
        const auto duration=25u+rng()%3476;
        if(now+duration>=until){Advance(until-now);return false;}
        Advance(duration);
        return (i!=sharedRoute||now>=restore)&&bus.Get(i,topic,output);
    }
    bool Get(unsigned i,const std::string& topic,std::string& output){
        return GetUntil(i,topic,output,now+4000);
    }
    bool Post(unsigned i,const std::string& topic,const std::string& body){
        Advance(25+rng()%3476);
        if(i==sharedRoute&&fault){
            lost=body;
            return std::exchange(fault,0u)==2;
        }
        if(i==sharedRoute&&!lost.empty())Check(lost==body,"randomized retry reuses sealed bytes");
        return bus.Post(i,topic,body);
    }
};

// Open both exact filters before delivering the probes, then complete the
// production return-path challenge and the invite-bound session handshake.
inline void Connect(direct::Path& host,direct::Path& client,Endpoint h,Endpoint g,std::uint64_t now){
    using join_flow::Datagram;
    using join_flow::Span;
    Datagram outbound[2];
    auto send=[&](unsigned seat,Endpoint to,Span bytes){
        Check(to==(seat?h:g),"only the newest guest receives a probe");
        outbound[seat].assign(bytes.begin(),bytes.end());
    };
    host.Tick(now,[&](Endpoint to,Span d){send(0,to,d);});
    client.Tick(now,[&](Endpoint to,Span d){send(1,to,d);});
    Check(!outbound[0].empty()&&!outbound[1].empty(),"both exact filters opened");
    Datagram challenges[2],proofs[2];
    host.Receive(g,outbound[1],now+1,[&](Endpoint,Span d){challenges[0].assign(d.begin(),d.end());});
    client.Receive(h,outbound[0],now+1,[&](Endpoint,Span d){challenges[1].assign(d.begin(),d.end());});
    host.Receive(g,challenges[1],now+2,[&](Endpoint,Span d){if(d[5]==3)proofs[0].assign(d.begin(),d.end());});
    client.Receive(h,challenges[0],now+2,[&](Endpoint,Span d){if(d[5]==3)proofs[1].assign(d.begin(),d.end());});
    host.Receive(g,proofs[1],now+3,[](Endpoint,Span){});
    client.Receive(h,proofs[0],now+3,[](Endpoint,Span){});
    Check(host.Verified(g)&&client.Verified(h),"both return paths verified");
    const auto deliver=[](direct::Path& sender,direct::Path& receiver,Endpoint from,const Datagram& d){
        const auto wrapped=sender.Wrap(d);
        const auto plain=receiver.Unwrap(from,wrapped);
        Check(!plain.empty(),"authenticated direct handshake envelope");
        return Datagram(plain.begin(),plain.end());
    };
    join_flow::HostSession server(28775,ActiveHandshakeBuild(),join_flow::PeerScope::DirectUnicast);
    join_flow::ClientSession guest(28775,ActiveHandshakeBuild());
    server.UseOpenCode(true);server.Start(now+4);
    const auto hello=guest.Start(now+5,h,join_flow::OpenCode);
    const auto challenge=server.OnDatagram(now+6,g,deliver(client,host,g,hello));
    Check(challenge.has_value(),"randomized host challenge");
    const auto proof=guest.OnDatagram(now+7,h,deliver(host,client,h,*challenge));
    Check(proof.has_value(),"randomized guest proof");
    const auto accept=server.OnDatagram(now+8,g,deliver(client,host,g,*proof));
    Check(accept.has_value(),"randomized host acceptance");
    guest.OnDatagram(now+9,h,deliver(host,client,h,*accept));
    join_flow::Bytes32 a{},b{};
    Check(server.SessionKey(a)&&guest.SessionKey(b)&&host.AppKey(a)==client.AppKey(b),"same direct session key");
    host.Bind(host.AppKey(a),now+10,g);client.Bind(client.AppKey(b),now+10,h);
}

inline void CrossFeedRetry(Endpoint hostEp,Endpoint guestEp){
    for(unsigned first:{1u,0u})for(unsigned fault:{0u,1u,2u}){
        Room room(hostEp);
        const auto code=room.svc.lobby.code;
        OfferLog host(room.bus,code);
        Visitor cancelled(code,100);
        room.bus.online[1-first]=false;
        cancelled.Poll(room.bus,100);
        Check(lobby::CancelJoin(cancelled.svc,*cancelled.menu),"cancel X before host poll");
        room.bus.online[1-first]=true;
        const auto last=[&](unsigned i){
            const auto& feed=room.bus.topics[i].at(host.cipher.topic);
            Check(feed.size()>=241,"expected encrypted request");
            return feed.substr(feed.size()-241,240);
        };
        const auto x=last(first);
        constexpr std::uint64_t start=600;
        Visitor guest(code,start);
        guest.Poll(room.bus,start);
        const auto y=last(0);
        const auto a=host.cipher.Open(x,100000),b=host.cipher.Open(y,100000);
        Check(a&&b&&a->attempt&&a->instance==b->instance&&a->attempt+1==b->attempt&&a->id!=b->id&&
              last(1)==y,"one launch, increasing attempts and identical Y on both services");
        host.Current(start);host.fault=fault;
        host.Poll(room,1100);
        Check(host.sent==1100&&host.offers.size()==1,"only Y gets an offer on the first poll");
        room.bus.Post(1-first,host.cipher.topic,x);
        Route onlyB(room.bus,false);
        std::uint64_t received{},paired{};
        const auto deadline=guest.svc.lobby.deadline;
        for(auto now=start+650;now+10<deadline;now+=150){
            if(guest.Poll(onlyB,now).remote){
                received=now;
                guest.svc.path.advertised=guestEp;
            }
            host.Poll(room,now);
            if(room.svc.path.candidate==guestEp){
                Connect(room.svc.path,guest.svc.path,hostEp,guestEp,now);
                paired=now+10;break;
            }
        }
        Check(received&&paired&&host.offers.size()==1&&host.copies==(fault?2u:1u),
              "Y pairs without repaste and late X cannot revive");
        std::printf("B7 X on %c, fault %u, receipt %llu ms, paired %llu ms\n",
                    'A'+first,fault,received-start,paired-start);
    }
    std::puts("PASS cancel and retry on either feed pairs the latest attempt despite rejection, loss and replay");
}

inline void Capacity(Endpoint hostEp){
    Room room(hostEp);
    auto& state=room.svc.lobby;
    lobby::Cipher cipher(state.code);
    auto known=lobby::GuestRequest();
    std::uint64_t now=1100;
    auto send=[&](const auto& request){
        room.bus.Post(0,cipher.topic,cipher.Seal(request,100000+now/1000));
    };
    auto poll=[&]{
        const auto before=room.bus.posts;
        room.Poll(now);now+=6000;
        room.bus.topics[0].clear();room.bus.topics[1].clear();
        return room.bus.posts>before;
    };
    for(unsigned i=0;i<512;++i){
        auto request=i?lobby::GuestRequest():known;
        if(i)std::memcpy(request.instance.data(),&i,sizeof i);
        send(request);
        if(i%32==31)Check(poll()&&!state.atCapacity,"launch within capacity");
    }
    auto extra=lobby::GuestRequest();extra.instance.fill(0xff);
    send(extra);Check(!poll()&&state.notifyHost&&state.atCapacity,"513th launch warning");
    state.notifyHost=false;
    send(lobby::GuestRequest());Check(poll()&&state.atCapacity&&!state.notifyHost,"known launch can advance");
    send(known);Check(!poll()&&state.Display(room.svc.LocalCode()).starts_with("DH1-"),"stale attempt or lost warning");
    state.Host(now);
    room.server=std::make_unique<lobby::Exchange>(state.code);
    room.Poll(now);now+=6000;
    lobby::Cipher fresh(state.code);
    room.bus.Post(0,fresh.topic,fresh.Seal(extra,100000+now/1000));
    Check(poll()&&!state.atCapacity&&state.Display(room.svc.LocalCode()).size()==11,"fresh invite capacity");
    std::puts("PASS r536 launch limit warns once, preserves known attempts and resets on a fresh invite");
}
inline void LaunchOrder(Endpoint hostEp){
    Room room(hostEp);
    OfferLog host(room.bus,room.svc.lobby.code);
    auto older=lobby::GuestRequest(),current=lobby::GuestRequest(),other=lobby::GuestRequest();
    other.instance[0]^=1;other.attempt=1;
    const auto post=[&](unsigned i,const lobby::Message& m,std::uint64_t now){
        room.bus.Post(i,host.cipher.topic,host.cipher.Seal(m,100000+now/1000));
    };
    post(0,current,1100);
    host.current=current.id;
    host.Poll(room,1100);
    Check(host.sent==1100,"first launch gets offer");
    post(1,other,7500);
    host.current=other.id;host.wire.clear();host.sent=0;
    host.Poll(room,7500);
    Check(host.sent==7500&&host.offers.size()==2,"new launch wins by receipt with a smaller counter");
    // First sight of an earlier attempt after the replacement, then a
    // freshly sealed repeat beyond the former replay cache lifetime.
    for(auto now:{14000u,140000u}){
        post(1,older,now);post(0,current,now);
        host.Poll(room,now);
        Check(host.offers.size()==2,"retired launch cannot return with a lower or equal number");
    }
    auto next=lobby::GuestRequest();
    post(0,next,147000);
    host.current=next.id;host.wire.clear();host.sent=0;
    host.Poll(room,147000);
    Check(host.sent==147000,"newer attempt can take over again");
    lobby::Message legacy{lobby::Kind::Request,{},{},{}};
    lobby::Random(legacy.id.data(),legacy.id.size());
    post(1,legacy,154000);
    host.current=legacy.id;host.wire.clear();host.sent=0;
    host.Poll(room,154000);
    Check(host.sent==154000,"legacy unnumbered request still works");
    std::puts("PASS launch order survives unseen lower attempts, replacement and replay beyond 125 seconds");
}

inline void RetryClock(Endpoint hostEp){
    Room room(hostEp);Visitor guest(room.svc.lobby.code,100);
    Route onlyB(room.bus,false);guest.Poll(onlyB,100);
    struct Clock {
        Fake& bus;
        std::uint64_t now{},retry[2]{};
        unsigned failures=2;
        std::uint64_t Now()const{return now;}
        bool GetUntil(unsigned i,const std::string& topic,std::string& out,std::uint64_t end){
            Check(now<end,"poll has time remaining");
            return bus.Get(i,topic,out);
        }
        bool PostUntil(unsigned i,const std::string& topic,const std::string& body,std::uint64_t end){
            Check(end==now+4000,"full write slot");
            if(failures){
                Check(i==failures-1,"requested B before spare A");
                if(!i)now+=2000;
                --failures;return false;
            }
            retry[i]=now;return bus.Post(i,topic,body);
        }
    } clock{room.bus};
    const auto poll=[&](std::uint64_t at){
        clock.now=at;
        Pump(*room.server,clock,room.svc,*room.menu,at);
    };
    poll(1100);poll(16100);
    Check(clock.retry[1]==16100&&!clock.retry[0]&&guest.Poll(onlyB,16250).remote,
          "requested retry and receipt before spare becomes due");
    const auto reads=room.bus.reads;
    poll(16400);
    Check(room.bus.reads>reads,"use remaining time for polls");
    poll(18100);
    Check(clock.retry[0]==18100,"spare still recovers");
    std::printf("S14 requested retry %llu ms, spare retry %llu ms, polled between retries\n",
                clock.retry[1]-100,clock.retry[0]-100);
    std::puts("PASS a later spare retry cannot block a due requested write or intervening polls");
}

inline void ReservedSlot(){
    for(bool confirm:{false,true}){
        struct Delayed {
            bool confirm;
            std::uint64_t now=100;
            unsigned posts{},reads{};
            std::uint64_t Now()const{return now;}
            bool Stall(std::uint64_t end){
                const auto before=now;
                now+=50; // Scheduling or lock delay before request startup.
                Check(end==before+4000,"reservation fixed before startup delay");
                now=(std::min)(now+4000,end);
                return false;
            }
            bool PostUntil(unsigned,const std::string&,const std::string&,std::uint64_t end){
                ++posts;
                if(!confirm)return Stall(end);
                now+=4000;return true;
            }
            bool GetUntil(unsigned,const std::string&,std::string&,std::uint64_t end){
                ++reads;return Stall(end);
            }
        } transport{confirm};
        Visitor guest(join_flow::NewCode(),100);
        auto job=guest.svc.lobby;
        job.deadline=transport.now+(confirm?8010:4010);
        guest.client.Step(transport,job,{},transport.now,100000);
        Check(transport.posts==1&&transport.reads==unsigned(confirm)&&transport.now+10==job.deadline,
              "delivery stopped before original cutoff after a delayed start");
        std::printf("S15 %s startup 50 ms, elapsed 4000 ms, 10 ms left\n",confirm?"confirmation":"POST");
    }
    std::puts("PASS POST and confirmation keep absolute deadlines through delayed request startup");
}

inline void RandomSchedules(Endpoint hostEp,Endpoint guestEp){
    constexpr unsigned seed=525006;
    std::mt19937 rng(seed);
    Room room(hostEp);
    const auto code=room.svc.lobby.code;
    lobby::Cipher producer(code);
    unsigned cancelled{},outages{},losses{},single[2]{},delayed{};
    std::uint64_t maxLookup{},maxJoin{};
    for(unsigned trial=0;trial<128;++trial){
        const auto start=60000ull+trial*108000ull;
        room.bus=Fake{};
        const unsigned count=6+rng()%18;
        std::vector<std::pair<unsigned,std::string>> late;
        for(unsigned n=0;n<count;++n){
            const auto at=start-50000+n*2000;
            const auto request=lobby::GuestRequest();
            const auto wire=producer.Seal(request,100000+at/1000+rng()%31-15);
            // The same launch posts to A, B or both. Hold some originals
            // and duplicates until after the retry has reached both feeds.
            const unsigned mask=1+rng()%3;
            if(mask!=3)++single[mask-1];
            for(unsigned i=0;i<2;++i)if(mask&(1u<<i)){
                if(rng()%4==0)late.emplace_back(i,wire);
                else room.bus.Post(i,producer.topic,wire);
            }
            if(rng()%3==0)room.Poll(at+100);
        }
        cancelled+=count;
        if(trial%4==0)room.Reset(start-1000);
        Visitor guest(code,start);
        const auto budget=guest.svc.lobby.deadline;
        const auto outage=rng()%10001;
        const auto fault=rng()%3;
        outages+=outage>0;losses+=fault!=0;
        Schedule transport{room.bus,guest,rng,guestEp,start,start,start+outage,rng()%2,fault,
                           static_cast<int>(rng()%31)-15};
        transport.Advance(rng()%5501);
        std::shuffle(late.begin(),late.end(),rng);
        for(const auto& [i,wire]:late){room.bus.Post(i,producer.topic,wire);++delayed;}
        while(transport.now<budget&&room.svc.path.candidate!=guestEp){
            Pump(*room.server,transport,room.svc,*room.menu,transport.now);
            transport.Advance(150);
        }
        if(!transport.found||transport.now+10>=budget||room.svc.path.candidate!=guestEp){
            throw std::runtime_error("randomized join exceeded budget at trial "+std::to_string(trial));
        }
        Connect(room.svc.path,guest.svc.path,hostEp,guestEp,transport.now);
        maxLookup=(std::max)(maxLookup,transport.found-start);
        maxJoin=(std::max)(maxJoin,transport.now+10-start);
        room.svc.PairedHost(transport.now+10);
        room.svc.EndConnection(false,transport.now+11);
    }
    Check(single[0]&&single[1]&&delayed,"both single-service orders and delayed attempts covered");
    std::printf("Cross-feed schedules A-only %u, B-only %u, delayed copies %u\n",single[0],single[1],delayed);
    std::printf("Schedule seed %u, 128/128 paired, %u cancellations, %u outages, %u lost offers, max lookup %llu ms, max join %llu ms\n",
                seed,cancelled,outages,losses,maxLookup,maxJoin);
    std::puts("PASS randomized schedules pair the newest guest within budget through cancellations, outages and clock skew");
}

inline void BatchedRequests(Endpoint hostEp){
    for(unsigned scenario=0;scenario<5;++scenario){
        Room room(hostEp);
        const auto code=room.svc.lobby.code;
        OfferLog host(room.bus,code);
        lobby::AttemptLimit attempts;
        const auto before=room.bus.reads;
        for(unsigned i=0;i<5;++i){
            const auto at=10000u+i*6000;
            Check(attempts.Allow(at),"cancelled attempt within local budget");
            Visitor old(code,at);
            old.Poll(room.bus,at);
            Check(lobby::CancelJoin(old.svc,*old.menu),"cancel after posting before host reads");
        }
        constexpr std::uint64_t start=40000;
        Check(attempts.Allow(start)&&!attempts.Allow(start+1),"sixth lookup within original limit");
        Visitor guest(code,start);
        const auto deadline=guest.svc.lobby.deadline;
        // B-only proves the host compares both feeds. In the other cases
        // the request is on both feeds but the guest can no longer read A.
        Route route(room.bus,scenario!=3);
        guest.Poll(route,start);route.canUseA=false;
        Check(room.bus.reads>before&&host.offers.empty(),"only guests accessed the feeds");
        host.Current(start);
        host.fault=scenario<3?scenario:1;
        if(scenario==4){
            // Keep the newest complete lines inside the bounded HTTP response.
            for(auto& topics:room.bus.topics)topics.at(host.cipher.topic).insert(0,std::string(64,'\n'));
        }
        std::uint64_t found{};
        for(auto at=start+250;at<=start+37000;at+=250){
            if(at<deadline&&guest.Poll(route,at).remote){found=at;break;}
            if(at>=start+4000)host.Poll(room,at);
            if(at==start+4000)Check(host.offers.size()==1,"first poll creates exactly one offer");
            if(host.fault&&at==start+12000)
                Check(host.offers.size()==1,"retired requests stay silent during backoff");
        }
        std::printf("Batch %u first current offer %llu ms, receipt %llu ms, limit %llu ms\n",
                    scenario,host.sent?host.sent-start:0,found?found-start:0,deadline-start);
        Check(host.first==start+4000&&host.sent==host.first&&host.offers.front()==host.wire,
              "sixth request receives the first offer in the first host poll");
        Check(found&&found<start+35000&&found<deadline&&host.copies==(host.fault?2u:1u)&&guest.svc.path.candidate==hostEp,
              "current guest receives its own offer before original deadline");
    }
    std::puts("PASS newest of six requests wins the first bounded poll and survives rejected and lost writes");
}

inline void IndependentClocks(Endpoint hostEp){
    for(int offset:{10,-10}){
        Room room(hostEp);
        const auto code=room.svc.lobby.code;
        OfferLog host(room.bus,code);
        Route onlyB(room.bus,false);
        Visitor old(code,5000);
        const auto job=old.svc.lobby;
        old.client.Step(onlyB,job,{},5000,static_cast<std::uint64_t>(100005+offset));
        Check(lobby::CancelJoin(old.svc,*old.menu),"guest with independent clock cancels after posting");
        // Relative to the current lookup, B refuses host writes from -5s
        // until +14s. A accepts spare copies and B remains readable.
        host.downUntil=24000;
        host.Poll(room,5000);host.Poll(room,6000);
        Check(host.offers.size()==1&&room.bus.topics[0].at(host.cipher.topic).find(host.offers.front())!=std::string::npos,
              "old request was valid and A stored its spare copy");
        constexpr std::uint64_t start=10000;
        Visitor guest(code,start);
        const auto deadline=guest.svc.lobby.deadline;
        guest.Poll(onlyB,start);host.Current(start);
        std::uint64_t found{};
        for(auto at=start+250;at<=start+36000;at+=250){
            if(at<deadline&&guest.Poll(onlyB,at).remote){found=at;break;}
            host.Poll(room,at);
        }
        std::printf("Cancelled guest clock %+d s, first current offer %llu ms, receipt %llu ms, limit %llu ms\n",
                    offset,host.sent?host.sent-start:0,found?found-start:0,deadline-start);
        Check(host.sent==start+1500&&found&&found<start+35000&&found<deadline&&guest.svc.path.candidate==hostEp,
              "deferred guest cannot reserve B by its wall clock");
    }
    std::puts("PASS fast and slow cancelled guest clocks cannot reserve a provider during backoff");
}

inline direct::Path::Route& RequireRoute(direct::Path& path,Endpoint ep,const char* reason){
    auto* route=path.Find(ep);
    Check(route!=nullptr,reason);
    return *route;
}
inline void FullRoutes(Endpoint hostEp,Endpoint guestEp){
    direct::Path empty;
    bool reported=false;
    try{RequireRoute(empty,guestEp,"missing route fixture");}
    catch(const std::runtime_error& error){reported=std::string_view(error.what())=="missing route fixture";}
    Check(reported,"missing route reaches the fixture failure reporter");
    for(unsigned action=0;action<3;++action){
        Room room(hostEp);
        auto& host=room.svc;
        Visitor waiting(host.lobby.code,100);
        waiting.Poll(room.bus,100);room.Poll(1100);
        Check(waiting.Poll(room.bus,2000).remote.has_value(),"waiting guest received offer");
        waiting.svc.path.advertised=guestEp;
        waiting.Poll(room.bus,2100);
        const Endpoint known{guestEp.ip,43000};
        const auto probe=waiting.svc.path.Packet(1,{});
        for(unsigned i=0;i<64;++i){
            const Endpoint from{known.ip,static_cast<std::uint16_t>(known.port+i)};
            host.path.Receive(from,probe,2150,[](Endpoint,join_flow::Span){});
        }
        Check(host.path.routes.size()==64&&room.Poll(2200).remote&&
              !host.path.Find(guestEp),"validated reply waits behind 64 unverified routes");
        if(action==1){
            host.path.ExpireAttempt(92200);
            room.Poll(92200);
            Check(!host.path.Find(guestEp),"expired reply never claims a freed slot");
            continue;
        }
        if(action==2){
            host.path.Bind({},2300,known);host.PairedHost(2300);
            host.EndConnection(false,2400);
            room.Poll(2500);
            Check(!host.path.Find(guestEp),"pair and departure discard blocked reply");
            continue;
        }
        Visitor other(host.lobby.code,3300);
        other.Poll(room.bus,3300);
        const auto reads=room.bus.reads;
        room.Poll(3300);
        Check(room.bus.reads>reads&&other.Poll(room.bus,5000).remote,
              "full route list still polls and answers another request");
        other.svc.path.advertised=known;other.Poll(room.bus,5100);
        Check(room.Poll(5200).remote&&RequireRoute(host.path,known,"known route missing after second reply").probing&&!host.path.Find(guestEp),
              "later reply on an existing route bypasses capacity wait");
        room.Reset(5300);
        const Endpoint freeing{known.ip,43001};
        RequireRoute(host.path,freeing,"slot selected for expiry is missing").until=5400;
        host.path.ExpireAttempt(5400);
        room.Poll(5400);
        const auto* admitted=host.path.Find(guestEp);
        Check(admitted&&admitted->probing&&admitted->start==5400&&host.path.routes.size()==64,
              "freed slot accepts original reply without another paste");
        room.Poll(11000);room.Poll(17000);
        Check(RequireRoute(host.path,guestEp,"admitted route missing after replay").start==5400,"replayed reply never refreshes the accepted route");
    }
    std::puts("PASS full UDP routes keep polling, admit existing and waiting guests once, and fence expiry and pairing");
}

inline void ClipboardChanges(Endpoint hostEp){
    struct Clipboard {
        std::string& text;
        bool Copy(std::string_view value) const {text=value;return true;}
    };
    Room room(hostEp);
    std::string text="unrelated";
    Clipboard clipboard{text};
    auto& state=room.svc.lobby;
    const auto full=room.svc.LocalCode(),shortCode=state.Display(full);
    lobby::CopyIntent automatic;
    state.degraded=true;
    Check(!automatic.Show(state.Display(full),clipboard)&&text=="unrelated","automatic warning preserves clipboard");
    state.degraded=false;
    Check(!automatic.Show(state.Display(full),clipboard)&&text=="unrelated","automatic recovery preserves clipboard");
    lobby::CopyIntent deliberate{true};
    Check(!deliberate.Show({},clipboard)&&deliberate.Show(shortCode,clipboard)&&text==shortCode,"INVITE copies once");
    text="other work";
    Check(!deliberate.Show(full,clipboard)&&!deliberate.Show(shortCode,clipboard)&&text=="other work",
          "outage and recovery on an open dialog cannot recopy");
    deliberate.requested=true;
    Check(deliberate.Show(state.Display(full,true),clipboard)&&text==full,"Ctrl+F copies DH1");
    deliberate.requested=true;
    Check(deliberate.Show(shortCode,clipboard)&&text==shortCode,"Ctrl+F copies short code");
    std::puts("PASS automatic outage and recovery preserve unrelated clipboard text, explicit actions copy once");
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
            std::string line;
            char bytes[3]{};
            while(!stop.stop_requested()&&line.size()<2048){
                const int n=recv(peer,bytes,sizeof(bytes),0);
                if(n==0||(n==SOCKET_ERROR&&WSAGetLastError()!=WSAEWOULDBLOCK))break;
                if(n<0){Sleep(2);continue;}
                line.append(bytes,n);
                if(line.find("\r\n\r\n")==line.npos)continue;
                ++received;
                if(line.starts_with("GET /retry ")){
                    std::string_view response="HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok";
                    while(!stop.stop_requested()&&!response.empty()){
                        const int sent=send(peer,response.data(),(std::min)(3,int(response.size())),0);
                        if(sent==SOCKET_ERROR&&WSAGetLastError()==WSAEWOULDBLOCK){Sleep(2);continue;}
                        if(sent<=0)break;
                        response.remove_prefix(sent);
                    }
                }else{
                    // Keep the connection open until the client cancels.
                    while(!stop.stop_requested()){
                        const int read=recv(peer,bytes,sizeof(bytes),0);
                        if(!read||(read<0&&WSAGetLastError()!=WSAEWOULDBLOCK))break;
                        if(read<0)Sleep(2);
                    }
                }
                break;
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
                  fresh->Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,deadline,[]{return true;}),"retry response headers");
            std::string body;
            do {
                Check(WinHttpReadData(retry.value,fresh->buffer,1,nullptr)&&
                      fresh->Await(WINHTTP_CALLBACK_STATUS_READ_COMPLETE,deadline,[]{return true;})&&
                      body.size()+fresh->length<=2,"bounded retry response");
                body.append(fresh->buffer,fresh->length);
            }while(fresh->length);
            Check(body=="ok","complete retry body");
        }
    }
    lobby::RequestContext stalled;
    Check(!stalled.Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,GetTickCount64()+20,[]{return true;}),
          "overall deadline covers missing headers");
    std::puts("PASS delayed HTTP wait interrupted by cancel, rejoin, pairing and network shutdown");
    std::puts("PASS split loopback request, short writes and one-byte reads return the complete expected body");
}

inline void Run(){
    constexpr Endpoint hostEp{0x08080801,45555},guestEp{0x09090902,45556};
    direct::Service host,guest;
    AdmissionDeadline(hostEp,guestEp);MenuChecks(hostEp);SlowRequest();
    OutageAndReorder(hostEp,guestEp);
    RetireWork(hostEp,guestEp);WriteHealth(hostEp);SlowRoute(hostEp,guestEp);ClipboardChanges(hostEp);
    CrossFeedRetry(hostEp,guestEp);LaunchOrder(hostEp);Capacity(hostEp);RetryClock(hostEp);ReservedSlot();
    RandomSchedules(hostEp,guestEp);
    SlowRetry(hostEp,false);SlowRetry(hostEp,true);
    std::puts("PASS one live offer protects the slow retry from cancelled writes and late polls");
    RequestPriority(hostEp);BatchedRequests(hostEp);IndependentClocks(hostEp);FullRoutes(hostEp,guestEp);
    namespace tr=lobby::trace;
    for(unsigned i=0;i<300;++i)tr::Record({},i,"fixture");
    const auto initial=tr::count;
    tr::enabled=false;tr::Record({},301,"disabled");tr::enabled=true;
    Check(initial==tr::count,"trace override");
    ExchangeCodes(host,guest,hostEp,guestEp,true);
    {
        const auto now=guest.path.started+11000;
        host.Tick(now);guest.Tick(now);
        host.TracePair(guestEp,now);guest.TracePair(hostEp,now);
        std::ostringstream out;tr::Write(out);const auto json=out.str();
        for(auto step:{"invite_created","invite_ready","code_entered","lookup_sent","lookup_received",
                       "lookup_reply","request_decrypted","offer_sent","offer_fetched","offer_decrypted",
                       "address_accepted","reply_sent","reply_fetched","reply_decrypted","punching","paired","post_failed"})
            Check(json.find(step)!=json.npos,"missing short-code trace stage");
        Check(json.find("DH1-")==json.npos&&json.find("DR1-")==json.npos&&
              json.find(join_flow::ShowCode(host.lobby.code))==json.npos&&json.find("disabled")==json.npos&&
              tr::count>tr::events.size()&&json.find("\"overwritten\":0,")==json.npos,"bounded redacted trace");
        Check(json.find("\"side\":\"host\"")!=json.npos&&json.find("\"side\":\"guest\"")!=json.npos,
              "paired trace needs both roles");
        std::puts("PASS r549 bounded short join steps on both peers, failed provider, redaction and override");
    }
    {
        direct::Service isolated;auto menu=std::make_unique<Shared>();
        menu->Apply(menu->flow.EnterAddress(true));
        const auto ticket=menu->flow.Attempt();
        isolated.Lookup(host.lobby.code,ticket,1);
        const auto key=isolated.lobby.generation;
        lobby::Exchange exchange(host.lobby.code);
        Fake corrupt;
        Pump(exchange,corrupt,isolated,*menu,10);
        for(auto& topics:corrupt.topics)for(auto& entry:topics)entry.second+="garbage\n";
        Pump(exchange,corrupt,isolated,*menu,1600);
        Check(lobby::CancelJoin(isolated,*menu),"cancel after rejected envelope");
        std::ostringstream out;tr::Write(out);const auto evidence=out.str();
        Check(evidence.find("\"generation\":"+std::to_string(key)+",\"ticket\":"+std::to_string(ticket)+",")!=evidence.npos&&
              evidence.find("\"step\":\"decrypt\",\"reason\":\"invalid_or_expired_envelope\"")!=evidence.npos&&
              evidence.find("\"step\":\"join\",\"reason\":\"cancelled\"")!=evidence.npos,
              "failed step and reason survive cancellation");
        std::puts("PASS r549 rejected envelope and cancellation retain the short lookup identity");
    }
    const auto job=host.lobby;
    auto session=std::make_unique<Shared>();
    Check(!lobby::Current(job,host,*session,job.deadline),"four-hour expiry");
    host.Clear();
    Check(!lobby::Current(job,host,*session,50000),"cancel fences late results");
    host.Begin(false,{},0,100);host.path.advertised=hostEp;host.lobby.Host(100);
    lobby::Exchange server(host.lobby.code);
    Fake down;down.online[0]=down.online[1]=false;
    Pump(server,down,host,*session,100);
    Check(host.lobby.phase==lobby::Phase::Publishing,"transient outage remains live");
    Pump(server,down,host,*session,host.lobby.publishBy);
    Check(host.lobby.phase==lobby::Phase::Fallback&&host.lobby.Display(host.LocalCode()).starts_with("DH1-"),
          "both services down restores full invite");
    Fake noCache;noCache.cache=false;
    host.lobby.Host(200);
    lobby::Exchange uncached(host.lobby.code);
    Pump(uncached,noCache,host,*session,200);
    Check(host.lobby.phase==lobby::Phase::Publishing&&noCache.posts==2,"both readbacks initially missing");
    const auto pending=host.lobby;
    Pump(uncached,noCache,host,*session,1200);
    Check(noCache.posts==2&&noCache.reads==4,"reread without duplicate post");
    Pump(uncached,noCache,host,*session,pending.publishBy);
    Check(host.lobby.phase==lobby::Phase::Fallback&&host.lobby.notifyHost,"full-code-only notification");
    struct Lagged:Fake {
        bool visible{};
        bool Get(unsigned i,const std::string& topic,std::string& body){
            if(!visible){++reads;return true;}
            return Fake::Get(i,topic,body);
        }
    } delayedFeed;
    host.lobby.Host(20000);
    const auto current=host.lobby;
    lobby::Exchange recovering(current.code);
    Pump(recovering,delayedFeed,host,*session,20000);
    delayedFeed.visible=true;
    Pump(recovering,delayedFeed,host,*session,21000);
    Check(host.lobby.phase==lobby::Phase::Ready&&host.lobby.generation==current.generation&&
          delayedFeed.posts==2,"same beacon recovers");
    host.Revoke();
    Check(!lobby::Current(current,host,*session,21001),"revoke cancels publication");
    host.Begin(false,{},0,21002);host.path.advertised=hostEp;host.lobby.Host(21002);
    lobby::Apply(current,{true},host,*session,21003);
    Check(host.lobby.phase==lobby::Phase::Publishing&&host.lobby.generation!=current.generation,"replacement fenced");
    lobby::State lookup;
    lookup.Lookup(current.code,4,100);
    Check(!lookup.NoOffer(60099)&&lookup.NoOffer(60100)&&
          std::string_view(FailureText(Failure::NoOffer)).find("No offer")!=std::string_view::npos,"explicit no-offer deadline");
    lookup.phase=lobby::Phase::Joining;
    Check(!lookup.NoOffer(60100),"punching keeps separate timeout");
    std::puts("PASS r572 short invitation delayed readback, bounded fallback, revoke and replacement");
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
