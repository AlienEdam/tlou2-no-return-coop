#pragma once
#include "r21_enemy_evaluation.hpp"

namespace standalone::r23_enemy_search_scope {
using Id=std::uint64_t;
using Subject=r21_enemy_evaluation::Subject;
struct Ticket {
    const void* params{};
    Subject subject{};
    Id set{},serial{};
    unsigned slot{};
    explicit operator bool()const{return serial!=0;}
};
// The game's serial and job paths pass the same MeleeMoveSearchParams reference.
// Only a copied subject can cross workers. The native search owns its input until it joins the jobs.
class Searches {
    struct Row {Ticket ticket{};unsigned callers{};bool traced{},ambiguous{};};
    std::array<Row,8> rows_{};
    SRWLOCK lock_=SRWLOCK_INIT;
    std::atomic<unsigned> active_{};
    unsigned overflow_{};
public:
    std::atomic<bool> enabled{};
    std::atomic<Id> considered{},sampled{},capacity{},collisions{};
    bool Any()const{return active_.load(std::memory_order_acquire)!=0;}
    static bool Sample(Id n){return n>0&&(n<=8||n%8==0);}
    Ticket Begin(const void* params,const Subject& subject,Id set){
        if(!params||!subject||!enabled.load(std::memory_order_relaxed))return {};
        const auto serial=considered.fetch_add(1,std::memory_order_relaxed)+1;
        const bool sample=Sample(serial);
        Ticket ticket{};
        AcquireSRWLockExclusive(&lock_);
        // Every live address occupies a slot, including unsampled searches. An
        // overlap silences the address until every owner has unwound in any order.
        for(auto& row:rows_)if(row.callers&&row.ticket.params==params){
            ++row.callers;row.ambiguous=true;ticket=row.ticket;++collisions;break;
        }
        if(!ticket&&!overflow_)for(unsigned i=0;i<rows_.size();++i){
            if(rows_[i].callers)continue;
            ticket={params,subject,set,serial,i};rows_[i]={ticket,1,sample,false};
            if(sample){active_.fetch_add(1,std::memory_order_release);++sampled;}
            break;
        }
        if(!ticket){
            ++overflow_;++capacity;
            ticket={params,{},0,serial,static_cast<unsigned>(rows_.size())};
        }
        ReleaseSRWLockExclusive(&lock_);
        return ticket;
    }
    void End(const Ticket& ticket){
        if(!ticket)return;
        AcquireSRWLockExclusive(&lock_);
        if(ticket.slot==rows_.size()){
            --overflow_;
        }else{
            auto& row=rows_[ticket.slot];
            if(row.ticket.serial==ticket.serial&&row.callers){
                --row.callers;
                if(!row.callers){
                    if(row.traced)active_.fetch_sub(1,std::memory_order_release);
                    row={};
                }
            }
        }
        ReleaseSRWLockExclusive(&lock_);
    }
    Ticket Read(const void* params){
        Ticket found{};
        if(!params||!Any())return found;
        AcquireSRWLockShared(&lock_);
        if(!overflow_)for(const auto& row:rows_)if(row.traced&&!row.ambiguous&&row.ticket.params==params){found=row.ticket;break;}
        ReleaseSRWLockShared(&lock_);
        return found;
    }
};
inline Searches searches;
}
