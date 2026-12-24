// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "recent_file.hpp"
#include "player_traversal.hpp"
#include <filesystem>
#include <windows.h>

namespace standalone::player_traversal {
// A process can play multiple encounters, disconnect, and pair with another peer in the same file.
class File {
    recent_file::Window window_{recent_file::Traversal,result_trace::Stats(result_trace::Traversal)};
public:
    bool Append(const std::filesystem::path& folder,DWORD pid,Id birth,Id batch,const Journal::Snapshot& snapshot){
        if(!pid||!birth)return false;
        const auto name=L"NoReturnCoop.player-traversal."+std::to_wstring(pid)+L"."+std::to_wstring(birth)+L".jsonl";
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<"{\"v\":1,\"batch\":"<<batch<<",\"processId\":"<<pid<<",\"birth\":\""<<birth<<"\",\"journal\":";
        Write(out,snapshot,true);out<<"}\n";
        const auto bytes=std::move(out).str();
        return window_.Append(folder/name,bytes);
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
