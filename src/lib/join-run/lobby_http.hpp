#pragma once
#include "lobby_worker.hpp"
#include <winhttp.h>
#include <ctime>
#pragma comment(lib,"winhttp.lib")

namespace native_join::lobby {
struct InternetHandle {
    HINTERNET value;
    explicit InternetHandle(HINTERNET handle):value(handle){}
    InternetHandle(const InternetHandle&)=delete;
    InternetHandle& operator=(const InternetHandle&)=delete;
    ~InternetHandle(){if(value)WinHttpCloseHandle(value);}
};

class Https {
    InternetHandle client_{WinHttpOpen(L"DirectJoin/1",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,0)};
    std::stop_token stop_;
    State job_;
    bool Active() const {
        if(stop_.stop_requested())return false;
        std::lock_guard guard(shared.mutex);
        return Current(job_,direct::service,shared,GetTickCount64());
    }
    bool Request(unsigned server,const std::string& topic,const std::string& post,std::string* output) {
        static constexpr const wchar_t* hosts[]={L"ntfy.sh",L"ntfy.adminforge.de"};
        if(!client_.value||server>=std::size(hosts)||!Active())return false;
        InternetHandle connection(WinHttpConnect(client_.value,hosts[server],INTERNET_DEFAULT_HTTPS_PORT,0));
        if(!connection.value)return false;
        std::wstring path=L"/";
        path.append(topic.begin(),topic.end());
        if(output)path+=L"/raw?poll=1&since=90s";
        InternetHandle request(WinHttpOpenRequest(connection.value,output?L"GET":L"POST",path.c_str(),
            nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE|WINHTTP_FLAG_REFRESH));
        if(!request.value)return false;
        DWORD disabled=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_AUTHENTICATION;
        if(!WinHttpSetOption(request.value,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled))||
           !WinHttpSetTimeouts(request.value,1500,2000,2000,2500))return false;
        const auto size=static_cast<DWORD>(post.size());
        if(!WinHttpSendRequest(request.value,L"Cache-Control: no-cache\r\n",static_cast<DWORD>(-1),
               size?const_cast<char*>(post.data()):nullptr,size,size,0)||
           !WinHttpReceiveResponse(request.value,nullptr))return false;
        DWORD status{},length=sizeof(status);
        if(!WinHttpQueryHeaders(request.value,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
            nullptr,&status,&length,nullptr)||status!=200)return false;
        if(!output)return true;
        char buffer[2048];
        const auto deadline=GetTickCount64()+4000;
        while(Active()&&GetTickCount64()<deadline){
            DWORD read{};
            if(!WinHttpReadData(request.value,buffer,sizeof(buffer),&read))return false;
            if(!read)return true;
            if(output->size()+read>16384)return false;
            output->append(buffer,read);
        }
        return false;
    }
public:
    explicit Https(std::stop_token stop):stop_(stop){}
    void Start(const State& job){job_=job;}
    bool Get(unsigned server,const std::string& topic,std::string& output){return Request(server,topic,{},&output);}
    bool Post(unsigned server,const std::string& topic,const std::string& body){return Request(server,topic,body,nullptr);}
};

inline void Serve(std::stop_token stop) {
    std::unique_ptr<Exchange> exchange;
    std::unique_ptr<Https> transport;
    std::uint64_t generation{};
    AttemptLimit attempts;
    while(!stop.stop_requested()){
        Sleep(150);
        State job;
        std::string local;
        auto& svc=direct::service;
        bool current{},keepHost{};
        {
            std::lock_guard guard(shared.mutex);
            job=svc.lobby;
            current=Current(job,svc,shared,GetTickCount64());
            if(current)local=svc.LocalCode();
            keepHost=job.phase==Phase::Ready&&generation==job.generation;
        }
        if(!current){
            if(keepHost&&exchange)exchange->Suspend();
            else {exchange.reset();transport.reset();}
            continue;
        }
        Result result;
        try {
            if(!exchange||generation!=job.generation){
                if(!attempts.Allow(GetTickCount64())){
                    std::lock_guard guard(shared.mutex);
                    Apply(job,Result{false,true,{}},svc,shared,GetTickCount64());
                    continue;
                }
                transport=std::make_unique<Https>(stop);
                exchange=std::make_unique<Exchange>(job.code);
                generation=job.generation;
            }
            transport->Start(job);
            result=exchange->Step(*transport,job,local,GetTickCount64(),static_cast<std::uint64_t>(std::time(nullptr)));
        }catch(const std::exception&){result.unavailable=true;}
        std::lock_guard guard(shared.mutex);
        Apply(job,result,svc,shared,GetTickCount64());
    }
}
}
