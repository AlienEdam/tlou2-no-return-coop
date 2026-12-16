#pragma once
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>

#pragma comment(lib,"winhttp.lib")

namespace native_join::lobby {
struct InternetHandle {
    HINTERNET value;
    explicit InternetHandle(HINTERNET handle):value(handle){}
    InternetHandle(const InternetHandle&)=delete;
    InternetHandle& operator=(const InternetHandle&)=delete;
    ~InternetHandle(){if(value)WinHttpCloseHandle(value);}
};


// One context per HTTP request. WinHTTP may finish a callback after the worker
// cancels and closes its handle. Keep the send and read buffers until the last
// HANDLE_CLOSING notification. A callback never touches the session or worker.
struct RequestContext {
    HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    std::shared_ptr<RequestContext> pending;
    std::string body;
    char buffer[2048]{};
    DWORD status{},length{};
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
    bool Await(DWORD expected,std::uint64_t deadline,Active active) const {
        while(active()){
            const auto now=GetTickCount64();
            if(now>=deadline)return false;
            const auto wait=WaitForSingleObject(event,static_cast<DWORD>((std::min)(deadline-now,25ULL)));
            if(wait==WAIT_OBJECT_0)return status==expected&&GetTickCount64()<deadline&&active();
            if(wait!=WAIT_TIMEOUT)return false;
        }
        return false;
    }
};
inline bool StartRequest(HINTERNET request,const std::shared_ptr<RequestContext>& data){
    DWORD_PTR context=reinterpret_cast<DWORD_PTR>(data.get());
    constexpr DWORD notifications=WINHTTP_CALLBACK_FLAG_HANDLES|WINHTTP_CALLBACK_FLAG_SENDREQUEST_COMPLETE|
        WINHTTP_CALLBACK_FLAG_HEADERS_AVAILABLE|WINHTTP_CALLBACK_FLAG_READ_COMPLETE|WINHTTP_CALLBACK_FLAG_REQUEST_ERROR;
    if(!data->event||
       !WinHttpSetOption(request,WINHTTP_OPTION_CONTEXT_VALUE,&context,sizeof(context))||
       WinHttpSetStatusCallback(request,&RequestContext::Notify,notifications,0)==WINHTTP_INVALID_STATUS_CALLBACK)
        return false;
    data->pending=data;
    const auto size=static_cast<DWORD>(data->body.size());
    return WinHttpSendRequest(request,L"Cache-Control: no-cache\r\n",static_cast<DWORD>(-1),
           size?data->body.data():nullptr,size,size,context)!=FALSE;
}
}
