#pragma once
#include "rescue_turn.hpp"

namespace standalone::finisher_lookup {
using Id=std::uint64_t;
// This is separate from a rescue attempt. Only the existing terminal-pair gate produces a row.
struct Row {
    Id scope{},tick{},action{},sequence{},player{},generation{};
    std::array<Id,2> clips{};
    std::array<int,2> lookup{};
    bool host{},bound{};
    Id look{};
    unsigned wanted{},ready{},unknown{};
    template<class Sample>
    void Banks(const Sample& sample,Id attempt){
        if(!attempt||sample.attempt!=attempt||!generation||sample.generation!=generation)return;
        const auto& counts=sample.assets.partnerBanks;
        bound=true;look=sample.assets.look;
        wanted=counts.meleeWanted;ready=counts.meleeReady;unknown=counts.meleeUnknown;
    }
};
inline void Write(std::ostream& s,const Row& r){
    s<<"{\"scope\":"<<r.scope<<",\"tick\":"<<r.tick<<",\"action\":"<<r.action<<",\"sequence\":"<<r.sequence
     <<",\"host\":"<<r.host<<",\"player\":"<<r.player<<",\"generation\":"<<r.generation
     <<",\"clips\":["<<r.clips[0]<<','<<r.clips[1]<<"],\"drawable\":["<<r.lookup[0]<<','<<r.lookup[1]
     <<"],\"lastBoundMeleeBanks\":";
    if(r.bound)s<<"{\"look\":"<<r.look<<",\"wanted\":"<<r.wanted<<",\"ready\":"<<r.ready<<",\"unknown\":"<<r.unknown<<'}';
    else s<<"null";
    s<<'}';
}
inline rescue_turn::Ring<Row,64> checks;
}
