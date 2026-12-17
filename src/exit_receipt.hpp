// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <filesystem>
#include <atomic>
#include <cstdint>
namespace standalone::exit_receipt {
using Word=std::uint64_t;
// Private launch evidence. A zero result means not attempted, 1 success,
// 2 failure. Keep this separate from public report and upload contents.
struct Receipt {
    Word magic,pid,birth,helperPid,spawn,spawnError,started,startError,quitTick,quitCode,
         windowEnded,wait,waitError,secondWait,codeRead,code,codeError,hint,hintTick,age,recent,
         eligible,save,rename,error,finished,exitTime,armed,stage;
    wchar_t destination[1024];
};
inline constexpr Word Magic=0x3154495845524eULL;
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
    wcsncpy_s(r.destination,path.c_str(),_TRUNCATE);
}
}
