// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/solo_rescue.hpp"
#include <chrono>
#include <fstream>

namespace solo_rescue_tests {
namespace s=standalone::solo_rescue;
inline void Dispatch();
inline void Run(){
    using nr_runner::Sid;
    s::Cast c{};
    c.player={11,21,31};c.enemy={12,22,32};
    c.playerMove={Sid("npc-infected-standing-struggle"),41,51};c.enemyMove=c.playerMove;
    standalone::speech::Record pre{};pre.key.request=300;pre.event="stock script";pre.tick=980;
    pre.fields[0]={"request",standalone::speech::Grabbed};s::Speech(pre);
    auto& g=s::Open(c,1000,60);
    Check(&s::Open(c,1010,61)==&g&&g.begin==1000,"one stock struggle across frames");
    standalone::speech::Record r{};r.key.request=301;r.tick=1030;r.event="stock script";
    r.fields[0]={"speaker",11};r.fields[1]={"request",standalone::speech::Help};s::Speech(r);
    r.event="refused";r.reason="speaker unresolved";s::Speech(r);
    r={};r.key.request=302;r.tick=1100;r.event="AI approach call";
    r.fields[0]={"speaker",13};r.fields[1]={"request",standalone::speech::Running};s::Speech(r);
    r.event="OnVoxStart";r.tick=1120;r.fields[2]={"take",43};s::Speech(r);
    r.event="linked or other caller";r.tick=1130;r.fields[1]={"request",standalone::speech::Save};s::Speech(r);
    pre.tick=1131;pre.event="OnVoxStart";pre.fields[0]={"emitter",13};s::Speech(pre);
    pre.tick=1132;pre.event="subtitle show";pre.fields[0]={"speaker",11};pre.fields[1]={"line",444};s::Speech(pre);
    pre.key.request=303;pre.event="dequeued";pre.fields[0]={"request",standalone::speech::Save};s::Speech(pre);
    Check(g.lines[1].event==standalone::speech::Running&&g.lines[1].tick==1100&&
          g.lines[2].event==standalone::speech::Grabbed&&g.lines[2].tick==980&&g.lines[2].emitter==13&&
          g.lines[2].subtitleSpeaker==11&&!g.lines[3].tick&&!g.lines[3].event,"request origin and independent speakers");
    auto a=c;a.helper={13,23,33};a.h={0,0,0,0,true};a.p={3,0,4,0,true};a.e={2,0,0,0,true};
    a.helperMove={Sid("buddy-f-knife-struggle-save-open-inf"),Sid("dina-saves-ellie-open-struggle-inf-intro--dina"),53};
    auto wrong=a;++wrong.enemy.generation;s::Action(g,s::Stage::Intro,wrong,1150);
    Check(!g.start,"different grabber life");
    s::Action(g,s::Stage::Intro,a,1200);s::Action(g,s::Stage::Sync,a,1250);
    s::Ordinary(g,1280,{});s::Action(g,s::Stage::Saved,a,1300);
    Check(!g.release&&!g.candidate&&g.start==1200&&g.sync==1250,"successor cancels transient empty");
    s::camera::Sample v{};v.seat=21;v.life=31;v.manager=25;v.owner=1;v.known=v.result=true;
    const auto post=[&](const char* kind,s::Id when){v.tick=when;v.frame=when/10;v.event=kind;s::Camera(v);};
    post("set",1350);post("reset",1490);post("update-return",1491);
    s::Ordinary(g,1500,a.p);
    v.values={0,0,0,1};post("render",1501);
    v.values={0,0,1,0};post("input",1502);v.values={0,0,0,-1};post("render",1510);
    Check(!g.steer,"opposite quaternion signs are one view");
    v.values={1,0,0,0};post("input",1511);v.values={0,.6f,0,.8f};post("render",1520);
    Check(!g.steer,"movement alone is not look");
    v.values={0,0,.7f,0};post("input",1521);v.values={0,0,0,1};post("render",1530);
    s::Ordinary(g,1620,{});
    Check(g.steer==1530&&g.release==1500&&g.reset==1490&&g.returned==1491,"first view change survives exit confirmation");
    post("set",1621);Check(!g.reset&&!g.returned,"new set invalidates the old handback");
    post("reset",1621);post("update-return",1621);post("set",1621);
    Check(!g.reset&&!g.returned,"same-stamp second set");
    post("reset",1621);post("update-return",1621);
    Check(g.reset==1621&&g.returned==1621,"same-stamp handback follows call order");
    auto& second=s::Open(c,1800,108);s::Action(second,s::Stage::Self,c,2000);
    s::Finish(second,2100,"controller-exit",a.e,true);
    r.event="VOX end";r.tick=2110;s::Speech(r);
    Check(!second.lineCount&&g.lines[1].end==2110,"late VOX end follows its original request");
    std::ostringstream out;out<<"{\"fixture\":true";s::Status(out);out<<'}';
    const auto text=out.str();
    for(auto token:{"\"outcome\":\"self\"","\"outcome\":\"companion\"","\"startToReleaseMs\":300",
        "\"metres\":2,\"degrees\":90","\"role\":\"player\"","\"role\":\"companion\"",
        "\"outcome\":\"speaker unresolved\"","\"firstLookChangeMs\":530","\"releasePose\":[3,0,4,0]",
        "\"ms\":-20,\"missingRequestStart\":false","\"ms\":null,\"missingRequestStart\":true",
        "\"speaker\":13,\"emitter\":13,\"subtitleSpeaker\":11",
        "\"rescueCamera\"","buddy-f-knife-struggle-save-open-inf","\"ms\":30,"})
        Check(text.find(token)!=std::string::npos,"per-grab JSON facts");
    char path[MAX_PATH]{};
    const auto size=GetEnvironmentVariableA("NR_SOLO_FIXTURE",path,MAX_PATH);
    if(size&&size<MAX_PATH)std::ofstream(path)<<text;
    auto& timed=s::Open(c,3000,150);
    constexpr unsigned frames=20000;
    const auto before=std::chrono::steady_clock::now();
    for(unsigned i=0;i<frames;++i){
        const auto at=3001+i;
        s::Open(c,at,i);
        v.values={0,0,.5f,0};post("input",at);post("set",at);post("update-return",at);
        v.values={0,0,0,1};post("render",at);
        if(i%200==0){r.tick=at;r.key.request=400+i/1000;r.event="VOX request";s::Speech(r);}
    }
    const double ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-before).count()/frames;
    Check(timed.renders==frames&&timed.sets==frames&&timed.lineCount==20,"bounded recording fixture");
    s::Finish(timed,24000,"timeout");
    Check(!timed.release&&!timed.steer,"timeout cannot establish release");
    Dispatch();
    std::cout<<"PASS r614 solo rescue roles, self escape, geometry, dialogue, release and first look change\n"
             <<"Solo rescue fixture "<<frames<<" frames, four camera samples/frame, ns/frame "<<ns<<'\n';
}
}
