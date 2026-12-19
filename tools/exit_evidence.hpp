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

template<class Modules>
void CopySite(Site& out,const obs::Slot& slot,const Modules& modules,Word at){
    const auto order=slot.order.load(std::memory_order_acquire);
    if(!order||(order&obs::Busy))return;
    out.order=order;out.thread=slot.thread;out.code=slot.code;out.tick=slot.tick;
    out.age=at>=out.tick?at-out.tick:0;
    out.pc=slot.pc;out.access=slot.access;out.address=slot.address;
    for(const auto& module:modules){
        if(out.pc<module.base||out.pc-module.base>=module.size)continue;
        const auto sep=module.path.find_last_of(L"\\/");
        wcsncpy_s(out.module,module.path.c_str()+(sep==std::wstring::npos?0:sep+1),_TRUNCATE);
        out.offset=out.pc-module.base;
        break;
    }
}
// The parent has signalled. There are no live writers. This evidence is
// separate from eligibility, consent and the public report projection.
template<class Modules>
void Finish(Receipt& r,const obs::State& state,const Modules& modules,Word at){
    r.channelReady=1;
    const auto message=state.message.load(),scene=state.scene.load();
    r.messageTick=message>>16;r.message=message&0xffff;
    r.windowHooks=state.windowHooks;r.imports=state.imports;
    r.gameTick=state.gameTick;r.scene=scene&255;r.encounter=scene>>8;r.down=state.down;
    for(unsigned i=0;i<2;++i)CopySite(r.calls[i],state.calls[i],modules,at);
    for(unsigned i=0;i<obs::Capacity;++i)CopySite(r.faults[i],state.faults[i],modules,at);
    std::sort(std::begin(r.faults),std::end(r.faults),[](const Site& a,const Site& b){return a.order>b.order;});
    r.outsidePossible=!r.calls[0].order&&!r.calls[1].order&&!message;
}

inline constexpr size_t Keep=12;
inline void Prune(const fs::path& dir){
    std::vector<std::pair<Word,fs::path>> closed;
    for(const auto& f:fs::directory_iterator(dir)){
        const auto name=f.path().filename().wstring();
        if(!name.starts_with(L"NoReturnStandalone.freeze.")||!name.ends_with(L".exit.bin"))continue;
        if(f.is_symlink()||!f.is_regular_file()||f.file_size()!=sizeof(Receipt))continue;
        HANDLE file=CreateFileW(f.path().c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,
                                OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(file==INVALID_HANDLE_VALUE)continue;
        Receipt r{};DWORD bytes{};
        const bool read=ReadFile(file,&r,sizeof(r),&bytes,nullptr)&&bytes==sizeof(r);
        CloseHandle(file);
        if(read&&r.magic==Magic&&r.finished&&r.pid&&r.birth&&name==L"NoReturnStandalone.freeze."+
           std::to_wstring(r.pid)+L"."+std::to_wstring(r.birth)+L".exit.bin")
            closed.emplace_back(r.birth,f.path());
    }
    std::sort(closed.rbegin(),closed.rend());
    for(auto i=Keep;i<closed.size();++i)DeleteFileW(closed[i].second.c_str());
}
}
