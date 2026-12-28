#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <ostream>

namespace standalone {
// The newest N rows of a record the game writes and the status file reads. The
// game never waits for the reader: it skips a row while the reader copies, and
// the reader builds its text from the copy.
template<class Row,std::size_t N>
struct RowLog {
    using Id=std::uint64_t;
    struct Data {std::array<Row,N> rows{};Id total{};};
    std::mutex lock;Data data;std::atomic<Id> skipped{};
    template<class F> bool Write(F f){
        std::unique_lock guard(lock,std::try_to_lock);
        if(!guard){++skipped;return false;}
        f(data);return true;
    }
    static void Push(Data& d,const Row& r){d.rows[d.total++%N]=r;}
    template<class F> void Json(std::ostream& out,F row){
        auto copy=std::make_unique<Data>();
        {std::lock_guard guard(lock);*copy=data;}
        out<<"\"skipped\":"<<skipped.load()<<",\"total\":"<<copy->total<<",\"rows\":[";
        const Id first=copy->total>N?copy->total-N:0;
        for(Id i=first;i<copy->total;++i){if(i!=first)out<<',';row(copy->rows[i%N]);}
        out<<']';
    }
};
// The status file is JSON, which has no word for a broken number.
template<class Point>
void WritePoint(std::ostream& out,const Point& p){
    for(int i=0;i<3;++i){if(i)out<<',';if(std::isfinite(p[i]))out<<p[i];else out<<"null";}
}
}
