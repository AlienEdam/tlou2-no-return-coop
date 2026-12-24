// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <initializer_list>

// The helper retains the page-file view until the process is signalled.
// Callbacks only publish owned scalars and short literal labels. No file I/O,
// allocation, lock waits or dependency on the status writer or HUD permission.
namespace standalone::result_trace {
using Word=std::uint64_t;
inline constexpr Word BudgetMs=250;
inline std::atomic<Word> deadline{};
inline bool Closing(){return deadline.load(std::memory_order_acquire)!=0;}
inline bool Expired(){
    const Word until=deadline.load();
    return until&&GetTickCount64()>=until;
}
enum File : unsigned {Motion,Combat,Camera,Traversal,Binding,Shield,FileCount};
inline constexpr const char* Names[]{"motion","combat","camera","traversal","binding","shield"};
struct Counters {
    std::atomic<Word> retained{},evictedBytes{},evictedUnits{},oversize{},errors{},firstError{},lost{},pending{},eventBytes{},eventLoss{};
    void Error(Word code){
        ++errors;
        Word empty{};
        firstError.compare_exchange_strong(empty,code?code:ERROR_WRITE_FAULT);
    }
};
struct Row {
    std::atomic<Word> order{};
    Word tick{},thread{};
    char label[48]{};
    Word data[12]{};
    unsigned size{};
};
template<unsigned N> struct Lane {
    std::atomic<Word> issued{},missed{};
    std::array<Row,N> rows{};
    void Add(Word traceOrder,const char* name,std::initializer_list<Word> values){
        constexpr Word busy=Word{1}<<63;
        auto& row=rows[issued.fetch_add(1)%N];
        auto old=row.order.load();
        if(old>=traceOrder||!row.order.compare_exchange_strong(old,traceOrder|busy)){++missed;return;}
        row.tick=GetTickCount64();
        row.thread=GetCurrentThreadId();
        unsigned i{};
        for(;i+1<sizeof(row.label)&&name[i];++i)row.label[i]=name[i];
        row.label[i]=0;
        row.size=0;
        for(auto value:values){
            if(row.size==std::size(row.data)){++missed;break;}
            row.data[row.size++]=value;
        }
        row.order.store(traceOrder,std::memory_order_release);
    }
};
struct Book {
    std::atomic<Word> serial{},closing{};
    Lane<512> results;
    Lane<128> decisions;
    Lane<64> exit;
    Counters files[FileCount];
};
static_assert(sizeof(Book)<128*1024&&std::atomic<Word>::is_always_lock_free);
inline Book fallback;
inline std::atomic<Book*> current{&fallback};
inline Counters& Stats(File file){return current.load()->files[file];}
inline void Result(const char* name,std::initializer_list<Word> values={}){
    auto& b=*current.load();b.results.Add(++b.serial,name,values);
}
inline void Decision(const char* name,std::initializer_list<Word> values={}){
    auto& b=*current.load();b.decisions.Add(++b.serial,name,values);
}
inline void Exit(const char* name,std::initializer_list<Word> values={}){
    auto& b=*current.load();b.exit.Add(++b.serial,name,values);
}
inline void Begin(Word now){
    Word open{};
    if(deadline.compare_exchange_strong(open,now+BudgetMs)){
        current.load()->closing=now;
        Exit("admission closed",{now,now+BudgetMs});
    }
}
}
