#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <sstream>

namespace standalone::hit_spray_refusals {
struct Producer {
    std::uintptr_t rva{};
    unsigned line{};
};
struct Row {
    std::uint64_t tick{}, ticket{};
    Producer caller{};
    std::uint64_t joint{};
    bool liveParent{}, atImpact{}, ownerProvided{}, ownerKnown{}, ownerResolved{};
    bool located{}, inspectedSupported{}, initiallyRelative{}, initiallyOnVictim{}, bound{}, relative{};
    // -1 when frame binding already failed and the stock path skipped the lifetime check.
    int victimLive{};
};
class Journal {
    std::mutex gate_;
    std::array<Row,64> rows_{};
    std::uint64_t written_{};
    std::atomic<std::uint64_t> busy_{};
public:
    void Record(const Row& row){
        std::unique_lock lock(gate_,std::try_to_lock);
        if(!lock){++busy_;return;}
        rows_[written_++%rows_.size()]=row;
    }
    std::string Json(){
        decltype(rows_) rows;
        std::uint64_t end;
        {
            std::lock_guard lock(gate_);
            rows=rows_;
            end=written_;
        }
        const auto begin=end>rows.size()?end-rows.size():0;
        std::ostringstream o;
        o<<std::boolalpha<<"{\"written\":"<<end<<",\"overwritten\":"<<begin
         <<",\"busyDrops\":"<<busy_.load()<<",\"rows\":[";
        for(auto i=begin;i<end;++i){
            const auto& r=rows[i%rows.size()];
            if(i!=begin)o<<',';
            o<<"{\"tick\":"<<r.tick<<",\"ticket\":"<<r.ticket<<",\"callerRva\":"<<r.caller.rva
             <<",\"stockLine\":"<<r.caller.line<<",\"joint\":"<<r.joint<<",\"liveParent\":"<<r.liveParent
             <<",\"atImpact\":"<<r.atImpact<<",\"ownerProvided\":"<<r.ownerProvided
             <<",\"ownerKnown\":"<<r.ownerKnown<<",\"ownerResolved\":"<<r.ownerResolved
             <<",\"located\":"<<r.located<<",\"inspectedSupported\":"<<r.inspectedSupported
             <<",\"initiallyRelative\":"<<r.initiallyRelative<<",\"initiallyOnVictim\":"<<r.initiallyOnVictim
             <<",\"bound\":"<<r.bound<<",\"relative\":"<<r.relative
             <<",\"victimLive\":"<<(r.victimLive<0?"null":r.victimLive?"true":"false")<<'}';
        }
        o<<"]}";
        return o.str();
    }
};
inline Journal journal;
}
