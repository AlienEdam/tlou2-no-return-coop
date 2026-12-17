#pragma once
#include "../src/extra_bench.hpp"
#include <cstdio>
#include <stdexcept>

namespace extra_bench_tests {
namespace e=standalone::bench::extra;
using standalone::bench::Id;
using standalone::bench::Sid;
using native_join::Hub;
using standalone::bench::Outcome;
inline void Need(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
struct Stock {
    unsigned calls{},spawns{},moves{},restores{},kills{};
    Id state=Sid("wait-for-player");
    bool extra{},failed{},gone{},held{},pending{},missing{},bindingWait{};
    e::Pose spawned{};
    bool Bind(const e::Layout& p,e::Binding& b){
        ++calls;if(bindingWait)return false;b.bench={17,18,19};b.original.fill(p.original);return true;
    }
    Id Spawn(e::Pose p){++calls;++spawns;spawned=p;return 35;}
    Outcome Check(Id id,e::Token& t,e::Pose p,e::Pose& read){
        ++calls;Need(id==35&&e::Same(p,spawned),"table readback");
        if(pending)return Outcome::Waiting;
        t={13,id,14};read=spawned;return Outcome::Done;
    }
    bool Live(e::Token t){++calls;return (t.id==18&&!gone)||(t.id==35&&!missing);}
    bool Gone(e::Token t){++calls;return t.id==18&&gone;}
    bool State(Id,Id& value){++calls;value=state;return true;}
    bool Move(const e::Layout& p,const e::Binding& b,bool to){
        ++calls;Need(!gone&&e::Same(b.original[0],p.original),"stale or modified original binding");
        extra=to;if(to)++moves;else ++restores;
        return !(failed&&to);
    }
    bool Remove(Id id,e::Token t){
        ++calls;Need(id==35&&t.id==35&&(!extra||gone),"foreign removal or still active");
        ++kills;return !held;
    }
};
inline void Run(){
    const bool old=e::enabled;
    for(auto hub:{Hub::Theater,Hub::Aquarium}){
        const auto p=e::Plan(hub);
        Need(p.bench&&std::abs(e::Distance(p.center,p.approach)-.9f)<.001f,"wrong center");
        Need(e::Same(e::Plan(hub).model,p.model)&&e::Distance(p.center,p.model)>1,"pivot");
        auto center=p.model;
        const float c=1-2*p.model.v[5]*p.model.v[5],s=2*p.model.v[5]*p.model.v[7];
        center.v[0]+=c*.94024f-s*.50651f;center.v[2]-=s*.94024f+c*.50651f;
        Need(e::Same(center,p.center),"world pivot transform");
        auto marker=e::At(-703.564514f,-.027219f,-113.737297f,0);
        Need(e::Overlap(p,marker,.60f)==(hub==Hub::Theater),"covered spawn marker");
        e::Scene x{1000,11,hub==Hub::Theater?native_join::TheaterTask:native_join::AquariumTask,
            {1,1,0},{2,1,0},p.original,p.original,p.original,true,false,false,false,hub,.60f};
        e::Control b;Stock g;
        auto tick=[&]{x.now+=350;b.Step(x,g);};
        e::enabled=false;tick();x.ready=true;tick();
        Need(!g.calls&&!b.table&&!b.Separate(true,x.peer,x.now),"off mode called stock");
        e::enabled=true;x.ready=false;tick();x.ready=true;
        for(auto* player:{&x.player,&x.copy,&x.peer}){
            *player=p.center;tick();*player=p.original;
        }
        Need(!g.spawns,"spawned under a player");
        g.bindingWait=true;tick();Need(!g.spawns,"spawned with missing stock group");
        g.bindingWait=false;tick();g.pending=true;x.player=p.approach;tick();
        Need(!g.moves&&g.spawns==1,"moved before readback");
        g.pending=false;tick();
        const auto events=e::journal.Json();
        for(auto tag:{"wait-spawn","wait-clear","wait-bind","spawn","wait-model","placement","move"})
            Need(events.find(std::string("\"action\":\"")+tag+"\"")!=std::string::npos,"missing table trace");
        Need(g.moves==1&&g.extra&&b.atExtra&&b.Separate(true,p.original,x.now)&&
             !b.Separate(true,p.approach,x.now),"wrong local or partner table");
        x.player=p.original;x.busy=true;tick();x.busy=false;g.state=Sid("workbench-exit");tick();
        Need(g.extra&&!g.restores,"moved during use");
        g.state=Sid("wait-for-player");tick();Need(!g.extra&&g.restores==1,"return to original");
        x.player=p.approach;tick();x.active=false;g.held=true;tick();
        Need(!g.extra&&g.restores==2&&b.table,"restore before delayed removal");
        g.held=false;tick();Need(!b.table&&g.spawns==1,"disconnect removal");
        for(unsigned mode=0;mode<6;++mode){
            b={};g={};x.active=true;x.player=p.original;x.leaving=false;e::enabled=true;
            tick();tick();x.player=p.approach;g.failed=mode==4;tick();
            if(mode==0)x.leaving=true;
            if(mode==1)e::enabled=false;
            if(mode==2)++x.partner.generation;
            if(mode==3){g.gone=true;x.leaving=true;}
            if(mode==5)g.missing=true;
            tick();
            Need(!b.table&&g.kills==1&&g.restores==(mode==3?0u:1u),"retirement or rollback");
        }
    }
    e::enabled=old;
    std::puts("PASS r562 adjusted table centers, pivot, capsule wait on both seats and stale peer gate");
    std::puts("PASS r562 stock visit lock, independent partner target, original return and disabled identity");
    std::puts("PASS r562 restore on exit, disconnect, owner change, disable, unload and failed move");
}
}
