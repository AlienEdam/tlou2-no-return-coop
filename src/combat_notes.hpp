#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <ostream>
#include <sstream>
#include <string>

namespace standalone::interactions {
using U=std::uint64_t;
inline bool enabled=true;
// No waiting on a producer or on the status thread. The reporter formats a
// private copy, never an entry the next callback might reuse.
template<class T> struct Cell {
    std::atomic_flag busy{};
    T value{};
    template<class F> bool Visit(F f){
        if(busy.test_and_set(std::memory_order_acquire))return false;
        f(value);
        busy.clear(std::memory_order_release);
        return true;
    }
};
template<class T,size_t N> struct History {
    struct Entry {U order{};T row{};};
    std::array<Cell<Entry>,N> cells{};
    std::atomic<U> next{},lost{};
    U Put(const T& row){
        if(!enabled)return 0;
        const U serial=++next;
        if(!cells[serial%N].Visit([&](Entry& e){
            if(e.order<serial)e={serial,row};else ++lost;
        }))++lost;
        return serial;
    }
    template<class F> void Write(std::ostream& out,F format,size_t limit=512*1024){
        const auto end=next.load();
        U skipped{},trimmed{};
        out<<"{\"total\":"<<end<<",\"overwritten\":"<<(end>N?end-N:0)<<",\"lost\":"<<lost.load()<<",\"rows\":[";
        size_t used{};
        for(U i=end;i&&end-i<N;--i){
            Entry e{};
            if(!cells[i%N].Visit([&](Entry& a){e=a;})||e.order!=i){++skipped;continue;}
            std::ostringstream record;
            format(record,e.row);
            auto s=record.str();
            if(used+s.size()+1>limit){trimmed=(std::min)(end,U{N})-(end-i);break;}
            if(used)out<<',';
            used+=s.size()+1;out<<s;
        }
        out<<"],\"snapshotGaps\":"<<skipped<<",\"omitted\":"<<trimmed<<'}';
    }
};
}
