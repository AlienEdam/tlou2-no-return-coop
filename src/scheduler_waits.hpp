#pragma once
#include "retail_pins.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <ostream>

namespace standalone::scheduler_waits {
using Word=std::uint64_t;
inline std::atomic<Word> verifiedImage{};
inline void Prepare(Word image) {
    for (const auto& pin:retail::stability::SchedulerPins) if (!pin_match::Matches(image,pin)) return;
    verifiedImage.store(image,std::memory_order_release);
}
inline constexpr size_t Limit=32;
struct Counter {
    Word address{};
    std::array<Word,7> fields{};
    bool read{};
};
struct Wait {
    Word record{}, callback{}, argument{}, fiberSlot{}, completion{}, mode{}, target[2]{};
    Counter depends[2]{}, finishes{};
    bool array{}, stable{};
};
struct Sample {
    Word tick{}, frame{}, scheduler{}, jobs{}, arrayHead{};
    unsigned count{}, unreadable{}, changing{};
    bool header{}, stable{}, truncated{};
    std::array<Wait,Limit*2> waits{};
};
inline Word Rva(Word ptr,Word base) {
    // External functions and names keep their absolute identity in the receipt.
    return base && ptr>=base && ptr-base<0x9a68000 ? ptr-base : 0;
}
template<class Read>
Sample Capture(Word image,Word tick,Word frame,Read read) {
    Sample out{};
    out.tick=tick;
    out.frame=frame;
    if (!image) return out;
    if (!read(image+retail::stability::Scheduler,out.scheduler) || !out.scheduler) {
        ++out.unreadable;
        return out;
    }
    // WakeUpWaitingJobs reads the linked arrays at +20, the job records at +30 and their count at +38.
    const Word table=out.scheduler+0x5e00;
    std::array<Word,4> header{};
    if (!read(table+0x20,header)) { ++out.unreadable; return out; }
    out.header=true;
    out.arrayHead=header[0];
    out.jobs=header[3];
    auto counter=[&](Word address) {
        Counter c{};
        c.address=address;
        if (address && !(c.read=read(address,c.fields))) ++out.unreadable;
        return c;
    };
    out.truncated=out.jobs>Limit;
    for (Word i=0; i<out.jobs && i<Limit; ++i) {
        Wait& w=out.waits[out.count++];
        if (!header[2]) { ++out.unreadable; break; }
        w.record=header[2]+i*0x100;
        std::array<Word,22> job{},again{};
        if (!read(w.record,job)) { ++out.unreadable; continue; }
        w.callback=job[0]; w.argument=job[1]; w.completion=job[2]; w.fiberSlot=job[21];
        w.depends[0]=counter(job[3]); w.depends[1]=counter(job[4]);
        w.target[0]=job[5]; w.target[1]=job[6]; w.mode=job[7]&15;
        w.finishes=counter(w.completion);
        w.stable=read(w.record,again) && again==job;
        if (!w.stable) ++out.changing;
    }
    Word node=out.arrayHead;
    std::array<Word,Limit> visited{};
    for (size_t i=0; node && i<Limit; ++i) {
        if (std::find(visited.begin(),visited.begin()+i,node)!=visited.begin()+i) {
            ++out.changing;
            break;
        }
        visited[i]=node;
        std::array<Word,2> link{},againLink{};
        std::array<Word,6> desc{},againDesc{};
        if (!read(node,link) || !link[0] || !read(link[0],desc)) { ++out.unreadable; break; }
        Wait& w=out.waits[out.count++];
        w.array=true; w.record=link[0];
        w.depends[0]=counter(desc[3]); w.target[0]=desc[4]; w.mode=static_cast<unsigned>(desc[5]);
        w.stable=read(w.record,againDesc) && againDesc==desc && read(node,againLink) && againLink==link;
        if (!w.stable) { ++out.changing; break; }
        node=link[1];
    }
    if (node) out.truncated=true;
    std::array<Word,4> after{};
    Word owner{};
    out.stable=read(table+0x20,after) && after==header &&
        read(image+retail::stability::Scheduler,owner) && owner==out.scheduler;
    return out;
}
// Only called on the watchdog worker after a real frame stall. Never take a game lock here.
inline Sample ReadIncident(Word tick,Word frame) {
    return Capture(verifiedImage.load(std::memory_order_acquire),tick,frame,[](Word address, auto& value) {
        SIZE_T got{};
        return address>=0x10000 && ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),
            &value,sizeof(value),&got) && got==sizeof(value);
    });
}
inline void WriteCounter(std::ostream& out,const Counter& c) {
    if (!c.address) { out<<"null"; return; }
    out<<"{\"address\":"<<c.address<<",\"readable\":"<<(c.read?"true":"false");
    if (c.read) {
        const auto image=verifiedImage.load();
        out<<",\"value\":"<<static_cast<std::int64_t>(c.fields[6])
           <<",\"sourceFileRva\":"<<Rva(c.fields[0],image)<<",\"sourceLine\":"<<c.fields[1]
           <<",\"sourceFunctionRva\":"<<Rva(c.fields[2],image)<<",\"registrationTick\":"<<c.fields[3];
    }
    out<<'}';
}
inline void Write(std::ostream& out,const Sample& s) {
    out<<"{\"tick\":"<<s.tick<<",\"frameTick\":"<<s.frame<<",\"scheduler\":"<<s.scheduler
       <<",\"headerRead\":"<<(s.header?"true":"false")<<",\"sameHeaderAfterRead\":"<<(s.stable?"true":"false")
       <<",\"waitingJobCount\":"<<s.jobs<<",\"arrayHead\":"<<s.arrayHead
       <<",\"truncated\":"<<(s.truncated?"true":"false")<<",\"unreadable\":"<<s.unreadable
       <<",\"changingRows\":"<<s.changing<<",\"waits\":[";
    for (unsigned i=0;i<s.count;++i) {
        const auto& w=s.waits[i];
        if (i) out<<',';
        out<<"{\"kind\":\""<<(w.array?"job-array":"job")<<"\",\"record\":"<<w.record
           <<",\"sameRecordAfterRead\":"<<(w.stable?"true":"false")<<",\"callback\":"<<w.callback
           <<",\"callbackRva\":"<<Rva(w.callback,verifiedImage.load())<<",\"argument\":"<<w.argument
           <<",\"fiberSlot\":"<<w.fiberSlot<<",\"comparisonFlags\":"<<w.mode<<",\"completionCounter\":";
        WriteCounter(out,w.finishes);
        out<<",\"dependencies\":[";
        for (unsigned n=0;n<(w.array?1u:2u);++n) {
            if (n) out<<',';
            out<<"{\"target\":"<<static_cast<std::int64_t>(w.target[n])<<",\"counter\":";
            WriteCounter(out,w.depends[n]); out<<'}';
        }
        out<<"]}";
    }
    out<<"]}";
}
}
