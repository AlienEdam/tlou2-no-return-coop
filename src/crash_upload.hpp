// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "crash_archive.hpp"
#include "lib/http_request.hpp"
#include <memory>
#include <optional>
#pragma comment(lib,"winhttp.lib")

namespace standalone::reports {
struct Endpoint {std::wstring host,path;};
inline std::optional<Endpoint> ParseDsn(std::wstring_view text){
    if(!text.starts_with(L"https://"))return {};
    text.remove_prefix(8);
    const auto at=text.find(L'@'),slash=text.find(L'/');
    if(!at||at==text.npos||slash==text.npos||slash<=at+1)return {};
    const auto key=text.substr(0,at),host=text.substr(at+1,slash-at-1),project=text.substr(slash+1);
    if(key.size()>128||key.find_first_not_of(L"0123456789abcdefABCDEF")!=key.npos||
       host.size()>253||host.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789.-")!=host.npos||
       host.starts_with(L'.')||host.find(L"..")!=host.npos||
       !(host==L"sentry.io"||host.ends_with(L".sentry.io"))||
       project.empty()||project.size()>20||project.find_first_not_of(L"0123456789")!=project.npos)return {};
    return Endpoint{std::wstring(host),L"/api/"+std::wstring(project)+L"/minidump/?sentry_key="+std::wstring(key)};
}
inline constexpr char Boundary[]="NoReturnStandalone-90c28b74c7b0";
inline Bytes Multipart(const Incident& r){
    if(!Valid(r))return {};
    const std::string prefix=std::string("--")+Boundary+"\r\nContent-Disposition: form-data; name=\"";
    const auto field=[&](const std::string& name,const std::string& value){return prefix+name+"\"\r\n\r\n"+value+"\r\n";};
    const auto headers=field("sentry[release]",Version(r))+field("sentry[tags][location_hint]",Site(r))+
        field("sentry[tags][event]",r.code?"abnormal-exit":"freeze")+
        field("sentry[tags][exit_code]",std::to_string(r.code))+prefix+
        "upload_file_minidump\"; filename=\"report.dmp\"\r\nContent-Type: application/octet-stream\r\n\r\n";
    auto dump=Mini(r);
    const auto end=std::string("\r\n--")+Boundary+"--\r\n";
    Bytes body(headers.begin(),headers.end());
    body.insert(body.end(),dump.begin(),dump.end());
    body.insert(body.end(),end.begin(),end.end());
    return body;
}
// Opening a request is a single atomic admission against the frame's lease.
// The frame revokes the lease and signals the wait without touching WinHTTP.
struct Startup {
    enum Phase:unsigned {Waiting,Open,Sending,Closed};
    std::atomic<unsigned> phase{Waiting};
    std::atomic<ULONGLONG> tick{};
    static constexpr ULONGLONG FreshMs=250;
    HANDLE cancelled{};
    bool Begin(){
        cancelled=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!cancelled)Stop();
        return cancelled!=nullptr;
    }
    ~Startup(){if(cancelled)CloseHandle(cancelled);}
    void Stop(){
        if(phase.exchange(Closed)!=Closed&&cancelled)SetEvent(cancelled);
    }
    bool Alive(ULONGLONG now=GetTickCount64()){
        const auto state=phase.load();
        if(state==Waiting||state==Closed)return false;
        const auto last=tick.load();
        if(now>=last&&now-last>FreshMs){Stop();return false;}
        return phase.load()!=Closed;
    }
    bool Observe(bool supported,bool menu,bool active,unsigned task,ULONGLONG now=GetTickCount64()){
        if(!supported||!menu||active||task!=3){Stop();return false;}
        unsigned expected=Waiting;
        if(phase.load()!=Waiting&&!Alive(now))return false;
        tick=now;
        phase.compare_exchange_strong(expected,Open);
        return phase.load()!=Closed;
    }
    bool Admit(){
        unsigned expected=Open;
        return Alive()&&phase.compare_exchange_strong(expected,Sending)&&Alive();
    }
    void Release(){unsigned expected=Sending;phase.compare_exchange_strong(expected,Open);}
};
struct Result {DWORD code{};std::uint64_t retrySeconds{};};
inline std::uint64_t RetryDelay(std::wstring_view text){
    std::uint64_t delay{};
    if(text.empty()||text.size()>10)return 0;
    for(auto c:text){
        if(c<L'0'||c>L'9')return 0;
        delay=delay*10+(c-L'0');
    }
    return delay;
}
inline Result Reply(HINTERNET request){
    Result r{standalone_http::Response(request)};
    wchar_t value[128]{};DWORD bytes=sizeof(value);
    if(WinHttpQueryHeaders(request,WINHTTP_QUERY_RETRY_AFTER,nullptr,value,&bytes,nullptr)){
        r.retrySeconds=RetryDelay(value);
        SYSTEMTIME when{};FILETIME ft{};
        if(!r.retrySeconds&&WinHttpTimeToSystemTime(value,&when)&&SystemTimeToFileTime(&when,&ft)){
            const auto due=(std::uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime,now=FileTimeNow();
            if(due>now)r.retrySeconds=(due-now+9999999)/10000000;
        }
    }
    return r;
}
struct Attempt {
    Startup& gate;
    ULONGLONG deadline;
    bool Active()const{return gate.Alive()&&GetTickCount64()<deadline;}
    bool Admit()const{return Active()&&gate.Admit()&&Active();}
    ~Attempt(){gate.Release();}
};
template<class Start=decltype(&WinHttpSendRequest)> struct HttpTransport {
    Start start=&WinHttpSendRequest;
    template<class Ready> Result operator()(const Endpoint& endpoint,const Bytes& body,Attempt& attempt,Ready ready)const{
        using namespace standalone_http;
        if(body.empty()||body.size()>UploadLimit||!attempt.Active())return {};
        InternetHandle session(WinHttpOpen(L"NoReturnStandalone/1",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,WINHTTP_FLAG_ASYNC));
        if(!session.value)return {};
        InternetHandle connection(WinHttpConnect(session.value,endpoint.host.c_str(),INTERNET_DEFAULT_HTTPS_PORT,0));
        if(!connection.value)return {};
        auto data=std::make_shared<RequestContext>();
        data->cancelled=attempt.gate.cancelled;
        data->body.assign(reinterpret_cast<const char*>(body.data()),body.size());
        InternetHandle request(WinHttpOpenRequest(connection.value,L"POST",endpoint.path.c_str(),nullptr,nullptr,
                                                 WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE|WINHTTP_FLAG_REFRESH));
        const std::string_view boundary=Boundary;
        const auto headers=L"Content-Type: multipart/form-data; boundary="+std::wstring(boundary.begin(),boundary.end())+L"\r\n";
        const auto active=[&]{return attempt.Active();};
        if(!Secure(request.value)||!active()||!Send(request.value,data,headers.c_str(),ready,start)||
           !data->Await(WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE,attempt.deadline,active)||
           !WinHttpReceiveResponse(request.value,nullptr)||
           !data->Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,attempt.deadline,active))return {};
        return Reply(request.value);
    }
};
using Transport=HttpTransport<>;
// Persist the reservation before sending. A cancelled attempt, process loss
// or failed final write cannot grant an extra attempt. Keep the ZIP on disk.
struct Pass {
    unsigned tried{};
    ULONGLONG until{};
    template<class Send> void Run(const fs::path& root,const fs::path& ini,std::uint64_t birth,
                                  Startup& gate,Send&& send){
        if(!gate.Alive()||!Enabled(ini)||tried>=5)return;
        auto dsn=ParseDsn(Option(ini,L"CrashUploadDsn"));
        if(!dsn)return;
        const auto files=Reports(root);
        for(size_t i=0;i<(std::min)(files.size(),size_t{5});++i){
            if(!gate.Alive()||tried>=5||(until&&GetTickCount64()>=until))break;
            Claim claim;
            if(!claim.Open(files[i]))continue;
            auto& row=claim.row;
            const auto now=FileTimeNow()/10000000;
            if(!row.pending||row.birth>=birth||row.lastLaunch>=birth||row.attempts>=3||now<row.retryAfter)continue;
            auto body=Multipart(row.incident);
            if(body.empty()||body.size()>UploadLimit||!Enabled(ini)||!gate.Alive())continue;
            const auto tick=GetTickCount64();
            if(!until)until=tick+10000;
            Attempt attempt{gate,(std::min)(until,tick+1800)};
            if(!attempt.Active())break;
            ++tried;
            ++row.attempts;row.lastLaunch=birth;
            row.retryAfter=now+(row.attempts==1?60:300);
            if(row.attempts>=3)row.pending=0;
            if(!claim.Commit())continue;
            Result result{};
            try {
                result=send(*dsn,body,attempt,[&]{return Enabled(ini)&&attempt.Admit();});
            }catch(...){}
            const auto code=result.code;
            const bool transient=!code||code==408||code==425||code==429||code>=500;
            if(!transient)row.pending=0;
            if(result.retrySeconds)row.retryAfter=(std::max)(row.retryAfter,FileTimeNow()/10000000+result.retrySeconds);
            // Success and permanent refusal retire the job in place. There is
            // no retryable file to delete after an acknowledged upload.
            if(!claim.Commit())continue;
        }
    }
};
}
