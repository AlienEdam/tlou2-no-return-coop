// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "player_traversal.hpp"
#include <filesystem>
#include <windows.h>

namespace standalone::player_traversal {
// A process can play multiple encounters, disconnect, and pair with another peer in the same file.
class File {
    HANDLE file_=INVALID_HANDLE_VALUE;
    LARGE_INTEGER committed_{};
public:
    File()=default;
    File(const File&)=delete;
    File& operator=(const File&)=delete;
    ~File(){if(file_!=INVALID_HANDLE_VALUE)CloseHandle(file_);}
    bool Append(const std::filesystem::path& folder,DWORD pid,Id birth,Id batch,const Journal::Snapshot& snapshot){
        if(!pid||!birth)return false;
        if(file_==INVALID_HANDLE_VALUE){
            const auto name=L"NoReturnStandalone.player-traversal."+std::to_wstring(pid)+L"."+std::to_wstring(birth)+L".jsonl";
            file_=CreateFileW((folder/name).c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file_==INVALID_HANDLE_VALUE)return false;
        }
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<"{\"v\":1,\"batch\":"<<batch<<",\"processId\":"<<pid<<",\"birth\":\""<<birth<<"\",\"journal\":";
        Write(out,snapshot,true);out<<"}\n";
        const auto bytes=std::move(out).str();
        if(bytes.size()>MAXDWORD||!SetFilePointerEx(file_,committed_,nullptr,FILE_BEGIN))return false;
        DWORD written{};
        if(!WriteFile(file_,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)||written!=bytes.size()){
            if(SetFilePointerEx(file_,committed_,nullptr,FILE_BEGIN))SetEndOfFile(file_);
            return false;
        }
        committed_.QuadPart+=written;return true;
    }
};
inline void Flush(const std::filesystem::path& folder){
    static File file;
    journal.Drain([&](Id batch,const Journal::Snapshot& data){
        FILETIME born{},exit{},kernel{},user{};
        if(!GetProcessTimes(GetCurrentProcess(),&born,&exit,&kernel,&user))return false;
        return file.Append(folder,GetCurrentProcessId(),(Id(born.dwHighDateTime)<<32)|born.dwLowDateTime,batch,data);
    });
}
}
