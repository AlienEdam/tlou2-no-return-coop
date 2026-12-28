#pragma once
#include "lib/join-run/native_memory.hpp"
#include "retail_pins.hpp"
#include "run_progress.hpp"

// The game's own script functions for this player's bag. Reads only.
namespace standalone::run_gear {
using Id=run_progress::Id;
inline bool ready{};
inline bool Prepare(std::uintptr_t base){
    ready=true;
    for(const auto& pin:retail::run_gear::Pins)ready=ready&&pin_match::Matches(base,pin);
    return ready;
}
template<class Out,class... In> bool Ask(std::uintptr_t rva,Out& out,In... in){
    __try{out=reinterpret_cast<Out(__fastcall*)(In...)>(native_join::native::game+rva)(in...);return true;}
    __except(NR_FREEZE_FILTER(297, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline run_progress::Gear Read(){
    if(!native_join::native::Player(0))return {};
    return run_progress::ReadGear([](int& n){return Ask(0xcb1990,n);},
        [](int i,Id& item){return Ask(0xcb1950,item,i);},
        [](Id item,int& n){return Ask(0xcb1910,n,item);});
}
}
