#pragma once
#include "enemy_motion_journal.hpp"
#include <windows.h>
#include <filesystem>

namespace standalone::enemy_motion {
// The background status writer is the sole file owner. A short/failed write retries
// at the same committed offset. A crash can leave one incomplete final JSON line.
class File {
    HANDLE file_=INVALID_HANDLE_VALUE;
    LARGE_INTEGER end_{};
public:
    ~File(){if(file_!=INVALID_HANDLE_VALUE)CloseHandle(file_);}
    bool Append(const std::filesystem::path& folder,const std::string& bytes){
        if(file_==INVALID_HANDLE_VALUE){
            FILETIME birth{},exit{},kernel{},user{};
            if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return false;
            const Id stamp=(Id(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
            const auto name=L"NoReturnStandalone.enemy-motion."+std::to_wstring(GetCurrentProcessId())+
                            L"."+std::to_wstring(stamp)+L".jsonl";
            file_=CreateFileW((folder/name).c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file_==INVALID_HANDLE_VALUE)return false;
        }
        if(bytes.size()>MAXDWORD||!SetFilePointerEx(file_,end_,nullptr,FILE_BEGIN))return false;
        DWORD written{};
        if(!WriteFile(file_,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)||written!=bytes.size())return false;
        end_.QuadPart+=written;
        return true;
    }
};
inline void Flush(const std::filesystem::path& folder){
    static File file;
    journal.Drain([&](const auto& bytes){return file.Append(folder,bytes);});
}
}
