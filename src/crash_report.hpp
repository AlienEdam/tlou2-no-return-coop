// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_profile.hpp"
#include "crash_capture.hpp"
#include "freeze_telemetry.hpp"
#include "standalone_version.hpp"
#include <dbghelp.h>
#include <algorithm>
#include <charconv>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <optional>
#include <vector>

namespace standalone::reports {
namespace fs=std::filesystem;
using Bytes=std::vector<unsigned char>;
constexpr size_t UploadLimit=256*1024;
constexpr wchar_t Section[]=L"NoReturnCoop";
inline std::wstring Option(const fs::path& path,const wchar_t* key){
    wchar_t value[1024]{};
    const DWORD n=GetPrivateProfileStringW(coop_profile::Section(path.c_str()),key,L"",value,static_cast<DWORD>(std::size(value)),path.c_str());
    return n<std::size(value)-1?std::wstring(value,n):std::wstring{};
}
inline bool Enabled(const fs::path& ini){return Option(ini,L"CrashUpload")==L"1";}
inline bool Configured(const fs::path& ini){
    return Enabled(ini)&&!Option(ini,L"CrashUploadDsn").empty();
}
inline bool Ask(const fs::path& ini){return !coop_profile::Legacy(ini.c_str())&&!Enabled(ini)&&Option(ini,L"CrashUploadAsked")!=L"1";}
// Bind a choice to the exact configuration displayed to that player. Hold
// a nonblocking cross-process commit lock only during validation and replace.
struct ProfileHandle {
    HANDLE h{INVALID_HANDLE_VALUE};
    ~ProfileHandle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
};
struct ProfileVersion {
    bool valid{},exists{};
    DWORD volume{},high{},low{};
    std::uint64_t modified{};
    Bytes contents;
    bool operator==(const ProfileVersion&)const=default;
};
inline ProfileVersion Inspect(const fs::path& ini,ProfileHandle& file){
    ProfileVersion result;
    file.h=CreateFileW(ini.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
                       OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file.h==INVALID_HANDLE_VALUE){
        result.valid=GetLastError()==ERROR_FILE_NOT_FOUND;
        return result;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(file.h,&info)||info.nNumberOfLinks!=1||
       info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)||
       info.nFileSizeHigh||info.nFileSizeLow>1024*1024)return result;
    result.contents.resize(info.nFileSizeLow);
    DWORD n{};
    if(info.nFileSizeLow&&(!ReadFile(file.h,result.contents.data(),info.nFileSizeLow,&n,nullptr)||
       n!=info.nFileSizeLow))return {};
    result.volume=info.dwVolumeSerialNumber;
    result.high=info.nFileIndexHigh;result.low=info.nFileIndexLow;
    result.modified=(std::uint64_t(info.ftLastWriteTime.dwHighDateTime)<<32)|info.ftLastWriteTime.dwLowDateTime;
    result.valid=true;result.exists=true;
    return result;
}
inline ProfileVersion VersionOf(const fs::path& ini){
    ProfileHandle h;return Inspect(ini,h);
}
enum class SaveChoice {Unchanged,Stale,Unverified,Saved};
inline SaveChoice SaveConsent(const fs::path& ini,bool yes,const ProfileVersion& original,
                              const std::function<bool()>& current={},bool (*verify)(const fs::path&,bool)=nullptr){
    if(!original.valid||coop_profile::Legacy(ini.c_str()))return SaveChoice::Unchanged;
    auto stage=ini;
    static std::atomic<unsigned> serial{};
    stage+=L".consent."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(++serial);
    if(original.exists){
        const auto flags=GetFileAttributesW(ini.c_str());
        if(flags==INVALID_FILE_ATTRIBUTES||(flags&(FILE_ATTRIBUTE_READONLY|FILE_ATTRIBUTE_REPARSE_POINT))||
           !CopyFileW(ini.c_str(),stage.c_str(),TRUE))return SaveChoice::Unchanged;
    }else{
        ProfileHandle created;
        created.h=CreateFileW(stage.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr);
        if(created.h==INVALID_HANDLE_VALUE)return SaveChoice::Unchanged;
    }
    struct Cleanup {
        const fs::path& file;
        bool moved{};
        ~Cleanup(){if(!moved)DeleteFileW(file.c_str());}
    } cleanup{stage};
    if(!WritePrivateProfileStringW(Section,L"CrashUpload",yes?L"1":L"0",stage.c_str())||
       !WritePrivateProfileStringW(Section,L"CrashUploadAsked",L"1",stage.c_str())||
       Enabled(stage)!=yes||Option(stage,L"CrashUploadAsked")!=L"1"||(current&&!current()))return SaveChoice::Unchanged;
    auto lock=ini;lock+=L".consent.lock";
    ProfileHandle writer,source;
    writer.h=CreateFileW(lock.c_str(),GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,
                         FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    if(writer.h==INVALID_HANDLE_VALUE||Inspect(ini,source)!=original)return SaveChoice::Stale;
    // Rename while the verified target is still open against writes.
    // Ordinary MoveFileEx replacement fails on an open destination.
    {
        ProfileHandle replacement;
        replacement.h=CreateFileW(stage.c_str(),GENERIC_WRITE|DELETE,0,nullptr,OPEN_EXISTING,
                                  FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(replacement.h==INVALID_HANDLE_VALUE||!FlushFileBuffers(replacement.h))return SaveChoice::Unchanged;
        const auto name=fs::absolute(ini).wstring();
        const auto size=static_cast<DWORD>(name.size()*sizeof(wchar_t));
        Bytes bytes(sizeof(FILE_RENAME_INFO)+size);
        auto* rename=reinterpret_cast<FILE_RENAME_INFO*>(bytes.data());
        rename->Flags=original.exists?FILE_RENAME_FLAG_POSIX_SEMANTICS|FILE_RENAME_FLAG_REPLACE_IF_EXISTS:0;
        rename->FileNameLength=size;
        std::memcpy(rename->FileName,name.data(),size);
        if((current&&!current())||!SetFileInformationByHandle(replacement.h,FileRenameInfoEx,rename,
            static_cast<DWORD>(bytes.size())))return SaveChoice::Unchanged;
    }
    cleanup.moved=true;
    // Replacement succeeded. A failed readback is a distinct outcome. Never
    // retry the write or roll back over another user's edit.
    WritePrivateProfileStringW(nullptr,nullptr,nullptr,ini.c_str());
    const bool confirmed=verify?verify(ini,yes):
        Option(ini,L"CrashUpload")== (yes?L"1":L"0")&&Option(ini,L"CrashUploadAsked")==L"1";
    if(auto* state=capture.load())state->allowed=confirmed&&yes&&Configured(ini);
    return confirmed?SaveChoice::Saved:SaveChoice::Unverified;
}
inline bool Consent(const fs::path& ini,bool yes,bool (*current)()=nullptr){
    return SaveConsent(ini,yes,VersionOf(ini),current)==SaveChoice::Saved;
}
// Construct every public string from a schema. Arbitrary text (including the
// DSN), private log lines, and binary process memory have no output channel.
inline std::string Settings(const fs::path& ini){
    std::string out="[NoReturnCoop]\n";
    const auto emit=[&](const wchar_t* key,std::initializer_list<std::wstring_view> allowed){
        auto value=Option(ini,key);
        if(std::find(allowed.begin(),allowed.end(),value)==allowed.end())return;
        for(auto c:std::wstring_view(key))out+=static_cast<char>(c);
        out+='=';
        for(auto c:value)out+=static_cast<char>(c);
        out+='\n';
    };
    for(const auto* key:{L"HitSprayParticle",L"HitSkinRibbon",L"HitDripSpawner",L"FinisherStageFirst",
        L"FinisherOwnsDeath",L"PartnerNoEmptyPose",L"PartnerClipResolve",L"PartnerLoadPackages",
        L"RescueHostDecides",L"RescueApproachAssist",L"EngagedNoInterrupt",L"DownedNoTarget",L"GrabKillRelay",
        L"HumanHostMotion",L"HumanFreeMotion",L"InternetJoin"})emit(key,{L"0",L"1"});
    emit(L"EnemyCopyMotion",{L"host",L"local",L"puppet",L"hybrid"});
    emit(L"HostMotionTiming",{L"newest",L"matched"});
    emit(L"HumanClipLookup",{L"strict",L"stock"});
    return out;
}
inline constexpr std::array Images{"unknown","tlou-ii.exe","NoReturnCoop.asi","ntdll.dll",
    "KERNELBASE.dll","KERNEL32.DLL","d3d12.dll","dxgi.dll","nvwgf2umx.dll","amdxx64.dll","D3D12Core.dll"};
struct Location { DWORD image{},rva{},size{},timestamp{}; };
template<class Modules> Location Locate(std::uint64_t pc,const Modules& modules){
    for(const auto& m:modules){
        if(pc<m.base||pc-m.base>=m.size)continue;
        const auto name=fs::path(m.path).filename().wstring();
        for(unsigned i=1;i<Images.size();++i){
            const std::string_view s=Images[i];
            if(!_wcsicmp(name.c_str(),std::wstring(s.begin(),s.end()).c_str()))
                return {i,static_cast<DWORD>(pc-m.base),m.size,m.timestamp};
        }
        return {0,static_cast<DWORD>(pc-m.base),m.size,m.timestamp};
    }
    return {};
}
// The pending upload is a typed record. Never relay bytes read from a ZIP,
// a private dump, or a stale file as a network request.
// Keep the same journal layout. Format 2 has one OS-reported fault site.
// Its exception code is independent of the process return value.
inline constexpr DWORD ApplicationError=2;
struct Incident {
    DWORD format{1},release{},code{},time{},count{1};
    std::array<Location,16> locations{};
};
inline bool Valid(const Incident& r){
    if(!r.release||r.release>9999999||!r.count||r.count>r.locations.size())return false;
    if(r.format==ApplicationError){
        if(!r.code||r.count!=1)return false;
    }else if(r.format!=1||(r.code&&!CrashExit(r.code)))return false;
    for(unsigned i=0;i<r.count;++i){
        const auto& l=r.locations[i];
        if(l.image>=Images.size()||(l.size?l.rva>=l.size:l.image||l.rva||l.timestamp))return false;
    }
    return true;
}
inline std::string Version(const Incident& r){return "standalone-r"+std::to_string(r.release);}
inline std::string Site(const Incident& r){
    const auto& l=r.locations.front();
    if(!l.size)return "unknown";
    std::ostringstream out;
    out<<Images[l.image]<<"+0x"<<std::hex<<l.rva;
    return out.str();
}
inline std::string Digest(const std::array<char,65>& hash){
    std::string s(hash.data(),64);
    return s.find_first_not_of("0123456789abcdefABCDEF")==std::string::npos?s:"unavailable";
}
inline std::string Evidence(const Incident& r){
    if(r.format==ApplicationError)return "Windows Application Error 1000";
    return !r.code?"freeze sample":r.locations[0].size?"last matching observation (unconfirmed)":"abnormal exit (location unknown)";
}
inline std::string Metadata(const Incident& r,const Capture& c,std::optional<DWORD> exitCode={}){
    const bool confirmed=r.format==ApplicationError;
    std::ostringstream out;
    out<<"{\"version\":\""<<Version(r)<<"\",\"event\":\""<<(r.code?"abnormal-exit":"freeze")
       <<"\",\"site\":\""<<Site(r)<<"\",\"exception\":"<<r.code
       <<",\"exitCode\":";
    if(exitCode)out<<*exitCode;
    else if(r.code&&!confirmed)out<<r.code;
    else out<<"null";
    out<<",\"evidence\":\""<<Evidence(r)<<"\",\"confirmedFatal\":"<<(confirmed?"true":"false")<<",\"pluginSha256\":\""<<Digest(c.pluginHash)<<"\",\"gameSha256\":\""<<Digest(c.gameHash)
       <<"\",\"game\":\"<game>/tlou-ii.exe\",\"profile\":\"<user>\"}";
    return out.str();
}
inline std::string LastStatus(const Capture& c,const freeze::Shared& state){
    const auto role=c.role.load();
    std::ostringstream out;
    out<<"{\"role\":\""<<(role==1?"host":role==2?"guest":"unknown")
       <<"\",\"runLive\":"<<(c.runLive.load()?"true":"false")
       <<",\"encounterSequence\":"<<c.sequence.load()<<",\"frameTick\":"<<state.frame.load()
       <<",\"eventCount\":"<<state.events.next.load()<<",\"guardedExceptions\":"<<state.exceptions.next.load()<<'}';
    return out.str();
}
inline std::string LastTrace(const freeze::Shared& s){
    std::ostringstream out;
    out<<"[";
    bool comma=false;
    const auto end=s.events.next.load();
    for(auto n=end>32?end-31:1;n<=end&&n;++n){
        const auto& row=s.events.slots[(n-1)%s.events.slots.size()];
        if(row.tag.load()!=2*n)continue;
        const auto tick=row.values[0].load(),op=row.values[13].load(),enter=row.values[14].load();
        if(row.tag.load()!=2*n||op>=freeze::names.size()||enter>1)continue;
        if(comma)out<<',';
        out<<"{\"tick\":"<<tick<<",\"op\":\""<<freeze::names[op]<<"\",\"entry\":"<<enter<<'}';
        comma=true;
    }
    return out.str()+"]";
}

struct Dump {
    Bytes bytes;
    RVA Space(size_t size){
        const auto pos=static_cast<RVA>((bytes.size()+3)&~size_t(3));
        bytes.resize(pos+size);return pos;
    }
    template<class T> void Put(RVA pos,const T& value){std::memcpy(bytes.data()+pos,&value,sizeof(value));}
    RVA Name(const char* name){
        const auto length=static_cast<DWORD>(std::strlen(name)*sizeof(wchar_t));
        const auto pos=Space(4+length+2);
        Put(pos,length);
        for(DWORD i=0;i<length/2;++i)bytes[pos+4+i*2]=static_cast<unsigned char>(name[i]);
        return pos;
    }
};
// Keep only control PCs and public image identities. Rebase to synthetic
// addresses and number threads locally. No memory, integer/SIMD registers,
// stack strings, command line, debug paths, usernames or environment streams.
inline Bytes Mini(const Incident& r){
    if(!Valid(r))return {};
    Dump d;
    MINIDUMP_HEADER h{};
    h.Signature=MINIDUMP_SIGNATURE;h.Version=MINIDUMP_VERSION;h.TimeDateStamp=r.time;
    // No exception stream: an observed first-chance PC is not a fatal context.
    h.NumberOfStreams=4;
    d.Space(sizeof(h));h.StreamDirectoryRva=d.Space(h.NumberOfStreams*sizeof(MINIDUMP_DIRECTORY));d.Put(0,h);
    auto directory=h.StreamDirectoryRva;
    const auto stream=[&](DWORD type,size_t size){
        const auto pos=d.Space(size);
        d.Put(directory,MINIDUMP_DIRECTORY{type,{static_cast<DWORD>(size),pos}});
        directory+=sizeof(MINIDUMP_DIRECTORY);return pos;
    };
    MINIDUMP_SYSTEM_INFO sys{};
    sys.ProcessorArchitecture=PROCESSOR_ARCHITECTURE_AMD64;sys.PlatformId=VER_PLATFORM_WIN32_NT;
    sys.CSDVersionRva=d.Name("");
    d.Put(stream(SystemInfoStream,sizeof(sys)),sys);
    const auto label=Evidence(r);
    const auto comment=stream(CommentStreamA,label.size()+1);
    std::memcpy(d.bytes.data()+comment,label.c_str(),label.size()+1);
    std::array<Location,16> images{};
    std::array<DWORD64,16> pcs{};
    DWORD used{};
    for(unsigned i=0;i<r.count;++i){
        const auto& loc=r.locations[i];
        if(!loc.size)continue;
        unsigned k=0;
        while(k<used&&(images[k].image!=loc.image||images[k].size!=loc.size||images[k].timestamp!=loc.timestamp))++k;
        if(k==used)images[used++]=loc;
        pcs[i]=(DWORD64(k+1)<<32)+loc.rva;
    }
    auto pos=stream(ModuleListStream,4+used*sizeof(MINIDUMP_MODULE));
    d.Put(pos,used);pos+=4;
    for(unsigned k=0;k<used;++k){
        MINIDUMP_MODULE m{};
        m.BaseOfImage=DWORD64(k+1)<<32;m.SizeOfImage=images[k].size;
        m.TimeDateStamp=images[k].timestamp;m.ModuleNameRva=d.Name(Images[images[k].image]);
        d.Put(pos,m);pos+=sizeof(m);
    }
    pos=stream(ThreadListStream,4+r.count*sizeof(MINIDUMP_THREAD));
    d.Put(pos,r.count);pos+=4;

    for(unsigned i=0;i<r.count;++i){
        CONTEXT c{};c.ContextFlags=CONTEXT_CONTROL;c.Rip=pcs[i];
        MINIDUMP_THREAD t{};t.ThreadId=i+1;
        t.ThreadContext={sizeof(c),d.Space(sizeof(c))};
        d.Put(t.ThreadContext.Rva,c);d.Put(pos,t);pos+=sizeof(t);
    }
    return std::move(d.bytes);
}
}
