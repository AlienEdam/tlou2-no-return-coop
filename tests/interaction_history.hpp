#pragma once
#include "../src/interaction_history.hpp"
#include "../src/grapple_rescue_trace.hpp"
#include <sstream>
#include <stdexcept>
namespace interaction_history_tests {
inline void Run(){
    using namespace standalone::interaction_history;
    History<int,int,2> trace;
    trace.Observe(10,1,20);trace.Observe(11,1,40);
    trace.Observe(13,2,50);trace.Observe(14,2,60);
    enabled=false;trace.Observe(15,7,0);enabled=true;
    trace.Observe(16,3,90);
    std::ostringstream out;
    trace.Write(out,[](auto& o,int state,int first){o<<",\"state\":"<<state<<",\"value\":"<<first;});
    if(out.str()!=R"({"total":3,"missedSamples":0,"changes":[{"firstMs":13,"lastMs":14,"state":2,"value":50},{"firstMs":16,"lastMs":16,"state":3,"value":90}]})")
        throw std::runtime_error("interaction history lost transition order or first sample");
    namespace rescue=standalone::grapple_rescue;
    rescue::Message request{};
    request.step=rescue::Step::Request;request.id.press=12;request.id.grab.token=4;
    request.hostHold=rescue::RescuePress{{31,42},100,{{1,2,3,1},{0,0,0,1}}};
    request.sequence=8;
    rescue::ReadPress(request,3,700,false,"waiting for live cast");
    request.hostHold->tick=110;request.hostHold->helper.position[0]=4;request.sequence++;
    rescue::ReadPress(request,3,750,false,"pending retry delay");
    rescue::ReadPress(request,3,760,false,"pending retry delay");
    std::ostringstream rows;
    rescue::WriteHostReads(rows);
    const auto json=rows.str();
    if(json.find(R"("firstMs":750,"lastMs":760)")==std::string::npos||
       json.find(R"("sequence":9,"helperTick":110)")==std::string::npos||
       json.find(R"("helperPosition":[4,2,3])")==std::string::npos)
        throw std::runtime_error("host rescue read did not retain the refreshed tap during backoff");
    std::puts("PASS r403 retained interaction transitions identify observation intervals and first operands");
}
}
