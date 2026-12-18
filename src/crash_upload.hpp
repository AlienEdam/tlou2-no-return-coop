// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "crash_archive.hpp"
#include "lib/http_request.hpp"
#include <memory>
#include <optional>
#include <thread>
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
    if(r.format==ApplicationError||!Valid(r))return {};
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
// The helper is the sole transport owner. Its read-only mapping contains
// neither a DSN nor request handles. A dead parent also ends the window.
inline constexpr size_t PostLimit=32*1024;
inline constexpr ULONGLONG RequestMs=1800,PollMs=5;
struct UploadWindow {
    const Capture& channel;
    HANDLE parent;
    std::stop_token stop;
    bool Running()const{
        return !stop.stop_requested()&&WaitForSingleObject(parent,0)==WAIT_TIMEOUT;
    }
    bool Alive()const{
        return Running()&&channel.allowed.load()&&channel.WindowOpen(GetTickCount64());
    }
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
    const UploadWindow& gate;
    ULONGLONG deadline;
    bool Active()const{return gate.Alive()&&GetTickCount64()<deadline;}
};
template<class Start=decltype(&WinHttpSendRequest)> struct HttpTransport {
    Start start=&WinHttpSendRequest;
    decltype(&WinHttpCloseHandle) close=&WinHttpCloseHandle;
    template<class Ready> Result operator()(const Endpoint& endpoint,const Bytes& body,Attempt& attempt,Ready ready)const{
        using namespace standalone_http;
        if(body.empty()||body.size()>PostLimit||!attempt.Active())return {};
        InternetHandle session(WinHttpOpen(L"NoReturnStandalone/1",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,WINHTTP_FLAG_ASYNC));
        if(!session.value||!attempt.Active())return {};
        InternetHandle connection(WinHttpConnect(session.value,endpoint.host.c_str(),INTERNET_DEFAULT_HTTPS_PORT,0));
        if(!connection.value||!attempt.Active())return {};
        auto data=std::make_shared<RequestContext>();
        data->body.assign(reinterpret_cast<const char*>(body.data()),body.size());
        InternetHandle request(WinHttpOpenRequest(connection.value,L"POST",endpoint.path.c_str(),nullptr,nullptr,
                                                 WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE|WINHTTP_FLAG_REFRESH),close);
        const std::string_view boundary=Boundary;
        const auto headers=L"Content-Type: multipart/form-data; boundary="+std::wstring(boundary.begin(),boundary.end())+L"\r\n";
        const auto active=[&]{return attempt.Active();};
        // Only this thread calls or closes these handles. On cancellation
        // unwind immediately, including when a native start returns late.
        if(!Secure(request.value)||!WinHttpSetTimeouts(request.value,750,750,750,750)||
           !active()||!Prepare(request.value,data)||!ready()||!active()||
           !BeginSend(request.value,data,headers.c_str(),start)||
           !data->Await(WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE,attempt.deadline,active,PollMs)||
           !active()||!WinHttpReceiveResponse(request.value,nullptr)||
           !data->Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,attempt.deadline,active,PollMs)||
           !active())return {};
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
                                  const UploadWindow& gate,Send&& send){
        if(!gate.Alive()||!Enabled(ini)||tried>=5)return;
        const auto configured=Option(ini,L"CrashUploadDsn");
        auto dsn=ParseDsn(configured);
        if(!dsn)return;
        const auto files=Reports(root);
        for(size_t i=0;i<(std::min)(files.size(),size_t{5});++i){
            if(!gate.Alive()||tried>=5||(until&&GetTickCount64()>=until))break;
            Claim claim;
            if(!claim.Open(files[i]))continue;
            auto& row=claim.row;
            // Retire Windows-only reports queued by older helpers without spending an attempt.
            if(row.incident.format==ApplicationError){
                if(row.pending){row.pending=0;claim.Commit();}
                continue;
            }
            const auto now=FileTimeNow()/10000000;
            if(!row.pending||row.birth>=birth||row.lastLaunch>=birth||row.attempts>=3||now<row.retryAfter)continue;
            auto body=Multipart(row.incident);
            if(body.empty()||body.size()>PostLimit||!Enabled(ini)||!gate.Alive())continue;
            const auto tick=GetTickCount64();
            if(!until)until=tick+10000;
            Attempt attempt{gate,(std::min)(until,tick+RequestMs)};
            if(!attempt.Active())break;
            ++tried;
            ++row.attempts;row.lastLaunch=birth;
            row.retryAfter=now+(row.attempts==1?60:300);
            if(row.attempts>=3)row.pending=0;
            if(!claim.Commit())continue;
            Result result{};
            try {
                result=send(*dsn,body,attempt,[&]{return Enabled(ini)&&Option(ini,L"CrashUploadDsn")==configured&&attempt.Active();});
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
// This loop runs on a separate helper thread. Never hold up freeze sampling
// or the exit snapshot while waiting for the menu, disk or an HTTP response.
template<class Send>
void UploadReports(const fs::path& root,const fs::path& ini,const UploadWindow& gate,Send send){
    const auto begin=GetTickCount64();
    while(gate.Running()&&!gate.channel.uploadWindow.load()&&GetTickCount64()-begin<90000)Sleep(40);
    if(!gate.Alive())return;
    const auto started=GetTickCount64();
    Pass pass;
    while(gate.Alive()&&GetTickCount64()-started<30000){
        pass.Run(root,ini,gate.channel.birth,gate,send);
        if(pass.tried>=5||(pass.until&&GetTickCount64()>=pass.until))return;
        for(unsigned i=0;i<25&&gate.Alive();++i)Sleep(20);
    }
}
}
