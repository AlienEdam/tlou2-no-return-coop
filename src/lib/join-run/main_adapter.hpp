#pragma once
#include "internet_ssdp.hpp"
#include <netioapi.h>
#include <tuple>

namespace native_join::internet {
// Ignore the enumeration order and the presence of an advertised gateway.
// Only an installed IPv4 /0 on a live hardware interface is a candidate.
struct Adapter {
    Route route{};
    std::uint32_t index{},routeMetric{},interfaceMetric{};
    bool up{},hardware{},connector{},ethernetOrWifi{},defaultRoute{};
    std::wstring name;
};
inline bool Physical(const Adapter& a) {
    if(!a.up||!a.hardware||!a.connector||!a.ethernetOrWifi||!a.defaultRoute||!a.index||
       !Routable(a.route.address)||!Routable(a.route.gateway))return false;
    auto name=a.name;
    for(auto& c:name)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c-L'A'+L'a');
    for(auto label:{L"vpn",L"virtual",L"hyper-v",L"vethernet",L"tailscale",L"zerotier",L"zero tier",
                    L"wireguard",L"wintun",L"tap-windows",L"tunnel",L"vmware",L"loopback",L"hamachi"})
        if(name.find(label)!=name.npos)return false;
    return true;
}
inline Route MainRoute(const std::vector<Adapter>& list,Route preferred={}){
    const auto rank=[&](const Adapter& a){
        // Preserve COPY JOIN CODE's gateway preference among equal cost defaults.
        // Never substitute a tunnel or a different outbound route for the socket.
        const bool previous=a.route.address==preferred.address&&a.route.gateway==preferred.gateway;
        return std::tuple{std::uint64_t(a.routeMetric)+a.interfaceMetric,!previous,a.index,a.route.gateway,a.route.address};
    };
    const Adapter* best{};
    for(const auto& a:list)if(Physical(a)&&(!best||rank(a)<rank(*best)))best=&a;
    return best?Route{best->route.address,best->route.gateway,best->index}:Route{};
}
inline Route SystemRoute(Route* previous){
    PMIB_IPFORWARD_TABLE2 table{};
    if(GetIpForwardTable2(AF_INET,&table)!=NO_ERROR)return {};
    struct Owner {PMIB_IPFORWARD_TABLE2 p;~Owner(){FreeMibTable(p);}} owner{table};
    std::vector<Adapter> list;
    for(ULONG i=0;i<table->NumEntries;++i){
        const auto& row=table->Table[i];
        if(row.DestinationPrefix.PrefixLength||row.DestinationPrefix.Prefix.Ipv4.sin_addr.s_addr||
           row.Loopback||!row.ValidLifetime||row.NextHop.si_family!=AF_INET)continue;
        MIB_IF_ROW2 link{};link.InterfaceLuid=row.InterfaceLuid;
        MIB_IPINTERFACE_ROW ip{};InitializeIpInterfaceEntry(&ip);ip.Family=AF_INET;ip.InterfaceLuid=row.InterfaceLuid;
        if(GetIfEntry2(&link)!=NO_ERROR||GetIpInterfaceEntry(&ip)!=NO_ERROR||
           !ip.Connected||ip.DisableDefaultRoutes)continue;
        MIB_IPFORWARD_ROW2 path{};
        SOCKADDR_INET source{};
        // Ask the local route table for this gateway's source address. No packet is sent.
        if(GetBestRoute2(nullptr,row.InterfaceIndex,nullptr,&row.NextHop,0,&path,&source)!=NO_ERROR||
           source.si_family!=AF_INET||path.InterfaceIndex!=row.InterfaceIndex)continue;
        MIB_UNICASTIPADDRESS_ROW unicast{};InitializeUnicastIpAddressEntry(&unicast);
        unicast.Address=source;unicast.InterfaceLuid=row.InterfaceLuid;
        if(GetUnicastIpAddressEntry(&unicast)!=NO_ERROR||unicast.SkipAsSource||unicast.DadState!=IpDadStatePreferred)continue;
        const auto& flags=link.InterfaceAndOperStatusFlags;
        list.push_back({{ntohl(source.Ipv4.sin_addr.s_addr),ntohl(row.NextHop.Ipv4.sin_addr.s_addr)},
            row.InterfaceIndex,row.Metric,ip.Metric,link.OperStatus==IfOperStatusUp,
            flags.HardwareInterface!=0&&flags.FilterInterface==0,flags.ConnectorPresent!=0,
            link.Type==IF_TYPE_ETHERNET_CSMACD||link.Type==IF_TYPE_IEEE80211,true,
            std::wstring(link.Alias)+L" "+link.Description});
    }
    if(previous)*previous=LocalRoute();
    return MainRoute(list,previous?*previous:Route{});
}
inline Route MainRoute(){return SystemRoute(nullptr);}
}
