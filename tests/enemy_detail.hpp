#pragma once
#include "../src/enemy_detail.hpp"
#include <limits>
#include <sstream>
#include <thread>

namespace enemy_detail_fixture {
namespace d=standalone::enemy_detail;
namespace s=standalone::player_shots;
inline bool wouldHide{};
inline bool __fastcall Stock(d::Ptr){return wouldHide;}
template<class Need,class Scene,class Start>
void Run(Need need,Scene*,Start start){
    const auto saved=d::stock;d::stock=&Stock;
    for(bool host:{false,true}){
        Scene f;const auto now=GetTickCount64();start(f,host,now);
        const auto kept=d::journal.kept.load();
        wouldHide=true;need(!d::Hook(0)&&d::journal.kept==kept+1,"an enemy stays shown and animated while both play");
        wouldHide=false;need(!d::Hook(0)&&d::journal.kept==kept+1,"an enemy the game keeps is not counted");
        s::channel.SetContext({},now+8);
        wouldHide=true;need(d::Hook(0)&&d::journal.kept==kept+1,"alone, the game decides");
    }
    d::stock=saved;
    d::Journal log;
    for(d::Id t=1000;t<3000;t+=16){log.Add(t,7);log.Add(t,8);}
    need(log.log.data.total==2&&log.kept==250&&log.log.data.rows[0].last==2984&&log.log.data.rows[1].times==125,"one row for each enemy's stretch");
    log.Add(4000,7);need(log.log.data.total==3,"a new stretch gets its own row");
    for(d::Id e=100;e<400;++e)log.Add(4001,e);
    std::ostringstream text;log.Json(text);
    need(log.log.data.total==303&&text.str().find("\"total\":303")!=std::string::npos,"the record stays bounded");
    {
        std::lock_guard reading(log.log.lock);
        std::thread([&]{log.Add(9000,1);}).join();
        need(log.log.skipped==1&&log.log.data.total==303,"the game never waits for the status file");
    }
    std::ostringstream broken;standalone::WritePoint(broken,std::array{1.f,std::numeric_limits<float>::quiet_NaN(),2.f});
    need(broken.str()=="1,null,2","a broken number keeps the file readable");
    std::puts("PASS r833 no enemy is hidden while both players are in the encounter");
}
}
