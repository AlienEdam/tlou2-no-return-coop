#pragma once
#include "../http_request.hpp"

// Public transport surface retained for the rendezvous worker. No crash state.
namespace native_join::lobby {
using standalone_http::InternetHandle;
using standalone_http::RequestContext;
inline bool StartRequest(HINTERNET request,const std::shared_ptr<RequestContext>& data){
    return standalone_http::Send(request,data,L"Cache-Control: no-cache\r\n",[]{return true;});
}
}
