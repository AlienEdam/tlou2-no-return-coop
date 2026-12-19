// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/exit_receipt.hpp"
#include <psapi.h>
#include <algorithm>
#include <vector>

namespace standalone::exit_receipt {
namespace fs=std::filesystem;
namespace obs=exit_observations;

// Called only by the helper. Keep the last successful sample if a process
// disappears between the wait and the memory query.
inline void Heartbeat(Receipt& r,HANDLE process,Word now){
    PERFORMANCE_INFORMATION info{};
    PROCESS_MEMORY_COUNTERS_EX memory{};
    if(!K32GetPerformanceInfo(&info,sizeof(info))||info.CommitLimit<info.CommitTotal||
       !K32GetProcessMemoryInfo(process,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory)))return;
    r.freeCommit=(info.CommitLimit-info.CommitTotal)*info.PageSize;
    r.privateBytes=memory.PrivateUsage;r.workingSet=memory.WorkingSetSize;r.heartbeat=now;
}

// Use only the helper's existing snapshots. Neither callback inspects a
// loader structure. A changed list cannot establish an older site's image.
template<class Modules>
bool Changed(const Modules& a,const Modules& b){
    return !std::equal(a.begin(),a.end(),b.begin(),b.end(),[](const auto& x,const auto& y){
        return x.base==y.base&&x.size==y.size&&x.timestamp==y.timestamp&&x.path==y.path;
    });
}
template<class Modules>
void Describe(Site& out,const Modules& modules,Word at){
    out.age=at>=out.tick?at-out.tick:0;
    for(const auto& module:modules){
        if(out.pc<module.base||out.pc-module.base>=module.size)continue;
        const auto sep=module.path.find_last_of(L"\\/");
        wcsncpy_s(out.module,module.path.c_str()+(sep==std::wstring::npos?0:sep+1),_TRUNCATE);
        out.base=module.base;out.size=module.size;out.timestamp=module.timestamp;
        out.offset=out.pc-module.base;
        break;
    }
}
// A returned call failed. Only a complete set of failed calls leaves a
// later stop unexplained. Overlap alone does not hide a recorded return.
inline bool OutsidePossible(const Receipt& r){
    if(!r.finished||!r.channelReady||r.eligible||r.unhandledCode||r.attemptCount>obs::Attempts)return false;
    for(unsigned i=0;i<obs::Attempts;++i){
        const auto& call=r.calls[i];
        if(i<r.attemptCount){
            if(call.order!=i+1||call.returned!=1)return false;
        }else if(call.order)return false;
    }
    return true;
}
// The parent has signalled. No writer can resume. A reservation without
// publication is evidence of an attempt, even with no readable fields.
template<class Modules>
void Finish(Receipt& r,const obs::State& state,const Modules& modules,Word at,Word changed){
    r.channelReady=1;r.observedTick=at;r.listChangedTick=changed;
    const auto message=state.message.load(),scene=state.scene.load(),down=state.down.load();
    r.messageTick=message>>16;r.message=message&0xffff;
    r.windowHooks=state.windowHooks;
    r.sceneTick=state.sceneTick;
    if(r.sceneTick){r.scene=scene&255;r.encounter=scene>>8;}
    r.downTick=down>>2;r.down=down&3;
    const auto timeline=state.timeline.load();
    r.attemptCount=timeline&UINT32_MAX;
    r.orderUnknown=r.attemptCount>obs::Attempts;
    for(unsigned i=0;i<obs::Attempts&&i<r.attemptCount;++i){
        const auto& slot=state.calls[i];
        auto& out=r.calls[i];
        if(!slot.published.load(std::memory_order_acquire)){r.orderUnknown=1;continue;}
        out.order=i+1;out.method=slot.method;out.pc=slot.pc;out.thread=slot.thread;
        out.tick=slot.tick;out.code=slot.code;out.returned=(timeline>>(32+i))&1;
        if(slot.overlap)r.orderUnknown=1;
        Describe(out,modules,at);
    }
    for(unsigned i=0;i<obs::Capacity;++i){
        const auto& slot=state.faults[i];
        auto& out=r.faults[i];
        const auto order=slot.order.load(std::memory_order_acquire);
        if(!order||(order&obs::Busy))continue;
        out.order=order;out.thread=slot.thread;out.code=slot.code;out.tick=slot.tick;
        out.pc=slot.pc;out.access=slot.access;out.address=slot.address;
        Describe(out,modules,at);
    }
    std::sort(std::begin(r.faults),std::end(r.faults),[](const Site& a,const Site& b){return a.order>b.order;});
}

inline constexpr size_t Keep=12;
inline bool Ended(Word pid,Word birth){
    if(!pid||pid>MAXDWORD)return false;
    HANDLE process=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,static_cast<DWORD>(pid));
    if(!process)return GetLastError()==ERROR_INVALID_PARAMETER;
    FILETIME start{},end{},kernel{},user{};
    const bool ended=WaitForSingleObject(process,0)==WAIT_OBJECT_0||
        (birth&&GetProcessTimes(process,&start,&end,&kernel,&user)&&
         ((Word(start.dwHighDateTime)<<32)|start.dwLowDateTime)>birth);
    CloseHandle(process);
    return ended;
}
// Validate and remove through the same handle. Do not follow links, trust
// names alone, or treat an access failure as evidence of a dead process.
inline Word Closed(const fs::path& path,Word removeBirth=0){
    const auto name=path.filename().wstring();
    if(!name.starts_with(L"NoReturnStandalone.freeze.")||!name.ends_with(L".exit.bin"))return 0;
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ|(removeBirth?DELETE:0),0,nullptr,
                            OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file==INVALID_HANDLE_VALUE)return 0;
    struct Guard {HANDLE h;~Guard(){CloseHandle(h);}} guard{file};
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(file,&info)||info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)||
       info.nNumberOfLinks!=1||info.nFileSizeHigh)return 0;
    const DWORD size=info.nFileSizeLow;
    if(size!=sizeof(Receipt)&&size!=4056)return 0;
    Receipt r{};DWORD bytes{};
    if(!ReadFile(file,&r,size,&bytes,nullptr)||bytes!=size||!r.birth||
       r.magic!=(size==sizeof(Receipt)?Magic:0x3454495845524eULL)||
       name!=L"NoReturnStandalone.freeze."+std::to_wstring(r.pid)+L"."+std::to_wstring(r.birth)+L".exit.bin"||
       !Ended(r.pid,r.birth)||(!r.finished&&r.helperPid&&!Ended(r.helperPid,0)))return 0;
    if(removeBirth&&removeBirth==r.birth){
        FILE_DISPOSITION_INFO disposition{TRUE};
        SetFileInformationByHandle(file,FileDispositionInfo,&disposition,sizeof(disposition));
    }
    return r.birth;
}
inline void Prune(const fs::path& dir){
    std::vector<std::pair<Word,fs::path>> closed;
    for(const auto& f:fs::directory_iterator(dir))
        if(auto birth=Closed(f.path()))closed.emplace_back(birth,f.path());
    std::sort(closed.rbegin(),closed.rend());
    for(auto i=Keep;i<closed.size();++i)Closed(closed[i].second,closed[i].first);
}
}
