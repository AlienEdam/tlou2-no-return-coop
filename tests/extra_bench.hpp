#pragma once
#include "../src/extra_bench_landing.hpp"
#include "../src/encounter_departure.hpp"
#include "../src/lib/join-run/control.hpp"
#include <cstdio>
#include <stdexcept>

namespace extra_bench_tests {
namespace e=standalone::bench::extra;
using standalone::bench::Id;
using standalone::bench::Sid;
using standalone::bench::Outcome;
using native_join::Hub;
inline void Need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Stock {
    unsigned calls{},spawns{},moves{},kills{},restored{},replaced{},delayed{};
    bool noBind{},fail{},noState{},visit{},hold{},gone{},missing{},unreadable{},failMove{};
    e::Pose spawned{};
    bool Ready(){++calls;return !hold;}
    bool Bind(const e::Layout& p,e::Binding& b){
        ++calls;b.bench={1,18,1};b.original.fill(p.original);return !noBind;
    }
    Id Spawn(e::Pose p){++calls;++spawns;spawned=p;return fail?0:35;}
    Outcome Check(Id id,e::Token& t,e::Pose p,e::Pose& read){
        Need(id==35&&e::Same(p,spawned),"wrong model pivot");
        if(missing)return Outcome::Refused;
        if(unreadable)return Outcome::Waiting;
        t={13,id,14};read=p;return Outcome::Done;
    }
    bool Live(e::Token t){return (t.id==18&&!gone)||(t.id==35&&!missing);}
    bool State(Id,Id& state){state=visit?Sid("workbench-enter"):Sid("wait-for-player");return !noState;}
    bool Move(const e::Layout&,const e::Binding&){++moves;restored=0;return !failMove;}
    Outcome RestorePart(const e::Layout&,const e::Binding&,e::Binding::Part part){
        const auto bit=1u<<part;
        if(replaced&bit)return Outcome::Refused;
        if(delayed&bit)return Outcome::Waiting;
        restored|=bit;return Outcome::Done;
    }
    bool Remove(Id id,e::Token token){
        Need(id==35&&token.id==35,"retired wrong table");
        ++kills;return true;
    }
};
struct Seat {
    e::Control c;
    Stock g;
    e::Scene x;
    explicit Seat(Hub room){
        x.room=room;x.hub=room==Hub::Theater?native_join::TheaterTask:native_join::AquariumTask;
        x.local={1,1,0};x.localReady=true;x.now=1000;x.player=e::Plan(room).original;
    }
    void Tick(Id delta=150){x.now+=delta;c.Step(x,g);}
    bool Show(const e::Pose& body,const e::Pose& weapon,bool& separate){
        return c.Display(x.hub,body,weapon,x.busy,x.now,separate,g);
    }
};
inline void Wire(Hub hub){
    using namespace native_join;
    for(bool client:{false,true}){
        Control tx,rx;join_flow::Bytes32 key{};key[0]=93;tx.Start(key,client);rx.Start(key,!client);
        Presence p;p.body=e::Plan(hub).approach;p.bodyReady=true;p.look=4;p.rules=5;p.boardKnown=true;
        p.scene=Scene::Hub;p.place={HubNode,hub==Hub::Theater?TheaterTask:AquariumTask,0};
        p.benchSession=tx.BenchSession();ControlMessage message{};
        for(Id i=0;i<6;++i){
            Id now=1000+50*i;
            if(i==1)p.CaptureBench({{Sid("pistol-beretta"),0,e::Plan(hub).center},now});
            else p.CaptureBench({});
            const auto heartbeat=tx.Encode(ControlKind::State,p,now);
            const auto page=tx.EncodeBench(p,now);
            Need(rx.Receive(heartbeat,now,message),"heartbeat");
            if(!i||i==5){Need(page.empty(),"unexpected bench traffic");continue;}
            Need(page.size()==96&&!std::memcmp(page.data(),"NWB1",4)&&!page[5],"r563 page");
            Need(rx.ReceiveBench(page,now)&&!rx.ReceiveBench(page,now),"page or replay");
            Need(bool(rx.Peer().bench.state.weapon)==(i==1),"selection or stop");
        }
    }
}
inline void Independent(Hub hub){
    Seat a(hub),b(hub);
    const auto p=e::Plan(hub);
    bool separate=true;
    e::enabled=false;a.Tick();a.Tick();
    Need(!a.g.calls&&!a.c.hub&&a.Show(p.approach,p.center,separate)&&!separate,"disabled changed r563");
    e::enabled=true;
    b.x.player=p.center;b.Tick();
    a.x.busy=true;a.g.noBind=true;a.Tick();a.g.unreadable=true;a.Tick();
    Need(a.g.spawns==1&&!a.c.placed&&!b.g.spawns,"placement bound to visit or peer");
    a.g.unreadable=false;a.Tick();a.x.busy=false;a.x.player=p.approach;a.Tick();
    Need(a.c.placed&&!a.c.dirty,"stock unavailable");
    a.g.noBind=false;a.Tick();b.Tick(18000);
    Need(a.c.atExtra&&!b.g.spawns&&!b.Show(p.approach,p.center,separate),"absent desk display");
    Need(b.Show(p.original,p.original,separate),"ordinary display lost");
    b.x.player=p.original;b.g.hold=true;b.Tick();b.g.hold=false;b.g.fail=true;b.Tick();
    Need(!b.c.table&&!b.Show(p.approach,p.center,separate),"failed desk display");
    b.g.fail=false;b.Tick();b.Tick();a.Tick(21000);
    Need(a.c.placed&&b.c.placed&&a.g.spawns==1&&b.g.spawns==2&&
         e::Same(a.g.spawned,b.g.spawned)&&!a.g.kills&&!b.g.kills,"offset PCs");
    b.x.busy=true;
    Need(b.Show(p.approach,p.center,separate)&&separate,"different desks");
    Need(b.Show(p.original,p.original,separate)&&!separate,"same desk conflict");
    b.g.unreadable=true;Need(!b.Show(p.approach,p.center,separate),"floating weapon during loss");
    b.g.unreadable=false;b.g.missing=true;Need(!b.Show(p.approach,p.center,separate),"stale placement");
    a.x.localReady=false;a.Tick(2300);Need(a.c.atExtra,"gap removed table");
    a.x.localReady=true;a.x.player=p.original;a.g.visit=true;a.Tick();
    Need(a.c.atExtra,"busy visit moved");
    a.g.visit=false;a.Tick();Need(!a.c.dirty&&a.g.restored==31&&a.c.placed,"walk away restore");
    a.x.player=p.approach;a.g.failMove=true;a.Tick();
    Need(!a.c.dirty&&a.g.restored==31&&a.c.placed,"partial move rollback");
}
inline void Travel(Hub hub){
    for(bool reverse:{false,true}){
        Seat a(hub),b(hub);
        auto& slow=reverse?a:b;
        for(auto* seat:{&a,&b}){seat->Tick();seat->Tick();seat->x.player=e::Plan(hub).approach;seat->Tick();}
        slow.g.delayed=8;slow.g.replaced=16;slow.x.busy=true;
        standalone::Departure first,second;
        Need(first.Begin(5,1,2,1000,0,false,2)&&second.Begin(5,1,2,1000,0,false,2),"departure begin");
        a.x.travel=b.x.travel=true;
        for(unsigned i=1;i<=2;++i){
            a.Tick(16);b.Tick(16);
            const auto ra=first.Observe(2,1000+16*i,i,true),rb=second.Observe(2,1000+16*i,i,true);
            Need(first.MayIssue(ra,rb)==(i==2)&&second.MayIssue(rb,ra)==(i==2),"shared wait changed");
        }
        Need(slow.c.dirty&&slow.g.restored==7&&a.c.placed&&b.c.placed&&!a.g.kills&&!b.g.kills,"premature teardown");
        slow.x.leaving=true;slow.Tick(16);
        Need(!slow.c.hub&&!slow.c.dirty&&!slow.c.group.bench&&slow.g.kills==1,"unload held or stale frames");
        slow.g={};slow.x.travel=slow.x.leaving=slow.x.busy=false;slow.x.player=e::Plan(hub).original;
        slow.Tick();slow.Tick();Need(slow.c.placed&&!slow.g.restored&&!slow.c.dirty,"write carried into new room");
    }
}
struct Floor {
    unsigned probes{},moves{};
    bool blocked{},width=true,waiting{};
    standalone::bench::mem::Handle moved{};
    e::Pose first{},placed{};
    float Width(standalone::bench::mem::Handle)const{return width?.45f:0.f;}
    bool Project(const e::Pose& at,e::Pose& goal){goal=at;return true;}
    bool Probe(const e::Pose& goal){if(!probes++)first=goal;return true;}
    Outcome Poll(e::Pose&){return waiting?Outcome::Waiting:blocked||probes==1?Outcome::Refused:Outcome::Done;}
    bool Relocate(standalone::bench::mem::Handle owner,const e::Pose& goal){moved=owner;placed=goal;++moves;return true;}
};
inline void Spawn(Hub hub){
    const auto p=e::Plan(hub);Seat host(hub);auto& x=host.x;
    const auto marker=e::At(-703.564514f,-.027219f,-113.737297f,37);
    Need(e::Overlap(p,marker,.60f)==(hub==Hub::Theater),"marker overlap");
    e::Landing landing;Floor floor;
    x.player=hub==Hub::Theater?marker:p.center;
    // An existing host in the footprint, then another PC joining the room.
    landing.Step(x,p,floor);host.Tick();
    Seat guest(hub);guest.Tick();guest.Tick();Wire(hub);
    x.localReady=false;landing.Step(x,p,floor);x.localReady=true;
    for(int i=0;i<5;++i){landing.Step(x,p,floor);host.Tick();}
    Need(!floor.probes&&!floor.moves&&!host.g.spawns&&guest.c.placed,"join moved stationary host");
    x.player=p.original;landing.Step(x,p,floor);host.Tick();host.Tick();
    x.player=p.center;landing.Step(x,p,floor);Need(!floor.probes,"ordinary walk moved host");
    ++x.local.generation;floor.width=false;landing.Step(x,p,floor);
    floor.width=true;floor.waiting=true;landing.Step(x,p,floor);landing.Step(x,p,floor);
    Need(!floor.moves,"unverified floor");
    floor.waiting=false;
    for(int i=0;i<9;++i)landing.Step(x,p,floor);
    Need(floor.moves==1&&floor.moved==x.local&&!e::Overlap(p,floor.placed,.60f)&&
         e::Distance(floor.first,x.player)<=e::Distance(floor.placed,x.player)&&
         std::equal(x.player.v.begin()+4,x.player.v.end(),floor.placed.v.begin()+4),"local reconnect");
    const auto log=e::journal.Json();
    for(auto reason:{"capsule-width","physics-query","body-changed","spawn-overlap","relocate"})
        Need(log.find(reason)!=std::string::npos,"missing landing reason");
    ++x.local.generation;floor.blocked=true;
    for(int i=0;i<50;++i)landing.Step(x,p,floor);
    Need(floor.moves==1,"blocked destination accepted");
    x.leaving=true;x.localReady=false;landing.Step(x,p,floor);
    x.leaving=false;x.localReady=true;floor.blocked=false;
    for(int i=0;i<6;++i)landing.Step(x,p,floor);
    Need(floor.moves==2,"physical room arrival missed");
    auto offset=p.original;offset.v[1]+=.16f;
    const auto shifted=e::Shift(offset,p.original,p.approach);
    Need(std::abs(shifted.v[1]-p.approach.v[1]-.16f)<.0001f,"tool offset collapsed");
    auto drift=p.original;drift.v[0]+=.01f;
    Need(!e::Same(drift,p.original),"centimetre drift");
    auto rotated=e::At(0,0,0,20);for(unsigned i=4;i<8;++i)rotated.v[i]*=1.02f;
    Need(!e::Same(rotated,e::At(0,0,0,0)),"non-unit rotation accepted");
}
inline void Run(){
    const bool old=e::enabled;
    for(auto hub:{Hub::Theater,Hub::Aquarium}){Independent(hub);Travel(hub);Spawn(hub);}
    e::enabled=old;
    std::puts("PASS r562 r563 heartbeat and 96-byte selection, three stops, idle silence, both roles");
    std::puts("PASS r562 independent local desks with offset timing, occupied footprint and retry");
    std::puts("PASS r562 disabled baseline, distinct partner targets and no weapon without a verified desk");
    std::puts("PASS r562 local walk and travel restore, two unblocked departures and unload during failed restore");
    std::puts("PASS r562 solo host join stays put, physical reconnect moves once, room entry and blocked floor");
    std::puts("PASS r562 capsule and physics waits, facing, tool offset, normalized rotation and precise readback");
}
}
