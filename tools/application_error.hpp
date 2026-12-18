// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/crash_archive.hpp"
#include <winevt.h>
#include <chrono>
#include <future>
#include <thread>
#pragma comment(lib,"wevtapi.lib")

namespace standalone::reports::fault {
// Only the helper calls this, after the parent handle signals. The header's
// Execution/ProcessID belongs to the reporter. Use the faulting process fields.
struct Marker {
    DWORD code{};
    std::uint64_t offset{};
    Location site{};
};
struct Event {
    std::uint64_t pid{},birth{},code{},offset{};
    const wchar_t* module{};
};
template<class Modules> Marker Match(const Event& event,DWORD pid,std::uint64_t birth,const Modules& modules){
    if(!pid||!birth||event.pid!=pid||event.birth!=birth||!event.code||event.code>MAXDWORD)return {};
    Marker result{static_cast<DWORD>(event.code),event.offset};
    // Never substitute a first-chance PC if the image is missing or stale.
    if(event.module&&*event.module)for(const auto& m:modules){
        if(!_wcsicmp(event.module,m.path.c_str())&&event.offset<m.size){
            result.site=Locate(m.base+event.offset,modules);
            break;
        }
    }
    return result;
}
inline bool Number(const EVT_VARIANT& field,std::uint64_t& value){
    switch(field.Type){
    case EvtVarTypeHexInt32:case EvtVarTypeUInt32:value=field.UInt32Val;return true;
    case EvtVarTypeHexInt64:case EvtVarTypeUInt64:value=field.UInt64Val;return true;
    case EvtVarTypeString:break;
    default:return false;
    }
    if(!field.StringVal)return false;
    std::wstring_view text(field.StringVal);
    if(text.starts_with(L"0x")||text.starts_with(L"0X"))text.remove_prefix(2);
    if(text.empty()||text.size()>16||text.find_first_not_of(L"0123456789abcdefABCDEF")!=text.npos)return false;
    value=std::wcstoull(text.data(),nullptr,16);
    return true;
}
struct Handle {
    EVT_HANDLE h{};
    ~Handle(){if(h)EvtClose(h);}
};
using Clock=std::chrono::steady_clock;
inline constexpr auto LookupBudget=std::chrono::milliseconds(800);
template<class Modules> Marker Query(DWORD pid,std::uint64_t birth,const Modules& modules,DWORD& error,
                                     Clock::time_point deadline){
    error=0;
    Handle query{EvtQuery(nullptr,L"Application",
        L"*[System[Provider[@Name='Application Error'] and EventID=1000 and Level=2]]",
        EvtQueryChannelPath|EvtQueryReverseDirection)};
    if(!query.h){error=GetLastError();return {};}
    const wchar_t* paths[]={L"Event/EventData/Data[@Name='ProcessId']",
        L"Event/EventData/Data[@Name='ProcessCreationTime']",L"Event/EventData/Data[@Name='ExceptionCode']",
        L"Event/EventData/Data[@Name='FaultingOffset']",L"Event/EventData/Data[@Name='ModulePath']"};
    Handle context{EvtCreateRenderContext(5,paths,EvtRenderContextValues)};
    if(!context.h){error=GetLastError();return {};}
    alignas(EVT_VARIANT) BYTE buffer[65536];
    for(unsigned i=0;i<32;++i){
        if(Clock::now()>=deadline){error=ERROR_TIMEOUT;return {};}
        Handle row;
        DWORD count{},used{};
        if(!EvtNext(query.h,1,&row.h,100,0,&count)){
            const auto status=GetLastError();
            if(status!=ERROR_NO_MORE_ITEMS)error=status;
            break;
        }
        if(!EvtRender(context.h,row.h,EvtRenderEventValues,sizeof(buffer),buffer,&used,&count)){
            error=GetLastError();continue;
        }
        const auto* fields=reinterpret_cast<const EVT_VARIANT*>(buffer);
        Event event;
        if(count!=5||!Number(fields[0],event.pid)||!Number(fields[1],event.birth))continue;
        if(event.pid!=pid||event.birth!=birth)continue;
        if(!Number(fields[2],event.code)||!event.code||event.code>MAXDWORD){
            error=ERROR_INVALID_DATA;return {};
        }
        if(Number(fields[3],event.offset)&&fields[4].Type==EvtVarTypeString)event.module=fields[4].StringVal;
        error=0;
        return Match(event,pid,birth,modules);
    }
    return {};
}
inline bool NeedsLookup(std::optional<DWORD> code,const Capture* channel,std::uint64_t birth){
    return !(code&&CrashExit(*code))&&channel&&channel->ready.load()==1&&channel->birth==birth&&
           !channel->writing.test()&&channel->exception.load()&&channel->thread.load()&&channel->observedAt.load();
}
struct Lookup {Marker marker{};DWORD error{};};
template<class Modules,class Read=decltype(&Query<Modules>)>
Marker Find(DWORD pid,std::uint64_t birth,const Modules& modules,DWORD& error,Read read=&Query<Modules>) noexcept {
    // Event Log can block even opening or closing a query. One worker owns
    // all its inputs and handles. A late result cannot reach the receipt.
    const auto deadline=Clock::now()+LookupBudget;
    try {
        std::packaged_task<Lookup()> work([=]{
            Lookup result;
            for(unsigned attempt=0;attempt<3;++attempt){
                if(attempt)std::this_thread::sleep_until((std::min)(deadline,Clock::now()+std::chrono::milliseconds(250)));
                if(Clock::now()>=deadline)break;
                result.marker=read(pid,birth,modules,result.error,deadline);
                if(result.marker.code||result.error)break;
            }
            return result;
        });
        auto done=work.get_future();
        std::thread(std::move(work)).detach();
        if(done.wait_until(deadline)!=std::future_status::ready||Clock::now()>=deadline){
            error=ERROR_TIMEOUT;
            return {};
        }
        const auto result=done.get();
        error=result.error;
        return result.marker;
    }catch(...){error=ERROR_UNHANDLED_EXCEPTION;return {};}
}
inline bool Eligible(std::optional<DWORD> exitCode,const Marker& marker){
    return marker.code||(exitCode&&CrashExit(*exitCode));
}
template<class Modules> Incident Report(const Marker& marker,const Capture& channel,DWORD code,
                                        const Modules& modules,bool recent){
    if(CrashExit(code)||!marker.code)return FatalObserved(channel,code,modules,recent);
    Incident result;
    result.format=ApplicationError;
    result.code=marker.code;
    result.locations[0]=marker.site;
    return result;
}
inline bool AllowUpload(const Incident& incident,const Capture& channel,bool recent){
    return incident.format!=ApplicationError&&channel.allowed.load()&&(!recent||channel.observedAllowed.load());
}
}
