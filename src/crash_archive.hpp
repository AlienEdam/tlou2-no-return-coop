// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "crash_report.hpp"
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
inline bool Ordinary(const fs::path& path,bool directory=false){
    const auto flags=GetFileAttributesW(path.c_str());
    return flags!=INVALID_FILE_ATTRIBUTES&&!(flags&FILE_ATTRIBUTE_REPARSE_POINT)&&
           ((flags&FILE_ATTRIBUTE_DIRECTORY)!=0)==directory;
}
inline bool Publish(const fs::path& dest,const Bytes& data){
    auto temp=dest;temp+=L".partial";
    const auto attributes=dest.extension()==L".zip"?FILE_ATTRIBUTE_NORMAL:FILE_ATTRIBUTE_HIDDEN;
    HANDLE file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,attributes,nullptr);
    if(file==INVALID_HANDLE_VALUE)return false;
    DWORD n{};
    bool ok=WriteFile(file,data.data(),static_cast<DWORD>(data.size()),&n,nullptr)&&n==data.size()&&FlushFileBuffers(file);
    if(!CloseHandle(file))ok=false;
    if(ok&&MoveFileExW(temp.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH))return true;
    DeleteFileW(temp.c_str());return false;
}
inline fs::path Marker(fs::path zip,const wchar_t* ext){return zip.replace_extension(ext);}
inline std::vector<fs::path> Reports(const fs::path& root){
    std::vector<fs::path> result;
    if(!Ordinary(root,true))return result;
    for(const auto& entry:fs::directory_iterator(root)){
        auto name=entry.path().filename().wstring();
        if(name.size()==33&&name.starts_with(L"NoReturn-")&&name.ends_with(L".zip")&&
           name.find_first_not_of(L"0123456789",9)==29&&Ordinary(entry.path()))result.push_back(entry.path());
    }
    std::sort(result.begin(),result.end(),std::greater<>{});
    return result;
}
inline void Prune(const fs::path& root){
    auto all=Reports(root);
    for(size_t i=5;i<all.size();++i){
        if(DeleteFileW(all[i].c_str())){
            DeleteFileW(Marker(all[i],L".pending").c_str());
            DeleteFileW(Marker(all[i],L".notice").c_str());
        }
    }
}
inline Bytes Ticket(const Incident& r){
    static_assert(sizeof(Incident)==69*sizeof(DWORD));
    Bytes data(sizeof(r));
    std::memcpy(data.data(),&r,sizeof(r));
    Zip::Long(data,Crc(data));
    return data;
}
inline bool ReadTicket(const fs::path& path,Incident& r){
    if(!Ordinary(path))return false;
    Bytes data(sizeof(r)+4);
    std::ifstream in(path,std::ios::binary);
    if(!in.read(reinterpret_cast<char*>(data.data()),data.size())||in.peek()!=EOF)return false;
    std::memcpy(&r,data.data(),sizeof(r));
    return Valid(r)&&Ticket(r)==data;
}
inline std::uint64_t FileTimeNow(){
    FILETIME ft{};GetSystemTimePreciseAsFileTime(&ft);
    return (std::uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime;
}
inline std::uint64_t Created(const fs::path& path){
    const auto name=path.filename().wstring();
    return std::wcstoull(name.c_str()+9,nullptr,10);
}
inline fs::path Save(const fs::path& root,const fs::path& ini,Incident r,const Capture& captureState,
                     const freeze::Shared& ring,std::uint64_t now=FileTimeNow()){
    constexpr std::string_view version=NR_STANDALONE_BUILD;
    const auto digits=version.substr(std::string_view("standalone-r").size());
    if(std::from_chars(digits.data(),digits.data()+digits.size(),r.release).ec!=std::errc{})return {};
    if(!Valid(r))return {};
    r.time=static_cast<DWORD>(std::time(nullptr));
    Zip archive;
    archive.Add("report.dmp",Mini(r));
    archive.Text("report.json",Metadata(r,captureState));
    archive.Text("settings.ini",Settings(ini));
    archive.Text("status.json",LastStatus(captureState,ring));
    archive.Text("trace.json",LastTrace(ring));
    auto bytes=archive.Finish();
    if(bytes.size()>UploadLimit)return {};
    fs::create_directory(root);
    if(!Ordinary(root,true))return {};
    for(unsigned attempt=0;attempt<16;++attempt){
        auto stamp=std::to_wstring(now+attempt);
        const auto zip=root/(L"NoReturn-"+std::wstring(20-stamp.size(),L'0')+stamp+L".zip");
        if(!Publish(zip,bytes))continue;
        const auto ticket=Ticket(r);
        Publish(Marker(zip,L".notice"),ticket);
        if(Enabled(ini))Publish(Marker(zip,L".pending"),ticket);
        Prune(root);
        return zip;
    }
    return {};
}
template<class Modules> Incident Fatal(const Capture& state,DWORD code,const Modules& modules){
    Incident result;
    result.code=code;
    if(code==state.exception.load()&&state.thread.load()&&!state.writing.test())
        result.locations[0]=Locate(state.pc.load(),modules);
    return result;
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
