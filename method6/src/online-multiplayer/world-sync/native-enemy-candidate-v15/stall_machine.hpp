#pragma once
// Diagnostics kit (2026-11-20): what the PC and the game process did during a stall of the diagnostics_r43.hpp watchdog. The
// watchdog keeps a reading every 40 ms while frames run and pairs the last one taken before the stall began with one at its end
// (and at each "open" line). Fields: system CPU busy % (all processes, all cores), the game's share and everyone else's, the game's
// CPU ms, disk reads / writes and page faults of the game process, working set and commit. Tells a freeze apart: the PC busy with
// other work, the game paging or reading, or everything idle (waiting on the GPU, a lock or a timer).
// r48 play 1: P1 froze 15 times in the fight with every sampled thread waiting, so stacks alone could not name a cause.
// Watchdog thread only; no locks, no allocation except the result string.
#include <windows.h>
#include <psapi.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace nr_diag {

struct Machine {
    std::uint64_t idle{},kernel{},user{},procKernel{},procUser{},readBytes{},writeBytes{},readOps{},writeOps{},faults{},workingSet{},commit{};bool ok{};
};
inline std::uint64_t FileTime64(const FILETIME& f){return (static_cast<std::uint64_t>(f.dwHighDateTime)<<32)|f.dwLowDateTime;}
inline Machine MachineNow(){
    Machine m{};FILETIME i{},k{},u{},c{},e{},pk{},pu{};
    if(!GetSystemTimes(&i,&k,&u)||!GetProcessTimes(GetCurrentProcess(),&c,&e,&pk,&pu))return m;
    m.idle=FileTime64(i);m.kernel=FileTime64(k);m.user=FileTime64(u);m.procKernel=FileTime64(pk);m.procUser=FileTime64(pu);
    IO_COUNTERS io{};
    if(GetProcessIoCounters(GetCurrentProcess(),&io)){m.readBytes=io.ReadTransferCount;m.writeBytes=io.WriteTransferCount;m.readOps=io.ReadOperationCount;m.writeOps=io.WriteOperationCount;}
    PROCESS_MEMORY_COUNTERS_EX pm{};pm.cb=sizeof pm;
    if(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pm),sizeof pm)){
        m.faults=pm.PageFaultCount;m.workingSet=pm.WorkingSetSize;m.commit=pm.PrivateUsage;}
    m.ok=true;return m;
}
inline std::uint64_t Up(std::uint64_t from,std::uint64_t to){return to>from?to-from:0;}
// GetSystemTimes' kernel time includes idle time.
inline std::string MachineDelta(const Machine& a,const Machine& b){
    if(!a.ok||!b.ok)return "null";
    const double total=static_cast<double>(Up(a.kernel,b.kernel)+Up(a.user,b.user)),idle=static_cast<double>(Up(a.idle,b.idle));
    const double game=static_cast<double>(Up(a.procKernel,b.procKernel)+Up(a.procUser,b.procUser));
    const double busyPct=total>0?100.0*(total-idle)/total:0.0,gamePct=total>0?100.0*game/total:0.0;
    char s[420]{};
    std::snprintf(s,sizeof s,"{\"systemBusyPct\":%.1f,\"gamePct\":%.1f,\"otherPct\":%.1f,\"gameCpuMs\":%.0f,\"readMB\":%.2f,\"readOps\":%llu,"
        "\"writeMB\":%.2f,\"pageFaults\":%llu,\"workingSetMB\":%.0f,\"commitMB\":%.0f}",
        busyPct,gamePct,busyPct>gamePct?busyPct-gamePct:0.0,game/10000.0,static_cast<double>(Up(a.readBytes,b.readBytes))/1048576.0,
        static_cast<unsigned long long>(Up(a.readOps,b.readOps)),static_cast<double>(Up(a.writeBytes,b.writeBytes))/1048576.0,
        static_cast<unsigned long long>(Up(a.faults,b.faults)),static_cast<double>(b.workingSet)/1048576.0,static_cast<double>(b.commit)/1048576.0);
    return s;
}
// The watchdog's ring of recent readings (newest overwrites oldest) and the one taken last before `qpc`.
struct MachineRing {
    struct Entry {std::uint64_t qpc{};Machine m{};};
    Entry e[16]{};unsigned next{};
    void Add(std::uint64_t qpc){e[next++%16]={qpc,MachineNow()};}
    Machine Before(std::uint64_t qpc)const{
        const Entry* best=nullptr;const Entry* oldest=nullptr;
        for(const auto& x:e){if(!x.qpc)continue;if(!oldest||x.qpc<oldest->qpc)oldest=&x;if(x.qpc<=qpc&&(!best||x.qpc>best->qpc))best=&x;}
        return best?best->m:oldest?oldest->m:MachineNow();
    }
};

// r87 (r86 duo test: this PC froze 14 times in a fight with other programs at 30-82 % CPU and nothing named them): CPU per
// process from the moment the watchdog sees a stall (StallMs in) to the line it writes, the OtherTop busiest processes other
// than the game. NtQuerySystemInformation(SystemProcessInformation) reads every process's times without opening it (protected
// ones such as Memory Compression too). Two queries per stall, into one buffer reserved on first use; watchdog thread only.
struct NrUnicode {USHORT length;USHORT maximum;PWSTR buffer;};
struct ProcInfo { // the documented head of SYSTEM_PROCESS_INFORMATION (x64)
    ULONG next;ULONG threads;LARGE_INTEGER privateWs;ULONG hardFaults;ULONG threadsPeak;ULONGLONG cycles;
    LARGE_INTEGER create,user,kernel;NrUnicode image;LONG basePriority;HANDLE pid;
};
static_assert(offsetof(ProcInfo,image)==0x38&&offsetof(ProcInfo,pid)==0x50,"SYSTEM_PROCESS_INFORMATION head");
class BusyProcesses {
    struct Row {std::uint64_t pid{},create{},cpu{},hard{};char name[48]{};};
    static constexpr unsigned MaxRows=1024,OtherTop=3,MaxTop=64;
    using Query=LONG(NTAPI*)(ULONG,PVOID,ULONG,PULONG);
    Query query_{};unsigned char* buffer_{};ULONG size_{};Row at_[MaxRows]{};unsigned count_{};std::uint64_t atTick_{};bool tried_{};
    char topName_[48]{}; // r92: the busiest other process of the last TopSince (stats panel)
    static void Name(const NrUnicode& u,char* out,unsigned cap){
        out[0]=0;if(!u.buffer||!u.length){std::snprintf(out,cap,"%s","system");return;}
        const int n=WideCharToMultiByte(CP_UTF8,0,u.buffer,u.length/2,out,static_cast<int>(cap)-1,nullptr,nullptr);out[n>0?n:0]=0;
        for(unsigned i=0;out[i];++i)if(out[i]=='"'||out[i]=='\\'||static_cast<unsigned char>(out[i])<0x20)out[i]='_';
    }
    // Fills rows (up to MaxRows, this process left out); false when the query fails.
    bool Read(Row* rows,unsigned& count){
        count=0;if(!tried_){tried_=true;if(const auto nt=GetModuleHandleW(L"ntdll.dll"))query_=reinterpret_cast<Query>(GetProcAddress(nt,"NtQuerySystemInformation"));}
        if(!query_)return false;
        for(int attempt=0;attempt<2;++attempt){
            if(!buffer_){size_=1u<<20;buffer_=static_cast<unsigned char*>(VirtualAlloc(nullptr,size_,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));if(!buffer_)return false;}
            ULONG need{};const LONG st=query_(5,buffer_,size_,&need);
            if(st==static_cast<LONG>(0xC0000004)&&need>size_&&need<=(8u<<20)&&!attempt){VirtualFree(buffer_,0,MEM_RELEASE);buffer_=nullptr;size_=0;
                const ULONG grow=need+(64u<<10);buffer_=static_cast<unsigned char*>(VirtualAlloc(nullptr,grow,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));if(!buffer_)return false;size_=grow;continue;}
            if(st<0)return false;break;}
        const auto self=static_cast<std::uint64_t>(GetCurrentProcessId());
        for(ULONG offset=0;count<MaxRows;){
            if(offset+sizeof(ProcInfo)>size_)break;const auto* pi=reinterpret_cast<const ProcInfo*>(buffer_+offset);
            const auto pid=reinterpret_cast<std::uint64_t>(pi->pid);
            if(pid&&pid!=self){Row& r=rows[count++];r.pid=pid;r.create=static_cast<std::uint64_t>(pi->create.QuadPart);
                r.cpu=static_cast<std::uint64_t>(pi->user.QuadPart)+static_cast<std::uint64_t>(pi->kernel.QuadPart);r.hard=pi->hardFaults;Name(pi->image,r.name,sizeof r.name);}
            if(!pi->next)break;offset+=pi->next;}
        return true;
    }
public:
    const char* TopName()const{return topName_;}
    // The stall was seen: the first snapshot.
    void Mark(){unsigned n{};if(Read(at_,n)){count_=n;atTick_=GetTickCount64();}else{count_=0;atTick_=0;}}
    // The busiest other processes since Mark(), as JSON: [{"name":..,"pid":..,"cpuMs":..,"pct":..,"hardFaults":..}] (pct: of all cores).
    std::string TopSince(unsigned limit=OtherTop){
        if(!atTick_)return "null";if(limit>MaxTop)limit=MaxTop;static Row now[MaxRows];unsigned n{};if(!Read(now,n))return "null";
        const auto windowMs=GetTickCount64()-atTick_;SYSTEM_INFO si{};GetSystemInfo(&si);const double cores=si.dwNumberOfProcessors?si.dwNumberOfProcessors:1;
        struct Top {const Row* row{};std::uint64_t cpu{},hard{};} top[MaxTop]{};
        for(unsigned i=0;i<n;++i){const Row& r=now[i];const Row* before=nullptr;
            for(unsigned j=0;j<count_;++j)if(at_[j].pid==r.pid&&at_[j].create==r.create){before=&at_[j];break;}
            if(!before)continue;const auto cpu=r.cpu>before->cpu?r.cpu-before->cpu:0,hard=r.hard>before->hard?r.hard-before->hard:0;
            for(unsigned k=0;k<limit;++k)if(cpu>top[k].cpu){for(unsigned m=limit-1;m>k;--m)top[m]=top[m-1];top[k]={&r,cpu,hard};break;}}
        topName_[0]=0;if(top[0].row)std::snprintf(topName_,sizeof topName_,"%s",top[0].row->name);
        std::string out="{\"windowMs\":"+std::to_string(windowMs)+",\"top\":[";bool first=true;
        for(unsigned k=0;k<limit;++k){const auto& t=top[k];if(!t.row)continue;char s[200]{};const double ms=t.cpu/10000.0;
            std::snprintf(s,sizeof s,"%s{\"name\":\"%s\",\"pid\":%llu,\"cpuMs\":%.0f,\"pct\":%.1f,\"hardFaults\":%llu}",first?"":",",t.row->name,
                static_cast<unsigned long long>(t.row->pid),ms,windowMs?100.0*ms/(static_cast<double>(windowMs)*cores):0.0,static_cast<unsigned long long>(t.hard));
            out+=s;first=false;}
        return out+"]}";
    }
};

} // namespace nr_diag
