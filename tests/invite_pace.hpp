#pragma once
#include "host_punch.hpp"
#include <algorithm>
#include <random>

// A waiting HOST against invite servers that count requests as the real ones do:
// sixty per address, then one more every five seconds. Host and guest run the real
// exchange, each on its own clock, over requests that take as long as real ones.
namespace invite_pace {
using namespace native_join;
namespace rv=rendezvous_tests;
namespace net=direct_internet_tests;
using r258_public_join_tests::Check;
using Time=std::uint64_t;
struct Servers {
    rv::Fake feeds;
    struct Allowance {double left=60;Time at{};};
    std::map<std::pair<unsigned,unsigned>,Allowance> used; // address, server
    unsigned refused{},asked{};
    bool Admit(unsigned address,unsigned i,Time now){
        auto& a=used[{address,i}];
        if(now>a.at){a.left=(std::min)(60.,a.left+double(now-a.at)/5000);a.at=now;}
        ++asked;
        if(a.left<1){++refused;return false;}
        a.left-=1;return true;
    }
};
struct Line { // One PC's connection to the servers.
    Servers& servers;unsigned address;std::mt19937& random;
    Time now{},slow{};
    bool limited[2]{},up[2]{true,true},refusesAtOnce{}; // Otherwise a server that is down times out.
    Time Now()const{return now;}
    bool Limited(unsigned i)const{return limited[i];}
    bool Ask(unsigned i,Time until){
        limited[i]=false;
        const Time end=now+120+random()%300+slow;
        if(!up[i]&&refusesAtOnce&&end<until){now=end;return false;}
        if(!up[i]||end>=until){now=(std::max)(now,until);return false;}
        now=end;
        if(servers.Admit(address,i,now))return true;
        limited[i]=true;return false;
    }
    bool PostUntil(unsigned i,const std::string& topic,const std::string& body,Time until){return Ask(i,until)&&servers.feeds.Post(i,topic,body);}
    bool GetUntil(unsigned i,const std::string& topic,std::string& body,Time until){return Ask(i,until)&&servers.feeds.Get(i,topic,body);}
};
struct Side {
    std::unique_ptr<Shared> menu=std::make_unique<Shared>();
    direct::Service svc;
    std::unique_ptr<lobby::Exchange> exchange;
    Line line;
    Time due{};
    lobby::Allowance* allowance;
    Side(Servers& s,unsigned address,std::mt19937& random,lobby::Allowance& a):line{s,address,random},allowance(&a){}
    lobby::Result Step(){
        line.now=due;
        if(!exchange)exchange=std::make_unique<lobby::Exchange>(svc.lobby.code,svc.lobby.menuTag,allowance);
        const auto r=rv::Pump(*exchange,line,svc,*menu,due);
        due=line.now+(svc.replyPending?0:lobby::WorkerIntervalMs);svc.replyPending=false;
        return r;
    }
    bool Live()const{return lobby::Current(svc.lobby,svc,*menu,due);}
};
struct Case {
    Time arrives{};        // How long HOST has waited when the guest presses JOIN.
    bool sameHouse{},again{}; // One address for both; an earlier HOST just before this one.
    int down=-1;Time slow{};
    bool drained{}; // Something else behind the same address has used everything up.
    int guestDown=-1; // Only the guest cannot reach this one.
    bool atOnce{}; // The host's failing server answers with an error instead of not at all.
    int back=-1; // The host could not reach this one until the guest pressed JOIN.
};
struct Outcome {bool joined{},warned{};Time took{};unsigned refused{};};
inline Outcome Play(const Case& c,unsigned seed){
    std::mt19937 random(seed);
    Servers servers;
    Outcome out;
    Time begin=100;
    std::unique_ptr<Side> host;
    lobby::Allowance hosts,guests; // One for each running game.
    const auto open=[&]{
        host=std::make_unique<Side>(servers,1,random,hosts);
        auto& m=*host->menu;m.ready=m.menuHooks=true;
        Check(m.BeginHosting(),"HOST");
        auto& s=m.preRun;
        const auto listen=[&](Time at){Check(s.Poll(at,{},false,[](auto,const auto&){})==Failure::None,"listeners");};
        listen(begin);BeginMenuDirect(s,host->svc,begin);listen(begin+10);
        host->svc.path.advertised=net::hostEp;host->due=begin+10;host->line.slow=c.slow;
        if(c.down>=0)host->line.up[c.down]=false;
        host->line.refusesAtOnce=c.atOnce;
        if(c.back>=0)host->line.up[c.back]=false;
    };
    open();
    if(c.drained)for(unsigned i:{0u,1u})servers.used[{1,i}]={0,begin};
    const auto wait=[&](Time until){while(host->due<until){host->Step();out.warned|=host->svc.lobby.MenuUnavailable();}};
    if(c.again){wait(begin+100000);begin=host->due+1000;open();}
    const Time join=begin+c.arrives+random()%3000;
    wait(join);
    if(c.back>=0)host->line.up[c.back]=true;
    Side guest(servers,c.sameHouse?1:2,random,guests);
    auto& m=*guest.menu;m.ready=m.menuHooks=true;
    auto& s=host->menu->preRun;
    const setup::Invite invite{host_punch_tests::outside,host_punch_tests::lan,s.code,false,net::hostEp,s.tag};
    m.Apply(m.flow.EnterAddress(true));
    Check(m.BeginJoining(m.flow.Attempt(),invite,join),"JOIN");
    BeginMenuDirect(m.preRun,guest.svc,join);
    guest.svc.path.advertised=net::guestEp;guest.due=join+setup::RetryMs+50;guest.line.slow=c.slow;
    if(c.down>=0)guest.line.up[c.down]=false;
    if(c.guestDown>=0)guest.line.up[c.guestDown]=false;
    const Time end=m.preRun.InviteDeadline();
    while(host->due<end){
        const bool guestTurn=guest.due<=host->due&&guest.due<end&&guest.Live();
        if(guestTurn){guest.Step();continue;}
        const auto r=host->Step();
        out.warned|=host->svc.lobby.MenuUnavailable();
        if(r.remote){out.joined=true;out.took=host->line.now-join;break;}
    }
    out.refused=servers.refused;
    return out;
}
struct Total {unsigned joined{},runs{},warned{},refused{};Time half{},most{};};
inline Total Many(const char* name,Case c,std::initializer_list<unsigned> minutes10,unsigned seeds=12){
    Total t;std::vector<Time> took;
    for(auto at:minutes10)for(unsigned seed=0;seed<seeds;++seed){
        c.arrives=at*6000ull;
        const auto o=Play(c,seed*977+at);
        ++t.runs;t.warned+=o.warned;t.refused+=o.refused;
        if(o.joined){++t.joined;took.push_back(o.took);}
    }
    std::sort(took.begin(),took.end());
    if(!took.empty()){t.half=took[took.size()/2];t.most=took.back();}
    std::printf("Invite pace %-34s joined %3u/%-3u half %5llu most %5llu ms, refused %5u, warned %3u\n",name,t.joined,t.runs,
        static_cast<unsigned long long>(t.half),static_cast<unsigned long long>(t.most),t.refused,t.warned);
    return t;
}
// Both servers go away for a while: say so after a few failures, not after one, and recover.
inline void Outage(){
    std::mt19937 random(5);Servers servers;lobby::Allowance hosts;
    Side host(servers,1,random,hosts);
    auto& m=*host.menu;m.ready=m.menuHooks=true;Check(m.BeginHosting(),"HOST");
    Check(m.preRun.Poll(100,{},false,[](auto,const auto&){})==Failure::None,"listeners");
    BeginMenuDirect(m.preRun,host.svc,100);host.svc.path.advertised=net::hostEp;host.due=200;
    const auto until=[&](Time at){while(host.due<at)host.Step();};
    until(20000);Check(!host.svc.lobby.MenuUnavailable(),"both servers work");
    host.line.up[0]=host.line.up[1]=false;const auto from=host.due;
    host.Step();while(host.due<from+3000)host.Step();
    Check(!host.svc.lobby.MenuUnavailable(),"one failed round is not an outage");
    until(from+20000);Check(host.svc.lobby.MenuUnavailable(),"a real outage is shown");
    until(from+60000);
    host.line.up[1]=true;const auto back=host.due;
    until(back+13000);Check(!host.svc.lobby.MenuUnavailable(),"cleared soon after one server is back");
}
// A guest cancels and presses JOIN again while the host is still posting its first
// offer. The readback of that offer already holds the new request.
inline void PressedAgain(){
    std::mt19937 random(7);Servers servers;lobby::Allowance hosts;
    Side host(servers,1,random,hosts);
    auto& m=*host.menu;m.ready=m.menuHooks=true;Check(m.BeginHosting(),"HOST");
    Check(m.preRun.Poll(100,{},false,[](auto,const auto&){})==Failure::None,"listeners");
    BeginMenuDirect(m.preRun,host.svc,100);host.svc.path.advertised=net::hostEp;host.due=200;
    lobby::Cipher guest(host.svc.lobby.code,host.svc.lobby.menuTag);
    const auto first=guest.Seal(lobby::GuestRequest(),100000),second=guest.Seal(lobby::GuestRequest(),100000);
    servers.feeds.topics[1][guest.topic]=first+"\n";
    struct Late {
        Line& line;const std::string& request;unsigned posts{};
        Time Now()const{return line.now;}
        bool Limited(unsigned i)const{return line.Limited(i);}
        bool GetUntil(unsigned i,const std::string& t,std::string& b,Time until){return line.GetUntil(i,t,b,until);}
        bool PostUntil(unsigned i,const std::string& t,const std::string& b,Time until){
            if(!posts++)line.servers.feeds.topics[i][t]+=request+"\n";
            return line.PostUntil(i,t,b,until);
        }
    } late{host.line,second};
    lobby::Exchange exchange(host.svc.lobby.code,host.svc.lobby.menuTag,&hosts);
    const auto seen=[]{unsigned n{};for(const auto& e:lobby::trace::events)n+=e.step&&!std::strcmp(e.step,"lookup_received")&&!std::strcmp(e.reason,"ok");return n;};
    lobby::trace::events={};lobby::trace::count=0;
    host.line.now=200;rv::Pump(exchange,late,host.svc,m,200);
    Check(late.posts&&seen()==2,"the new request is found with the old offer");
    lobby::trace::events={};lobby::trace::count=0;
}
inline void Run(){
    const bool enabled=std::exchange(setup::enabled,true),allowed=std::exchange(setup::internetAllowed,true);
    const auto ticket=setup::requested.load();
    // Each game has its own count. The code lasts ten minutes and has to work until its end.
    const auto all=[](const Total& t,Time half,Time most){
        Check(t.joined==t.runs&&!t.refused&&!t.warned,"every guest joins, no request refused, no false warning");
        Check(t.half<=half&&t.most<=most,"joining stays as fast as before the servers were spared");
    };
    all(Many("in the first two minutes",{},{0,1,5,10,15},5),3400,4300);
    all(Many("after 3 to 9.5 minutes",{},{30,50,70,95},4),4000,7000);
    all(Many("HOST pressed again",{0,false,true},{0,15},3),3700,5000);
    all(Many("only ntfy.sh works",{0,false,false,1},{0,5,30,90},3),6000,9900);
    all(Many("only the second server works",{0,false,false,0},{0,5,30,90},3),6000,9900);
    all(Many("slow connection",{0,false,false,-1,500},{0,5,90},3),7500,9900);
    for(int i:{0,1}){
        all(Many(i?"guest reaches only ntfy.sh":"guest reaches only the second",{0,false,false,-1,0,false,i},{0,1,5,30,90},3),6500,9900);
        all(Many("its only server was just down",{0,false,false,-1,500,false,1-i,false,i},{1,2,5,30,90},3),9900,13000);
        Case slow{0,false,false,i,850};slow.atOnce=true;
        all(Many("very slow, one server for both",slow,{12,16,18,20},4),10000,10800); // 11 s when the failing one delays the answer.
    }
    const auto empty=Many("allowance used up by others",{0,false,false,-1,0,true},{15,40,90},4);
    Check(empty.joined==empty.runs,"a shared address that ran out recovers while the HOST waits");
    Outage();
    PressedAgain();
    setup::requested=ticket;setup::internetAllowed=allowed;setup::enabled=enabled;
    std::puts("PASS r840 a HOST can wait ten minutes without using up the invite servers, joins as fast as before, outages shown late and cleared");
}
}
