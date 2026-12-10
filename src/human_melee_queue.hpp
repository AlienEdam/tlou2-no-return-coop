#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <algorithm>
#include <chrono>
#include <mutex>

// Fixed storage for concurrent producers and one journal drain. No producer
// takes a consumer lock or waits for a reserved slot to be published.
namespace standalone::human_melee_trace {
#ifdef NR_HUMAN_MELEE_TIMING
inline thread_local bool measureAttempts{};
inline thread_local std::uint64_t longestAttemptNs{},hookAttemptNs{};
struct TimedAttempt {
    std::chrono::steady_clock::time_point begin{};
    TimedAttempt(){if(measureAttempts)begin=std::chrono::steady_clock::now();}
    ~TimedAttempt(){if(measureAttempts){
        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count();
        hookAttemptNs+=static_cast<std::uint64_t>(ns);
        longestAttemptNs=(std::max)(longestAttemptNs,static_cast<std::uint64_t>(ns));
    }}
};
#endif
inline std::unique_lock<std::mutex> TryWatch(std::mutex& lock){
#ifdef NR_HUMAN_MELEE_TIMING
    TimedAttempt sample;
#endif
    return std::unique_lock<std::mutex>(lock,std::try_to_lock);
}
enum class Push {Saved, Full, Busy};
template<class T, unsigned Limit> class Mailbox {
    using Ticket=std::uint64_t;
    struct Cell {std::atomic<Ticket> turn{};T value{};};
    std::array<Cell,Limit> cells_;
    std::atomic<Ticket> next_{};
    std::atomic<Ticket> read_{};
public:
    Mailbox(){for(unsigned i=0;i<Limit;++i)cells_[i].turn.store(i,std::memory_order_relaxed);}
    Push Put(const T& value,std::atomic<Ticket>& collisions){
#ifdef NR_HUMAN_MELEE_TIMING
        TimedAttempt sample;
#endif
        auto pos=next_.load(std::memory_order_relaxed);
        for(unsigned attempt=0;attempt<12;++attempt){
            auto& cell=cells_[pos%Limit];
            const auto turn=cell.turn.load(std::memory_order_acquire);
            if(turn==pos){
                if(next_.compare_exchange_strong(pos,pos+1,std::memory_order_relaxed)){
                    cell.value=value;
                    cell.turn.store(pos+1,std::memory_order_release);
                    return Push::Saved;
                }
            }else if(turn<pos&&next_.load(std::memory_order_relaxed)==pos)return Push::Full;
            else pos=next_.load(std::memory_order_relaxed);
            collisions.fetch_add(1,std::memory_order_relaxed);
        }
        return Push::Busy;
    }
    bool Pending()const{return read_.load(std::memory_order_relaxed)!=next_.load(std::memory_order_relaxed);}
    template<class F> void Drain(F consume){
        auto pos=read_.load(std::memory_order_relaxed);
        const auto limit=next_.load(std::memory_order_acquire);
        for(;pos<limit;++pos){
            auto& cell=cells_[pos%Limit];
            if(cell.turn.load(std::memory_order_acquire)!=pos+1)break;
            consume(cell.value);
            cell.turn.store(pos+Limit,std::memory_order_release);
        }
        read_.store(pos,std::memory_order_relaxed);
    }
};
}
