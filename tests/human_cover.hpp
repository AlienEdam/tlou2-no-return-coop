#pragma once
#include "../src/human_cover.hpp"
#include "human_fire.hpp"

namespace human_cover_fixture {
namespace c=standalone::human_cover;
using human_fire_fixture::Store;
using c::Point;
inline Point partnerAt{40,2,-7,1};
inline bool unreadable{};
inline void* __fastcall World(c::Ptr,void* out){
    if(unreadable)*reinterpret_cast<volatile int*>(16)=1;
    std::memcpy(out,partnerAt.data(),sizeof(partnerAt));return out;
}
struct Snap {
    alignas(16) std::array<std::uint8_t,0x700> bytes{};
    c::Ptr at=reinterpret_cast<c::Ptr>(bytes.data());
    Point host{1,2,3,1},seen{39,2,-7,1};
    Snap(){Store(at+c::Filled,c::HasTarget|c::HasPlayer|4u);Store(at+c::PlayerPoint,host);Store(at+c::TargetPoint,seen);}
    Point Player()const{Point p{};std::memcpy(p.data(),bytes.data()+c::PlayerPoint,sizeof(p));return p;}
};
inline void Run(){
    auto world=std::make_unique<human_fire_fixture::World>();auto& w=*world;
    const auto run=[&](Snap& s,c::Row& row){return c::Correct(w.base,s.at,w.who,&World,row);};
    {
        Snap s;const auto before=s.bytes;c::Row row{};
        Check(run(s,row)&&s.Player()==partnerAt&&row.corrected&&row.selected==2&&row.p1==s.host&&row.believed==s.seen,
              "an enemy fighting the partner takes cover from the partner");
        auto after=s.bytes;std::memcpy(after.data()+c::PlayerPoint,before.data()+c::PlayerPoint,sizeof(Point));
        Check(after==before,"nothing else in the snapshot changes");
    }
    const auto keeps=[&](const char* why){
        Snap s;c::Row row{};Check(!run(s,row)&&s.Player()==s.host&&!row.corrected,why);return row;
    };
    Store(w.perception+0xc8,w.one);Check(keeps("an enemy fighting the host keeps the host's point").selected==1,"host choice is recorded");
    Store(w.perception+0xc8,w.two);
    Store(w.npc.address+0x3fd0,std::uint16_t{1});Store(w.npc.address+0x4040,w.p1.Target());keeps("a scripted target decides");
    Store(w.npc.address+0x3fd0,std::uint16_t{});
    Store(w.p2.address+0x94,w.p2.gen+1);keeps("a replaced partner body is not used");Store(w.p2.address+0x94,w.p2.gen);
    unreadable=true;keeps("an unreadable partner body keeps the stock point");unreadable=false;
    const auto good=partnerAt;partnerAt[1]=std::numeric_limits<float>::quiet_NaN();keeps("a broken position is refused");partnerAt=good;
    {
        Snap s;Store(s.at+c::Filled,unsigned(c::HasTarget));c::Row row{};
        Check(!run(s,row)&&s.Player()==s.host,"a point the game left empty stays empty");
        Check(!c::Correct(w.base,0,w.who,&World,row),"no snapshot, no write");
    }
    c::Journal log;c::Row r{};r.enemy=5;r.selected=2;r.corrected=true;
    for(c::Id t=1000;t<4000;t+=16){r.tick=t;log.Add(r);}
    Check(log.log.data.total==3&&log.corrections==188,"one row a second while nothing changes");
    r.selected=1;r.corrected=false;r.tick+=16;log.Add(r);Check(log.log.data.total==4,"a new choice is recorded at once");
    for(c::Id e=100;e<700;++e){r.enemy=e;r.tick+=16;log.Add(r);}
    std::ostringstream text;log.Json(text);
    Check(log.log.data.total==604&&text.str().find("\"total\":604")!=std::string::npos,"the record stays bounded");
    std::cout<<"PASS r833 a human fighting the partner chooses cover against the partner\n";
}
}
