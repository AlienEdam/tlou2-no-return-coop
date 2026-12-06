#pragma once
// r43 diagnostics for the Join module. Ideas from Twelve Weeks (GPL-3.0, https://twelve-weeks.com) tools/ext/stall_diag.c,
// tools/ext/hookreg.h and the dead puppet guard in tools/ext/t2r-ext.c dc_call; rewritten for this module. Nothing here changes
// what the game does: the frame hook only stamps a heartbeat, everything else reads.
//  - Stall watchdog: 0x1c4cd80 (GameDebugUpdate; its only caller is the game loop 0x2b7670 at 0x2b794e, Twelve Weeks' frame tick)
//    stamps a heartbeat every frame. A watchdog thread wakes every 40 ms; when no frame began for 250 ms it suspends each
//    thread that has run a frame (r44: the frame job moves between worker threads), one at a time, for a few microseconds
//    (GetThreadContext + a copy of up to 8 KB of its stack, no locks, no allocation, no fault possible), resumes it, and logs
//    where each was, the thread of the last frame marked: NoReturnStall-<pid>.jsonl, one line per stall when it ends (and "open" lines
//    at 2 s and 10 s, so a freeze that never ends is still on disk). StallWatchdog=0 in NoReturnEncounterJoin.ini leaves it out.
//  - Native timing: every enemy-module native call (nr_enemy::GuardedNative) is timed; >= 30 ms is kept (rva, ms, thread), and the
//    oldest native still running is shown in each stall sample (the r22 freeze was our start-melee-action inside ProcessMgr's lock).
//  - Dead objects (observe only): an object the NPC resolver (0x402a60) hands to a native whose first qword is not a vtable in
//    tlou-ii.exe is counted with its caller (Twelve Weeks' crash at exe+e6c345 / d504d9 was a native on a freed puppet).
//  - Hook audit: the first bytes of every address this module hooks, and of the addresses later stages would hook, are decoded
//    (jmp chains followed through private trampolines) and the owning module named: before our hooks are enabled, right after,
//    and every 30 s. NoReturnHookAudit.json = current table, NoReturnHookAudit-<pid>.jsonl = every change.
#include "../../../third_party/minhook/include/MinHook.h"
#include <Windows.h>
#include <psapi.h>
#include "stall_machine.hpp" // diagnostics kit
#include <tlhelp32.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../action-follow/async_files.hpp"

namespace nr_diag {
inline std::uintptr_t game{},gameEnd{};inline HMODULE self{};
inline std::uint64_t Qpc(){LARGE_INTEGER t{};QueryPerformanceCounter(&t);return static_cast<std::uint64_t>(t.QuadPart);}
inline std::uint64_t Freq(){static const std::uint64_t f=[]{LARGE_INTEGER x{};QueryPerformanceFrequency(&x);return static_cast<std::uint64_t>(x.QuadPart);}();return f;}
inline std::uint64_t Ms(std::uint64_t ticks){return ticks*1000/Freq();}
inline std::uint64_t Us(std::uint64_t ticks){return ticks*1000000/Freq();}
inline void Max(std::atomic<std::uint64_t>& m,std::uint64_t v){auto old=m.load(std::memory_order_relaxed);while(old<v&&!m.compare_exchange_weak(old,v,std::memory_order_relaxed)){}}
inline std::string Hex(std::uint64_t v){char b[24]{};std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
inline bool ReadBytes(std::uintptr_t at,void* to,std::size_t n){if(at<0x10000)return false;__try{std::memcpy(to,reinterpret_cast<const void*>(at),n);return true;}__except(NR_FREEZE_FILTER(19, EXCEPTION_EXECUTE_HANDLER)){return false;}}
inline void Setup(std::uintptr_t gameBase){
    game=gameBase;MODULEINFO mi{};if(K32GetModuleInformation(GetCurrentProcess(),reinterpret_cast<HMODULE>(gameBase),&mi,sizeof mi))gameEnd=gameBase+mi.SizeOfImage;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&Setup),&self);
}

// ---------------------------------------------------------------- native timing
inline constexpr std::uint64_t SlowNativeUs=30000;
struct SlowNative {std::atomic<std::uint32_t> rva{},ms{},thread{};std::atomic<std::uint64_t> tick{};};
inline std::array<SlowNative,16> slow{};inline std::atomic<unsigned> slowCursor{};
inline std::atomic<std::uint64_t> nativeCalls{},nativeSlow{},nativeMaxUs{},nativeTotalUs{};inline std::atomic<std::uint32_t> nativeMaxRva{};
inline std::atomic<std::uint64_t> running{},runningQpc{}; // rva << 32 | thread of the oldest native still running
struct NativeToken {std::uint32_t rva{};std::uint64_t started{};bool owner{};};
inline NativeToken NativeBegin(std::uintptr_t fn){
    NativeToken t{fn>=game&&fn<gameEnd?static_cast<std::uint32_t>(fn-game):0u,Qpc(),false};
    std::uint64_t expected=0;const auto mark=(static_cast<std::uint64_t>(t.rva)<<32)|GetCurrentThreadId();
    if(running.compare_exchange_strong(expected,mark,std::memory_order_acq_rel)){runningQpc.store(t.started,std::memory_order_release);t.owner=true;}
    return t;
}
inline void NativeEnd(const NativeToken& t){
    const auto us=Us(Qpc()-t.started);++nativeCalls;nativeTotalUs+=us;
    auto old=nativeMaxUs.load(std::memory_order_relaxed);
    while(old<us){if(nativeMaxUs.compare_exchange_weak(old,us,std::memory_order_relaxed)){nativeMaxRva.store(t.rva,std::memory_order_relaxed);break;}}
    if(us>=SlowNativeUs){++nativeSlow;auto& s=slow[slowCursor.fetch_add(1,std::memory_order_relaxed)%slow.size()];
        s.rva.store(t.rva);s.ms.store(static_cast<std::uint32_t>(us/1000));s.thread.store(GetCurrentThreadId());s.tick.store(GetTickCount64());}
    if(t.owner){runningQpc.store(0,std::memory_order_release);running.store(0,std::memory_order_release);}
}

// ---------------------------------------------------------------- dead objects (observe only)
struct DeadObject {std::atomic<std::uint64_t> actor{},vtable{},tick{};std::atomic<std::uint32_t> caller{};};
inline std::array<DeadObject,24> dead{};inline std::atomic<std::uint64_t> resolved{},deadObjects{};
inline void NoteResolved(std::uintptr_t actor,std::uintptr_t callerRva){
    if(!actor||!game||!gameEnd)return;++resolved;std::uint64_t vtable{};
    if(ReadBytes(actor,&vtable,8)&&vtable>=game&&vtable<gameEnd)return;
    const auto i=deadObjects.fetch_add(1,std::memory_order_relaxed);
    if(i<dead.size()){auto& d=dead[i];d.actor.store(actor);d.vtable.store(vtable);d.caller.store(static_cast<std::uint32_t>(callerRva));d.tick.store(GetTickCount64());}
}

// ---------------------------------------------------------------- modules (watchdog / audit thread only, never while suspended)
struct Module {std::uintptr_t base{},end{};std::string name;};
inline SRWLOCK moduleLock=SRWLOCK_INIT;inline std::vector<Module> modules;
inline void RefreshModules(){
    std::array<HMODULE,512> list{};DWORD bytes{};std::vector<Module> found;
    if(K32EnumProcessModules(GetCurrentProcess(),list.data(),static_cast<DWORD>(sizeof(HMODULE)*list.size()),&bytes)){
        const auto count=(std::min)(static_cast<std::size_t>(bytes/sizeof(HMODULE)),list.size());
        for(std::size_t i=0;i<count;++i){MODULEINFO mi{};wchar_t wide[MAX_PATH]{};
            if(!K32GetModuleInformation(GetCurrentProcess(),list[i],&mi,sizeof mi)||!K32GetModuleBaseNameW(GetCurrentProcess(),list[i],wide,MAX_PATH))continue;
            char narrow[MAX_PATH*2]{};WideCharToMultiByte(CP_UTF8,0,wide,-1,narrow,static_cast<int>(sizeof narrow),nullptr,nullptr);
            found.push_back({reinterpret_cast<std::uintptr_t>(mi.lpBaseOfDll),reinterpret_cast<std::uintptr_t>(mi.lpBaseOfDll)+mi.SizeOfImage,narrow});}}
    AcquireSRWLockExclusive(&moduleLock);modules=std::move(found);ReleaseSRWLockExclusive(&moduleLock);
}
inline const Module* ModuleOf(std::uintptr_t at,const std::vector<Module>& in){for(const auto& m:in)if(at>=m.base&&at<m.end)return &m;return nullptr;}
inline std::string Name(std::uintptr_t at,const std::vector<Module>& in){if(const auto* m=ModuleOf(at,in))return m->name+"+"+Hex(at-m->base);return Hex(at);}
// a return address: the bytes before it end in a call
inline bool AfterCall(std::uintptr_t at){
    unsigned char b[7]{};if(!ReadBytes(at-7,b,7))return false;
    return b[2]==0xE8||(b[1]==0xFF&&b[2]==0x15)||(b[5]==0xFF&&(b[6]&0xF8)==0xD0)||(b[4]==0x41&&b[5]==0xFF&&(b[6]&0xF8)==0xD0)||
        (b[4]==0xFF&&(b[5]&0xF8)==0x50)||(b[1]==0xFF&&(b[2]&0xF8)==0x90)||(b[3]==0xFF&&b[4]==0x54)||(b[0]==0xFF&&b[1]==0x94);
}

// ---------------------------------------------------------------- frame heartbeat + stall watchdog
inline constexpr std::uintptr_t FrameRva=0x1c4cd80;inline constexpr std::uint64_t FrameFnv40=0xf205a72538b67914ULL;
inline constexpr std::uint64_t StallMs=250,SampleGapMs=250,OpenFirstMs=2000,OpenSecondMs=10000,StallFileCap=4ULL*1024*1024;
inline constexpr unsigned SamplesPerStall=3,StackBytes=8192,StackFrames=16,MaxStallLines=300;
using Frame=void(__fastcall*)();
inline Frame frameOriginal{};inline const char* watchReason="not_installed";
inline std::atomic<std::uint64_t> beatQpc{},beats{},beatOtherThread{},frameThreadOverflow{};inline std::atomic<DWORD> mainThread{},lastBeatThread{};
// r44: the frame job runs on whichever worker thread is free (r43 play 1: 58,436 of 78,712 beats were not on the first
// thread), so every thread that runs a frame is remembered and a stall samples all of them.
inline constexpr unsigned MaxFrameThreads=32; // r45: 8 overflowed (r44 play 1); counted only, a stall samples every thread
struct FrameThread {std::atomic<DWORD> id{};std::atomic<std::uint64_t> beats{};};
inline std::array<FrameThread,MaxFrameThreads> frameThreads{};
inline void __fastcall FrameHook(){
    const auto t=Qpc();const auto me=GetCurrentThreadId();DWORD expected=0;
    if(!mainThread.compare_exchange_strong(expected,me,std::memory_order_acq_rel)&&expected!=me)++beatOtherThread;
    bool known=false;
    for(auto& f:frameThreads){DWORD id=f.id.load(std::memory_order_relaxed);
        if(id==me){f.beats.fetch_add(1,std::memory_order_relaxed);known=true;break;}
        if(!id&&f.id.compare_exchange_strong(id,me,std::memory_order_acq_rel)){f.beats.fetch_add(1,std::memory_order_relaxed);known=true;break;}
        if(id==me){f.beats.fetch_add(1,std::memory_order_relaxed);known=true;break;}}
    if(!known)++frameThreadOverflow;
    lastBeatThread.store(me,std::memory_order_release);beatQpc.store(t,std::memory_order_release);beats.fetch_add(1,std::memory_order_release);frameOriginal();
}
inline std::wstring logFolder;inline HANDLE watchThread{};inline std::atomic<bool> stopWatch{};
inline std::atomic<std::uint64_t> stalls{},stallLines{},openLines{},longestMs{},samples{},suspendFailed{},contextFailed{},stackUnreadable{};
inline SRWLOCK lastLock=SRWLOCK_INIT;inline std::string lastStall="null";
inline std::uint64_t ThreadCpuMs(HANDLE h){FILETIME c{},e{},k{},u{};if(!h||!GetThreadTimes(h,&c,&e,&k,&u))return 0;
    const auto v=[](FILETIME f){return (static_cast<std::uint64_t>(f.dwHighDateTime)<<32)|f.dwLowDateTime;};return (v(k)+v(u))/10000;}
struct Captured {bool ok{};std::uint64_t rip{},rsp{};std::uint32_t bytes{};};
inline std::array<std::uint64_t,StackBytes/8> stackCopy{}; // watchdog thread only
inline Captured Capture(HANDLE h){
    Captured c{};
    if(SuspendThread(h)==static_cast<DWORD>(-1)){++suspendFailed;return c;}
    // While the frame thread is suspended: kernel calls and plain copies of committed memory only.
    CONTEXT ctx{};ctx.ContextFlags=CONTEXT_CONTROL|CONTEXT_INTEGER;
    if(GetThreadContext(h,&ctx)){c.ok=true;c.rip=ctx.Rip;c.rsp=ctx.Rsp;MEMORY_BASIC_INFORMATION mbi{};
        if(VirtualQuery(reinterpret_cast<const void*>(ctx.Rsp),&mbi,sizeof mbi)&&mbi.State==MEM_COMMIT&&!(mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS))&&
           ((mbi.Protect&0xff)==PAGE_READWRITE||(mbi.Protect&0xff)==PAGE_WRITECOPY)){
            const auto end=reinterpret_cast<std::uintptr_t>(mbi.BaseAddress)+mbi.RegionSize;
            const auto n=(std::min)(static_cast<std::uintptr_t>(StackBytes),end>ctx.Rsp?end-ctx.Rsp:0)&~static_cast<std::uintptr_t>(7);
            std::memcpy(stackCopy.data(),reinterpret_cast<const void*>(ctx.Rsp),n);c.bytes=static_cast<std::uint32_t>(n);}
        else ++stackUnreadable;}
    else ++contextFailed;
    ResumeThread(h);return c;
}
inline std::string SampleJson(const Captured& c,std::uint64_t stallStart,std::uint64_t now){
    std::vector<Module> mods;AcquireSRWLockShared(&moduleLock);mods=modules;ReleaseSRWLockShared(&moduleLock);
    std::string out="{\"atMs\":"+std::to_string(Ms(now-stallStart));
    if(!c.ok)return out+",\"captured\":false}";
    out+=",\"rip\":\""+Name(c.rip,mods)+"\",\"stack\":[";unsigned frames=0;
    for(std::uint32_t i=0;i<c.bytes/8&&frames<StackFrames;++i){const auto v=stackCopy[i];const auto* m=ModuleOf(v,mods);
        if(!m||!AfterCall(v))continue;if(frames++)out+=',';out+="\""+m->name+"+"+Hex(v-m->base)+"\"";}
    out+="]";
    const auto mark=running.load(std::memory_order_acquire),since=runningQpc.load(std::memory_order_acquire);
    if(mark&&since)out+=",\"ourNative\":{\"rva\":\""+Hex(mark>>32)+"\",\"thread\":"+std::to_string(mark&0xffffffffULL)+",\"ms\":"+std::to_string(Ms(now>since?now-since:0))+"}";
    return out+"}";
}
inline void WriteStall(const std::string& line){
    if(stallLines.fetch_add(1)>=MaxStallLines)return;
    nr::Files().Append(logFolder+L"\\NoReturnStall-"+std::to_wstring(GetCurrentProcessId())+L".jsonl",line+"\n",StallFileCap);
}
// r45: one sample round = every thread of the process, one suspension at a time (r44 play 1: more than 8 workers ran frames,
// and the last frame's thread was idle in every stall, so the stuck work was on another thread). Identical stacks are grouped
// and listed rarest first, the last frame's thread first of all: a stuck thread rarely shares the idle workers' stack.
inline constexpr unsigned MaxGroups=24;
struct Group {std::string key,json,ids;unsigned count{};bool last{};};
inline std::vector<DWORD> ProcessThreads(){
    std::vector<DWORD> ids;const HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(snap==INVALID_HANDLE_VALUE)return ids;
    THREADENTRY32 te{};te.dwSize=sizeof te;const auto pid=GetCurrentProcessId();
    if(Thread32First(snap,&te))do{if(te.th32OwnerProcessID==pid)ids.push_back(te.th32ThreadID);te.dwSize=sizeof te;}while(Thread32Next(snap,&te));
    CloseHandle(snap);return ids;
}
inline std::string StackKey(const Captured& c,const std::vector<Module>& mods,std::string& frames){
    frames.clear();if(!c.ok)return "uncaptured";std::string key=Name(c.rip,mods);unsigned n=0;
    for(std::uint32_t i=0;i<c.bytes/8&&n<StackFrames;++i){const auto v=stackCopy[i];const auto* m=ModuleOf(v,mods);if(!m||!AfterCall(v))continue;
        const auto s=m->name+"+"+Hex(v-m->base);if(n<8)key+="|"+s;if(n++)frames+=',';frames+="\""+s+"\"";}
    return key;
}
inline std::string RoundJson(std::uint64_t stallStart){
    const auto last=lastBeatThread.load(std::memory_order_acquire);const auto watcher=GetCurrentThreadId();
    std::vector<Module> mods;AcquireSRWLockShared(&moduleLock);mods=modules;ReleaseSRWLockShared(&moduleLock);
    std::vector<Group> groups;unsigned sampled=0;
    for(const auto id:ProcessThreads()){if(id==watcher)continue;
        const HANDLE h=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT,FALSE,id);if(!h)continue;
        const auto c=Capture(h);CloseHandle(h);++samples;++sampled;std::string frames;const auto key=StackKey(c,mods,frames);
        Group* g=nullptr;for(auto& x:groups)if(x.key==key){g=&x;break;}
        if(!g){groups.push_back({key,"\"rip\":\""+(c.ok?Name(c.rip,mods):std::string("?"))+"\",\"stack\":["+frames+"]",{},0,false});g=&groups.back();}
        ++g->count;if(id==last)g->last=true;if(g->count<=4){if(!g->ids.empty())g->ids+=',';g->ids+=std::to_string(id);}}
    std::sort(groups.begin(),groups.end(),[](const Group& a,const Group& b){if(a.last!=b.last)return a.last;return a.count<b.count;});
    std::string out;unsigned listed=0;
    for(const auto& g:groups){if(listed++>=MaxGroups)break;if(!out.empty())out+=',';
        out+="{\"count\":"+std::to_string(g.count)+",\"last\":"+(g.last?"true":"false")+",\"threads\":["+g.ids+"],"+g.json+"}";}
    std::string native;const auto mark=running.load(std::memory_order_acquire),since=runningQpc.load(std::memory_order_acquire);const auto now=Qpc();
    if(mark&&since)native=",\"ourNative\":{\"rva\":\""+Hex(mark>>32)+"\",\"thread\":"+std::to_string(mark&0xffffffffULL)+",\"ms\":"+std::to_string(Ms(now>since?now-since:0))+"}";
    return "{\"atMs\":"+std::to_string(Ms(now-stallStart))+",\"lastThread\":"+std::to_string(last)+",\"sampled\":"+std::to_string(sampled)
        +",\"groups\":"+std::to_string(groups.size())+native+",\"stacks\":["+out+"]}";
}
// r92 stats panel: the last freeze this watchdog wrote (ms, when, the busiest other process).
inline std::atomic<std::uint64_t> lastFreezeMs{},lastFreezeTick{};
inline SRWLOCK lastFreezeLock=SRWLOCK_INIT;inline char lastFreezeBusy[48]{};
inline void NoteFreeze(std::uint64_t ms,const char* busy){
    AcquireSRWLockExclusive(&lastFreezeLock);std::snprintf(lastFreezeBusy,sizeof lastFreezeBusy,"%s",busy?busy:"");ReleaseSRWLockExclusive(&lastFreezeLock);
    lastFreezeMs.store(ms);lastFreezeTick.store(GetTickCount64());
}
inline void LastFreezeBusy(char* out,std::size_t cap){AcquireSRWLockShared(&lastFreezeLock);std::snprintf(out,cap,"%s",lastFreezeBusy);ReleaseSRWLockShared(&lastFreezeLock);}
inline DWORD WINAPI Watch(void*){
    HANDLE stallHandle{}; // r45: CPU of the thread that ran the last frame before the stall (r44 mixed two threads and underflowed)
    std::uint64_t modulesAt{},stallBeat{},stallStart{},lastSample{},cpuStart{};unsigned taken{},opened{};std::string sampleList;
    MachineRing machines{};Machine machineAt{}; // diagnostics kit: a reading every 40 ms while frames run; the one before the stall began
    static BusyProcesses busy; // r87: which other processes used the CPU during the stall
    const auto cpu=[&]{const auto v=ThreadCpuMs(stallHandle);return v>=cpuStart?v-cpuStart:0;};
    while(!stopWatch.load(std::memory_order_acquire)){
        Sleep(40);const auto now=Qpc();if(!stallBeat)machines.Add(now);
        if(!modulesAt||Ms(now-modulesAt)>=10000){RefreshModules();modulesAt=Qpc();}
        if(!lastBeatThread.load(std::memory_order_acquire))continue;
        const auto beat=beats.load(std::memory_order_acquire),at=beatQpc.load(std::memory_order_acquire);const auto t=Qpc();
        if(stallBeat){
            if(beat!=stallBeat){const auto ms=Ms(at>stallStart?at-stallStart:0);++stalls;Max(longestMs,ms);
                const auto line="{\"kind\":\"stall\",\"tick\":"+std::to_string(GetTickCount64())+",\"ms\":"+std::to_string(ms)+",\"cpuMsLastThread\":"+std::to_string(cpu())
                    +",\"beat\":"+std::to_string(stallBeat)+",\"machine\":"+MachineDelta(machineAt,MachineNow())+",\"busy\":"+busy.TopSince()+",\"rounds\":["+sampleList+"]}";
                WriteStall(line);AcquireSRWLockExclusive(&lastLock);lastStall=line;ReleaseSRWLockExclusive(&lastLock);
                NoteFreeze(ms,busy.TopName()); // r92 stats panel
                if(stallHandle){CloseHandle(stallHandle);stallHandle={};}stallBeat=0;sampleList.clear();continue;}
            const auto open=Ms(t-stallStart);
            if(taken<SamplesPerStall&&Ms(t-lastSample)>=SampleGapMs){++taken;if(!sampleList.empty())sampleList+=',';sampleList+=RoundJson(stallStart);lastSample=Qpc();}
            if((opened==0&&open>=OpenFirstMs)||(opened==1&&open>=OpenSecondMs)){++opened;++openLines;
                WriteStall("{\"kind\":\"open\",\"tick\":"+std::to_string(GetTickCount64())+",\"ms\":"+std::to_string(open)+",\"cpuMsLastThread\":"+std::to_string(cpu())
                    +",\"beat\":"+std::to_string(stallBeat)+",\"machine\":"+MachineDelta(machineAt,MachineNow())+",\"busy\":"+busy.TopSince()+",\"rounds\":["+sampleList+"]}");}
            continue;}
        if(at&&t>at&&Ms(t-at)>=StallMs){stallBeat=beat;stallStart=at;taken=1;opened=0;
            stallHandle=OpenThread(THREAD_QUERY_LIMITED_INFORMATION,FALSE,lastBeatThread.load(std::memory_order_acquire));cpuStart=ThreadCpuMs(stallHandle);machineAt=machines.Before(stallStart);busy.Mark();
            sampleList=RoundJson(stallStart);lastSample=Qpc();}
    }
    if(stallHandle)CloseHandle(stallHandle);return 0;
}
inline std::uint64_t Fnv40(const unsigned char* p){std::uint64_t h=0xcbf29ce484222325ULL;for(unsigned i=0;i<40;++i)h=(h^p[i])*0x100000001b3ULL;return h;}
// Before MH_EnableHook(MH_ALL_HOOKS). The watchdog thread starts once the frame hook exists.
inline bool InstallWatchdog(const std::wstring& folder,bool wanted){
    if(!wanted){watchReason="off";return false;}
    unsigned char head[40]{};
    if(!ReadBytes(game+FrameRva,head,40)||Fnv40(head)!=FrameFnv40){watchReason="pin_mismatch";return false;}
    if(MH_CreateHook(reinterpret_cast<void*>(game+FrameRva),reinterpret_cast<void*>(&FrameHook),reinterpret_cast<void**>(&frameOriginal))!=MH_OK){watchReason="hook_refused";return false;}
    logFolder=folder;watchThread=CreateThread(nullptr,0,&Watch,nullptr,0,nullptr);
    watchReason=watchThread?"installed":"thread_refused";return watchThread!=nullptr;
}

// ---------------------------------------------------------------- hook audit
struct AuditEntry {std::uintptr_t rva{};const char* name{};bool ours{};std::string state;};
inline std::vector<AuditEntry> audit;inline std::atomic<std::uint64_t> auditRuns{},auditChanges{},auditConflicts{};inline std::string auditJson="null";
inline void Audit(std::uintptr_t rva,const char* name,bool ours){audit.push_back({rva,name,ours,{}});}
// Every address the Join module may hook (some only on one role or behind a switch: clean then is fine), and the
// addresses Twelve Weeks hooks that later stages would use (owner tells whether the original mod or NdGameSdk got there).
inline void AuditDefaults(){
    if(!audit.empty())return;
    Audit(0x402a60,"npc-resolver",true);Audit(0xd64710,"task-get-current-symbol",true);Audit(0x1bcbd80,"darray-at",true);
    Audit(0x1486d20,"draw-control-flags",true);Audit(0x6295a0,"c-spawn-npc",true);Audit(0x104ddc0,"rogue-set-prng-seed",true);
    Audit(0x104c440,"run-info-setter",true);Audit(0x1650830,"broadcast-event (host)",true);Audit(0xfd9a00,"menu-new-run-next (join)",true);
    Audit(0x395360,"attack-dispatch",true);Audit(0x1699bd0,"segment-copy-out",true);Audit(0x615e10,"npc-input-producer",true);
    Audit(0x309810,"mover-location-stub",true);Audit(0x1602980,"layer-fade-request",true);Audit(0x16048d0,"layer-transition-request",true);
    Audit(0x1604a20,"layer-resolved-request",true);Audit(0x4d27c0,"infected-off-guard",true);Audit(0xe40a90,"melee-clip-check",true);
    Audit(0x187d0f0,"animate-body",true);Audit(0x1feb9a0,"health-apply-damage",true);Audit(0x1feb7d0,"health-predict",true);
    Audit(0x1fecf70,"health-set",true);Audit(0x17b9980,"enemy-pose-sync",true);Audit(0x1613510,"appearance-gate",true);
    Audit(0x1bc5290,"spawn-process (appearance)",true);Audit(0x509190,"runner-resolve",true);Audit(0x14cd790,"spawn-process (audio)",true);
    Audit(0x1643230,"leg-ray",true);Audit(0x189ef10,"segment-modifiers",true);
    Audit(FrameRva,"frame-heartbeat (r43)",true);Audit(0x14427a0,"create-anim-cmds census (r43)",true);
    Audit(0x1d59650,"update-root-locator",false);Audit(0x1d58840,"teleport-to-bound-frame (r47 count)",true);Audit(0x6a3170,"npc-leg-ik-mode (r47 guard)",true);
    Audit(0x4fc3a0,"npc-foot-plant-params (r47 guard)",true);Audit(0x11a0280,"bullet-hit-victim",false);Audit(0x1593350,"joypad-update",false);
    Audit(0x158eb70,"joypad-command-reader",false);Audit(0x167e1f0,"anim-table-lookup",false);Audit(0xe41b10,"find-melee-move",false);
    Audit(0x1ceb380,"post-anim-blending",false);Audit(0x1622850,"weapon-ik-feather-apply",false);Audit(0x9e1fb0,"fill-anim-cmd-bitstream",false);
    Audit(0xe79ec0,"start-melee-action",false);Audit(0x2b794e,"frame call site (e8 = clean)",false);
}
// follows jmp rel32 / jmp rel8 / jmp [rip] / mov rax|r11,imm64; jmp through private memory, at most 4 hops
inline std::string Describe(std::uintptr_t at,const std::vector<Module>& mods,bool& patched,std::string& owner){
    patched=false;owner.clear();std::string chain;std::uintptr_t cur=at;
    for(unsigned hop=0;hop<5;++hop){
        unsigned char b[16]{};if(!ReadBytes(cur,b,sizeof b))return chain.empty()?"unreadable":chain+" -> unreadable";
        std::uintptr_t next{};
        if(b[0]==0xE9){std::int32_t rel{};std::memcpy(&rel,b+1,4);next=cur+5+static_cast<std::intptr_t>(rel);}
        else if(b[0]==0xEB){next=cur+2+static_cast<std::intptr_t>(static_cast<std::int8_t>(b[1]));}
        else if(b[0]==0xFF&&b[1]==0x25){std::int32_t rel{};std::memcpy(&rel,b+2,4);std::uint64_t to{};if(!ReadBytes(cur+6+static_cast<std::intptr_t>(rel),&to,8))break;next=static_cast<std::uintptr_t>(to);}
        else if(b[0]==0x48&&b[1]==0xB8&&b[10]==0xFF&&b[11]==0xE0){std::memcpy(&next,b+2,8);}
        else if(b[0]==0x49&&b[1]==0xBB&&b[10]==0x41&&b[11]==0xFF&&b[12]==0xE3){std::memcpy(&next,b+2,8);}
        else break;
        if(!next)break;
        if(hop==0&&next>=game&&next<gameEnd)return "clean jmp -> "+Name(next,mods); // the game's own jump (a thunk), not a hook
        patched=true;chain+=(chain.empty()?"":" -> ")+Name(next,mods);cur=next;
        if(const auto* m=ModuleOf(next,mods)){owner=m->name;break;}
    }
    if(!patched){unsigned char b[5]{};ReadBytes(at,b,5);char t[24]{};std::snprintf(t,sizeof t,"clean %02x %02x %02x %02x %02x",b[0],b[1],b[2],b[3],b[4]);return t;}
    if(owner.empty())owner="private";return chain;
}
// phase: "before_enable", "after_enable", "periodic". Returns the change lines (JSONL) for the caller to append.
inline std::string RunAudit(const char* phase){
    RefreshModules();std::vector<Module> mods;AcquireSRWLockShared(&moduleLock);mods=modules;ReleaseSRWLockShared(&moduleLock);
    std::string selfName;if(const auto* m=ModuleOf(reinterpret_cast<std::uintptr_t>(self),mods))selfName=m->name;
    std::string lines,table;++auditRuns;
    for(auto& e:audit){bool patched{};std::string owner;const auto d=Describe(game+e.rva,mods,patched,owner);
        const bool mine=patched&&owner==selfName;const bool afterEnable=std::strcmp(phase,"before_enable")!=0;
        const bool conflict=e.ours&&afterEnable&&patched&&!mine;
        const auto state=d+(conflict?" [conflict]":"");
        const auto row="{\"rva\":\""+Hex(e.rva)+"\",\"name\":\""+e.name+"\",\"expected\":\""+(e.ours?"ours":"watch")+"\",\"patched\":"+(patched?"true":"false")
            +",\"owner\":\""+(patched?(mine?std::string("self"):owner):std::string())+"\",\"conflict\":"+(conflict?"true":"false")+",\"state\":\""+d+"\"}";
        if(!table.empty())table+=',';table+=row;
        if(state!=e.state){if(conflict)++auditConflicts;if(!e.state.empty()||patched){++auditChanges;
            lines+="{\"tick\":"+std::to_string(GetTickCount64())+",\"phase\":\""+phase+"\",\"entry\":"+row+"}\n";}e.state=state;}
    }
    auditJson="{\"phase\":\""+std::string(phase)+"\",\"self\":\""+selfName+"\",\"runs\":"+std::to_string(auditRuns.load())+",\"changes\":"+std::to_string(auditChanges.load())
        +",\"conflicts\":"+std::to_string(auditConflicts.load())+",\"entries\":["+table+"]}";
    return lines;
}

inline std::string Json(){
    const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
    std::string sl;for(const auto& s:slow){if(!s.tick.load())continue;if(!sl.empty())sl+=',';
        sl+="{\"rva\":\""+Hex(s.rva.load())+"\",\"ms\":"+std::to_string(s.ms.load())+",\"thread\":"+std::to_string(s.thread.load())+",\"tick\":"+std::to_string(s.tick.load())+"}";}
    std::string dd;const auto deadCount=(std::min)(deadObjects.load(),static_cast<std::uint64_t>(dead.size()));
    for(std::uint64_t i=0;i<deadCount;++i){const auto& d=dead[i];if(!d.tick.load())continue;if(!dd.empty())dd+=',';
        dd+="{\"actor\":\""+Hex(d.actor.load())+"\",\"vtable\":\""+Hex(d.vtable.load())+"\",\"caller\":\""+Hex(d.caller.load())+"\",\"tick\":"+std::to_string(d.tick.load())+"}";}
    std::string last;AcquireSRWLockShared(&lastLock);last=lastStall;ReleaseSRWLockShared(&lastLock);
    std::string ft;for(const auto& f:frameThreads){const auto id=f.id.load();if(!id)continue;if(!ft.empty())ft+=',';ft+="{\"thread\":"+std::to_string(id)+",\"beats\":"+n(f.beats)+"}";}
    return "{\"build\":\"r45\",\"watchdog\":{\"reason\":\""+std::string(watchReason)+"\",\"beats\":"+n(beats)+",\"mainThread\":"+std::to_string(mainThread.load())
        +",\"lastBeatThread\":"+std::to_string(lastBeatThread.load())+",\"frameThreads\":["+ft+"],\"frameThreadOverflow\":"+n(frameThreadOverflow)
        +",\"beatOtherThread\":"+n(beatOtherThread)+",\"stalls\":"+n(stalls)+",\"openLines\":"+n(openLines)+",\"stallLines\":"+n(stallLines)+",\"longestMs\":"+n(longestMs)
        +",\"samples\":"+n(samples)+",\"suspendFailed\":"+n(suspendFailed)+",\"contextFailed\":"+n(contextFailed)+",\"stackUnreadable\":"+n(stackUnreadable)+",\"last\":"+last+"}"
        +",\"natives\":{\"calls\":"+n(nativeCalls)+",\"totalUs\":"+n(nativeTotalUs)+",\"maxUs\":"+n(nativeMaxUs)+",\"maxRva\":\""+Hex(nativeMaxRva.load())+"\",\"slow\":"+n(nativeSlow)+",\"recentSlow\":["+sl+"]}"
        +",\"deadObjects\":{\"resolved\":"+n(resolved)+",\"notVtable\":"+n(deadObjects)+",\"first\":["+dd+"]}"
        +",\"hookAudit\":{\"runs\":"+n(auditRuns)+",\"changes\":"+n(auditChanges)+",\"conflicts\":"+n(auditConflicts)+"}}";
}
}
