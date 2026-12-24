#include "../src/lib/join-run/internet_igd.hpp"

int main(int argc,char** argv) {
    if(argc!=3)return 2;
    const bool pc3=std::string_view(argv[1])=="internet-igd-pc3";
    if(!pc3&&std::string_view(argv[1])!="internet-igd-loopback")return 2;
    const auto port=std::stoul(argv[2]);if(!port||port>65535)return 2;
    WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))return 3;
    struct Cleanup{~Cleanup(){WSACleanup();}} cleanup;
    native_join::internet::Gateway gateway({0x7f000001,0x7f000001},0x7f000001,static_cast<unsigned short>(port));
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
