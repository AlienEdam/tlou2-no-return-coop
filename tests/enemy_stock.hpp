#pragma once
#include "../src/enemy_ping_stock.hpp"
#include <cstdio>
#include <stdexcept>
namespace r253_enemy_stock_tests {
inline void Run(){
    namespace s=standalone::enemy_ping_stock;
    auto check=[](bool ok,const char* name){if(!ok)throw std::runtime_error(name);};
    check(s::Canvas==s::sid("canvas.hudRoot")&&std::string_view(s::Art)=="hud-buddy-status/marked-npc"&&s::Category==32768&&
          s::Offset==std::array<float,4>{0,.4f,0,1}&&s::OrdinaryJoint==s::sid("headb")&&s::DogJoint==s::sid("head"),"stock recipient's exact canvas, two joints, prefab, offset and category");
    for(bool markingHost:{true,false}){
        const s::Id manual=markingHost?131:471,automatic=markingHost?871:244;
        for(unsigned valid:{4,5,7}){
            const auto slot=[&](unsigned i,s::Id& id,unsigned& type){id=i?automatic:manual;type=i?valid:2;return true;};
            check(s::InNativeList(manual,2,slot)==s::Ownership::Manual,"unrelated/incorrectly-typed mark cannot claim the manual target");
            check(s::InNativeList(automatic,2,slot)==s::Ownership::Automatic,"manual expiry must hand the real stock marker back");
            check(s::InNativeList(automatic,0,slot)==s::Ownership::Manual,"native unmark released ownership");
            check(s::InNativeList(automatic,129,slot)==s::Ownership::Unknown,"unbounded stock list cannot authorize widget destruction");
        }
    }
    std::puts("PASS r253 stock last-enemy art uses both native head joints and preserves automatic marks");
}
}
