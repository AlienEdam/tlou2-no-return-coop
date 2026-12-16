// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <mutex>
#include <ostream>

namespace native_join::lobby::trace {
using Id=std::uint64_t;
struct Context {
    Id generation{},ticket{},epoch{};
    bool guest{};
};
struct Event {
    Context context;
    Id tick{},attempt{};
    const char* step{};
    const char* reason{};
    unsigned provider{};
};
inline std::atomic<bool> enabled{true};
inline std::atomic<Id> missed{};
inline std::mutex mutex;
inline std::array<Event,256> events{};
inline Id count{};
// Only static diagnostic literals are retained. A busy producer drops its row.
// No address, code, request ID, topic, provider response or exception text.
inline void Record(Context context,Id now,const char* step,const char* reason="ok",unsigned provider=0,Id attempt=0){
    if(!enabled)return;
    std::unique_lock guard(mutex,std::try_to_lock);
    if(!guard){++missed;return;}
    events[count++%events.size()]={context,now,attempt,step,reason,provider};
}
inline void Write(std::ostream& out){
    decltype(events) rows;
    Id end{};
    {std::lock_guard guard(mutex);rows=events;end=count;}
    const auto first=end>rows.size()?end-rows.size():0;
    out<<"{\"enabled\":"<<(enabled?"true":"false")<<",\"overwritten\":"<<first
       <<",\"missed\":"<<missed.load()<<",\"events\":[";
    for(Id i=first;i<end;++i){
        const auto& r=rows[i%rows.size()];const auto& c=r.context;
        if(i!=first)out<<',';
        out<<"{\"order\":"<<i+1<<",\"tick\":"<<r.tick<<",\"side\":\""<<(c.guest?"guest":"host")
           <<"\",\"generation\":"<<c.generation<<",\"ticket\":"<<c.ticket<<",\"pairEpoch\":"<<c.epoch
           <<",\"provider\":"<<r.provider<<",\"attempt\":"<<r.attempt
           <<",\"step\":\""<<r.step<<"\",\"reason\":\""<<r.reason<<"\"}";
    }
    out<<"]}";
}
}
