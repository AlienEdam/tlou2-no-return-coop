#pragma once
#include "coop_revive_wire.hpp"
#include <sstream>

namespace standalone::coop_revive {
struct AttemptLog {
    struct Event {
        Id at{},episode{},gesture{};
        std::uint32_t run{},encounter{};
        unsigned progress{};
        bool host{},patient{};
        const char* cause{};
        const char* unavailable{};
    };
    std::array<Event,48> recent{};
    Id total{};
    void Add(const Room& room,bool patient,Id at,Id episode,Id gesture,unsigned progress,const char* cause,const char* unavailable=nullptr){
        recent[total++%recent.size()]={at,episode,gesture,room.link.run,room.link.encounter,progress,
            room.link.host,patient,cause,unavailable};
    }
    std::string Json()const{
        std::ostringstream out;out<<std::boolalpha<<"{\"total\":"<<total<<",\"recent\":[";
        const Id begin=total>recent.size()?total-recent.size():0;
        for(Id i=begin;i<total;++i){
            const auto& e=recent[i%recent.size()];
            if(i>begin)out<<',';
            out<<"{\"at\":"<<e.at<<",\"run\":"<<e.run<<",\"encounter\":"<<e.encounter
               <<",\"host\":"<<e.host<<",\"patient\":"<<e.patient<<",\"episode\":"<<e.episode
               <<",\"gesture\":"<<e.gesture<<",\"heldMs\":"<<e.progress<<",\"event\":\""<<e.cause<<'"';
            if(e.unavailable)out<<",\"unavailable\":\""<<e.unavailable<<'"';
            out<<'}';
        }
        return out.str()+"]}";
    }
};
}
