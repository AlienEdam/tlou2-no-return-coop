#pragma once
// r52 crash-safe melee journal. r51 play 1 crashed P1 on the game's own check "ProcessMeleeAction ... is being destroyed when it
// didn't finish spawning"; the status logs (written every 0.25-1 s) stopped ~0.1 s before it, so the logs could not say which
// melee action was killed or by whom. Every melee decision this module makes or observes is written at once, one WriteFile per
// line on an append handle (a line the OS accepted survives a game crash): interaction events (start / change / end / death /
// replay / replay failed), refusals and admissions of a zombie's melee pairing with the other player's character (RefusePeer),
// our melee natives (start-melee-action, cancel-melee-action) and off-guard refusals.
// NoReturnMeleeJournal-<pid>.jsonl, capped at 16 MB; MeleeJournal=0 in NoReturnEncounterJoin.ini leaves it closed. Any thread.
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>

namespace nr_journal {

inline HANDLE file{INVALID_HANDLE_VALUE};
inline std::atomic<std::uint64_t> lines{},bytes{},dropped{};
inline constexpr std::uint64_t Cap=16ULL*1024*1024;
inline bool Open(const std::wstring& path){
    if(file!=INVALID_HANDLE_VALUE)return true;
    file=CreateFileW(path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    return file!=INVALID_HANDLE_VALUE;
}
inline void Write(const char* text,std::size_t n){
    if(file==INVALID_HANDLE_VALUE||!n)return;
    if(bytes.load(std::memory_order_relaxed)+n>Cap){++dropped;return;}
    DWORD wrote{};
    if(WriteFile(file,text,static_cast<DWORD>(n),&wrote,nullptr)){bytes+=wrote;++lines;}else ++dropped;
}
inline std::uint64_t NowUs(){
    LARGE_INTEGER f{},c{};QueryPerformanceFrequency(&f);QueryPerformanceCounter(&c);
    const auto q=static_cast<std::uint64_t>(c.QuadPart),r=static_cast<std::uint64_t>(f.QuadPart);
    return q/r*1000000ULL+q%r*1000000ULL/r;
}
// One line: {"t":<GetTickCount64>,"us":<QPC us>,"thread":<id>,"kind":"<kind>"[,<body>]}
inline void Line(const char* kind,const char* format,...){
    if(file==INVALID_HANDLE_VALUE)return;
    const auto error=GetLastError();
    char b[768];
    int n=std::snprintf(b,sizeof b,"{\"t\":%llu,\"us\":%llu,\"thread\":%lu,\"kind\":\"%s\"",static_cast<unsigned long long>(GetTickCount64()),
        static_cast<unsigned long long>(NowUs()),GetCurrentThreadId(),kind);
    if(n<0||n>=static_cast<int>(sizeof b)-8){SetLastError(error);return;}
    if(format&&*format){
        b[n++]=',';va_list a;va_start(a,format);const int m=std::vsnprintf(b+n,sizeof b-static_cast<std::size_t>(n)-3,format,a);va_end(a);
        if(m<0){SetLastError(error);return;}
        n+=(std::min)(m,static_cast<int>(sizeof b)-n-4);}
    b[n++]='}';b[n++]='\n';Write(b,static_cast<std::size_t>(n));
    SetLastError(error);
}
inline std::string Json(){
    return "{\"open\":"+std::string(file!=INVALID_HANDLE_VALUE?"true":"false")+",\"lines\":"+std::to_string(lines.load())+",\"bytes\":"+std::to_string(bytes.load())
        +",\"dropped\":"+std::to_string(dropped.load())+"}";
}

} // namespace nr_journal
