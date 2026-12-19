#pragma once
#include "infected_binding_trace.hpp"
#include <windows.h>
#include <filesystem>
#include <algorithm>
#include <string_view>

namespace standalone::infected_binding {
namespace recordings {
inline constexpr Id MaxBytes=256ull*1024*1024;
inline constexpr size_t Keep=3;
inline constexpr wchar_t Prefix[]=L"NoReturnStandalone.infected-binding.v1.";
inline std::wstring Name(DWORD pid,Id birth){
    return Prefix+std::to_wstring(pid)+L"."+std::to_wstring(birth)+L".bin";
}
inline bool Ended(DWORD pid,Id birth){
    HANDLE process=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return GetLastError()==ERROR_INVALID_PARAMETER;
    FILETIME start{},end{},kernel{},user{};
    const bool ended=WaitForSingleObject(process,0)==WAIT_OBJECT_0||
        (GetProcessTimes(process,&start,&end,&kernel,&user)&&
         ((Id(start.dwHighDateTime)<<32)|start.dwLowDateTime)>birth);
    CloseHandle(process);
    return ended;
}
// Recheck ownership, file type and payload through the exclusive handle
// used for deletion. Leave inaccessible, linked and uncertain files alone.
inline Id Closed(const std::filesystem::path& path,Id removeBirth=0){
    const auto name=path.filename().wstring();
    std::wstring_view tail(name);
    if(!tail.starts_with(Prefix)||!tail.ends_with(L".bin"))return 0;
    tail.remove_prefix(std::size(Prefix)-1);
    const auto number=[&]{
        Id value{};
        while(!tail.empty()&&tail.front()>=L'0'&&tail.front()<=L'9'){
            value=value*10+static_cast<unsigned>(tail.front()-L'0');tail.remove_prefix(1);
        }
        return value;
    };
    const auto pid=number();
    if(!pid||pid>MAXDWORD||!tail.starts_with(L"."))return 0;
    tail.remove_prefix(1);
    const auto birth=number();
    const auto owner=static_cast<DWORD>(pid);
    if(!birth||name!=Name(owner,birth)||!Ended(owner,birth))return 0;
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ|(removeBirth?DELETE:0),0,nullptr,
                            OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file==INVALID_HANDLE_VALUE)return 0;
    struct Guard {HANDLE h;~Guard(){CloseHandle(h);}} guard{file};
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(file,&info)||info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)||
       info.nNumberOfLinks!=1||info.nFileSizeHigh||!info.nFileSizeLow||info.nFileSizeLow%sizeof(Fact))return 0;
    Fact first{};DWORD bytes{};
    if(!ReadFile(file,&first,sizeof(first),&bytes,nullptr)||bytes!=sizeof(first)||!first.serial||
       first.kind>Limit||(first.seal!=Seal(first)&&first.seal!=~first.serial))return 0;
    if(removeBirth==birth){
        FILE_DISPOSITION_INFO disposition{TRUE};
        SetFileInformationByHandle(file,FileDispositionInfo,&disposition,sizeof(disposition));
    }
    return birth;
}
inline void Prune(const std::filesystem::path& folder){
    std::vector<std::pair<Id,std::filesystem::path>> closed;
    for(const auto& f:std::filesystem::directory_iterator(folder))
        if(auto birth=Closed(f.path()))closed.emplace_back(birth,f.path());
    std::sort(closed.rbegin(),closed.rend());
    for(auto i=Keep;i<closed.size();++i)Closed(closed[i].second,closed[i].first);
}
}
// The background status writer is the sole file owner. A short/failed write retries
// at the same committed offset. A crash can leave an incomplete final row, rejected offline.
class File {
    HANDLE file_=INVALID_HANDLE_VALUE;
    LARGE_INTEGER end_{};
    Id firstMissing_{};
    bool Write(const Fact* data,size_t count){
        const auto bytes=static_cast<DWORD>(count*sizeof(Fact));
        DWORD written{};
        return !bytes||(WriteFile(file_,data,bytes,&written,nullptr)&&written==bytes);
    }
public:
    ~File(){if(file_!=INVALID_HANDLE_VALUE)CloseHandle(file_);}
    Id FirstMissing()const{return firstMissing_;}
    bool Append(const std::filesystem::path& folder,const std::vector<Fact>& rows){
        if(firstMissing_||rows.empty())return true;
        if(file_==INVALID_HANDLE_VALUE){
            FILETIME birth{},exit{},kernel{},user{};
            if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return false;
            const Id stamp=(Id(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
            const auto name=recordings::Name(GetCurrentProcessId(),stamp);
            file_=CreateFileW((folder/name).c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file_==INVALID_HANDLE_VALUE)return false;
            try{recordings::Prune(folder);}catch(...){/* Retention is best effort. */}
        }
        // Reserve the final whole row for an explicit end-of-coverage marker.
        const auto left=(recordings::MaxBytes-static_cast<Id>(end_.QuadPart))/sizeof(Fact);
        const auto count=(std::min)(rows.size(),static_cast<size_t>(left-1));
        if(!SetFilePointerEx(file_,end_,nullptr,FILE_BEGIN)||!Write(rows.data(),count))return false;
        if(count<rows.size()){
            Fact stop{};stop.kind=Limit;stop.serial=rows[count].serial;stop.seal=Seal(stop);
            if(!Write(&stop,1))return false;
            firstMissing_=stop.serial;
        }
        end_.QuadPart+=static_cast<LONGLONG>(count*sizeof(Fact));
        return true;
    }
    void Drain(Journal& source,const std::filesystem::path& folder){
        source.Drain([&](const auto& rows){
            if(!Append(folder,rows))return false;
            if(firstMissing_)source.Capped(firstMissing_);
            return true;
        });
    }
};
inline void Flush(const std::filesystem::path& folder){
    static File file;
    file.Drain(journal,folder);
}
}
