#pragma once
#include "lobby_worker.hpp"
#include "lobby_request.hpp"
#include <chrono>
#include <ctime>

namespace native_join::lobby {
class Https {
    InternetHandle client_{WinHttpOpen(L"DirectJoin/1",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,WINHTTP_FLAG_ASYNC)};
    std::stop_token stop_;
    State job_;
    bool limited_[2]{};
    bool Active() const {
        if(stop_.stop_requested())return false;
        std::lock_guard guard(shared.mutex);
        return Current(job_,direct::service,shared,GetTickCount64());
    }
    bool Request(unsigned server,const std::string& topic,const std::string& post,std::string* output,std::uint64_t until) {
        static constexpr const wchar_t* hosts[]={L"ntfy.sh",L"ntfy.adminforge.de"};
        if(server<std::size(limited_))limited_[server]=false;
        const auto deadline=(std::min)(until,GetTickCount64()+RequestMs);
        const auto active=[this,deadline]{return GetTickCount64()<deadline&&Active()&&GetTickCount64()<deadline;};
        if(!client_.value||server>=std::size(hosts)||!active())return false;
        InternetHandle connection(WinHttpConnect(client_.value,hosts[server],INTERNET_DEFAULT_HTTPS_PORT,0));
        if(!connection.value)return false;
        std::wstring path=L"/";
        path.append(topic.begin(),topic.end());
        if(output)path+=L"/raw?poll=1&since=90s";
        InternetHandle request(WinHttpOpenRequest(connection.value,output?L"GET":L"POST",path.c_str(),
            nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE|WINHTTP_FLAG_REFRESH));
        if(!request.value)return false;
        if(!standalone_http::Secure(request.value))return false;
        auto data=std::make_shared<RequestContext>();
        data->body=post;
        if(!active()||!StartRequest(request.value,data)||
           !data->Await(WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE,deadline,active)||
           !WinHttpReceiveResponse(request.value,nullptr)||
           !data->Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,deadline,active))return false;
        if(const auto status=standalone_http::Response(request.value);status!=200){limited_[server]=status==429;return false;}
        if(!output)return active();
        while(active()){
            if(!WinHttpReadData(request.value,data->buffer,sizeof(data->buffer),nullptr)||
               !data->Await(WINHTTP_CALLBACK_STATUS_READ_COMPLETE,deadline,active))return false;
            if(!data->length)return true;
            if(output->size()+data->length>16384)return false;
            output->append(data->buffer,data->length);
        }
        return false;
    }
public:
    struct Interrupted {};
    std::uint64_t Now() const {return GetTickCount64();}
    bool Limited(unsigned server) const {return limited_[server];} // Of the last request to it.
    explicit Https(std::stop_token stop):stop_(stop){}
    void Start(const State& job){job_=job;}
    bool GetUntil(unsigned server,const std::string& topic,std::string& output,std::uint64_t until){
        const bool ok=Request(server,topic,{},&output,until);
        if(!Active())throw Interrupted{};
        return ok;
    }
    bool PostUntil(unsigned server,const std::string& topic,const std::string& body,std::uint64_t until){
        const bool ok=Request(server,topic,body,nullptr,until);
        if(!Active())throw Interrupted{};
        return ok;
    }
};

inline void Serve(std::stop_token stop) {
    Allowance allowance; // For as long as the game runs, over every invite and join.
    std::unique_ptr<Exchange> exchange;
    std::unique_ptr<Https> transport;
    std::uint64_t generation{};
    AttemptLimit attempts;
    while(!stop.stop_requested()){
        State job;
        std::string local;
        auto& svc=direct::service;
        Work work;
        {
            std::unique_lock guard(shared.mutex);
            // Whichever arrives last, the validated offer or our first
            // observation, wakes this worker. Recheck the whole job below.
            svc.replyWake.wait_for(guard,std::chrono::milliseconds(WorkerIntervalMs),[&]{return svc.replyPending;});
            svc.replyPending=false;
            if(stop.stop_requested())break;
            job=svc.lobby;
            work=Prepare(job,svc,shared,GetTickCount64(),exchange.get(),generation);
            if(work==Work::Run)local=svc.LocalCode();
        }
        if(work!=Work::Run){
            if(work==Work::Discard){exchange.reset();transport.reset();}
            continue;
        }
        Result result;
        try {
            if(!exchange||generation!=job.generation){
                if(!attempts.Allow(GetTickCount64())){
                    trace::Record(job.Trace(),GetTickCount64(),"start","rate_limit");
                    std::lock_guard guard(shared.mutex);
                    Apply(job,Result{false,true,{}},svc,shared,GetTickCount64());
                    continue;
                }
                transport=std::make_unique<Https>(stop);
                exchange=std::make_unique<Exchange>(job.code,job.menuTag,&allowance);
                generation=job.generation;
            }
            transport->Start(job);
            result=exchange->Step(*transport,job,local,GetTickCount64(),static_cast<std::uint64_t>(std::time(nullptr)));
        }catch(const Https::Interrupted&){
            trace::Record(job.Trace(),GetTickCount64(),"http",GetTickCount64()>=job.deadline?"timeout":"interrupted");
            continue;
        }catch(const CryptoError&){trace::Record(job.Trace(),GetTickCount64(),"crypto","failed");result.unavailable=true;}
        catch(const std::exception&){trace::Record(job.Trace(),GetTickCount64(),"worker","exception");result.unavailable=true;}
        std::lock_guard guard(shared.mutex);
        Apply(job,result,svc,shared,GetTickCount64(),exchange.get());
    }
}
}
