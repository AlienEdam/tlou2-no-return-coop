// Out-of-process diagnostics for the game which started this helper. It never sets a
// thread context. Suspend only long enough to copy that thread's registers and stack.
#include "result_trace_file.hpp"
#include "../src/freeze_client.hpp"
#include "../src/crash_freeze.hpp"
#include "../src/freeze_worker.hpp"
#include "../src/crash_upload.hpp"
#include <dbghelp.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <vector>
#include <memory>
#include <thread>
#include <deque>
#include "camera_fault_sample.hpp"
#include "application_error.hpp"
#include "exit_evidence.hpp"

namespace fx=standalone::freeze;
using fx::Word;
namespace fs=std::filesystem;
struct Handle {
    HANDLE h{};
    explicit Handle(HANDLE v=nullptr):h(v){}
    ~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    Handle(const Handle&)=delete;
    explicit operator bool()const{return h&&h!=INVALID_HANDLE_VALUE;}
};
struct Module { std::wstring path; Word base{}; DWORD size{},timestamp{},checksum{}; };
struct Thread {
    DWORD tid{},error{}; std::wstring name; CONTEXT ctx{};
    std::vector<BYTE> stack;
};
struct Mark {
    Word serial{}; std::array<Word,16> data{};
};
Mark Last(const fx::Shared& s){
    Mark out{};
    const auto next=s.events.next.load();
    for(Word i=next;i&&next-i<512;--i){
        const auto& slot=s.events.slots[(i-1)%512];
        if(slot.tag.load()!=i*2)continue;
        for(size_t k=0;k<out.data.size();++k)out.data[k]=slot.values[k].load();
        if(slot.tag.load()==i*2){out.serial=i;break;}
    }
    return out;
}
DWORD ParentPid(){
    Handle all(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
    PROCESSENTRY32W e{};e.dwSize=sizeof(e);
    if(all&&Process32FirstW(all.h,&e))do{
        if(e.th32ProcessID==GetCurrentProcessId())return e.th32ParentProcessID;
    }while(Process32NextW(all.h,&e));
    return 0;
}
template<class T> bool ReadValue(HANDLE process,Word address,T& value){
    SIZE_T n{};
    return ReadProcessMemory(process,reinterpret_cast<const void*>(address),&value,sizeof(T),&n)&&n==sizeof(T);
}
std::vector<Module> Modules(HANDLE process,DWORD pid){
    std::vector<Module> out;
    for(unsigned attempt=0;attempt<3&&out.empty();++attempt){
        Handle list(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid));
        MODULEENTRY32W e{};e.dwSize=sizeof(e);
        if(list&&Module32FirstW(list.h,&e))do{
            Module m{e.szExePath,reinterpret_cast<Word>(e.modBaseAddr),e.modBaseSize};
            IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
            if(ReadValue(process,m.base,dos)&&dos.e_magic==IMAGE_DOS_SIGNATURE&&dos.e_lfanew>0&&
               static_cast<DWORD>(dos.e_lfanew)<m.size&&ReadValue(process,m.base+dos.e_lfanew,nt)&&nt.Signature==IMAGE_NT_SIGNATURE){
                m.timestamp=nt.FileHeader.TimeDateStamp;m.checksum=nt.OptionalHeader.CheckSum;
            }
            out.push_back(std::move(m));
        }while(Module32NextW(list.h,&e));
    }
    return out;
}
Thread CaptureThread(HANDLE process,DWORD pid,DWORD tid){
    Thread t{};t.tid=tid;
    Handle h(OpenThread(THREAD_QUERY_INFORMATION|THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT,FALSE,tid));
    if(!h||GetProcessIdOfThread(h.h)!=pid){t.error=GetLastError();return t;}
    PWSTR label{};
    if(SUCCEEDED(GetThreadDescription(h.h,&label))&&label){t.name=label;LocalFree(label);}
    t.stack.resize(64*1024);
    SIZE_T copied{};
    if(SuspendThread(h.h)==DWORD(-1)){t.error=GetLastError();t.stack.clear();return t;}
    {
        struct Resume {HANDLE h;~Resume(){ResumeThread(h);}} resume{h.h};
        t.ctx.ContextFlags=CONTEXT_FULL;
        if(!GetThreadContext(h.h,&t.ctx))t.error=GetLastError();
        else {
            const auto sp=reinterpret_cast<const void*>(t.ctx.Rsp);
            MEMORY_BASIC_INFORMATION region{};
            if(VirtualQueryEx(process,sp,&region,sizeof(region))&&region.State==MEM_COMMIT){
                const auto end=reinterpret_cast<Word>(region.BaseAddress)+region.RegionSize;
                const auto count=(std::min)(static_cast<Word>(t.stack.size()),end-t.ctx.Rsp);
                if(!ReadProcessMemory(process,sp,t.stack.data(),static_cast<SIZE_T>(count),&copied))t.error=GetLastError();
            }else t.error=ERROR_PARTIAL_COPY;
        }
    }
    t.stack.resize(copied);return t;
}
struct Sample {
    Word tick{},beat{},closed{},encounter{};
    Mark mark; std::array<Word,3> roles{};std::vector<Word> render;
    std::vector<Thread> threads;
    std::string cameraFaults{"[]"};
};
Sample Capture(HANDLE process,DWORD pid,const fx::Shared& s){
    Sample a{};a.tick=GetTickCount64();a.beat=s.frame.load();a.encounter=s.encounter.load();a.mark=Last(s);
    for(size_t i=0;i<a.roles.size();++i)a.roles[i]=s.threads[i].load();
    for(auto& cell:s.render)if(auto id=cell.load())a.render.push_back(id);
    Handle list(CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0));
    THREADENTRY32 e{};e.dwSize=sizeof(e);
    if(list&&Thread32First(list.h,&e))do{
        if(e.th32OwnerProcessID==pid)a.threads.push_back(CaptureThread(process,pid,e.th32ThreadID));
    }while(Thread32Next(list.h,&e));
    return a;
}
// Inspect copies after all threads have resumed. There is no extra thread suspension.
void CameraFaults(HANDLE process, Word image, Sample& sample) {
    if (!image) return;
    std::ostringstream out;
    out << '[';
    unsigned written{};
    for (size_t i=0; i<sample.threads.size() && i<256 && written<2; ++i) {
        const auto& thread=sample.threads[i];
        const auto request=camera_fault_sample::Find(thread.stack,image);
        if (!request) continue;
        // The sampler register layout belongs to the pinned stock body.
        std::array<BYTE,0xc8> code{};
        if (!ReadValue(process,image+0xedd010,code)) break;
        Word hash=14695981039346656037ull;
        for (const auto byte:code) hash=(hash^byte)*1099511628211ull;
        if (hash!=0xd3b019aaa997278cull) break;
        if (written++) out << ',';
        out << "{\"threadId\":" << thread.tid << ",\"readTick\":" << GetTickCount64() << ",\"participants\":";
        camera_fault_sample::Write(out,*request,image,[&](Word address,auto& value) {
            return ReadValue(process,address,value);
        });
        out << '}';
    }
    out << ']';
    sample.cameraFaults=out.str();
}
std::string Utf8(const std::wstring& s){
    if(s.empty())return {};
    const auto len=static_cast<int>(s.size());
    const int n=WideCharToMultiByte(CP_UTF8,0,s.data(),len,nullptr,0,nullptr,nullptr);
    std::string out(n,' ');WideCharToMultiByte(CP_UTF8,0,s.data(),len,out.data(),n,nullptr,nullptr);return out;
}
void Quoted(std::ostream& out,const std::string& s){
    out<<'"';for(unsigned char c:s){if(c=='"'||c=='\\')out<<'\\';if(c>=32)out<<char(c);}out<<'"';
}
const char* Name(Word op){return op<fx::names.size()?fx::names[static_cast<size_t>(op)]:"unknown";}
std::string MarkerJson(const Sample& a){
    const auto& m=a.mark.data;std::ostringstream o;
    o<<"{\"eventSerial\":"<<a.mark.serial<<",\"encounter\":"<<a.encounter<<",\"tick\":"<<m[0]
     <<",\"threadId\":"<<m[1]<<",\"callbackId\":"<<m[3]<<",\"serviceId\":"<<m[4]<<",\"invocationId\":"<<m[5]
     <<",\"frameSerial\":"<<m[6]<<",\"symbol\":"<<m[7]<<",\"spawner\":"<<m[8]<<",\"occurrence\":"<<m[9]
     <<",\"episode\":"<<m[10]<<",\"phase\":"<<m[11]<<",\"wire\":"<<m[12]<<",\"event\":\""<<Name(m[13])
     <<"\",\"entry\":"<<(m[14]?"true":"false")<<",\"open\":\""<<Name(m[15])<<"\"}";return o.str();
}
// Standard Windows minidump streams. Sizes are bounded by thread count and a 64 KiB
// committed stack window. No heap enumeration, symbol lookup or native call is on this path.
struct DumpBuffer {
    std::vector<BYTE> bytes;
    RVA Space(size_t n){while(bytes.size()%4)bytes.push_back(0);const auto pos=static_cast<RVA>(bytes.size());bytes.resize(pos+n);return pos;}
    template<class T> void At(RVA at,const T& v){std::memcpy(bytes.data()+at,&v,sizeof(v));}
    RVA Data(const void* p,size_t n){auto pos=Space(n);if(n)std::memcpy(bytes.data()+pos,p,n);return pos;}
    RVA String(const std::wstring& s){
        DWORD len=static_cast<DWORD>(s.size()*sizeof(wchar_t));RVA pos=Space(sizeof(len)+len+2);
        At(pos,len);std::memcpy(bytes.data()+pos+sizeof(len),s.c_str(),len);return pos;
    }
};
bool Publish(const fs::path& dest,const void* data,size_t n){
    auto tmp=dest;tmp+=L".partial";
    {std::ofstream file(tmp,std::ios::binary|std::ios::trunc);
     file.write(static_cast<const char*>(data),static_cast<std::streamsize>(n));file.close();if(!file)return false;}
    return MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE;
}
bool Dump(const fs::path& path,DWORD pid,const std::vector<Module>& modules,const Sample& a){
    DumpBuffer b;MINIDUMP_HEADER header{};header.Signature=MINIDUMP_SIGNATURE;header.Version=MINIDUMP_VERSION;
    header.NumberOfStreams=5;header.TimeDateStamp=static_cast<ULONG32>(std::time(nullptr));
    b.Space(sizeof(header));header.StreamDirectoryRva=b.Space(5*sizeof(MINIDUMP_DIRECTORY));b.At(0,header);
    unsigned ix{};
    auto stream=[&](ULONG32 kind,size_t n){const auto p=b.Space(n);
        MINIDUMP_DIRECTORY d{kind,{static_cast<ULONG32>(n),p}};b.At(header.StreamDirectoryRva+ix++*static_cast<RVA>(sizeof(d)),d);return p;};
    MINIDUMP_SYSTEM_INFO sys{};sys.ProcessorArchitecture=PROCESSOR_ARCHITECTURE_AMD64;sys.PlatformId=VER_PLATFORM_WIN32_NT;
    SYSTEM_INFO si{};GetNativeSystemInfo(&si);sys.NumberOfProcessors=static_cast<UCHAR>(si.dwNumberOfProcessors);sys.MajorVersion=10;
    auto pos=stream(SystemInfoStream,sizeof(sys));sys.CSDVersionRva=b.String(L"");b.At(pos,sys);
    MINIDUMP_MISC_INFO misc{};misc.SizeOfInfo=sizeof(misc);misc.Flags1=MINIDUMP_MISC1_PROCESS_ID;misc.ProcessId=pid;
    pos=stream(MiscInfoStream,sizeof(misc));b.At(pos,misc);
    DWORD count=static_cast<DWORD>(modules.size());
    pos=stream(ModuleListStream,4+count*sizeof(MINIDUMP_MODULE));b.At(pos,count);pos+=4;
    for(const auto& m:modules){MINIDUMP_MODULE row{};row.BaseOfImage=m.base;row.SizeOfImage=m.size;
        row.TimeDateStamp=m.timestamp;row.CheckSum=m.checksum;row.ModuleNameRva=b.String(m.path);b.At(pos,row);pos+=sizeof(row);}
    count=static_cast<DWORD>(a.threads.size());pos=stream(ThreadListStream,4+count*sizeof(MINIDUMP_THREAD));b.At(pos,count);pos+=4;
    for(const auto& t:a.threads){MINIDUMP_THREAD row{};row.ThreadId=t.tid;
        if(t.ctx.Rip){
            row.ThreadContext={sizeof(CONTEXT),b.Data(&t.ctx,sizeof(CONTEXT))};row.Stack.StartOfMemoryRange=t.ctx.Rsp;
            row.Stack.Memory={static_cast<ULONG32>(t.stack.size()),b.Data(t.stack.data(),t.stack.size())};
        }
        b.At(pos,row);pos+=sizeof(row);}
    const auto comment=MarkerJson(a);pos=stream(CommentStreamA,comment.size()+1);
    std::memcpy(b.bytes.data()+pos,comment.c_str(),comment.size()+1);
    return !a.threads.empty()&&!modules.empty()&&Publish(path,b.bytes.data(),b.bytes.size());
}
#include "freeze_unwind.inl"

namespace reports=standalone::reports;
int wmain(int argc,wchar_t** argv){
    if(argc!=3)return 2;
    const auto pid=static_cast<DWORD>(std::wcstoull(argv[1],nullptr,10));const Word birth=std::wcstoull(argv[2],nullptr,10);
    if(!pid||!birth)return 3;
    const auto stem=fx::Stem(pid,birth);
    namespace evidence=standalone::exit_receipt;
    auto& receipt=evidence::Open(stem+L".exit.bin",pid,birth,false);
    receipt.started=GetTickCount64();
    const auto fail=[&](int stage){receipt.startError=GetLastError();receipt.stage=100+stage;return stage;};
    if(ParentPid()!=pid)return fail(3);
    Handle process(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid));
    if(!process||fx::Birth(process.h)!=birth)return fail(4);
    Handle file(CreateFileW((stem+L".bin").c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr));
    if(!file)return fail(5);
    Handle mapping(CreateFileMappingW(file.h,nullptr,PAGE_READONLY,0,0,nullptr));if(!mapping)return fail(6);
    const auto* s=static_cast<const fx::Shared*>(MapViewOfFile(mapping.h,FILE_MAP_READ,0,0,sizeof(fx::Shared)));
    if(!s||s->magic.load()!=fx::Magic||s->version.load()!=fx::Format||s->pid.load()!=pid||s->birth.load()!=birth)return fail(7);
    auto modules=Modules(process.h,pid);
    Word changed=GetTickCount64();
    Handle reportMap(OpenFileMappingW(FILE_MAP_READ,FALSE,reports::MappingName(pid,birth).c_str()));
    const auto* channel=reportMap?static_cast<const reports::Capture*>(
        MapViewOfFile(reportMap.h,FILE_MAP_READ,0,0,sizeof(reports::Capture))):nullptr;
    fs::path reportsRoot,ini;
    if(channel&&channel->ready.load(std::memory_order_acquire)==1){
        try {
            std::wstring exe(32768,L'\0');
            DWORD n=static_cast<DWORD>(exe.size());
            if(QueryFullProcessImageNameW(process.h,0,exe.data(),&n)){
                exe.resize(n);
                ini=coop_profile::ReadPath(fs::current_path());
                reportsRoot=fs::path(exe).parent_path()/L"NoReturnCrashReports";
            }
        }catch(...){}
    }
    reports::LocalDiagnostic lastFreeze;
    reports::PublicFreezes writer([&](const auto& snap){
        const auto zip=reports::Save(reportsRoot,ini,snap);
        lastFreeze.SaveFor(zip,ini,snap.allowed);
    });
    std::jthread uploads;
    if(!reportsRoot.empty()&&channel->birth==birth&&channel->allowed.load())try {
        uploads=std::jthread([&](std::stop_token stop){
            try {
                reports::UploadReports(reportsRoot,ini,{*channel,process.h,stop},reports::Transport{});
            }catch(...){}
        });
    }catch(...){} // Upload failure must leave private and public capture available.
    Word armed{},lastIncidentBeat{};
    const auto* local=channel&&channel->ready.load()==1&&channel->birth==birth?&channel->localExit:nullptr;
    evidence::Heartbeat(receipt,process.h,GetTickCount64());
    std::deque<std::wstring> retained;
    DWORD wait{};
    while((wait=WaitForSingleObject(process.h,40))==WAIT_TIMEOUT){
        const Word encounter=s->encounter.load(),beat=s->frame.load(),since=s->since.load(),now=GetTickCount64();
        if(now-receipt.heartbeat>=250)evidence::Heartbeat(receipt,process.h,now);
        // Do not start a freeze dump during a confirmed process exit.
        if(local&&channel->results.closing.load())continue;
        if(!encounter||!beat||beat<since){armed=0;continue;}
        if(encounter!=armed){
            auto current=Modules(process.h,pid);
            if(!current.empty()){
                if(evidence::Changed(modules,current))changed=GetTickCount64();
                modules=std::move(current);
            }
            armed=encounter;
        }
        if(now<beat||now-beat<fx::ThresholdMs||beat==lastIncidentBeat||s->frame.load()!=beat||s->encounter.load()!=encounter)continue;
        // A current signed call must still be captured when a previously observed pause is stale.
        if(fx::PausedAt(*s,beat)&&Last(*s).data[15]<static_cast<Word>(fx::Op::Collect))continue;
        const bool consent=channel&&channel->allowed.load();
        const auto captured=reports::FileTimeNow();
        auto a=Capture(process.h,pid,*s);
        if(a.beat!=beat||a.encounter!=encounter||s->frame.load()!=beat||
           (fx::PausedAt(*s,beat)&&a.mark.data[15]<static_cast<Word>(fx::Op::Collect)))continue;
        CameraFaults(process.h,s->gameBase.load(),a);
        lastIncidentBeat=beat;
        const auto incident=stem+L"."+std::to_wstring(beat);
        const auto first=incident+L".1",second=incident+L".2";
        bool firstOk{};
        auto writeFirst=[&]{firstOk=Dump(first+L".dmp",pid,modules,a);a.closed=GetTickCount64();};
        std::jthread firstWriter;
        try {firstWriter=std::jthread(writeFirst);} catch(const std::system_error&) {writeFirst();}
        const auto due=a.tick+fx::SampleGapMs;const auto now2=GetTickCount64();
        if(now2<due)WaitForSingleObject(process.h,static_cast<DWORD>(due-now2));
        auto b=Capture(process.h,pid,*s);
        CameraFaults(process.h,s->gameBase.load(),b);
        const bool secondOk=Dump(second+L".dmp",pid,modules,b);b.closed=GetTickCount64();
        if(firstWriter.joinable())firstWriter.join();

        // First close both independent snapshots, then decode only their saved stacks and disk images.
        Symbols symbols(process.h,modules);
        const bool stacksA=Stacks(first+L".json",a,symbols,firstOk);
        const bool stacksB=Stacks(second+L".json",b,symbols,secondOk);
        if(firstOk&&secondOk&&stacksA&&stacksB){
            retained.push_back(incident);
            if(retained.size()>3){
                for(const auto* suffix:{L".1.dmp",L".2.dmp",L".1.json",L".2.json"})
                    DeleteFileW((retained.front()+suffix).c_str());
                retained.pop_front();
            }
        }
        if(!reportsRoot.empty())try {
            auto snap=reports::SnapshotOf(reports::Frozen(a,modules),*channel,*s,consent,captured);
            const auto image=s->gameBase.load();
            if(image&&s->frame.load()==beat&&s->encounter.load()==encounter){
                const auto jobs=reports::waits::Capture(image,GetTickCount64(),beat,
                    [&](Word address,auto& value){return address>=0x10000&&ReadValue(process.h,address,value);});
                if(reports::IncidentWorkerHint(a,b,image,jobs,beat,encounter)&&
                   s->frame.load()==beat&&s->encounter.load()==encounter)reports::WithWorkerHint(snap.metadata);
            }
            writer.Submit(std::move(snap));
        }catch(...){}
    }
    DWORD code{};
    receipt.wait=wait;
    if(wait==WAIT_FAILED)receipt.waitError=GetLastError();
    receipt.secondWait=WaitForSingleObject(process.h,0);
    if(receipt.secondWait==WAIT_FAILED)receipt.secondWaitError=GetLastError();
    const bool exited=receipt.secondWait==WAIT_OBJECT_0&&GetExitCodeProcess(process.h,&code);
    if(receipt.secondWait==WAIT_OBJECT_0&&!exited)receipt.codeError=GetLastError();
    receipt.codeRead=exited?1:receipt.secondWait==WAIT_OBJECT_0?2:0;receipt.code=code;
    evidence::ExitTime(receipt,reports::FileTimeNow(),[&](FILETIME& end){
        FILETIME start{},kernel{},user{};
        return GetProcessTimes(process.h,&start,&end,&kernel,&user);
    });
    if(channel){
        const auto at=GetTickCount64();
        if(local&&receipt.secondWait==WAIT_OBJECT_0)evidence::Finish(receipt,*local,modules,at,changed);
        receipt.hint=channel->exception.load();receipt.hintTick=channel->observedAt.load();
        if(receipt.hintTick&&at>=receipt.hintTick)receipt.age=at-receipt.hintTick;
        receipt.recent=exited&&reports::Recent(*channel,code,at);
    }
    if(local&&receipt.secondWait==WAIT_OBJECT_0)try {
        standalone::result_trace::Save(stem+L".results.jsonl",channel->results,pid,birth,receipt.exitTime,receipt.observedTick);
    }catch(...){ /* The normal exit receipt is independent of this private stream. */ }
    const auto exitCode=exited?std::optional<DWORD>(code):std::nullopt;
    reports::fault::Marker marker;
    if(receipt.secondWait==WAIT_OBJECT_0&&reports::fault::NeedsLookup(exitCode,channel,birth)){
        DWORD error{};
        marker=reports::fault::Find(pid,birth,modules,error);
        receipt.eventError=error;
        receipt.unhandledOffset=marker.offset;
        receipt.unhandledImage=marker.site.image;
        receipt.unhandledCode=marker.code;
    }
    const bool eligible=reports::fault::Eligible(exitCode,marker);
    receipt.eligible=eligible;
    if(!reportsRoot.empty())evidence::Path(receipt,reportsRoot);
    else if(eligible)receipt.error=ERROR_PATH_NOT_FOUND;
    if(!reportsRoot.empty()&&eligible)try {
        const bool recent=receipt.recent!=0;
        const auto incident=reports::fault::Report(marker,*channel,code,modules,recent);
        const bool allowed=reports::fault::AllowUpload(incident,*channel,recent);
        const auto snap=reports::SnapshotOf(incident,*channel,*s,allowed,reports::FileTimeNow(),exitCode);
        const auto zip=reports::Save(reportsRoot,ini,snap,&receipt);
        reports::LocalDiagnostic{}.SaveFor(zip,ini,allowed,exitCode);
    }catch(const std::system_error& e){receipt.error=e.code().value();if(!receipt.save)receipt.save=2;}
    catch(...){receipt.error=ERROR_UNHANDLED_EXCEPTION;if(!receipt.save)receipt.save=2;}
    receipt.finished=GetTickCount64();
    receipt.outsidePossible=evidence::OutsidePossible(receipt);
    if(&receipt!=&evidence::empty){
        FlushViewOfFile(&receipt,sizeof(receipt));
        // Release our writable view before the exclusive retention check.
        evidence::current.store(nullptr);
        UnmapViewOfFile(&receipt);
    }
    try {evidence::Prune(fs::current_path());}catch(...){}
    // Exit evidence is already saved. Join before releasing the read-only view.
    if(uploads.joinable()){uploads.request_stop();uploads.join();}
    if(writer.worker.joinable()){writer.worker.request_stop();writer.worker.join();}
    if(exited)try {lastFreeze.Exit(code);}catch(...){}
    if(channel)UnmapViewOfFile(channel);
    return 0;
}
