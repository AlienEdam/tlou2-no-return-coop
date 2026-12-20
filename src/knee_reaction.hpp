#pragma once
#include "clicker_stun_layer.hpp"
#include <atomic>
#include <cstdint>
#include <optional>

namespace standalone::knee_reaction {
using Id=std::uint64_t;
using Window=clicker_reaction::NativeWindow;
inline bool enabled=true;
inline std::atomic<Id> changes{};
inline void Arrival(){if(enabled)++changes;}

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
