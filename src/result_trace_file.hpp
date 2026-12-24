// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "result_trace.hpp"
#include <filesystem>
#include <iomanip>
#include <sstream>

namespace standalone::result_trace {
// Called by the helper only after the parent has exited. A writer killed
// between reservation and publication leaves a busy slot, never a torn row.
inline void WriteCounters(std::ostream& out,const Book& b){
    out<<'{';
    for(unsigned i=0;i<FileCount;++i){
        const auto& c=b.files[i];
        if(i)out<<',';
        out<<std::quoted(Names[i])<<":{\"retained\":"<<c.retained<<",\"evictedBytes\":"<<c.evictedBytes
           <<",\"evictedUnits\":"<<c.evictedUnits<<",\"oversize\":"<<c.oversize<<",\"errors\":"<<c.errors
           <<",\"firstError\":"<<c.firstError<<",\"lost\":"<<c.lost<<",\"pending\":"<<c.pending
           <<",\"eventBytes\":"<<c.eventBytes<<",\"eventLoss\":"<<c.eventLoss<<'}';
    }
    out<<'}';
}
inline std::string Encode(const Book& b,Word pid,Word birth,Word exitTime,Word observed){
    std::ostringstream out;out.imbue(std::locale::classic());
    out<<"{\"schema\":1,\"pid\":"<<pid<<",\"birth\":"<<birth<<",\"exitFiletime\":"<<exitTime
       <<",\"observedTick\":"<<observed<<",\"files\":";
    WriteCounters(out,b);
    out<<"}\n";
    const auto emit=[&](const char* name,const auto& lane){
        const auto issued=lane.issued.load(),n=lane.rows.size();
        Word saved{};
        for(auto i=issued>n?issued-n:0;i<issued;++i){
            const auto& r=lane.rows[i%n];
            const auto order=r.order.load();
            if(!order||(order>>63)||r.size>std::size(r.data))continue;
            ++saved;
            out<<"{\"lane\":"<<std::quoted(name)<<",\"order\":"<<order<<",\"tick\":"<<r.tick
               <<",\"thread\":"<<r.thread<<",\"event\":"<<std::quoted(r.label)<<",\"data\":[";
            for(unsigned j=0;j<r.size;++j){if(j)out<<',';out<<r.data[j];}
            out<<"]}\n";
        }
        out<<"{\"lane\":"<<std::quoted(name)<<",\"issued\":"<<issued<<",\"saved\":"<<saved
           <<",\"lost\":"<<issued-saved<<",\"contention\":"<<lane.missed<<"}\n";
    };
    emit("results",b.results);emit("decisions",b.decisions);emit("exit",b.exit);
    return out.str();
}
inline bool Save(const std::filesystem::path& path,const Book& b,Word pid,Word birth,Word exitTime,Word observed){
    const auto text=Encode(b,pid,birth,exitTime,observed);
    HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,0,nullptr);
    if(file==INVALID_HANDLE_VALUE)return false;
    DWORD n{};
    const bool ok=WriteFile(file,text.data(),static_cast<DWORD>(text.size()),&n,nullptr)&&n==text.size();
    CloseHandle(file);
    return ok;
}
}
