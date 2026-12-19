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
        require(Rescue(voice,Players[0],1,1,lookup).event==Grab);
        require(Rescue(voice,Players[0],2,1,lookup).event==Help);
        require(Rescue(voice,Players[1],3,1,lookup).event==Desperate);
        require(Rescue(voice,Players[1],4,1,lookup).event==Struggle);
    }
    for(unsigned failure=0;failure<4;++failure){
        unsigned fallbacks{};
        auto fault=[&](Id v,Id e,Id seed){
            if(e!=Grab){++fallbacks;return Choice{v,e,17,1,true};}
            if(!failure)return Choice{};
            if(failure==1)return Pick(v,e,100,seed,[](Id,auto&){return false;});
            return Choice{v,e,0,0,failure==2};
        };
        const auto line=Rescue(Players[0],Players[1],1,1,fault);
        require(bool(line)==(failure>=2)&&fallbacks==unsigned(failure>=2));
    }
    for(bool seat:{false,true}){
        const auto seed=EnemySeed(1,2,33,0,seat);
        require(seed!=EnemySeed(2,2,33,0,seat)&&seed!=EnemySeed(1,3,33,0,seat)&&
                seed!=EnemySeed(1,2,34,0,seat)&&seed!=EnemySeed(1,2,33,1,seat)&&seed!=EnemySeed(1,2,33,0,!seat));
    }
    for(auto voice:Players){
        auto takes=[](Id v,Id e,Id n){
            if(e!=PlayerGrab&&e!=Struggle)return Choice{v,e};
            return Choice{v,e,1+n%5,5,true};
        };
        require(!Rescue(voice,Players[1],1,0,takes));
        for(Id grab=1;grab<=10;++grab){
            Id lines[4]{};
            for(unsigned stage=1;stage<=4;++stage){
                const auto h=Rescue(voice,Players[1],stage,EnemySeed(1,1,grab,0,true),takes);
                require(bool(h));
                lines[stage-1]=h.take;
            }
            require(lines[1]!=lines[2]&&lines[1]!=lines[3]&&lines[2]!=lines[3]);
            if(grab==2)continue; // This PC missed every stage of grab 2.
            for(unsigned stage=1;stage<=4;++stage)
                require(Rescue(voice,Players[1],stage,EnemySeed(1,1,grab,0,true),takes).take==lines[stage-1]);
        }
        auto two=[](Id v,Id e,Id n){return Choice{v,e,1+n%2,2,true};};
        require(Rescue(voice,Players[1],2,1,two).take!=Rescue(voice,Players[1],4,1,two).take);
    }
    std::puts("PASS r633 ten grabs per speaker, same opening and help after missing a grab, distinct shared stages");
    calls=0;
    require(!Rescue(0,Players[0],1,1,lookup)&&!Rescue(Players[0],99,2,1,lookup)&&
        !Rescue(Players[1],Players[0],5,1,lookup)&&!calls);
    require(!Rescue(Players[0],Players[1],1,1,[](Id,Id,Id){return Choice{};}));
    require(!Pick(1,2,3,0,[](Id,auto&){return false;}));
    require(Effort(Sid("vox-eff-gen-infected-struggle"))&&!Effort(Struggle));
    std::puts("PASS r633 bound rescue rows, listener variants, empty and unavailable voices");
}
}
