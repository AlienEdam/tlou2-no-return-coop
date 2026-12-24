#include "../src/lib/join-run/internet_igd.hpp"
#include <thread>

int main(int argc,char** argv) {
    if(argc!=3)return 2;
    const bool pc3=std::string_view(argv[1])=="internet-igd-pc3";
    const std::string_view mode=argv[1];
    const bool replaced=mode=="manual"||mode=="cancel"||mode=="restored";
    if(!pc3&&!replaced&&!mode.starts_with("cleanup-")&&mode!="internet-igd-loopback")return 2;
    const auto port=std::stoul(argv[2]);if(!port||port>65535)return 2;
    WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))return 3;
    struct Cleanup{~Cleanup(){WSACleanup();}} cleanup;
    std::stop_source worker;
    native_join::internet::Gateway gateway({0x7f000001,0x7f000001},0x7f000001,static_cast<unsigned short>(port),worker.get_token());
    if(mode.starts_with("cleanup-")){
        using namespace native_join::internet;
        if(mode=="cleanup-stop-address"){
            if(!gateway.Discover(gateway.Lan()))return 32;
            std::jthread stop([&]{Sleep(500);worker.request_stop();});
            const auto start=GetTickCount64();
            const auto address=gateway.External();
            return !address&&worker.stop_requested()&&GetTickCount64()-start<1200?0:33;
        }
        Mapping map(gateway,29100,true,true);
        if(!map.Tick(0,true))return 24;
        if(mode.starts_with("cleanup-lost")||mode=="cleanup-refused"||mode=="cleanup-finite-refused"){
            // The simulator checks rollback even if the Add was applied.
            return map.Get().state==State::Refused&&!map.Get().port&&map.Release()?0:25;
        }
        if(map.Get().state!=State::Ready||map.Get().port!=29100)return 26;
        if(mode!="cleanup-immediate"){
            for(unsigned p:{29101u,29102u})
                if(gateway.Readback(p,p)!=PortCheck::Match)return 27;
        }
        if(mode.starts_with("cleanup-route-")){
            // Same listener throughout. A partial poll must neither lose
            // our lease nor let a partial recheck authorize a write.
            if(gateway.Readback(29102,29102)!=PortCheck::Match)return 34;
            if(gateway.Add(29102,29102,LeaseSeconds)!=AddResult::Refused)return 35;
            if(gateway.Remove(29102))return 36;
            // The simulator resumes complete replies for normal release.
        }
        if(mode=="cleanup-lease"){
            if(map.Get().lease!=600||map.Tick(299999,true)||!map.Tick(300000,true)||
               map.Get().state!=State::Ready||map.Get().lease!=600)return 31;
        }
        if(mode.starts_with("cleanup-exit")||mode=="cleanup-immediate"||mode=="cleanup-lease"){
            worker.request_stop();
            return 0; // Exercise the worker's destructor path while stopped.
        }
        if(mode=="cleanup-renew"&&(!map.Tick(RenewMs,true)||map.Get().state!=State::Ready))return 28;
        if(mode=="cleanup-stuck"&&map.Release())return 29;
        return map.Release()?0:30;
    }
    if(replaced){
        using namespace native_join::internet;
        Mapping map(gateway,29100,true,true);
        if(!map.Tick(0,true)||map.Get().state!=State::Ready||map.Get().port!=29100)return 20;
        // The first periodic check loses the gameplay port. The control
        // lease remains ours throughout the replacement and cancellation.
        for(auto expected:{PortCheck::Match,PortCheck::Missing,PortCheck::Match})
            if(gateway.Readback(29101,29101)!=expected||gateway.Readback(29102,29102)!=PortCheck::Match)return 21;
        if(mode!="cancel"&&(!map.Tick(RenewMs,true)||map.Get().state!=State::Ready))return 22;
        if(!map.Release())return 23;
        return 0;
    }
    if(pc3){
        using namespace native_join::internet;
        if(!gateway.Discover(gateway.Lan()))return 9;
        for(unsigned external:{28776u,28778u}){
            auto add=[&]{return gateway.Add(external,28772,LeaseSeconds)==AddResult::Ok&&
                                gateway.Add(external+1,28773,LeaseSeconds)==AddResult::Ok;};
            if(!add())return 10;
            for(unsigned i=0;i<(external==28776?2u:1u);++i){
                Snapshot pair;
                pair.gameplay=gateway.Readback(external,28772);
                pair.control=gateway.Readback(external+1,28773);
                if(!pair.CheckedPair())return 11;
            }
            if(!add()||!gateway.Remove(external)||!gateway.Remove(external+1))return 12;
        }
        if(gateway.Add(28780,28772,LeaseSeconds)!=AddResult::Conflict||!gateway.Remove(28780))return 13;
        if(gateway.Add(28781,28772,LeaseSeconds)!=AddResult::Ok||!gateway.Remove(28781))return 14;
        if(gateway.Add(28782,28772,LeaseSeconds)!=AddResult::Ok||!gateway.Remove(28782))return 15;
        // Separate ports make the read, renew and cancel decisions independent.
        for(unsigned score=0;score<16;++score){
            const unsigned p=29000+5*score;
            const bool usable=(score&7)==7;
            const auto expected=usable?AddResult::Ok:AddResult::Conflict;
            auto add=[&](unsigned ext){return gateway.Add(ext,28772,LeaseSeconds);};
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
