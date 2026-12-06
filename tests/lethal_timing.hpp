#pragma once
namespace lethal_timing_tests {
inline void Run(){
    namespace lt=standalone::lethal_timing;
    lt::History h;
    lt::Row r{lt::Event::Stage,{1,2,3,4},{5,0,6,7},100,80,90,54,16,11};
    h.Add(r);r.tick=115;h.Add(r);
    r.event=lt::Event::Debit;r.serial=8;r.tick=132;h.Add(r);
    r.event=lt::Event::Retired;r.tick=601;h.Add(r);
    auto j=h.Json();
    Check(j.find("\"tick\":100")!=std::string::npos&&j.find("\"tick\":115")==std::string::npos&&
          j.find("\"tick\":132")!=std::string::npos&&j.find("\"nativeGeneration\":11")!=std::string::npos&&
          j.find("native-binding-retired")!=std::string::npos,"independent host clocks and original binding survive duplicate observations");
    std::cout<<"PASS r188 lethal stage debit and observed native retirement timeline\n";
}
}
