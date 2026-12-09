#pragma once
#include "freeze_telemetry.hpp"
#include "script_context.hpp"
#include "scheduler_waits.hpp"
#include "lib/join-run/native_memory.hpp"

namespace standalone::fit_capture {
using W=freeze::Word;
constexpr W Magic=0x314d56544946524eULL;
struct Journal {
    W magic=Magic;
    freeze::Ring<20,512> events;
    std::array<freeze::Slot<20>,64> outstanding{};
    freeze::Cell next{},lost{};
};
inline std::atomic<Journal*> journal{};
using Fields=std::array<W,20>;
struct Pending {Journal* log{};W serial{};unsigned slot{};Fields fields{};};
inline Pending Enter(Fields fields){
    auto* log=journal.load(std::memory_order_acquire);if(!log)return {};
    const W seq=++log->next;fields[0]=seq;fields[1]=1;fields[2]=GetTickCount64();fields[3]=GetCurrentThreadId();
    for(unsigned i=0;i<log->outstanding.size();++i){
        auto& s=log->outstanding[(seq+i)%log->outstanding.size()];W free{};
        if(!s.tag.compare_exchange_strong(free,seq*2-1))continue;
        for(unsigned j=0;j<fields.size();++j)s.values[j].store(fields[j],std::memory_order_relaxed);
        s.tag.store(seq*2,std::memory_order_release);log->events.Put(fields);
        return {log,seq,static_cast<unsigned>((seq+i)%log->outstanding.size()),fields};
    }
    ++log->lost;log->events.Put(fields);return {log,seq,64,fields};
}
inline void End(Pending& p,bool returned,W result){
    if(!p.log)return;
    p.fields[1]=returned?2:3;p.fields[2]=GetTickCount64();p.fields[19]=result;p.log->events.Put(p.fields);
    if(p.slot<64&&returned)p.log->outstanding[p.slot].tag.store(0,std::memory_order_release);
}
// The scheduler's registered callback and its descriptor are identified at the
// verified dispatch frame. An absent frame produces an explicitly unknown job.
inline std::array<W,2> WorkerJob(){
    const auto image=scheduler_waits::verifiedImage.load();
    if(!image)return {};
    CONTEXT c{};RtlCaptureContext(&c);
    const W stackLimit=reinterpret_cast<W>(reinterpret_cast<NT_TIB*>(NtCurrentTeb())->StackBase);
    for(unsigned depth=0;depth<48&&c.Rip&&c.Rsp<stackLimit;++depth){
        if(c.Rip==image+0x126e01b){
            std::array<W,3> job{};
            if(native_join::native::Read(c.Rsi,job)&&job[0]==image+0xe40930&&job[1]&&job[2])return {c.Rsi,job[2]};
            break;
        }
        DWORD64 base{};const auto before=c.Rsp;
        if(auto* entry=RtlLookupFunctionEntry(c.Rip,&base,nullptr)){
            void* handler{};DWORD64 frame{};
            RtlVirtualUnwind(UNW_FLAG_NHANDLER,base,c.Rip,entry,&c,&handler,&frame,nullptr);
        }else{
            if(!native_join::native::Read(c.Rsp,c.Rip))break;
            c.Rsp+=sizeof(W);
        }
        if(c.Rsp<=before)break;
    }
    return {};
}
}
