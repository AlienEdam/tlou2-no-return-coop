#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <cstddef>
#include <mutex>
#include <ostream>

namespace standalone::interaction_history {
inline std::atomic<bool> enabled{true};

// Writers run on the VM, input or UI callback. Copy under the lock and
// format on the status thread. Missing samples remain visible to the reader.
template<class State, class Detail, std::size_t Capacity=64>
class History {
    using Id=std::uint64_t;
    struct Row {Id first{},last{};State state{};Detail detail{};};
    std::array<Row,Capacity> rows_{};
    std::mutex mutex_;
    Id total_{};
    std::atomic<Id> missed_{};
public:
    bool Observe(Id now,const State& state,const Detail& detail){
        if(!enabled.load(std::memory_order_relaxed))return false;
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){missed_.fetch_add(1,std::memory_order_relaxed);return false;}
        if(total_){
            auto& prev=rows_[(total_-1)%Capacity];
            if(now>=prev.last&&prev.state==state){prev.last=now;return false;}
        }
        rows_[total_++%Capacity]={now,now,state,detail};
        return true;
    }
    template<class Fields> void Write(std::ostream& out,Fields fields){
        decltype(rows_) copy;
        Id count{};
        {std::lock_guard lock(mutex_);copy=rows_;count=total_;}
        out<<"{\"total\":"<<count<<",\"missedSamples\":"<<missed_.load()<<",\"changes\":[";
        const auto first=count>Capacity?count-Capacity:0;
        for(auto i=first;i<count;++i){
            const auto& r=copy[i%Capacity];
            if(i!=first)out<<',';
            out<<"{\"firstMs\":"<<r.first<<",\"lastMs\":"<<r.last;
            fields(out,r.state,r.detail);out<<'}';
        }
        out<<"]}";
    }
};
}
