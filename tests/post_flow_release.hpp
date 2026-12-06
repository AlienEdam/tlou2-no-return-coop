#pragma once
#include "glides.hpp"

// r221 (GOAL 66): the partner is released after retail post-flow, never during the score
// screen, with the first hideout frame as a fallback for a carried encounter partner.
namespace r221_tests {
inline constexpr char Marker[]="PASS r221 the encounter partner is released after post-flow or on the first hideout frame, never during the scores";
inline void Run(){
    using standalone::PartnerAction;
    constexpr std::uint32_t start=57;
    Check(standalone::CarriedIntoHub(true,true,start),"r221 an encounter partner that reached the hideout is carried");
    Check(!standalone::CarriedIntoHub(true,true,0),"r221 a partner spawned in the hideout stays");
    Check(!standalone::CarriedIntoHub(false,true,start)&&!standalone::CarriedIntoHub(true,false,start),
          "r221 in the encounter, or without a partner, nothing is carried");
    const bool carried=standalone::CarriedIntoHub(true,true,start);
    Check(standalone::PlanPartner(true,true,true,carried,false,true,true)==PartnerAction::Release,
          "r221 the carried partner is released before it can be rebound");
    Check(standalone::PlanPartner(true,true,true,false,false,true,true)==PartnerAction::Present,
          "r221 during the score screen the partner is kept");
    std::cout<<Marker<<'\n';
}
}
