#pragma once
#include "stun.hpp"
#include <ws2tcpip.h>

namespace native_join::direct {
// Runs only on the resolver worker. The overlapped structure and result list must
// outlive completion, including completion of a cancelled lookup.
inline join_flow::Endpoint ResolveStunServer(const wchar_t* name,std::uint16_t port,std::stop_token stop) {
    if(stop.stop_requested())return {};
    OVERLAPPED query{};
    query.hEvent=WSACreateEvent();
    if(query.hEvent==WSA_INVALID_EVENT)return {};
    ADDRINFOEXW hints{};
    hints.ai_family=AF_INET;hints.ai_socktype=SOCK_DGRAM;hints.ai_protocol=IPPROTO_UDP;
    ADDRINFOEXW* records{};
    HANDLE cancellation{};
    int error=GetAddrInfoExW(name,nullptr,NS_DNS,nullptr,&hints,&records,nullptr,&query,nullptr,&cancellation);
    if(error==WSA_IO_PENDING){
        const auto deadline=GetTickCount64()+2000;
        DWORD wait{};
        do {
            wait=WaitForSingleObject(query.hEvent,100);
        } while(wait==WAIT_TIMEOUT&&!stop.stop_requested()&&GetTickCount64()<deadline);
        if(wait!=WAIT_OBJECT_0){
            GetAddrInfoExCancel(&cancellation);
            WaitForSingleObject(query.hEvent,INFINITE);
        }
        error=GetAddrInfoExOverlappedResult(&query);
    }
    join_flow::Endpoint result{};
    if(!error&&!stop.stop_requested()){
        for(auto* r=records;r;r=r->ai_next){
            if(r->ai_family!=AF_INET||!r->ai_addr||r->ai_addrlen<sizeof(sockaddr_in))continue;
            const join_flow::Endpoint ep{ntohl(reinterpret_cast<const sockaddr_in*>(r->ai_addr)->sin_addr.s_addr),port};
            if(stun::Public(ep)){result=ep;break;}
        }
    }
    if(records)FreeAddrInfoExW(records);
    WSACloseEvent(query.hEvent);
    return result;
}
}
