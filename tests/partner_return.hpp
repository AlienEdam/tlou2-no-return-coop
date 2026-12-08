#pragma once
#include "status_and_rescue.hpp"

// r219 (GOAL 61): after a won encounter, each PC releases its partner once the statistics
// page starts and holds until the hideout, where a fresh partner is spawned. A partner
// kept into the hideout died there in r217 and turned the won run into "Encounter Failed".
namespace r219_tests {
inline constexpr char Marker[]="PASS r219 the encounter partner is released before the return trip and respawned in the hideout";
inline void Run(){
    using standalone::PartnerAction;
    namespace eo=standalone::encounter_outcome;
    constexpr std::uint32_t start=41;
    Check(standalone::ReturningFromEncounter(true,start,start),"r219 the statistics page of this encounter means leaving it");
    Check(!standalone::ReturningFromEncounter(true,start+1,start)&&!standalone::ReturningFromEncounter(true,start,0),
          "r219 a later encounter or no statistics page is not leaving");
    Check(!standalone::ReturningFromEncounter(false,start,start),"r219 in the hideout the return is over");
    const bool returning=standalone::ReturningFromEncounter(true,start,start);
    Check(standalone::PlanPartner(true,true,true,returning,false,true,true)==PartnerAction::Release,
          "r219 an owned encounter partner is released after the statistics page");
    Check(standalone::PlanPartner(false,true,true,returning,false,true,true)==PartnerAction::Hold,
          "r219 no new partner is spawned in the encounter after the statistics page");
    const bool inHideout=standalone::ReturningFromEncounter(false,0,start);
    Check(standalone::PlanPartner(false,true,true,inHideout,false,true,true)==PartnerAction::Present,
          "r219 a fresh partner is presented once both PCs share the hideout");
    Check(standalone::PlanPartner(true,true,true,false,false,true,true)==PartnerAction::Present,
          "r219 during the encounter the partner is kept as before");
    Check(eo::Message(eo::Sid("npc-died"))==eo::Event::NpcDied&&
          std::string(eo::Names[static_cast<unsigned>(eo::Event::NpcDied)])=="npc died","r219 the npc-died event is recorded by name");
    eo::Journal journal;
    eo::Sample completed{};completed.liveSequence=1;
    journal.Begin(3,1,101,completed);
    const auto old=journal.Active();
    journal.Note(old,eo::Event::PostFlow,completed);
    Check(journal.ClosingStart()==1,"completed first pairing still releases its encounter partner");
    journal.Suspend();
    Check(!journal.ClosingStart(),"unpaired return marker is inactive");
    journal.Begin(5,1,101,completed);
    journal.Note(old,eo::Event::PostFlow,completed);
    const bool inherited=standalone::ReturningFromEncounter(true,1,journal.ClosingStart());
    Check(!inherited&&standalone::PlanPartner(false,true,true,inherited,false,true,true)==PartnerAction::Present,
          "same map and start on a fresh pairing can spawn both partner replicas");
    journal.Note(journal.Active(),eo::Event::PostFlow,completed);
    Check(journal.ClosingStart()==1,"the second pairing owns its own completed return");
    std::cout<<"PASS r315 a new pairing can spawn partners on the previous pairing's completed start number\n";
    std::cout<<Marker<<'\n';
}
}
