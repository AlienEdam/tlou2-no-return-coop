#pragma once
#include "internet_ssdp.hpp"
#include <charconv>
#include <optional>

namespace native_join::internet::igd {
using Deadline = ULONGLONG;

// Cleanup has one absolute deadline across connect, send and every read.
// Ordinary calls use the socket's connect/send timeout and allow five
// seconds between reads. All waits still poll the worker's stop token.
class Connection {
    SOCKET socket_=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    Deadline end_;
    std::stop_token stop_;
    std::string input_;
    size_t pos_{};
    bool closed_{},complete_{};
    bool Wait(bool write){
        const auto end=end_?end_:(write?ULLONG_MAX:GetTickCount64()+5000);
        while(!stop_.stop_requested()){
            const auto now=GetTickCount64();
            if(now>=end)return false;
            const auto ms=(std::min)(end-now,50ULL);
            timeval wait{0,static_cast<long>(ms*1000)};
            fd_set ready,errors;
            FD_ZERO(&ready);FD_SET(socket_,&ready);errors=ready;
            const int n=select(0,write?nullptr:&ready,write?&ready:nullptr,&errors,&wait);
            if(n)return n>0&&!FD_ISSET(socket_,&errors)&&GetTickCount64()<end&&!stop_.stop_requested();
        }
        return false;
    }
    bool Receive(){
        constexpr size_t limit=128*1024;
        if(input_.size()>=limit||!Wait(false))return false;
        char block[4096];
        const int n=recv(socket_,block,sizeof(block),0);
        closed_=n==0; // Only an orderly EOF can finish a close-delimited body.
        if(n<=0||input_.size()+n>limit)return false;
        input_.append(block,n);
        return true;
    }
    bool Line(std::string_view& line){
        auto at=input_.find("\r\n",pos_);
        while(at==input_.npos){
            if(input_.size()-pos_>8192||!Receive())return false;
            at=input_.find("\r\n",pos_);
        }
        line=std::string_view(input_).substr(pos_,at-pos_);
        pos_=at+2;
        return line.size()<=8192&&line.find_first_of("\r\n\0",0,3)==line.npos;
    }
    static bool Equal(std::string_view a,std::string_view b){
        return a.size()==b.size()&&!_strnicmp(a.data(),b.data(),a.size());
    }
    static bool Count(std::string_view text,unsigned& n,int base){
        const auto end=text.data()+text.size();
        const auto parsed=std::from_chars(text.data(),end,n,base);
        return parsed.ec==std::errc{}&&parsed.ptr==end&&n<=128*1024;
    }
    bool Body(std::string& body){
        bool chunked=false,unambiguous=true;
        std::optional<unsigned> length;
        std::string_view line;
        for(;;){
            if(!Line(line))return false;
            if(line.empty())break;
            const auto colon=line.find(':');
            if(!colon||colon==line.npos||line.substr(0,colon).find_first_of(" \t")!=line.npos)return false;
            const auto key=line.substr(0,colon);
            auto value=line.substr(colon+1);
            while(!value.empty()&&(value.front()==' '||value.front()=='\t'))value.remove_prefix(1);
            while(!value.empty()&&(value.back()==' '||value.back()=='\t'))value.remove_suffix(1);
            if(Equal(key,"Content-Length")){
                unsigned n{};
                if(!Count(value,n,10))return false;
                if(length||chunked)unambiguous=false;
                length=n;
            }else if(Equal(key,"Transfer-Encoding")){
                if(!Equal(value,"chunked"))return false;
                if(length||chunked)unambiguous=false;
                chunked=true;
            }
        }
        // Preserve received bytes separately from proof of framing. A router
        // can supply a usable address before an interrupted end of message.
        if(!chunked){
            while((!length||input_.size()-pos_<*length)&&Receive()){}
            body.assign(input_,pos_,length?*length:std::string::npos);
            return unambiguous&&(length?input_.size()-pos_==*length:closed_);
        }
        for(;;){
            unsigned n{};
            if(!Line(line)||!Count(line.substr(0,line.find(';')),n,16))return false;
            if(!n){
                // The zero chunk alone is insufficient. Require the final
                // empty line too, including when there are trailer fields.
                do {
                    if(!Line(line))return false;
                    if(!line.empty()&&line.find(':')==line.npos)return false;
                }while(!line.empty());
                return unambiguous&&pos_==input_.size();
            }
            while(input_.size()-pos_<n+2&&Receive()){}
            body.append(input_,pos_,n);
            if(input_.size()-pos_<n+2||input_.compare(pos_+n,2,"\r\n"))return false;
            pos_+=n+2;
        }
    }
public:
    Connection(Deadline end,std::stop_token stop):end_(end),stop_(stop){}
    Connection(const Connection&)=delete;
    ~Connection(){if(socket_!=INVALID_SOCKET)closesocket(socket_);}
    bool Complete()const{return complete_;}
    // RouterURL only admits the selected adapter's numeric gateway.
    // Bind to that adapter and never follow redirects or perform DNS.
    int Request(Route route,std::string_view url,const std::string& payload,std::string& body){
        if(socket_==INVALID_SOCKET||!RouterURL(url,route.gateway)||stop_.stop_requested()||(end_&&GetTickCount64()>=end_))return 0;
        url.remove_prefix(7);
        const auto slash=url.find('/');
        const std::string host(url.substr(0,slash));
        const auto colon=host.find(':');
        const auto port=colon==host.npos?80u:std::stoul(host.substr(colon+1));
        sockaddr_in local{},dest{};
        local.sin_family=dest.sin_family=AF_INET;
        local.sin_addr.s_addr=htonl(route.address);
        dest.sin_addr.s_addr=htonl(route.gateway);
        dest.sin_port=htons(static_cast<unsigned short>(port));
        u_long nonblocking=1;
        if(ioctlsocket(socket_,FIONBIO,&nonblocking)||
           bind(socket_,reinterpret_cast<const sockaddr*>(&local),sizeof(local)))return 0;
        if(connect(socket_,reinterpret_cast<const sockaddr*>(&dest),sizeof(dest))){
            if(WSAGetLastError()!=WSAEWOULDBLOCK||!Wait(true))return 0;
            int error{},size=sizeof(error);
            if(getsockopt(socket_,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&size)||error)return 0;
        }
        const auto request=std::string(payload.empty()?"GET ":"POST ")+std::string(url.substr(slash))+
            " HTTP/1.1\r\nHost: "+host+"\r\nConnection: close\r\n"+(payload.empty()?"\r\n":payload);
        for(size_t sent=0;sent<request.size();){
            if(!Wait(true))return 0;
            const int n=send(socket_,request.data()+sent,static_cast<int>(request.size()-sent),0);
            if(n<=0)return 0;
            sent+=n;
        }
        std::string_view status;
        if(!Line(status)||(!status.starts_with("HTTP/1.1 ")&&!status.starts_with("HTTP/1.0 ")))return 0;
        const auto code=status.substr(9,4);
        const int result=code=="200 "?200:code=="500 "?500:0;
        if(!result)return 0;
        complete_=Body(body);
        if(stop_.stop_requested()||(end_&&GetTickCount64()>=end_))return 0;
        return result;
    }
};
}
