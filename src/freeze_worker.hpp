#pragma once
#include "scheduler_waits.hpp"
#include <cstring>
#include <span>

namespace standalone::reports {
namespace waits=scheduler_waits;
using Address=std::uint64_t;

// A saved AMD64 exception and its dispatcher context, not a string of possible
// return addresses. Only inspect copies after all suspended workers resumed.
inline bool WorkerEvidence(std::span<const BYTE> stack,Address low,Address image,const waits::Sample& jobs){
    if(!image||!jobs.header||!jobs.stable||jobs.truncated||!jobs.count||jobs.count>jobs.waits.size())return false;
    const auto word=[&](size_t at){Address v{};std::memcpy(&v,stack.data()+at,sizeof v);return v;};
    constexpr size_t recordOffset=0x4f0; // Windows x64 exception dispatch frame
    for(size_t i=0;i+recordOffset+48<=stack.size();i+=8){
        const auto record=i+recordOffset;
        if(word(record)!=EXCEPTION_ACCESS_VIOLATION||word(record+8)||word(record+24)!=2)continue;
        CONTEXT saved{};std::memcpy(&saved,stack.data()+i,sizeof saved);
        if((saved.ContextFlags&CONTEXT_FULL)!=CONTEXT_FULL||saved.Rip!=word(record+16)||
           !waits::Rva(saved.Rip,image)||saved.Rsp<low||saved.Rsp-low<record+48||
           saved.Rsp-low>=stack.size()||saved.Rsp%8)continue;
        for(size_t j=saved.Rsp-low;j+24<=stack.size();j+=8){
            if(word(j)!=image+retail::stability::ProcessJob)continue;
            const auto counter=word(j+16);
            if(!counter)continue;
            for(unsigned k=0;k<jobs.count;++k){
                const auto& job=jobs.waits[k];
                if(!job.stable)continue;
                for(unsigned slot=0;slot<2;++slot){
                    const auto& c=job.depends[slot];
                    if(c.read&&c.address==counter&&c.fields[1]==1499&&c.fields[6]==1&&!job.target[slot])return true;
                }
            }
        }
    }
    return false;
}
template<class Threads> bool WorkerHint(const Threads& threads,Address image,const waits::Sample& jobs){
    for(const auto& thread:threads){
        if(!thread.error&&thread.name.starts_with(L"NdJobWorkerThread ")&&
           WorkerEvidence(thread.stack,thread.ctx.Rsp,image,jobs))return true;
    }
    return false;
}
template<class Sample>
bool IncidentWorkerHint(const Sample& first,const Sample& second,Address image,const waits::Sample& jobs,
                        Address frame,Address encounter){
    if(!image||!frame||!encounter||jobs.frame!=frame||first.beat!=frame||second.beat!=frame||
       first.encounter!=encounter||second.encounter!=encounter)return false;
    return WorkerHint(first.threads,image,jobs)||WorkerHint(second.threads,image,jobs);
}
inline void WithWorkerHint(std::string& metadata){
    metadata.pop_back();
    metadata+=R"(,"workerExceptionHint":{"status":"unconfirmed","exception":"access violation","job":"outstanding process execution"}})";
}
}
