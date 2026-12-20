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

// Our echo left before the peer sampled its send clock. Adding the entire
// elapsed interval bounds the peer's current tick without assuming symmetry.
struct Echo {
    Id local{},peer{};
    Id Upper(Id now)const{
        if(!local||!peer||now<local||now-local>=300||peer>UINT64_MAX-332)return 0;
        return peer+(now-local)+32; // allow for the two coarse system clocks
    }
};
struct Proof {
    int general{-1},knee{-1};
    bool Both()const{return general==1&&knee==1;}
    bool Clear()const{return general==0&&knee==0;}
};
struct Observation {
    Id begun{},confirmed{},checked{},through{},controller{};
    Proof sample{};
    const char* result{"waiting for owner layer"};
    bool submitted{};
};
struct Budget {
    Id first{},sentAge{},receipt{},applied{};
    Window window{};
    Id Age(Id tick,Id upper)const{
        if(!first||!receipt||!applied||tick<receipt||tick<applied||upper<first||
           sentAge>=Window::limit||upper-first<sentAge||tick-receipt>=Window::limit)return UINT64_MAX;
        return (std::max)(upper-first,sentAge+tick-receipt);
    }
    Window Remaining(Id tick,Id upper,bool opening)const{
        const auto age=Age(tick,upper);
        if(age==UINT64_MAX||(opening&&(age>500||tick-receipt>125||tick-applied>500)))return {};
        // Transmission already removed the sender's queue time.
        return window.Aged(age-sentAge);
    }
};
}
