// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include "exit_observations.hpp"
#include <filesystem>
#include <atomic>
#include <cstdint>
namespace standalone::exit_receipt {
using Word=std::uint64_t;
// spawn, codeRead, timeRead, save and rename use 0 unattempted, 1 success,
// 2 failure. wait and secondWait are raw Win32 results (0 = signalled).
// Interpret waits only on completion. code is known only with codeRead == 1.
struct Site {
    Word order,code,thread,tick,age,pc,offset,access,address,method,returned,base,size,timestamp;
    wchar_t module[64];
};
struct Receipt {
    Word magic,pid,birth,helperPid,spawn,spawnError,started,startError,quitTick,quitCode,
         windowEnded,wait,waitError,secondWait,codeRead,code,codeError,hint,hintTick,age,recent,
         eligible,save,rename,error,finished,exitTime,armed,stage;
    wchar_t destination[1024];
    Word observedTime,timeRead,timeError,secondWaitError;
    // Application Error event for this exact launch, independent of hint and exit code.
    Word unhandledCode,unhandledOffset,unhandledImage,eventError;
    Word messageTick,message,windowHooks,attemptCount,heartbeat,freeCommit,privateBytes,workingSet,
         sceneTick,scene,encounter,down,outsidePossible,channelReady,
         downTick,observedTick,orderUnknown,listChangedTick;
    Site calls[exit_observations::Attempts],faults[exit_observations::Capacity];
};
inline constexpr Word Magic=0x3554495845524eULL;
static_assert(offsetof(Receipt,messageTick)==2344&&sizeof(Site)==240&&sizeof(Receipt)==5848);
template<class Query> inline void ExitTime(Receipt& r,Word observed,Query query){
    r.observedTime=observed;
    r.exitTime=r.timeRead=r.timeError=0;
    if(r.wait!=WAIT_OBJECT_0||r.secondWait!=WAIT_OBJECT_0)return;
    FILETIME end{};
    if(!query(end)){r.timeError=GetLastError();r.timeRead=2;return;}
    r.exitTime=(Word(end.dwHighDateTime)<<32)|end.dwLowDateTime;
    r.timeRead=1;
}
inline Receipt empty{};
inline std::atomic<Receipt*> current{};
inline Receipt& Open(const std::filesystem::path& path,Word pid,Word birth,bool create){
    auto file=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,
                          create?CREATE_NEW:OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return empty;
    auto map=CreateFileMappingW(file,nullptr,PAGE_READWRITE,0,sizeof(Receipt),nullptr);
    CloseHandle(file);
    if(!map)return empty;
    auto* r=static_cast<Receipt*>(MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(Receipt)));
    CloseHandle(map);
    if(!r)return empty;
    if(create){*r={};r->pid=pid;r->birth=birth;r->magic=Magic;}
    if(r->magic!=Magic||r->pid!=pid||r->birth!=birth){UnmapViewOfFile(r);return empty;}
    current.store(r);return *r;
}
inline void Quit(UINT code){
    if(auto* r=current.load()){r->quitCode=code;r->quitTick=GetTickCount64();}
}
inline void Path(Receipt& r,const std::filesystem::path& path){
    wcsncpy_s(r.destination,path.filename().c_str(),_TRUNCATE);
}
}
