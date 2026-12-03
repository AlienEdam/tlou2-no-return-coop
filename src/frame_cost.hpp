#pragma once
#include <array>
#include <cstdint>
#include <ostream>
#include <windows.h>

namespace standalone {
class FrameCost {
    struct Total {std::uint64_t wallMs{},cpu100ns{},frames{};};
    std::array<Total,2> totals_{};
    std::uint64_t at_{},cpu_{},frames_{};
    bool paired_{};
public:
    void Sample(std::uint64_t now,std::uint64_t cpu,std::uint64_t frames,bool paired){
        if(at_&&paired_==paired&&now>at_&&now-at_<=5000&&cpu>=cpu_&&frames>=frames_){
            auto& total=totals_[paired?1:0];
            total.wallMs+=now-at_;total.cpu100ns+=cpu-cpu_;total.frames+=frames-frames_;
        }
        at_=now;cpu_=cpu;frames_=frames;paired_=paired;
    }
    void Observe(std::uint64_t now,std::uint64_t frames,bool paired){
        FILETIME created{},exitTime{},kernel{},user{};
        if(GetProcessTimes(GetCurrentProcess(),&created,&exitTime,&kernel,&user)){
            const auto ticks=[](FILETIME time){return (std::uint64_t(time.dwHighDateTime)<<32)|time.dwLowDateTime;};
            Sample(now,ticks(kernel)+ticks(user),frames,paired);
        }
    }
    // CPU time is summed across game threads. Frame intervals also include waiting and GPU time.
    void Write(std::ostream& out) const {
        out<<"{";
        for(unsigned i=0;i<totals_.size();++i){
            const auto& t=totals_[i];
            out<<(i?",\"paired\":{" : "\"unpaired\":{")<<"\"wallMs\":"<<t.wallMs<<",\"frames\":"<<t.frames<<",\"processCpuMs\":"<<t.cpu100ns/10000;
            out<<",\"meanFrameIntervalMs\":";
            if(t.frames)out<<static_cast<double>(t.wallMs)/t.frames;else out<<"null";
            out<<"}";
        }
        out<<"}";
    }
};
}
