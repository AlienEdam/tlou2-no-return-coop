#pragma once
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

#pragma comment(lib,"winhttp.lib")

namespace standalone_http {
struct InternetHandle {
    HINTERNET value;
    decltype(&WinHttpCloseHandle) close;
    explicit InternetHandle(HINTERNET handle,decltype(close) release=&WinHttpCloseHandle):value(handle),close(release){}
    InternetHandle(const InternetHandle&)=delete;
    InternetHandle& operator=(const InternetHandle&)=delete;
    ~InternetHandle(){if(value)close(value);}
};


// One context per HTTP request. WinHTTP may finish a callback after the worker
// cancels and closes its handle. Keep the send and read buffers until the last
// HANDLE_CLOSING notification. A callback never touches the session or worker.
struct RequestContext {
    HANDLE cancelled{}; // borrowed, used only during Await
    HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    std::shared_ptr<RequestContext> pending;
    std::string body;
    char buffer[2048]{};
    std::atomic<DWORD> status{},length{};
    ~RequestContext(){if(event)CloseHandle(event);}
    static void CALLBACK Notify(HINTERNET,DWORD_PTR context,DWORD code,void*,DWORD count) noexcept {
        auto* self=reinterpret_cast<RequestContext*>(context);
        if(!self)return;
        if(code==WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING){
            self->pending.reset();
            return;
        }
        self->status=code;
        self->length=count;
        SetEvent(self->event);
    }
    template<class Active>
    bool Await(DWORD expected,std::uint64_t deadline,Active active,ULONGLONG interval=20) const {
        while(active()){
            const auto now=GetTickCount64();
            if(now>=deadline)return false;
            const HANDLE events[]={event,cancelled};
            const auto wait=WaitForMultipleObjects(cancelled?2u:1u,events,FALSE,
                static_cast<DWORD>((std::min)(deadline-now,interval)));
            if(wait==WAIT_OBJECT_0)return status==expected&&GetTickCount64()<deadline&&active();
            if(wait!=WAIT_TIMEOUT)return false;
        }
        return false;
    }
};
inline bool Secure(HINTERNET request){
    DWORD disabled=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_AUTHENTICATION;
    return request&&WinHttpSetOption(request,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled))&&
           WinHttpSetTimeouts(request,1500,2000,2000,2500);
}
inline DWORD Response(HINTERNET request){
    DWORD code{},length=sizeof(code);
    return WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        nullptr,&code,&length,nullptr)?code:0;
}
inline bool Prepare(HINTERNET request,const std::shared_ptr<RequestContext>& data){
    DWORD_PTR context=reinterpret_cast<DWORD_PTR>(data.get());
    constexpr DWORD notifications=WINHTTP_CALLBACK_FLAG_HANDLES|WINHTTP_CALLBACK_FLAG_SENDREQUEST_COMPLETE|
        WINHTTP_CALLBACK_FLAG_HEADERS_AVAILABLE|WINHTTP_CALLBACK_FLAG_READ_COMPLETE|WINHTTP_CALLBACK_FLAG_REQUEST_ERROR;
    if(!data->event||
       !WinHttpSetOption(request,WINHTTP_OPTION_CONTEXT_VALUE,&context,sizeof(context))||
       WinHttpSetStatusCallback(request,&RequestContext::Notify,notifications,0)==WINHTTP_INVALID_STATUS_CALLBACK)
        return false;
    data->pending=data;
    return true;
}
template<class Start>
inline bool BeginSend(HINTERNET request,const std::shared_ptr<RequestContext>& data,const wchar_t* headers,Start start){
    const auto context=reinterpret_cast<DWORD_PTR>(data.get());
    const auto size=static_cast<DWORD>(data->body.size());
    return start(request,headers,static_cast<DWORD>(-1),
           size?data->body.data():nullptr,size,size,context)!=FALSE;
}
template<class Admit>
inline bool Send(HINTERNET request,const std::shared_ptr<RequestContext>& data,const wchar_t* headers,Admit admit){
    return Prepare(request,data)&&admit()&&BeginSend(request,data,headers,&WinHttpSendRequest);
}
}
