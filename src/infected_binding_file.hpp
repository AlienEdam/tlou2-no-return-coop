#pragma once
#include "infected_binding_trace.hpp"
#include <windows.h>
#include <filesystem>

namespace standalone::infected_binding {
// The background status writer is the sole file owner. A short/failed write retries
// at the same committed offset. A crash can leave an incomplete final row, rejected offline.
class File {
    HANDLE file_=INVALID_HANDLE_VALUE;
    LARGE_INTEGER end_{};
public:
    ~File(){if(file_!=INVALID_HANDLE_VALUE)CloseHandle(file_);}
    bool Append(const std::filesystem::path& folder,const std::vector<Fact>& rows){
        if(file_==INVALID_HANDLE_VALUE){
            FILETIME birth{},exit{},kernel{},user{};
            if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return false;
            const Id stamp=(Id(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
            const auto name=L"NoReturnStandalone.infected-binding.v1."+std::to_wstring(GetCurrentProcessId())+
                            L"."+std::to_wstring(stamp)+L".bin";
            file_=CreateFileW((folder/name).c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file_==INVALID_HANDLE_VALUE)return false;
        }
        const auto bytes=rows.size()*sizeof(Fact);
        if(bytes>MAXDWORD||!SetFilePointerEx(file_,end_,nullptr,FILE_BEGIN))return false;
        DWORD written{};
        if(!WriteFile(file_,rows.data(),static_cast<DWORD>(bytes),&written,nullptr)||written!=bytes)return false;
        end_.QuadPart+=written;
        return true;
    }
};
inline void Flush(const std::filesystem::path& folder){
    static File file;
    journal.Drain([&](const auto& rows){return file.Append(folder,rows);});
}
}
