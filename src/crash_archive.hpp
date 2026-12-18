// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "crash_report.hpp"
#include "exit_receipt.hpp"
#include <ctime>

namespace standalone::reports {
// Stored ZIP entries are sufficient for these small, bounded projections.
inline DWORD Crc(const Bytes& data){
    DWORD c=0xffffffff;
    for(auto byte:data){
        c^=byte;
        for(int j=0;j<8;++j)c=(c>>1)^((c&1)?0xedb88320u:0u);
    }
    return ~c;
}
struct Zip {
    Bytes bytes,central;
    WORD count{};
    static void Short(Bytes& out,DWORD n){
        out.push_back(static_cast<BYTE>(n));out.push_back(static_cast<BYTE>(n>>8));
    }
    static void Long(Bytes& out,DWORD n){Short(out,n);Short(out,n>>16);}
    void Add(std::string_view name,const Bytes& contents){
        const DWORD start=static_cast<DWORD>(bytes.size()),length=static_cast<DWORD>(contents.size());
        Long(bytes,0x04034b50);Long(central,0x02014b50);Short(central,20);
        const DWORD crc=Crc(contents);
        for(auto* dst:{&bytes,&central}){
            Short(*dst,20);Short(*dst,0);Short(*dst,0);Short(*dst,0);Short(*dst,0x21);
            Long(*dst,crc);Long(*dst,length);Long(*dst,length);
            Short(*dst,static_cast<DWORD>(name.size()));Short(*dst,0);
        }
        Short(central,0);Short(central,0);Short(central,0);Long(central,0);Long(central,start);
        central.insert(central.end(),name.begin(),name.end());
        bytes.insert(bytes.end(),name.begin(),name.end());
        bytes.insert(bytes.end(),contents.begin(),contents.end());++count;
    }
    void Text(std::string_view name,const std::string& text){Add(name,Bytes(text.begin(),text.end()));}
    Bytes Finish(){
        const DWORD start=static_cast<DWORD>(bytes.size());
        bytes.insert(bytes.end(),central.begin(),central.end());
        Long(bytes,0x06054b50);Short(bytes,0);Short(bytes,0);Short(bytes,count);Short(bytes,count);
        Long(bytes,static_cast<DWORD>(central.size()));Long(bytes,start);Short(bytes,0);
        return std::move(bytes);
    }
};
// The state file binds one immutable ZIP to its source launch, notice and
// upload budget. No independent, replayable pending/notice files.
inline fs::path Marker(fs::path zip,const wchar_t* ext){return zip.replace_extension(ext);}
inline std::uint64_t FileTimeNow(){
    FILETIME ft{};GetSystemTimePreciseAsFileTime(&ft);
    return (std::uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime;
}
inline std::uint64_t Created(const fs::path& path){
    const auto name=path.filename().wstring();
    return std::wcstoull(name.c_str()+9,nullptr,10);
}
struct Record {
    std::uint64_t stamp{},birth{},lastLaunch{},retryAfter{};
    Incident incident{};
    DWORD magic{0x3152434e},zipBytes{},zipCrc{},notice{1},pending{},attempts{},sum{};
};
static_assert(offsetof(Record,sum)+4==sizeof(Record));
inline DWORD Checksum(const Record& row){
    const auto* p=reinterpret_cast<const BYTE*>(&row);
    return Crc(Bytes(p,p+offsetof(Record,sum)));
}
struct File {
    HANDLE h{INVALID_HANDLE_VALUE};
    bool busy{};
    File()=default;
    File(const File&)=delete;
    ~File(){Close();}
    void Close(){if(h!=INVALID_HANDLE_VALUE){CloseHandle(h);h=INVALID_HANDLE_VALUE;}}
    bool Open(const fs::path& path,DWORD access,DWORD mode=OPEN_EXISTING,bool dir=false){
        Close();
        h=CreateFileW(path.c_str(),access,dir?FILE_SHARE_READ|FILE_SHARE_WRITE:0,nullptr,mode,
            FILE_FLAG_OPEN_REPARSE_POINT|(dir?FILE_FLAG_BACKUP_SEMANTICS:0)|
            (mode==CREATE_NEW&&path.extension()==L".state"?FILE_ATTRIBUTE_HIDDEN:0),nullptr);
        busy=h==INVALID_HANDLE_VALUE&&GetLastError()==ERROR_SHARING_VIOLATION;
        BY_HANDLE_FILE_INFORMATION info{};
        return h!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(h,&info)&&
            !(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&
            ((info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0)==dir&&(dir||info.nNumberOfLinks==1);
    }
    bool Write(const void* data,DWORD size,DWORD offset=0){
        DWORD done{};
        return SetFilePointer(h,static_cast<LONG>(offset),nullptr,FILE_BEGIN)==offset&&WriteFile(h,data,size,&done,nullptr)&&
               done==size&&FlushFileBuffers(h);
    }
    bool Read(void* data,DWORD size){
        LARGE_INTEGER total{};DWORD done{};
        return GetFileSizeEx(h,&total)&&total.QuadPart==size&&ReadFile(h,data,size,&done,nullptr)&&done==size;
    }
    bool Erase(){
        FILE_DISPOSITION_INFO drop{TRUE};
        return SetFileInformationByHandle(h,FileDispositionInfo,&drop,sizeof(drop))!=FALSE;
    }
    bool Rename(const fs::path& path){
        const auto name=fs::absolute(path).wstring();
        const auto bytes=static_cast<DWORD>(name.size()*sizeof(wchar_t));
        Bytes buffer(sizeof(FILE_RENAME_INFO)+bytes);
        auto* info=reinterpret_cast<FILE_RENAME_INFO*>(buffer.data());
        info->FileNameLength=bytes;
        std::memcpy(info->FileName,name.data(),bytes);
        return SetFileInformationByHandle(h,FileRenameInfo,info,static_cast<DWORD>(buffer.size()))!=FALSE;
    }
};
struct Claim {
    File dir,state,archive;
    Record row{};
    // Slot zero is also a valid original one-record file. Each subsequent
    // generation starts on its own 4 KiB boundary. Never overwrite the last
    // valid generation: a torn outcome must leave its flushed reservation.
    static constexpr DWORD Stride=4096,MaxSlots=32;
    DWORD next{};
    bool Commit(){
        if(next>=MaxSlots)return false;
        row.sum=Checksum(row);
        if(!state.Write(&row,sizeof(row),next*Stride))return false;
        ++next;
        return true;
    }
    bool Recover(const fs::path& zip){
        LARGE_INTEGER length{};
        if(!GetFileSizeEx(state.h,&length)||length.QuadPart<static_cast<LONGLONG>(sizeof(row))||
           length.QuadPart>MaxSlots*Stride)return false;
        const auto stamp=Created(zip);
        next=0;
        for(DWORD slot=0;slot*Stride+sizeof(row)<=static_cast<ULONGLONG>(length.QuadPart);++slot){
            Record candidate{};
            DWORD count{};
            if(SetFilePointer(state.h,static_cast<LONG>(slot*Stride),nullptr,FILE_BEGIN)!=slot*Stride||
               !ReadFile(state.h,&candidate,sizeof(candidate),&count,nullptr)||count!=sizeof(candidate))return false;
            if(candidate.sum!=Checksum(candidate)){
                // Only the trailing update may be incomplete. Never accept
                // an earlier budget if a later complete generation exists.
                if(!slot||length.QuadPart>static_cast<LONGLONG>(slot*Stride+sizeof(row)))return false;
                break;
            }
            if(candidate.magic!=Record{}.magic||candidate.stamp!=stamp||!Valid(candidate.incident)||
               candidate.pending>1||candidate.notice>1||candidate.attempts>3||
               !candidate.birth||candidate.zipBytes<22||candidate.zipBytes>UploadLimit)return false;
            if(slot&&(candidate.birth!=row.birth||candidate.zipBytes!=row.zipBytes||candidate.zipCrc!=row.zipCrc||
                std::memcmp(&row.incident,&candidate.incident,sizeof(row.incident))||
                candidate.attempts<row.attempts||candidate.lastLaunch<row.lastLaunch||
                candidate.notice>row.notice||candidate.pending>row.pending))return false;
            row=candidate;
            next=slot+1;
        }
        return next!=0;
    }
    bool Open(const fs::path& zip,bool prune=false){
        if(!dir.Open(zip.parent_path(),FILE_READ_ATTRIBUTES,OPEN_EXISTING,true)||
           !state.Open(Marker(zip,L".state"),GENERIC_READ|GENERIC_WRITE|(prune?DELETE:0))||
           !Recover(zip))return false;
        const bool recover=!archive.Open(zip,GENERIC_READ|(prune?DELETE:0));
        if(recover&&archive.busy)return false;
        if(recover&&!archive.Open(Marker(zip,L".partial"),GENERIC_READ|DELETE))return false;
        Bytes bytes(row.zipBytes);
        if(!archive.Read(bytes.data(),row.zipBytes)||Crc(bytes)!=row.zipCrc||
           std::memcmp(bytes.data(),"PK\003\004",4)!=0)return false;
        // Recovery never replaces an existing destination, including a locked ZIP.
        return !recover||archive.Rename(zip);
    }
};
inline std::vector<fs::path> ReportNames(const fs::path& root){
    std::vector<fs::path> result;
    File directory;
    if(!directory.Open(root,FILE_READ_ATTRIBUTES,OPEN_EXISTING,true))return result;
    for(const auto& entry:fs::directory_iterator(root)){
        const auto name=entry.path().filename().wstring();
        if(name.size()!=35||!name.starts_with(L"NoReturn-")||!name.ends_with(L".state")||
           name.find_first_not_of(L"0123456789",9)!=29)continue;
        auto zip=Marker(entry.path(),L".zip");
        result.push_back(zip);
    }
    std::sort(result.begin(),result.end(),std::greater<>{});
    return result;
}
inline std::vector<fs::path> Reports(const fs::path& root){
    auto names=ReportNames(root);
    std::erase_if(names,[](const fs::path& file){Claim c;return !c.Open(file);});
    return names;
}
inline void Prune(const fs::path& root){
    const auto all=Reports(root);
    for(size_t i=5;i<all.size();++i){
        Claim c;
        if(c.Open(all[i],true)&&c.archive.Erase()){
            c.state.Erase();
            File local;if(local.Open(Marker(all[i],L".local.json"),DELETE))local.Erase();
        }
    }
}
// Private sibling, excluded from the ZIP, state record and transport.
struct LocalDiagnostic {
    fs::path path;
    std::string original;
    void SaveFor(const fs::path& zip,const fs::path& ini,bool pending,std::optional<DWORD> code={}){
        if(zip.empty())return;
        path=Marker(zip,L".local.json");
        // This is a save-time INI observation, not consent or endpoint validation.
        original=std::string("{\"iniUploadEnabledAndDsnPresentAtSave\":")+(Configured(ini)?"true":"false")+
            ",\"queuedAtCapture\":"+(pending?"true":"false")+",\"exitCode\":"+
            (code?std::to_string(*code):"null")+"}";
        File local;
        if(!local.Open(path,GENERIC_WRITE,CREATE_NEW)||!local.Write(original.data(),static_cast<DWORD>(original.size())))
            path.clear();
    }
    // The process can exit long after ZIP publication. Never rewrite that ZIP,
    // and don't claim a later exit was the cause of a recovered freeze.
    void Exit(DWORD code)const{
        if(path.empty()||!original.ends_with("null}"))return;
        File local;std::string check(original.size(),'\0');
        if(!local.Open(path,GENERIC_READ|GENERIC_WRITE)||!local.Read(check.data(),static_cast<DWORD>(check.size()))||
           check!=original)return;
        auto value=std::to_string(code);
        if(value.size()<4)value.resize(4,' ');
        value+='}';
        local.Write(value.data(),static_cast<DWORD>(value.size()),static_cast<DWORD>(original.size()-5));
    }
};
struct Snapshot {
    Incident incident;
    std::uint64_t birth{},stamp{};
    bool allowed{};
    std::string metadata,status,trace;
};
inline Snapshot SnapshotOf(Incident r,const Capture& source,const freeze::Shared& ring,
                           bool allowed,std::uint64_t now=FileTimeNow(),std::optional<DWORD> exitCode={}){
    constexpr std::string_view version=NR_STANDALONE_BUILD;
    const auto digits=version.substr(std::string_view("standalone-r").size());
    if(std::from_chars(digits.data(),digits.data()+digits.size(),r.release).ec!=std::errc{})return {};
    r.time=static_cast<DWORD>(std::time(nullptr));
    return {r,source.birth,now,allowed,Metadata(r,source,exitCode),LastStatus(source,ring),LastTrace(ring)};
}
inline fs::path Save(const fs::path& root,const fs::path& ini,const Snapshot& snap,exit_receipt::Receipt* receipt=nullptr){
    const auto failure=[&](DWORD stage,DWORD error){
        if(receipt){receipt->stage=stage;receipt->error=error;receipt->save=2;}
    };
    const auto& r=snap.incident;
    if(!Valid(r)||!snap.birth){failure(1,ERROR_INVALID_DATA);return {};}
    Zip archive;
    archive.Add("report.dmp",Mini(r));
    archive.Text("report.json",snap.metadata);
    archive.Text("settings.ini",Settings(ini));
    archive.Text("status.json",snap.status);
    archive.Text("trace.json",snap.trace);
    const auto bytes=archive.Finish();
    if(bytes.size()>UploadLimit){failure(2,ERROR_FILE_TOO_LARGE);return {};}
    fs::create_directory(root);
    File directory;
    if(!directory.Open(root,FILE_READ_ATTRIBUTES,OPEN_EXISTING,true)){failure(3,GetLastError());return {};}
    for(unsigned attempt=0;attempt<16;++attempt){
        const auto stamp=std::to_wstring(snap.stamp+attempt);
        const auto zip=root/(L"NoReturn-"+std::wstring(20-stamp.size(),L'0')+stamp+L".zip");
        if(receipt)exit_receipt::Path(*receipt,zip);
        if(GetFileAttributesW(zip.c_str())!=INVALID_FILE_ATTRIBUTES){failure(4,ERROR_FILE_EXISTS);continue;}
        {
            Claim c;
            if(!c.state.Open(Marker(zip,L".state"),GENERIC_WRITE|DELETE,CREATE_NEW)){failure(5,GetLastError());continue;}
            c.row.stamp=snap.stamp+attempt;c.row.birth=snap.birth;c.row.incident=r;
            c.row.pending=snap.allowed&&r.format!=ApplicationError;
            c.row.zipCrc=Crc(bytes);c.row.zipBytes=static_cast<DWORD>(bytes.size());
            if(!c.Commit()||!c.archive.Open(Marker(zip,L".partial"),GENERIC_WRITE|DELETE,CREATE_NEW)){
                failure(6,GetLastError());c.state.Erase();continue;
            }
            if(!c.archive.Write(bytes.data(),c.row.zipBytes)){
                failure(7,GetLastError());c.archive.Erase();c.state.Erase();return {};
            }
            if(receipt){receipt->save=1;receipt->error=0;receipt->stage=8;}
            if(!c.archive.Rename(zip)){
                if(receipt){receipt->error=GetLastError();receipt->rename=2;}
                return {}; // A later scan can complete publication.
            }
            if(receipt){receipt->rename=1;receipt->stage=9;}
        }
        Prune(root);
        return zip;
    }
    return {};
}
inline bool Recent(const Capture& state,DWORD code,ULONGLONG now){
    const auto tick=state.observedAt.load();
    return !state.writing.test()&&code==state.exception.load()&&state.thread.load()&&tick&&now>=tick&&now-tick<=5000;
}
template<class Modules> Incident FatalObserved(const Capture& state,DWORD code,const Modules& modules,bool recent){
    Incident result;
    result.code=code;
    if(recent)result.locations[0]=Locate(state.pc.load(),modules);
    return result;
}
template<class Modules> Incident Fatal(const Capture& state,DWORD code,const Modules& modules,ULONGLONG now=GetTickCount64()){
    return FatalObserved(state,code,modules,Recent(state,code,now));
}
template<class Modules,class Sample> Incident Frozen(const Sample& sample,const Modules& modules){
    Incident result;
    result.count=0;
    // The first PC describes the game thread's sample, not an exception.
    for(bool main:{true,false})for(const auto& thread:sample.threads){
        if((thread.tid==sample.roles[0])!=main||!thread.ctx.Rip)continue;
        result.locations[result.count++]=Locate(thread.ctx.Rip,modules);
        if(result.count==result.locations.size())return result;
    }
    if(!result.count)result.count=1;
    return result;
}
}
