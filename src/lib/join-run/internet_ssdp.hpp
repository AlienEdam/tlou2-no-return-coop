#pragma once
#include "internet_join.hpp"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <algorithm>
#include <climits>
#include <cstring>
#include <stop_token>
#include <string_view>
#include <vector>

namespace native_join::internet {
struct Route {
    std::uint32_t address{}, gateway{}, index{};
    bool operator==(const Route&)const=default;
};
inline Route LocalRoute() {
    ULONG size = 16384;
    std::vector<unsigned char> bytes(size);
    constexpr ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_MULTICAST |
                            GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_DNS_SERVER;
    auto* adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(bytes.data());
    auto error = GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &size);
    if (error == ERROR_BUFFER_OVERFLOW) {
        bytes.resize(size); adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(bytes.data());
        error = GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &size);
    }
    if (error != NO_ERROR) return {};
    Route best{};
    unsigned bestRank = UINT_MAX, bestMetric = UINT_MAX;
    for (auto* a = adapters; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        std::uint32_t gateway{};
        for (auto* entry = a->FirstGatewayAddress; entry; entry = entry->Next) {
            if (!entry->Address.lpSockaddr || entry->Address.lpSockaddr->sa_family != AF_INET) continue;
            gateway = ntohl(reinterpret_cast<sockaddr_in*>(entry->Address.lpSockaddr)->sin_addr.s_addr);
            if (gateway) break;
        }
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            if (!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family != AF_INET) continue;
            const auto ip = ntohl(reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr)->sin_addr.s_addr);
            if (!Routable(ip)) continue;
            const bool physical = a->IfType == IF_TYPE_ETHERNET_CSMACD || a->IfType == IF_TYPE_IEEE80211;
            const unsigned rank = (gateway ? 0u : 4u) + (physical ? 0u : 2u) + ((ip >> 22) == 0x191 ? 1u : 0u);
            if (rank < bestRank || (rank == bestRank && a->Ipv4Metric < bestMetric)) {
                best = {ip, gateway}; bestRank = rank; bestMetric = a->Ipv4Metric;
            }
        }
    }
    return best;
}
inline std::string Dotted(std::uint32_t ip) {
    in_addr a{}; a.s_addr = htonl(ip);
    char text[INET_ADDRSTRLEN]{};
    return InetNtopA(AF_INET, &a, text, sizeof(text)) ? text : "";
}
inline bool RouterURL(std::string_view url, std::uint32_t gateway) {
    if (!url.starts_with("http://") || url.size() > 1024 || url.find_first_of(" \t\r\n\\@#") != url.npos) return false;
    url.remove_prefix(7);
    const auto end = url.find('/');
    if (end == url.npos) return false;
    const auto authority = url.substr(0, end);
    const auto colon = authority.find(':');
    if (colon != authority.npos) {
        const auto digits = authority.substr(colon + 1);
        if (digits.empty() || digits.size() > 5 || digits.find_first_not_of("0123456789") != digits.npos) return false;
        unsigned port{}; for (char ch : digits) port = port * 10 + (ch - '0');
        if (!port || port > 65535) return false;
    }
    return gateway && authority.substr(0, colon) == Dotted(gateway);
}
inline std::string Location(std::string_view reply, std::uint32_t gateway) {
    auto pos = reply.find("\r\n");
    if (pos == reply.npos || !reply.substr(0,pos).starts_with("HTTP/1.1 200 ")) return {};
    for (reply.remove_prefix(pos+2); (pos = reply.find("\r\n")) != reply.npos; reply.remove_prefix(pos+2)) {
        const auto line = reply.substr(0,pos);
        if (line.empty()) break;
        if (line.size() < 9 || _strnicmp(line.data(), "location:", 9)) continue;
        auto value = line.substr(9);
        const auto first = value.find_first_not_of(" \t");
        if (first == value.npos) return {};
        value = value.substr(first, value.find_last_not_of(" \t") - first + 1);
        return RouterURL(value, gateway) ? std::string(value) : std::string{};
    }
    return {};
}
// Select to one absolute deadline. Unrelated SSDP traffic never extends discovery.
// Production accepts only the selected adapter's gateway and numeric HTTP control URLs on it.
inline std::string DiscoverURL(Route route, std::uint32_t target, unsigned short port, std::stop_token stop) {
    if (!route.address || !route.gateway) return {};
    struct Socket { SOCKET s = socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP); ~Socket(){if(s!=INVALID_SOCKET) closesocket(s);} } socketOwner;
    const auto s = socketOwner.s;
    if (s == INVALID_SOCKET) return {};
    sockaddr_in local{}; local.sin_family=AF_INET; local.sin_addr.s_addr=htonl(route.address);
    if (bind(s,reinterpret_cast<const sockaddr*>(&local),sizeof(local))) return {};
    if (setsockopt(s,IPPROTO_IP,IP_MULTICAST_IF,reinterpret_cast<const char*>(&local.sin_addr),sizeof(local.sin_addr))) return {};
    sockaddr_in dest{}; dest.sin_family=AF_INET; dest.sin_addr.s_addr=htonl(target); dest.sin_port=htons(port);
    const std::string query = "M-SEARCH * HTTP/1.1\r\nHOST: " + Dotted(target) + ":" + std::to_string(port) +
        "\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n";
    if (sendto(s,query.data(),static_cast<int>(query.size()),0,reinterpret_cast<const sockaddr*>(&dest),sizeof(dest)) == SOCKET_ERROR) return {};
    const auto end = GetTickCount64() + 2000;
    while (!stop.stop_requested()) {
        const auto now = GetTickCount64();
        if (now >= end) break;
        timeval wait{0, static_cast<long>((std::min)(end-now,100ULL)*1000)};
        fd_set sockets; FD_ZERO(&sockets); FD_SET(s,&sockets);
        const int ready = select(0,&sockets,nullptr,nullptr,&wait);
        if (ready < 0) break;
        if (!ready) continue;
        std::array<char,2048> bytes{}; sockaddr_in from{}; int length=sizeof(from);
        const int n=recvfrom(s,bytes.data(),static_cast<int>(bytes.size()),0,reinterpret_cast<sockaddr*>(&from),&length);
        if (n <= 0 || length != sizeof(from) || from.sin_family != AF_INET || ntohl(from.sin_addr.s_addr)!=route.gateway) continue;
        auto url=Location({bytes.data(),static_cast<std::size_t>(n)},route.gateway);
        if (!url.empty()) return url;
    }
    return {};
}
}
