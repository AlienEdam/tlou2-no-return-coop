#pragma once
#include "../combined/join_handshake.hpp"
#include "internet_join.hpp"

namespace native_join::stun {
using join_flow::Endpoint;
using join_flow::Span;
using Transaction = std::array<std::uint8_t,12>;
inline constexpr std::uint32_t Cookie=0x2112a442;
inline bool Public(Endpoint e) {
    return e.port && internet::Routable(e.ip) && !internet::ProviderShared(e.ip) &&
        (e.ip>>17)!=0x6309 && (e.ip>>8)!=0xc00000 && (e.ip>>8)!=0xc00002 &&
        (e.ip>>8)!=0xc63364 && (e.ip>>8)!=0xcb0071;
}
inline unsigned U16(const std::uint8_t* p) {return (unsigned(p[0])<<8)|p[1];}
inline std::uint32_t U32(const std::uint8_t* p) {return (U16(p)<<16)|U16(p+2);}
inline std::array<std::uint8_t,20> Binding(const Transaction& id) {
    std::array<std::uint8_t,20> wire{0,1,0,0,0x21,0x12,0xa4,0x42};
    std::copy(id.begin(),id.end(),wire.begin()+8);
    return wire;
}
inline bool Marker(Span wire) {return wire.size()>=20 && wire[0]<4 && U32(wire.data()+4)==Cookie;}
inline Endpoint Mapped(Span wire,const Transaction& id) {
    if(!Marker(wire)||U16(wire.data())!=0x0101||U16(wire.data()+2)!=wire.size()-20||
       wire.size()%4||!std::equal(id.begin(),id.end(),wire.begin()+8))return {};
    Endpoint found{};
    for(std::size_t at=20;at<wire.size();){
        const auto type=U16(wire.data()+at),length=U16(wire.data()+at+2);
        at+=4;
        const auto padded=(length+3u)&~3u;
        if(padded>wire.size()-at)return {};
        if(type==0x0020){
            if(length!=8||wire[at+1]!=1||found.port)return {};
            found={U32(wire.data()+at+4)^Cookie,static_cast<std::uint16_t>(U16(wire.data()+at+2)^(Cookie>>16))};
            if(!Public(found))return {};
        }
        at+=padded;
    }
    return found;
}
struct Observation {
    Endpoint server{},mapped{};
    Transaction id{};
    std::uint64_t next{};
    unsigned sent{};
};
struct Discovery {
    std::array<Observation,3> probes{};
    std::uint64_t began{};
    void Begin(const std::array<Endpoint,3>& servers,std::uint64_t now) {
        *this={};began=now;
        for(std::size_t i=0;i<servers.size();++i){
            auto& p=probes[i];p.server=servers[i];p.next=now+(i==2?2000:0);
            join_flow::Random(p.id.data(),p.id.size());
        }
    }
    bool Finished(std::uint64_t now) const {return Count()>=2||now-began>=7500;}
    template<class Send> void Tick(std::uint64_t now,Send send) {
        if(Finished(now))return;
        for(auto& p:probes){
            if(!Public(p.server)||p.mapped.port||p.sent>=4||now<p.next)continue;
            send(p.server,Binding(p.id));
            p.next=now+(500ULL<<p.sent++);
        }
    }
    bool Observe(Endpoint source,Span wire,std::uint64_t now) {
        if(Finished(now))return false;
        for(auto& p:probes){
            if(p.sent&&!p.mapped.port&&p.server==source){
                auto mapped=Mapped(wire,p.id);
                if(mapped.port){p.mapped=mapped;return true;}
            }
        }
        return false;
    }
    Endpoint First() const {for(auto& p:probes)if(p.mapped.port)return p.mapped;return {};}
    unsigned Count() const {
        unsigned count=0;
        for(std::size_t i=0;i<probes.size();++i){
            if(!probes[i].mapped.port)continue;
            bool duplicate=false;
            for(std::size_t j=0;j<i;++j)if(probes[j].mapped.port&&probes[j].server.ip==probes[i].server.ip)duplicate=true;
            if(!duplicate)++count;
        }
        return count;
    }
    bool Consistent() const {
        const auto first=First();
        for(const auto& p:probes)if(p.mapped.port&&p.mapped!=first)return false;
        return first.port!=0;
    }
    // Only a completed cycle can replace an advertised endpoint. A different
    // observer needs corroboration from a second, independent address.
    const Observation* Refresh(Endpoint previous) const {
        if(!Consistent())return nullptr;
        const bool agreement=Count()>=2;
        for(const auto& p:probes)
            if(p.mapped.port&&(agreement||p.server==previous))return &p;
        return nullptr;
    }
    const char* Mapping() const {
        if(Count()<2)return "unknown";
        return Consistent()?"endpoint_independent_observed":"destination_dependent_observed";
    }
    const char* Upstream(std::uint32_t wan) const {
        if((wan>>22)==0x191)return "shared_carrier_range";
        if(internet::ProviderShared(wan))return "private_router_wan";
        if(!wan||!First().port)return "unknown";
        for(auto& p:probes)if(p.mapped.port&&p.mapped.ip!=wan)return "router_stun_ip_mismatch";
        return "router_stun_ip_agree";
    }
};
}
