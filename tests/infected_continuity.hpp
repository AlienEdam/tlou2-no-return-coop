#pragma once
#include "../src/infected_continuity.hpp"

namespace infected_continuity_tests {
namespace ih=standalone::infected_history;
inline void Run(){
    using namespace ih;
    namespace c=standalone::continuity;
    const auto original=enabled.exchange(true);
    Writer writer{issued.load()};
    std::vector<Row> rows;
    const auto take=[&](std::string_view bytes){
        const auto start=rows.size();
        rows.resize(start+bytes.size()/sizeof(Row));
        std::memcpy(rows.data()+start,bytes.data(),bytes.size());
        return true;
    };
    auto& r=receivers[3];r.life=42;r.epoch=17;r.post=8;
    Changed(3,4,3,c::Denied,11,400);
    Changed(3,5,4,c::Clear,0,19,1);
    Changed(3,6,5,c::Clear,0,0,2);
    Observation event{};event.Begin(3);
    Check(event.stamp==((6ull<<4)|c::Clear)&&event.post==8,"job sees last reset");
    event.Test(false,3);event.Test(false,4);
    Check(event.failure==3,"first failed submission check");
    writer.Drain(take);
    Check(rows.size()==3&&rows[0].fields[5]==c::Denied&&rows[1].fields[8]==1&&rows[2].fields[8]==2,"ordered revoke");
    Check(rows[1].seal==rows[1].Hash()&&rows[1].fields[7]==19,"seal and last sequence");
    std::cout<<"PASS r664 deny and both queue clears retain separate revisions and parent post\n";
    enabled=false;
    Put(Job,42,{4});Changed(3,7,6,c::RigChange);
    Check(writer.saved==issued&&r.stamp==event.stamp,"disabled");
    enabled=true;
    auto& busy=ring[(writer.saved+1)%ring.size()];busy.busy.test_and_set();
    Put(Job,42,{5});busy.busy.clear();
    Put(Job,42,{6});writer.Drain(take);
    Check(rows.size()==5&&rows[3].kind==Lost&&rows[4].fields[0]==6,"contention witnessed");
    auto prior=issued.load();writer.saved=issued=maxRows-2;
    Put(Job,42,{7});Put(Job,42,{8});writer.Drain(take);
    Check(rows.size()==7&&rows[6].kind==Limit&&writer.saved==maxRows,"cap marker");
    issued=prior;r.life=0;r.epoch=0;r.post=0;r.stamp=0;enabled=original;
    std::cout<<"PASS r664 switch, nonwaiting contention, recovery and file cap\n";
}
}
