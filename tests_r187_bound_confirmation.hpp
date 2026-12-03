#pragma once
namespace bound_confirmation_tests {
inline void Run(){
    using namespace one_start_rule_tests;
    Playback p;p.attach=false;
    Check(p.Pump()==pd::Result::Wait&&p.calls==1,"returned allocation retained");
    p.now+=100;p.Pump();
    Check(p.calls==1,"pending pair has no second selection");
    p.playing=p.returned;p.proof={true,true,false,true,true};
    Check(p.Pump()==pd::Result::Started&&p.calls==1,"same allocation confirms after a later sample");
    std::cout<<"PASS r187 bound stage confirmation retains the first allocation\n";
}
}
