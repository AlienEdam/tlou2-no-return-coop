#pragma once
#include "hit_visuals.hpp"

namespace attached_wound_tests {
namespace v=standalone::hit_visuals;
namespace w=standalone::enemy_wounds;
namespace d=r262_enemy_wound_delivery_tests;
using r356_tests::Receive;
using r356_tests::Send;
using v::Id;
using d::Check;
inline void Run(){
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_ATTACHED_WOUND_HITS",path,MAX_PATH))return;
    std::ifstream in{std::filesystem::path(path)};
    Check(bool(in),"archived wound fixture opens");
    unsigned host{},serial{},expectedWounds{},stockWounds{},stockSprays{},count{},wounds{},covered{},noWound{},nonlethal{};
    Id hostId{},guestId{},spawner{};std::uint16_t occurrence{};float before{},after{};
    while(in>>host>>serial>>spawner>>occurrence>>hostId>>guestId>>before>>after>>stockWounds>>stockSprays>>expectedWounds){
        constexpr Id now=15000;
        auto sender=std::make_unique<v::Channel>(),peer=std::make_unique<v::Channel>();
        auto room=d::Room(host!=0,now),other=d::Room(host==0,now);sender->Set(room,true,now);peer->Set(other,true,now);
        v::Key key{w::Scope(room.link),{spawner,occurrence,hostId,guestId},serial,19,host!=0};
        v::Impact impact{27,34,{0,1,0},{0,0,1},{before,after},v::Family::Infected,true};
        std::vector<v::Component> parts;
        for(unsigned i=0;i<stockSprays;++i)parts.push_back(v::Captured(d::Spray()));
        for(unsigned i=0;i<stockWounds;++i)parts.push_back(v::Captured(d::Injury(0x100+i)));
        Check(sender->Queue(key,impact,parts,now,now),"authored physical hit accepts its stock components");
        const auto flight=Send(*sender,now);Receive(*peer,flight,now+1);Receive(*peer,flight,now+2);
        unsigned burst{},attached{};
        peer->Drain(now+3,[&](const v::Packet& p,Id){
            Check(p.key==key,"original hit identity");
            return v::Isolated(31,[&]{return after;},[&]{
                return v::RenderComponent(p,[&](const auto&){++burst;return v::Decision::Presented;},
                    [&](const auto&){++attached;return v::Decision::Presented;},
                    [](const auto&)->v::Decision{throw std::runtime_error("unwitnessed mask on archive hit");});
            });
        });
        Check(attached==expectedWounds&&burst==(std::max)(stockSprays,1u),"native wound count from shooter and blood coverage");
        Receive(*peer,flight,now+4);peer->Drain(now+5,[](const auto&,Id)->v::Result{throw std::runtime_error("duplicate archived wound");});
        ++count;wounds+=attached;covered+=burst>0;noWound+=attached==0;nonlethal+=attached==0&&after>0;
    }
    Check(in.eof()&&count==13&&covered==13&&wounds==5&&noWound==9&&nonlethal==5,"paired archive denominators");
    // An authenticated older sender can still transmit the retired request. Its
    // ordinal terminates without entering any native wound or damage callback.
    v::Channel rx;auto room=d::Room(false,1000);rx.Set(room,true,1000);
    v::Packet p{};p.key={w::Scope(room.link),d::A,3,2,true};p.seats=room.bodies;p.total=1;
    p.impact={27,34,{0,1,0},{0,0,1},{50,30},v::Family::Infected,true};
    p.part.kind=v::Kind::MaskRequest;p.digest=v::Digest({p.part});
    auto bytes=v::Encode(p);auto mac=d::Auth(bytes);bytes.insert(bytes.end(),mac.begin(),mac.end());
    Check(rx.Receive(bytes,1000,d::Verify),"legacy cosmetic record authenticates");
    auto unexpected=[](const auto&)->v::Verdict{throw std::runtime_error("legacy guess issued a visual");};
    rx.Drain(1001,[&](const v::Packet& request,Id)->v::Result{
        return {v::RenderComponent(request,unexpected,unexpected,unexpected),3,30,30,721,81};
    });
    Check(rx.Receive(bytes,1002,d::Verify)&&rx.Json().find("\"reason\":\"shooter supplied no stock wound\",\"joint\":34,\"bodyLook\":721,\"skeleton\":81,\"count\":1")!=std::string::npos,
          "one refusal, classified by actual joint and visible look");
    std::puts("PASS r357 archived shooter wounds, blood on all thirteen hits and single classified refusal for an older mask request");
}
}
