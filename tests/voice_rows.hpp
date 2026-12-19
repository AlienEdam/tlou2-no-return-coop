#pragma once
#include "../src/voice_rows.hpp"
namespace voice_row_tests {
using namespace standalone::voice_rows;
inline void Run(){
    auto require=[](bool ok){if(!ok)throw std::runtime_error("voice row invariant");};
    unsigned calls{};
    auto lookup=[&](Id v,Id e,Id){
        ++calls;
        return Choice{v,e,e==HelpAbby?0ULL:123ULL,e==HelpAbby?0u:1u,true};
    };
    for(auto voice:Players){
        require(Rescue(voice,Players[0],1,0,lookup).event==Grab);
        require(Rescue(voice,Players[0],2,0,lookup).event==Help);
        require(Rescue(voice,Players[1],3,0,lookup).event==Desperate);
        require(Rescue(voice,Players[1],4,0,lookup).event==Struggle);
    }
    calls=0;
    require(!Rescue(0,Players[0],1,0,lookup)&&!Rescue(Players[0],99,2,0,lookup)&&
        !Rescue(Players[1],Players[0],5,0,lookup)&&!calls);
    require(!Rescue(Players[0],Players[1],1,0,[](Id,Id,Id){return Choice{};}));
    require(!Pick(1,2,3,0,[](Id,auto&){return false;}));
    require(Effort(Sid("vox-eff-gen-infected-struggle"))&&!Effort(Struggle));
    std::puts("PASS r633 bound rescue rows, listener variants, empty and unavailable voices");
}
}
