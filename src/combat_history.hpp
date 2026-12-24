// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "result_trace.hpp"
#include "trace_options.hpp"
#include "enemy_wound_fiber.hpp"
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <initializer_list>
#include <type_traits>

namespace standalone::combat_history {
using Id=std::uint64_t;
inline std::atomic<bool> enabled{true};
inline std::atomic<bool> archive{true};
// The older observation rings have their own switch. Leave it untouched.
template<class Option> bool Configure(Option option){
    const bool decisions=option(L"TraceCombatDecisions")!=0;
    archive=decisions&&option(L"TraceCombatHistory")!=0;
    return decisions;
}
struct Value {
    Id n{};
    template<class T> requires(std::is_integral_v<T>||std::is_enum_v<T>)
    constexpr Value(T v):n(static_cast<Id>(v)){}
    constexpr Value(float f):n(std::bit_cast<unsigned>(f)){}
};
enum Group : unsigned {Bite,Sound,Action,Rescue,Count};
inline constexpr std::array labels{"bite","sound","action","rescue"};
struct Event {
    Id order,tick,counter;
    const char *name,*fields,*reason;
    unsigned thread,size;
    std::array<Id,24> data;
};
// Only literal strings and owned scalars cross a callback. The writer cannot
// observe a reserved record until the outermost decision/lock scope has left.
struct Cell {
    enum State : unsigned char {Free,Reserved,Committed};
    std::atomic<unsigned char> state{};
    // The writer can inspect the order while the event is still producer-owned.
    std::atomic<Id> reservedOrder{};
    Cell* next{};
    Event event;
    void Release(){
        reservedOrder.store(0,std::memory_order_relaxed);
        state.store(Free,std::memory_order_release);
    }
};
struct Batch;
inline enemy_wound_fiber::Slot<Batch> pending;
inline std::atomic<Id> sequence{},failedBatch{};
// One admission per outer batch or unbatched producer. The second check
// closes the race with the file worker without waiting on a game thread.
inline std::atomic<Id> closeDeadline{};
inline std::atomic<unsigned> active{};
inline bool On(){
    return enabled.load(std::memory_order_relaxed)&&archive.load(std::memory_order_relaxed)&&
           !result_trace::Closing()&&!failedBatch.load()&&(!closeDeadline.load()||pending.Get());
}
inline bool Enter(){
    ++active;
    if(!closeDeadline.load()&&!result_trace::Closing())return true;
    --active;
    return false;
}
struct Batch {
    Cell* first{};
    bool owns{};
    explicit Batch(bool start=true){if(start)Begin();}
    void Begin(){
        if(!On()||pending.Get()||!Enter())return;
        pending.Set(this);
        owns=pending.Get()==this;
        // Never fall back to immediate publication under a decision lock.
        if(!owns){++failedBatch;--active;}
    }
    Batch(const Batch&)=delete;
    ~Batch(){
        if(!owns)return;
        pending.Set(nullptr);
        while(first){
            auto* next=first->next;
            first->state.store(Cell::Committed,std::memory_order_release);
            first=next;
        }
        --active;
    }
};
struct Lane {
    Cell* slots;
    unsigned capacity;
    std::atomic<Id> claimed{},lost{},written{};
    void Stage(const char* name,const char* fields,std::initializer_list<Value> values,const char* reason){
        const auto ticket=claimed.fetch_add(1,std::memory_order_relaxed);
        auto& cell=slots[ticket%capacity];
        unsigned char free=Cell::Free;
        if(values.size()>cell.event.data.size()||
           !cell.state.compare_exchange_strong(free,Cell::Reserved,std::memory_order_acquire)){
            ++lost;return;
        }
        auto& e=cell.event;
        e.order=++sequence;
        cell.reservedOrder.store(e.order,std::memory_order_release);
        e.tick=GetTickCount64();e.thread=GetCurrentThreadId();
        LARGE_INTEGER stamp{};QueryPerformanceCounter(&stamp);e.counter=stamp.QuadPart;
        e.name=name;e.fields=fields;e.reason=reason;e.size=0;
        for(auto v:values)e.data[e.size++]=v.n;
        if(auto* pass=pending.Get()){cell.next=pass->first;pass->first=&cell;}
        else cell.state.store(Cell::Committed,std::memory_order_release);
    }
    // One background consumer. Failed writes leave their cells in place.
    template<class Sink> void Drain(Sink&& sink){
        for(unsigned i=0;i<capacity;++i){
            auto& c=slots[i];
            if(c.state.load(std::memory_order_acquire)!=Cell::Committed)continue;
            if(!sink(c.event))break;
            ++written;c.Release();
        }
    }
};
inline Cell bites[16384],sounds[32768],actions[8192],rescues[16384];
inline Lane lanes[Count]{{bites,16384},{sounds,32768},{actions,8192},{rescues,16384}};
static_assert(sizeof(bites)+sizeof(sounds)+sizeof(actions)+sizeof(rescues)<20u*1024*1024);
inline void Keep(Group group,const char* name,const char* fields,std::initializer_list<Value> values,const char* why=""){
    if((group==Bite&&!trace_options::bite)||!On())return;
    const bool single=!pending.Get();
    if(single&&!Enter())return;
    const auto saved=GetLastError();
    lanes[group].Stage(name,fields,values,why);
    if(single)--active;
    SetLastError(saved);
}
inline std::atomic<Id> ticket{};
inline Id Next(){return On()?++ticket:0;}
} // namespace standalone::combat_history
namespace standalone {namespace history_log=combat_history;}
