#pragma once
#include "infected_binding_trace.hpp"
#include <windows.h>
#include <filesystem>
#include <algorithm>
#include <string_view>

namespace standalone::infected_binding {
namespace recordings {
inline constexpr Id MaxBytes=256ull*1024*1024;
inline constexpr Id BudgetBytes=512ull*1024*1024;
inline constexpr unsigned MaxEntries=4096;
inline constexpr wchar_t Prefix[]=L"NoReturnStandalone.infected-binding.v1.";
inline std::wstring Name(DWORD pid,Id birth){
    return Prefix+std::to_wstring(pid)+L"."+std::to_wstring(birth)+L".bin";
}
inline bool Matches(std::wstring_view name){
    if(!name.starts_with(Prefix)||!name.ends_with(L".bin"))return false;
    name.remove_prefix(std::size(Prefix)-1);
    const auto number=[&](Id maximum){
        if(name.empty()||name.front()==L'0')return false;
        Id value{};
        while(!name.empty()&&name.front()>=L'0'&&name.front()<=L'9'){
            const auto digit=static_cast<unsigned>(name.front()-L'0');
            if(value>(maximum-digit)/10)return false;
            value=value*10+digit;
            name.remove_prefix(1);
        }
        return value!=0;
    };
    if(!number(MAXDWORD)||!name.starts_with(L"."))return false;
    name.remove_prefix(1);
    return number(UINT64_MAX)&&name==L".bin";
}
// Use only directory metadata. A partial listing cannot establish free space.
struct Budget {
    Id remaining=BudgetBytes;
    unsigned entries{};
    Storage Add(const WIN32_FIND_DATAW& entry){
        if(++entries>MaxEntries)return Storage::Unavailable;
        if(!(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&Matches(entry.cFileName)){
            const Id bytes=(Id(entry.nFileSizeHigh)<<32)|entry.nFileSizeLow;
            if(bytes>=remaining)return Storage::Full;
            remaining-=bytes;
        }
        return Storage::Ready;
    }
};
inline Storage CheckStorage(const std::filesystem::path& folder){
    const auto pattern=folder/(std::wstring(Prefix)+L"*.bin");
    WIN32_FIND_DATAW entry{};
    const auto search=FindFirstFileExW(pattern.c_str(),FindExInfoBasic,&entry,FindExSearchNameMatch,nullptr,0);
    if(search==INVALID_HANDLE_VALUE)
        return GetLastError()==ERROR_FILE_NOT_FOUND?Storage::Ready:Storage::Unavailable;
    struct Guard {HANDLE h;~Guard(){FindClose(h);}} guard{search};
    Budget budget;
    do{
        const auto result=budget.Add(entry);
        if(result!=Storage::Ready)return result;
    }while(FindNextFileW(search,&entry));
    return GetLastError()==ERROR_NO_MORE_FILES?Storage::Ready:Storage::Unavailable;
}
}
// The background status writer is the sole file owner. A short/failed write retries
// at the same committed offset. A crash can leave an incomplete final row, rejected offline.
class File {
    HANDLE file_=INVALID_HANDLE_VALUE;
    LARGE_INTEGER end_{};
    Id firstMissing_{};
    Storage storage_=Storage::Unchecked;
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
        if(storage_==Storage::Unchecked){
            try{storage_=recordings::CheckStorage(folder);}
            catch(const std::exception&){storage_=Storage::Unavailable;}
        }
        if(storage_!=Storage::Ready)return false;
        if(file_==INVALID_HANDLE_VALUE){
            FILETIME birth{},exit{},kernel{},user{};
            if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return false;
            const Id stamp=(Id(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
            const auto name=recordings::Name(GetCurrentProcessId(),stamp);
            file_=CreateFileW((folder/name).c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file_==INVALID_HANDLE_VALUE)return false;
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
            if(!Append(folder,rows)){
                if(storage_!=Storage::Ready)source.StopStorage(storage_);
                return false;
            }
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
