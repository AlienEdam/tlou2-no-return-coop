#pragma once
#include "../src/engaged_wire.hpp"
#include <stdexcept>

namespace engaged_tests {
namespace e=standalone::engaged;
inline void Check(bool ok){if(!ok)throw std::runtime_error("engaged infected interrupt regression");}
inline void Run(){
    constexpr e::Target enemy{411,3,90,501},other{412,3,91,502};
    constexpr e::Id room=17;
    for(bool hostPlayer:{false,true}){
        e::State s;s.Route(room,true);
        const auto stage=[&](e::Stage type,unsigned lane,e::Id ep,e::Id at){
            s.Edge(room,enemy,hostPlayer,lane,ep,type,at,at);
        };
        const auto hit=[&](e::Input in,bool killer,e::Id now){
            return e::Suppress(s.Find(room,true,enemy.hostId,now),!hostPlayer,in,killer,false);
        };
        stage(e::Stage::Attack,1,7,100);
        Check(hit(e::Input::Melee,false,101)&&!hit(e::Input::Melee,true,102));
        Check(!e::Suppress(s.Find(room,true,enemy.hostId,103),hostPlayer,e::Input::Melee,false,false));
        Check(!s.Find(room,true,other.hostId,103).target);
        s.Edge(room,enemy,!hostPlayer,0,12,e::Stage::Melee,104,104);
        Check(hit(e::Input::Melee,false,104));
        stage(e::Stage::End,1,6,105);Check(hit(e::Input::Melee,false,105));
        stage(e::Stage::End,1,7,106);Check(!hit(e::Input::Melee,false,106));
        stage(e::Stage::Finisher,0,15,110);
        Check(hit(e::Input::Finisher,false,111)&&!hit(e::Input::Finisher,true,111));
        s.Death(room,enemy);Check(!hit(e::Input::Melee,false,112));
        stage(e::Stage::Pair,0,16,120);stage(e::Stage::Hold,3,100,122);
        Check(!hit(e::Input::Melee,false,123)&&!hit(e::Input::Finisher,false,123));
        stage(e::Stage::Escape,3,100,125);Check(!s.Find(room,true,enemy.hostId,126).target);
        stage(e::Stage::Attack,1,18,140);stage(e::Stage::Dodge,0,200,141);
        Check(!hit(e::Input::Melee,false,142));
        stage(e::Stage::Melee,0,20,200);Check(!hit(e::Input::Melee,false,2200));
        s.Snapshot(room,2200);Check(!s.Find(room,true,enemy.hostId,2201).target);
        stage(e::Stage::Melee,0,23,2300);
        Check(!s.Find(room+1,true,enemy.hostId,2301).target);
        e::enabled=false;Check(!hit(e::Input::Melee,false,2301));e::enabled=true;
    }
    // Exercise the production snapshot encoder, MAC verification, receiver and replay fence.
    nr_enemy::Link link{101,202,3,4,1000,true,true,true};
    e::state.Route(room,true);
    e::state.Edge(room,enemy,true,1,90,e::Stage::Attack,1000,1000);
    std::vector<std::uint8_t> packet;
    const auto sign=[](e::Bytes b){std::array<std::uint8_t,32> mac{};for(auto c:b)mac[0]^=c;return mac;};
    const auto verify=[&](e::Bytes b,e::Bytes tag){const auto mac=sign(b);return std::equal(tag.begin(),tag.end(),mac.begin());};
    const auto send=[&](e::Bytes b){packet.assign(b.begin(),b.end());};
    e::Send(link,room,1000,sign,send,[](e::Target){return false;});
    auto start=packet;
    e::state.Edge(room,enemy,true,1,90,e::Stage::End,1041,1041);
    e::Send(link,room,1041,sign,send,[](e::Target){return false;});
    link.host=false;e::state.Route(room,false);
    auto corrupted=start;corrupted.back()^=1;
    Check(!e::Receive(corrupted,link,room,1050,verify));
    Check(e::Receive(start,link,room,1050,verify));
    Check(e::Suppress(e::state.Find(room,false,90,1051),false,e::Input::Melee,false,false));
    Check(!e::state.Find(room,false,90,1300).target);
    Check(e::Receive(packet,link,room,1060,verify)&&e::Receive(start,link,room,1070,verify));
    Check(!e::state.Find(room,false,90,1071).target);
    e::state.Route(0,false);
    std::puts("PASS r392 signed host engagement preserves damage, lethal finishers and rescue on both seats");
}
}

