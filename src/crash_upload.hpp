// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "crash_archive.hpp"
#include <winhttp.h>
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
    const auto headers=field("sentry[release]",Version(r))+field("sentry[tags][site]",Site(r))+
        field("sentry[tags][event]",r.code?"crash":"freeze")+prefix+
        "upload_file_minidump\"; filename=\"report.dmp\"\r\nContent-Type: application/octet-stream\r\n\r\n";
    auto dump=Mini(r);
    const auto end=std::string("\r\n--")+Boundary+"--\r\n";
    Bytes body(headers.begin(),headers.end());
    body.insert(body.end(),dump.begin(),dump.end());
    body.insert(body.end(),end.begin(),end.end());
    return body;
}
struct InternetHandle {
    HINTERNET h{};
    explicit InternetHandle(HINTERNET value):h(value){}
    InternetHandle(const InternetHandle&)=delete;
    ~InternetHandle(){if(h)WinHttpCloseHandle(h);}
};
struct Transfer {
    Bytes body;
    HANDLE event{CreateEventW(nullptr,FALSE,FALSE,nullptr)};
    std::atomic<DWORD> status{};
    std::atomic<unsigned> refs{1};
    ~Transfer(){if(event)CloseHandle(event);}
    void Release(){if(refs.fetch_sub(1)==1)delete this;}
    static void CALLBACK Callback(HINTERNET,DWORD_PTR context,DWORD state,void*,DWORD) noexcept {
        auto* self=reinterpret_cast<Transfer*>(context);
        if(!self)return;
        if(state==WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING){self->Release();return;}
        if(state==WINHTTP_CALLBACK_STATUS_REQUEST_ERROR||state==WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE||
           state==WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE){
            self->status.store(state);
            SetEvent(self->event);
        }
    }
    template<class Active> bool Wait(DWORD expected,ULONGLONG deadline,Active active){
        while(active()&&GetTickCount64()<deadline){
            const auto result=WaitForSingleObject(event,20);
            if(result==WAIT_OBJECT_0)return status.load()==expected&&active();
            if(result!=WAIT_TIMEOUT)return false;
        }
        return false;
    }
};
// The request owns a reference until the last asynchronous notification. Closing
// it on a menu departure or deadline cancels I/O without waiting on the game.
template<class Active> DWORD Post(const Endpoint& endpoint,Bytes body,Active active){
    if(body.empty()||body.size()>UploadLimit||!active())return 0;
    const auto deadline=GetTickCount64()+6000;
    InternetHandle session(WinHttpOpen(L"NoReturnStandalone/1",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,WINHTTP_FLAG_ASYNC));
    if(!session.h||!WinHttpSetTimeouts(session.h,1500,1500,2000,2000))return 0;
    InternetHandle connection(WinHttpConnect(session.h,endpoint.host.c_str(),INTERNET_DEFAULT_HTTPS_PORT,0));
    if(!connection.h)return 0;
    auto release=[](Transfer* p){p->Release();};
    std::unique_ptr<Transfer,decltype(release)> op(new Transfer,release);
    op->body=std::move(body);
    InternetHandle request(WinHttpOpenRequest(connection.h,L"POST",endpoint.path.c_str(),nullptr,nullptr,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
    DWORD disabled=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    if(!request.h||!op->event||!WinHttpSetOption(request.h,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled)))return 0;
    DWORD_PTR context=reinterpret_cast<DWORD_PTR>(op.get());
    if(!WinHttpSetOption(request.h,WINHTTP_OPTION_CONTEXT_VALUE,&context,sizeof(context)))return 0;
    if(WinHttpSetStatusCallback(request.h,&Transfer::Callback,WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS|
        WINHTTP_CALLBACK_FLAG_HANDLES,0)==WINHTTP_INVALID_STATUS_CALLBACK)return 0;
    op->refs.fetch_add(1);
    const std::string_view boundary=Boundary;
    const auto headers=L"Content-Type: multipart/form-data; boundary="+std::wstring(boundary.begin(),boundary.end())+L"\r\n";
    const auto length=static_cast<DWORD>(op->body.size());
    if(!active()||GetTickCount64()>=deadline||
       !WinHttpSendRequest(request.h,headers.c_str(),static_cast<DWORD>(headers.size()),op->body.data(),length,length,context)||
       !op->Wait(WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE,deadline,active)||
       !WinHttpReceiveResponse(request.h,nullptr)||
       !op->Wait(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,deadline,active))return 0;
    DWORD code{},size=sizeof(code);
    return WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&code,&size,WINHTTP_NO_HEADER_INDEX)?code:0;
}
template<class Active,class Send>
void UploadPrevious(const fs::path& root,const fs::path& ini,std::uint64_t birth,Active active,Send send){
    if(!active()||!Enabled(ini))return;
    auto dsn=ParseDsn(Option(ini,L"CrashUploadDsn"));
    if(!dsn)return;
    for(const auto& zip:Reports(root)){
        if(!active()||!Enabled(ini))break;
        if(Created(zip)>=birth)continue;
        auto pending=Marker(zip,L".pending");
        Incident r;
        if(!ReadTicket(pending,r))continue;
        auto body=Multipart(r);
        if(body.empty()||body.size()>UploadLimit||!active())continue;
        const auto code=send(*dsn,std::move(body),active);
        if(code<200||code>=300)break;
        DeleteFileW(pending.c_str());
    }
}
}
