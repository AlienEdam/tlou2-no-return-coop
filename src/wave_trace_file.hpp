#pragma once
#include "wave_trace.hpp"
#include <windows.h>
#include <filesystem>

namespace standalone::wave_trace {
class File {
    HANDLE handle=INVALID_HANDLE_VALUE;
public:
    ~File(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
    bool Append(const std::filesystem::path& folder,const std::string& batch){
        if(handle==INVALID_HANDLE_VALUE){
            FILETIME birth{},exit{},kernel{},user{};
            if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return false;
            const Id stamp=(Id(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
            const auto name=L"NoReturnStandalone.wave-gate."+std::to_wstring(GetCurrentProcessId())+
                L"."+std::to_wstring(stamp)+L".jsonl";
            handle=CreateFileW((folder/name).c_str(),FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,
                               CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(handle==INVALID_HANDLE_VALUE)return false;
        }
        DWORD written{};
        return WriteFile(handle,batch.data(),static_cast<DWORD>(batch.size()),&written,nullptr)&&written==batch.size();
    }
};
inline void Flush(const std::filesystem::path& folder){
    static File file;
    output.Drain([&](const auto& batch){return file.Append(folder,batch);});
}
}
