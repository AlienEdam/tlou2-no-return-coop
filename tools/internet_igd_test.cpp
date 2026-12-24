#include "../src/lib/join-run/internet_igd.hpp"
#include "../src/lib/join-run/session_code.hpp"
#include "../src/status_quit.hpp"
#include <cstdio>

namespace {
using namespace native_join::internet;
constexpr unsigned loop=0x7f000001;

// Measure the actual hosted drain signal separately from the worker's eventual join.
// No exit import is armed. Only the loopback simulator receives gateway requests.
int Shutdown(unsigned short port,std::string_view mode){
    namespace q=standalone::status_quit;
    std::atomic<bool> hosting{true},ready{};
    q::waitGateway=&hosting;
    q::drained=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(!q::drained)return 40;
    const bool setup=mode=="cleanup-stop-address";
    int result=0;
    std::jthread network([&]{
        q::Workers workers;
        workers.gateway=std::jthread([&,deadline=&workers.gatewayDeadline](std::stop_token stop){
            Gateway router({loop,loop},loop,port,stop,deadline);
            if(setup){
                if(!router.Discover(router.Lan()))result=41;
                ready=true;
                if(!result&&!router.External())result=42;
                return;
            }
            Mapping map(router,29100,true,true);
            if(!map.Tick(0,true)||map.Get().state!=State::Ready)result=43;
            if(!result&&mode!="cleanup-immediate"){
                for(unsigned p:{29101u,29102u})
                    if(router.Readback(p,p)!=PortCheck::Match)result=44;
            }
            ready=true;
            while(!stop.stop_requested())Sleep(1);
        });
        while(!q::requested.load())Sleep(1);
        workers.StopGateway();
    });
    while(!ready.load())Sleep(1);
    if(setup)Sleep(100);
    const auto start=GetTickCount64();
    q::Drain();
    const auto waited=GetTickCount64()-start;
    const bool signalled=WaitForSingleObject(q::drained,0)==WAIT_OBJECT_0;
    network.join();
    const auto joined=GetTickCount64()-start;
    std::printf("exitWaitMs=%llu workerMs=%llu\n",waited,joined);
    CloseHandle(q::drained);q::drained=nullptr;q::waitGateway=nullptr;
    if(!signalled||waited>q::Workers::GatewayGraceMs+350)return 45;
    if((setup||mode=="cleanup-stall")&&(joined<2000||waited<1100))return 46;
    return result;
}
bool PublicInvite(const Snapshot& snapshot){
    using namespace native_join;
    setup::enabled=true;
    const auto invite=setup::Advertise(loop,29100,snapshot,join_flow::NewCode(),{},31);
    const auto code=invite.Text();
    const auto parsed=setup::Invite::Read(std::wstring(code.begin(),code.end()));
    return parsed&&*parsed==invite&&parsed->MenuExchange()&&parsed->outside.port==29100&&
        parsed->outside.ip==snapshot.routerWan&&parsed->First()==parsed->outside&&setup::Public(parsed->First());
}
}
int main(int argc,char** argv) {
    if(argc!=3)return 2;
    const bool pc3=std::string_view(argv[1])=="internet-igd-pc3";
    const std::string_view mode=argv[1];
    const bool replaced=mode=="manual"||mode=="cancel"||mode=="restored";
    if(!pc3&&!replaced&&!mode.starts_with("cleanup-")&&mode!="internet-igd-loopback")return 2;
    const auto port=std::stoul(argv[2]);if(!port||port>65535)return 2;
    WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))return 3;
    struct Cleanup{~Cleanup(){WSACleanup();}} cleanup;
    using namespace native_join::internet;
    const auto servicePort=static_cast<unsigned short>(port);
    if(mode.starts_with("cleanup-exit")||mode=="cleanup-stall"||mode=="cleanup-immediate"||
       mode=="cleanup-first-exit"||mode=="cleanup-omitted"||mode=="cleanup-stop-address")
        return Shutdown(servicePort,mode);
    Gateway gateway({loop,loop},loop,servicePort);
    if(mode.starts_with("cleanup-")){
        Mapping map(gateway,29100,true,true);
        if(!map.Tick(0,true))return 24;
        if(mode.starts_with("cleanup-lost")||mode=="cleanup-refused"||mode=="cleanup-finite-refused")
            return map.Get().state==State::Refused&&!map.Get().port&&map.Release()?0:25;
        auto pair=map.Get();
        if(pair.state!=State::Ready||pair.port!=29100)return 26;
        pair.gameplay=gateway.Readback(29101,29101);
        pair.control=gateway.Readback(29102,29102);
        if(!pair.CheckedPair()||!PublicInvite(pair))return 27;
        if(mode=="cleanup-lease"||mode=="cleanup-fallback"||mode=="cleanup-mixed"){
            const unsigned seconds=mode=="cleanup-fallback"?3600u:600u;
            if(pair.lease!=seconds||map.Tick(seconds*500-1,true)||!map.Tick(seconds*500,true)||
               map.Get().state!=State::Ready||map.Get().lease!=seconds)return 31;
        }
        if(mode=="cleanup-renew"||mode=="cleanup-first-renew"){
            if(!map.Tick(300000,true)||map.Get().state!=State::Refused)return 28;
        }
        if(mode=="cleanup-lease")return map.Release()?32:0; // Neither exit lookup gets a reply.
        if(mode=="cleanup-stuck"&&map.Release())return 29;
        return map.Release()?0:30;
    }
    if(replaced){
        Mapping map(gateway,29100,true,true);
        if(!map.Tick(0,true)||map.Get().state!=State::Ready||map.Get().port!=29100)return 20;
        for(auto expected:{PortCheck::Match,PortCheck::Missing,PortCheck::Match})
            if(gateway.Readback(29101,29101)!=expected||gateway.Readback(29102,29102)!=PortCheck::Match)return 21;
        if(mode!="cancel"&&(!map.Tick(300000,true)||
           map.Get().state!=(mode=="restored"?State::Ready:State::Refused)))return 22;
        return map.Release()?0:23;
    }
    if(pc3){
        if(!gateway.Discover(gateway.Lan()))return 9;
        for(unsigned external:{28776u,28778u}){
            auto add=[&]{return gateway.Add(external,28772,HostLeaseSeconds)==AddResult::Ok&&
                                gateway.Add(external+1,28773,HostLeaseSeconds)==AddResult::Ok;};
            if(!add())return 10;
            for(unsigned i=0;i<(external==28776?2u:1u);++i){
                Snapshot pair;
                pair.gameplay=gateway.Readback(external,28772);
                pair.control=gateway.Readback(external+1,28773);
                if(!pair.CheckedPair())return 11;
            }
            if(gateway.Add(external,28772,HostLeaseSeconds)!=AddResult::Conflict||
               gateway.Add(external+1,28773,HostLeaseSeconds)!=AddResult::Conflict||
               !gateway.Remove(external)||!gateway.Remove(external+1))return 12;
        }
        if(gateway.Add(28780,28772,HostLeaseSeconds)!=AddResult::Conflict||!gateway.Remove(28780))return 13;
        if(gateway.Add(28781,28772,HostLeaseSeconds)!=AddResult::Conflict||!gateway.Remove(28781))return 14;
        if(gateway.Add(28782,28772,HostLeaseSeconds)!=AddResult::Ok||!gateway.Remove(28782))return 15;
        // Separate ports make the read, renew and cancel decisions independent.
        for(unsigned score=0;score<16;++score){
            const unsigned p=29000+5*score;
            const bool usable=(score&7)==7;
            const auto expected=(score&11)==11?AddResult::Ok:AddResult::Conflict;
            auto add=[&](unsigned ext){return gateway.Add(ext,28772,HostLeaseSeconds);};
            if(add(p)!=AddResult::Ok||gateway.Readback(p,28772)!=(usable?PortCheck::Match:PortCheck::Mismatch)||
               !gateway.Remove(p))return 16;
            if(add(p+1)!=AddResult::Ok||add(p+1)!=expected||!gateway.Remove(p+1))return 17;
            if(add(p+2)!=AddResult::Ok||!gateway.Remove(p+2))return 18;
            if(add(p+3)!=expected||!gateway.Remove(p+3)||!gateway.Remove(p+4))return 19;
        }
        return 0;
    }
    native_join::internet::Mapping map(gateway,28771,true,true);
    if(!map.Tick(1,true))return 4;
    const auto& field=map.Get().field;
    std::uint32_t ip{};std::uint16_t base{};
    const bool ready=native_join::join_code::Decode(std::wstring(field.begin(),field.end()),ip,base)&&ip==0xcb007165&&base==28773;
    using native_join::internet::PortCheck;
    using namespace native_join::join_observation;
    enabled=true;
    Context(5);
    for(auto expected:{PortCheck::Match,PortCheck::Mismatch,PortCheck::Mismatch,PortCheck::Mismatch,
                       PortCheck::Match,PortCheck::Missing,PortCheck::Match,PortCheck::Unknown}){
        if(gateway.Readback(base+2,28773)!=expected)return 6;
    }
    if(gateway.Readback(base+1,28772)!=PortCheck::Match)return 7;
    enabled=false;
    if(gateway.Readback(base+2,28773)!=PortCheck::Match)return 8;
    if(!map.Release())return 5;
    return ready?0:4;
}
