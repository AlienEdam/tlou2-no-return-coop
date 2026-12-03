#pragma once
namespace r191_tests {
inline void Run(){
    using namespace standalone::lethal_timing;
    History journal;
    Row row{Event::ReachWait,{1,2,3,4},{5,1,6,7},100,8,9,10,1,11};
    journal.Add(row);
    row.reach={2.7f,0.f,1.f,2.f,true,false};
    journal.Add(row);
    row.event=Event::ConfirmedStart;
    journal.Add(row);journal.Add(row);
    const auto json=journal.Json();
    Check(json.find("\"bodyHorizontalM\":null")!=json.npos&&json.find("\"bodyHorizontalM\":2.700")!=json.npos,"unreadable and measured waits survive");
    Check(json.find("\"ownerFramesApplied\":false")!=json.npos,"wait never claims placement");
    Check(json.find("confirmed-signed-visual-start")!=json.npos&&json.find("confirmed-signed-visual-start")==json.rfind("confirmed-signed-visual-start"),"duplicate confirmation coalesced");
    std::puts("PASS r191 bound reach samples and confirmed visual timing");
}
}
