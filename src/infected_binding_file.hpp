#pragma once
#include "recent_file.hpp"
#include "infected_binding_trace.hpp"
#include <windows.h>
#include <filesystem>
#include <algorithm>
#include <string_view>

namespace standalone::infected_binding {
namespace recordings {
inline constexpr Id MaxBytes=recent_file::Binding;
inline constexpr Id BudgetBytes=512ull*1024*1024;
inline constexpr unsigned MaxEntries=4096;
inline constexpr wchar_t Prefix[]=L"NoReturnCoop.infected-binding.v1.";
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
// Retain whole sealed rows and original serials. Preserve the first
// refusal or bad read of each enrolled life outside the rotating stream.
class File {
    Storage storage_=Storage::Unchecked;
    recent_file::Window window_{recordings::MaxBytes,result_trace::Stats(result_trace::Binding)};
    recent_file::Events events_;
    std::array<bool,Journal::MaxLives+1> failed_{};
public:
    bool Append(const std::filesystem::path& folder,const std::vector<Fact>& rows){
        if(rows.empty())return true;
        if(storage_==Storage::Unchecked){
            try{storage_=recordings::CheckStorage(folder);}
            catch(const std::exception&){storage_=Storage::Unavailable;}
        }
        if(storage_!=Storage::Ready)return false;
        FILETIME birth{},exit{},kernel{},user{};
        if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return false;
        const Id stamp=(Id(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
        auto path=folder/recordings::Name(GetCurrentProcessId(),stamp);
        if(!window_.Append(path,{reinterpret_cast<const char*>(rows.data()),rows.size()*sizeof(Fact)},rows.size()))return false;
        std::vector<Fact> first;
        for(const auto& row:rows)if(row.life<failed_.size()&&!failed_[row.life]&&
            (row.kind==Refused||row.check||(row.flags&SampleError))){
            first.push_back(row);failed_[row.life]=true;
        }
        if(!first.empty()){
            path.replace_extension(L".events.bin");
            events_.Append(path,{reinterpret_cast<const char*>(first.data()),first.size()*sizeof(Fact)},
                recent_file::BindingEvents,result_trace::Stats(result_trace::Binding),first.size());
        }
        return true;
    }
    void Drain(Journal& source,const std::filesystem::path& folder){
        source.Drain([&](const auto& rows){
            if(!Append(folder,rows)){
                if(storage_!=Storage::Ready)source.StopStorage(storage_);
                return false;
            }
            return true;
        });
    }
};
inline void Flush(const std::filesystem::path& folder){
    static File file;
    file.Drain(journal,folder);
}
}
