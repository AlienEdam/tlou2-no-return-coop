#pragma once
#include "clicker_stun_layer.hpp"
#include <atomic>
#include <cstdint>
#include <optional>

namespace standalone::knee_reaction {
using Id=std::uint64_t;
using Window=clicker_reaction::NativeWindow;
inline bool enabled=true;

// The encounter script scans one life at a time. Writers call Arrival while
// holding their queue lock. An earlier arrival is visible to the queue read,
// a later one invalidates only the matching scan. Never wait on a writer.
struct Life {Id scope,spawner,occurrence,host,guest;};
class OwnershipScan {
    static constexpr Id idle=0,changed=1;
    inline static std::atomic<Id> ticket{},scope{},spawner{},occurrence{},host{},guest{};
    inline static Id next=changed; // Only the script holding the slot advances it.
    bool acquired{};
public:
    explicit OwnershipScan(Life life){
        Id empty=idle;
        if(!ticket.compare_exchange_strong(empty,changed))return;
        acquired=true;
        scope.store(life.scope,std::memory_order_relaxed);
        spawner.store(life.spawner,std::memory_order_relaxed);
        occurrence.store(life.occurrence,std::memory_order_relaxed);
        host.store(life.host,std::memory_order_relaxed);
        guest.store(life.guest,std::memory_order_relaxed);
        Arm();
    }
    OwnershipScan(const OwnershipScan&)=delete;
    OwnershipScan& operator=(const OwnershipScan&)=delete;
    ~OwnershipScan(){if(acquired)ticket.store(idle);}
    explicit operator bool()const{return acquired;}
    void Arm(){ticket.store(++next);}
    bool Stable()const{return ticket.load()!=changed;}
    static void Arrival(Life life){
        auto observed=ticket.load();
        if(observed<=changed||scope.load()!=life.scope||spawner.load()!=life.spawner||
           occurrence.load()!=life.occurrence||host.load()!=life.host||guest.load()!=life.guest)return;
        // A delayed writer cannot cancel a recheck or a later enemy's scan.
        ticket.compare_exchange_strong(observed,changed);
    }
};

inline bool HoldAllows(bool known,bool held,bool infected){return !held&&(known||infected);}
struct Proof {
    int general{-1},knee{-1};
    bool Both()const{return general==1&&knee==1;}
    bool Clear()const{return general==0&&knee==0;}
};
struct Observation {
    Id begun{},confirmed{},checked{},through{},controller{};
    Proof sample{};
    const char* result{"waiting for owner layer"};
    bool submitted{},ordinary{},ordinaryTimer{};
};
struct Budget {
    Id receipt{};
    double transit{};
    Window window{};
    // As for queued attacks, keep the transit estimate from receipt. The
    // signed window has already paid for the time spent in the sender queue.
    Id Age(Id tick)const{
        if(!receipt||tick<receipt||tick-receipt>=Window::limit||!(transit>0&&transit<Window::limit))return UINT64_MAX;
        return tick-receipt+Id(transit+.5);
    }
    Window Remaining(Id tick)const{return window.Aged(Age(tick));}
};
}
