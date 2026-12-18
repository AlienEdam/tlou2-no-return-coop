#pragma once
#include "grapple_rescue_wire.hpp"

namespace standalone::grapple_rescue {
// One history per victim seat, independent of transient hold observations,
// press retries and the diagnostic ring. Only the script thread writes it.
struct DialogHold {
    Grab grab{};
    std::array<Id,3> ids{};
    std::array<unsigned,3> generations{};
    float began{-1.f};
    unsigned last{};
    Id winner{};
    bool Same(const Grab& g,const std::array<Id,3>& names,const std::array<unsigned,3>& gens)const{
        return grab==g&&ids==names&&generations==gens;
    }
    unsigned Due(float clock){
        if(began<0&&clock>=0)began=clock;
        if(!last)return 1;
        if(clock<began||began<0||last>=4)return 0;
        constexpr float thresholds[]{0.f,3.45f,11.5f,18.4f};
        return clock-began>=thresholds[last]?last+1:0;
    }
    bool Consume(const Attempt& id,unsigned stage){
        if(!grab||id.grab!=grab||stage<=last||stage>5||((stage==5)!=(id.press!=0)))return false;
        last=stage;winner=id.press;return true;
    }
    std::array<Id,7> Arguments(unsigned stage)const{
        constexpr Id events[]{0,speech::Grabbed,speech::Help,speech::Desperate,speech::Help,speech::Save};
        return {events[stage],ids[stage==5?0:1],stage==5?ids[1]:0,0,0,0,0};
    }
};
struct DialogHistory {
    std::array<DialogHold,2> current{};
    std::array<Grab,32> seen{};
    unsigned count{};
    DialogHold* Bind(const Grab& g,const std::array<Id,3>& ids,const std::array<unsigned,3>& gens){
        if(!g||!ids[0]||!ids[1]||ids[0]==ids[1]||!gens[0]||!gens[1]||!gens[2])return nullptr;
        auto& h=current[g.victimHost];
        if(h.grab==g)return h.Same(g,ids,gens)?&h:nullptr;
        for(const auto& prior:seen)if(prior==g)return nullptr;
        seen[count++%seen.size()]=g;
        h={g,ids,gens};return &h;
    }
};
}
