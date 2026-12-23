#pragma once
#include "../../trace_text.hpp"
#include <winsock2.h>
#include <windows.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <ostream>
#include <string_view>

// Status-only, fixed storage. Producers never wait, allocate, format or open a file.
// A loss includes an unavailable slot, even if the attempt is already over.
namespace native_join::join_observation {
using Time=std::uint64_t;
enum Route : unsigned { Control, Public, Local, Punch, Stun, Gateway, Menu, Count };
inline constexpr const char* names[]{"control","public","local","punch","stun","gateway","menu"};
inline bool enabled{};
inline thread_local Time attempt{};
inline thread_local unsigned correlation{};
inline void Context(Time ticket,unsigned tag=0){attempt=ticket;correlation=tag;}
inline const char* Class(unsigned ip){
    if(!ip)return "unknown";
    if(ip>>24==127)return "loopback";
    if(ip>>24==10||ip>>20==0xac1||ip>>16==0xc0a8)return "private";
    if(ip>>22==0x191)return "shared";
    if(!(ip>>24)||ip>>24>=224||ip>>16==0xa9fe)return "other";
    return "public";
}
struct Event {
    Time ticket{},at{},utc{};
    const char* event{};
    const char* scope{};
    Route route{};
    unsigned tag{},label{},port{},detail{};
    int result{};
};
// Written under the join mutex into the current setup attempt. These totals
// survive event-ring rollover. A reply counts only a successful socket send.
struct SetupTraffic {
    unsigned stunResponses{},punchAuthenticated{},punchReplies{},punchReplyFailures{},punchVerified{};
    unsigned envelopeAuthenticated{},handshakeAuthenticated{},setupAuthenticated{},setupReplies{},setupReplyFailures{},setupVerified{};
};
struct Counts {Time sent{},failed{},raw{},drops{};};
struct Summary {
    Time ticket{};
    std::array<Counts,Count> routes{};
};
struct Snapshot {
    std::array<Event,1024> rows{};
    std::array<Summary,8> attempts{};
    Time written{},begins{};
    void Write(auto& out,Time busy,Time labels)const{
        const auto lost=written>rows.size()?written-rows.size():0;
        out<<",\"joinTransport\":{\"written\":"<<written<<",\"overwritten\":"<<lost
           <<",\"contentionLoss\":"<<busy<<",\"labelLoss\":"<<labels
           <<",\"summaryLoss\":"<<(begins>attempts.size()?begins-attempts.size():0)
           <<",\"routes\":[";
        bool first=true;
        for(const auto& a:attempts)if(a.ticket)for(unsigned r=0;r<Count;++r){
            const auto& c=a.routes[r];
            if(!c.raw&&!c.sent&&!c.drops&&!c.failed)continue;
            if(!first)out<<',';
            first=false;
            out<<"{\"attempt\":"<<a.ticket<<",\"route\":\""<<names[r]<<"\",\"raw\":"<<c.raw
               <<",\"sends\":"<<c.sent<<",\"errors\":"<<c.failed<<",\"drops\":"<<c.drops<<"}";
        }
        out<<"],\"events\":[";
        for(Time n=lost;n<written;++n){
            const auto& e=rows[n%rows.size()];
            if(n!=lost)out<<',';
            out<<"{\"seq\":"<<n+1<<",\"attempt\":"<<e.ticket<<",\"tag\":"<<e.tag
               <<",\"ms\":"<<e.at<<",\"utcMs\":"<<e.utc<<",\"route\":\""<<names[e.route]
               <<"\",\"event\":\""<<e.event<<"\",\"class\":\""<<e.scope<<"\",\"label\":"<<e.label
               <<",\"port\":"<<e.port<<",\"detail\":"<<e.detail<<",\"result\":"<<e.result<<"}";
        }
        out<<"]}";
    }
};
class Journal {
    std::atomic_flag claimed_{};
    std::atomic<Time> busy_{};
    Snapshot data_{};
    // Process-local equality labels only. This table never enters a snapshot.
    std::array<unsigned,128> addresses_{};
    Time noLabel_{};
    unsigned Label(unsigned ip){
        if(!ip)return 0;
        for(unsigned i=0;i<addresses_.size();++i)if(addresses_[i]==ip||!addresses_[i]){
            addresses_[i]=ip;return i+1;
        }
        ++noLabel_;return 0;
    }
public:
    void Record(Route route,const char* event,unsigned ip,unsigned port,unsigned detail,int result,Time at){
        if(claimed_.test_and_set(std::memory_order_acquire)){++busy_;return;}
        FILETIME ft{};GetSystemTimeAsFileTime(&ft);
        const auto utc=((Time(ft.dwHighDateTime)<<32)|ft.dwLowDateTime)/10000-11644473600000ULL;
        data_.rows[data_.written++%data_.rows.size()]={attempt,at,utc,event,Class(ip),route,
                                                      correlation,Label(ip),port,detail,result};
        if(attempt){
            Summary* slot{};
            for(auto& a:data_.attempts)if(a.ticket==attempt){slot=&a;break;}
            if(!slot){
                slot=&data_.attempts[data_.begins++%data_.attempts.size()];
                *slot={};slot->ticket=attempt;
            }
            auto& c=slot->routes[route];
            const std::string_view type(event);
            if(type=="send"||type=="reply"){++c.sent;if(result)++c.failed;}
            else if(type=="raw")++c.raw;
            else if(type.starts_with("drop_"))++c.drops;
        }
        claimed_.clear(std::memory_order_release);
    }
    void Write(std::ostream& out){
        if(!enabled)return;
        auto snap=std::make_unique<Snapshot>();
        if(claimed_.test_and_set(std::memory_order_acquire)){
            out<<",\"joinTransport\":{\"snapshotBusy\":true,\"contentionLoss\":"<<busy_.load()<<"}";return;
        }
        *snap=data_;
        const auto labels=noLabel_;
        claimed_.clear(std::memory_order_release);
        standalone::TraceText text;
        snap->Write(text,busy_.load(),labels);
        out<<text.text;
    }
};
inline Journal journal;
inline void Note(Route route,const char* event,unsigned ip=0,unsigned port=0,unsigned detail=0,int result=0){
    if(!enabled)return;
    const auto error=WSAGetLastError();
    journal.Record(route,event,ip,port,detail,result,GetTickCount64());
    WSASetLastError(error);
}
template<class Invite> inline void Endpoints(const Invite& invite){
    if(invite.outside.port)Note(Public,"code_endpoint",invite.outside.ip,invite.outside.port+2,invite.outside.port+1);
    if(invite.inside.port)Note(Local,"code_endpoint",invite.inside.ip,invite.inside.port+2,invite.inside.port+1);
    if(invite.observed.port)Note(Punch,"code_endpoint",invite.observed.ip,invite.observed.port);
}
inline void Raw(Route socket,const sockaddr_in& from,int bytes,Time readAt){
    if(!enabled||!attempt)return;
    const int error=WSAGetLastError();
    if(bytes>=0){
        journal.Record(socket,"raw",ntohl(from.sin_addr.s_addr),ntohs(from.sin_port),unsigned(bytes),0,readAt);
        WSASetLastError(error);
        return;
    }
    if(error==WSAEMSGSIZE)Note(socket,"raw",ntohl(from.sin_addr.s_addr),ntohs(from.sin_port),0,error);
    if(error!=WSAEWOULDBLOCK)Note(socket,error==WSAEMSGSIZE?"drop_size":"receive_error",0,0,0,error);
}
inline void Drop(Route route,const char* reason,unsigned ip=0,unsigned port=0,unsigned detail=0){
    if(attempt)Note(route,reason,ip,port,detail);
}
}
