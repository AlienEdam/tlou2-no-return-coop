#pragma once
#include "../src/extra_bench_landing.hpp"
#include "../src/encounter_departure.hpp"
#include "../src/lib/join-run/control.hpp"
#include "../src/tw_player_state.hpp"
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
    unsigned calls{},writes{},spawns{},moves{},kills{},restored{},replaced{},delayed{};
    bool noBind{},fail{},noState{},visit{},hold{},gone{},missing{},unreadable{},failMove{};
    e::Pose spawned{};
    Id selected=37;
    unsigned generation=1,kitKills{},kits{};
    bool pendingKill{},kitPresent{},lostTools{},reselect{},unresolved{};
    bool OriginalReady(const e::Layout&,Id retired){return !gone&&!unreadable&&selected&&selected!=retired;}
    bool StockSelected(const e::Binding& b){return Gone(b.bench)||selected==b.tools.id;}
    bool RetireKit(const e::Layout&,Id id,e::Token t){
        Need(id==36,"wrong kit retired");
        if(!kitPresent)return true;
        if(t.id!=id||selected==id)return false;
        ++kitKills;
        if(pendingKill)return false;
        kitPresent=false;return true;
    }
    bool Furnish(const e::Layout&,Id& id,e::Token& token){if(!id){Need(!kitPresent,"duplicate tools");kitPresent=true;++kits;}id=36;if(unresolved)return false;token={14,id,15};return true;}
    bool Ready(){++calls;return !hold;}
    bool Bind(const e::Layout& p,e::Binding& b,Id kit){
        ++calls;if(kit==selected)return false;b.bench={1,18,generation};b.tools={2,selected,2};b.original.fill(p.original);return !noBind;
    }
    Id Spawn(e::Pose p){++calls;++spawns;spawned=p;return fail?0:35;}
    Outcome Check(Id id,e::Token& t,e::Pose p,e::Pose& read){
        Need(id==35&&e::Same(p,spawned),"wrong model pivot");
        if(missing)return Outcome::Refused;
        if(unreadable)return Outcome::Waiting;
        t={13,id,14};read=p;return Outcome::Done;
    }
    bool Live(e::Token t){return t.id==36||(t.id==18&&!gone&&t.generation==generation)||(t.id==35&&!missing);}
    bool Gone(e::Token t){return t.id==18&&(gone||t.generation!=generation);}
    bool exiting{};
    bool State(Id,Id& state){state=exiting?Sid("workbench-exit"):visit?Sid("workbench-enter"):Sid("wait-for-player");return !noState;}
    bool Move(const e::Layout&,const e::Binding& b){++moves;restored=0;if(!failMove)selected=b.kit.id;return !failMove;}
    Outcome RestorePart(const e::Layout&,const e::Binding& b,e::Binding::Part part){
        ++writes;
        const auto bit=1u<<part;
        if(replaced&bit)return Outcome::Refused;
        if(delayed&bit)return Outcome::Waiting;
        if(part==e::Binding::Tools){
            if(lostTools)return Outcome::Waiting;
            selected=b.tools.id;
        }
        if(part==e::Binding::Lights&&reselect){
            Need(selected==b.tools.id,"setter ran before stock selection");
            selected=b.kit.id;reselect=false;
        }
        restored|=bit;return Outcome::Done;
    }
    bool Remove(Id id,e::Token token){
        if(id==36)return token.id==36;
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
inline void AtExtra(Seat& a){
    a.x.connected=true;a.Tick();a.Tick();a.x.player=e::Plan(a.x.room).approach;a.Tick();
    Need(a.c.atExtra&&a.g.moves==1&&!a.g.writes,"fixture never reached extra desk");
}
inline void Travel(Hub hub){
    for(bool reverse:{false,true})for(bool unloadFirst:{false,true}){
        Seat host(hub),guest(hub);
        AtExtra(host);AtExtra(guest);
        auto& active=reverse?host:guest;
        auto& idle=reverse?guest:host;
        active.x.busy=true;
        standalone::Departure first,second;
        Need(first.Begin(5,1,2,1000,0,false,2)&&second.Begin(5,1,2,1000,0,false,2),"departure begin");
        host.x.travel=guest.x.travel=true;
        host.x.localReady=guest.x.localReady=false; // departing masks benchScene readiness
        for(unsigned i=1;i<=3;++i){
            host.Tick(16);guest.Tick(16);
            const auto ra=first.Observe(2,1000+16*i,i,true),rb=second.Observe(2,1000+16*i,i,i>1);
            Need(first.MayIssue(ra,rb)==(i==3)&&second.MayIssue(rb,ra)==(i==3),"shared wait changed");
            Need(active.c.atExtra&&active.c.restoring&&!active.g.writes&&active.g.moves==1,"menu moved on departure");
        }
        active.Tick(4500);
        Need(!active.g.writes&&idle.g.restored==31&&active.c.placed&&idle.c.placed,"delayed departure");
        if(!unloadFirst){
            active.x.busy=false;active.g.exiting=true;active.Tick(16);
            Need(!active.g.writes,"wrote during stock exit");
            active.g.exiting=false;active.g.noState=true;active.Tick(16);
            Need(!active.g.writes,"unreadable visit treated as idle");
            active.g.noState=false;active.Tick(16);
            Need(active.g.restored==31&&!active.c.dirty&&active.c.placed,"release during travel");
        }
        active.x.leaving=true;active.x.busy=false; // capture clears the watch on confirmed unload
        active.Tick(16);
        Need(active.g.writes==(unloadFirst?0u:5u)&&!active.c.hub&&!active.c.dirty&&
             !active.c.group.bench&&active.g.kills==1,"unload wrote frames or retained binding");
        active.g={};active.g.generation=2;active.x.travel=active.x.leaving=false;active.x.localReady=true;
        active.x.player=e::Plan(hub).original;active.Tick(350);active.Tick();
        Need(active.c.placed&&!active.g.writes,"old binding leaked into next room");
    }
}
inline void Repeat(Hub hub){
    Seat a(hub);AtExtra(a);
    const auto p=e::Plan(hub);
    for(unsigned i=0;i<2;++i){
        Need(a.g.selected==36&&a.c.atExtra,"extra desk selection");
        a.g.visit=true;a.Tick();a.g.visit=false;
        a.x.player=p.original;a.g.lostTools=true;a.Tick();
        Need(a.c.restoring&&a.c.dirty&&a.c.group.tools.id==37&&a.g.selected==36,"lost original forgotten");
        a.g.lostTools=false;a.Tick();
        Need(!a.c.dirty&&a.g.selected==37,"original desk selection");
        a.g.visit=true;a.Tick();a.g.visit=false;
        a.x.player=p.approach;a.Tick();
    }
    Need(a.g.moves==3&&a.g.kits==1,"second switch did not reuse kit");
    a.x.leaving=true;a.x.localReady=false;a.Tick();
    Need(!a.c.hub&&a.c.retired.id==36&&!a.g.kitKills,"selected kit retired on unload");
    a.x.leaving=false;a.x.localReady=true;a.x.player=p.original;a.g.pendingKill=true;a.Tick(350);
    Need(a.g.selected==37&&a.g.kitKills==1&&a.c.retired.id&&!a.c.table,"retirement failure forgotten");
    a.Tick(100);Need(a.g.kitKills==1&&a.g.kits==1,"unbounded retry or duplicate");
    a.g.pendingKill=false;a.Tick(350);a.Tick();
    Need(!a.c.retired.id&&a.g.kits==2&&a.g.selected==37,"re-entry before confirmed removal");
    a.x.player=p.approach;a.Tick();a.x.player=p.original;a.Tick();
    Need(a.g.moves==4&&a.g.selected==37&&!a.c.dirty,"re-entry switch failed");
    a.x.leaving=true;a.Tick();Need(!a.c.retired.id&&!a.g.kitPresent,"clean exit retained kit");
}
inline void PendingDisplay(Hub hub){
    const auto p=e::Plan(hub);
    bool separate=true;
    for(bool unresolved:{false,true}){
        Seat a(hub);a.g.unresolved=unresolved;a.g.pendingKill=true;a.Tick();a.Tick();
        a.x.leaving=true;a.Tick();a.x.leaving=false;a.Tick(1);
        Need(a.c.retired.id==36&&a.g.kitPresent&&a.Show(p.original,p.original,separate)&&!separate,
             "pending removal hid the original desk");
        Need(!a.Show(p.approach,p.center,separate)&&!a.c.table&&a.g.kits==1,"pending kit duplicated");
        a.g.unreadable=true;Need(!a.Show(p.original,p.original,separate),"unverified original desk");
        a.g.unreadable=false;a.x.localReady=false;a.Tick(1);
        Need(!a.Show(p.original,p.original,separate),"unverified room");
        a.x.localReady=true;a.Tick(350);
        Need(a.Show(p.original,p.original,separate)&&a.g.kits==1,"retry blocked original or spawned another kit");
    }
    Seat a(hub);AtExtra(a);a.g.reselect=true;a.x.player=p.original;a.Tick();
    Need(a.g.restored==31&&a.g.selected==36&&a.c.dirty&&a.c.restoring,"late kit selection escaped restore");
    a.Tick();Need(!a.c.dirty&&!a.c.restoring&&a.g.selected==37,"late selection did not recover");
    a.x.player=p.approach;a.Tick();a.x.leaving=true;a.Tick();
    a.x.leaving=false;a.g.lostTools=true;a.g.selected=37;a.Tick(350);
    Need(a.c.retired.pending.bench&&!a.Show(p.original,p.original,separate),"unfinished switch allowed display");
}
inline void ParentReplacement(){
    struct LampStock {
        bool busy=true,benchGone=false;
        mutable bool on=true;
        mutable unsigned events{},poses{};
        bool Live(e::Token t)const{return t.id==18&&!benchGone;}
        bool Gone(e::Token t)const{return !Live(t);}
        bool LampIdle(const e::Lighting& l)const{return !busy&&Live(l.bench);}
        bool LampState(const e::Lighting&,Id& value)const{value=on;return true;}
        bool LampEvent(const e::Lighting& l,bool value)const{
            Need(LampIdle(l)&&!value,"unsafe lamp event");++events;on=false;return true;
        }
        bool RestoreLampPose(const e::Lighting&)const{++poses;return true;}
    } stock;
    e::Lighting borrowed{};borrowed.bench={1,18,1};borrowed.parent={2,19,1};
    borrowed.shifted=borrowed.requested=true;
    auto l=borrowed;
    Need(!l.Release(stock,1)&&!stock.events&&l.bench&&!l.parent,"busy parent replacement lost ownership");
    stock.busy=false;
    Need(!l.Release(stock,2)&&!stock.on&&stock.events==1,"surviving bench stayed lit");
    Need(l.Release(stock,3)&&!l.bench&&!stock.poses&&stock.events==1,"replacement received stale pose");
    stock.on=true;l=borrowed;l.requested=false;
    Need(l.Release(stock,4)&&stock.on&&stock.events==1&&!stock.poses,"pre-lit bench switched off");
    stock.benchGone=true;l=borrowed;
    Need(l.Release(stock,5)&&stock.on&&stock.events==1&&!stock.poses,"replacement bench switched off");
    for(auto room:{Hub::Theater,Hub::Aquarium})for(bool replaced:{false,true}){
        Seat seat(room);seat.Tick();
        const auto hub=seat.c.hub;
        e::LampReturns returns;
        stock={};l=borrowed;
        Need(!l.Release(stock,1)&&!l.parent&&l.requested,"busy replacement lost off request");
        auto tick=[&]{
            const auto previous=seat.c.hub;
            seat.Tick();
            return returns.Update(previous,seat.c.hub,seat.x,l,stock);
        };
        seat.x.leaving=true;
        Need(!tick()&&!seat.c.hub&&!l.bench&&!stock.events,"lamp written on exit");
        stock.busy=false;seat.x.leaving=false;seat.x.localReady=false;
        Need(!tick()&&!stock.events,"lamp written during loading");
        const auto other=room==Hub::Theater?native_join::AquariumTask:native_join::TheaterTask;
        seat.x.localReady=true;seat.x.hub=other;seat.x.room=room==Hub::Theater?Hub::Aquarium:Hub::Theater;
        Need(tick()&&!stock.events,"other room consumed lamp request");
        seat.x.hub=hub;seat.x.room=room;seat.x.leaving=true;tick();
        seat.x.leaving=false;stock.busy=true;
        Need(!tick()&&!stock.events,"busy return switched off light");
        stock.busy=false;stock.benchGone=replaced;
        if(!replaced)Need(!tick()&&!stock.on&&stock.events==1,"surviving bench stayed lit after exit");
        Need(tick()&&tick()&&stock.on==replaced&&stock.events==unsigned(!replaced)&&!stock.poses,
             "stale lamp write or repeated off after return");
    }
}
inline void Disconnect(Hub hub){
    for(bool busy:{false,true}){
        Seat a(hub);AtExtra(a);
        a.x.busy=busy;a.x.connected=false;a.Tick(1);
        if(busy){
            Need(!a.g.writes&&a.c.restoring,"disconnect moved menu");
            a.x.connected=true;a.x.busy=false;a.g.exiting=true;a.Tick(1);
            Need(!a.g.writes,"reconnect lost pending restore");
            a.g.exiting=false;a.Tick(1);
        }
        Need(a.g.writes==5&&a.g.restored==31&&!a.c.dirty&&a.c.placed,"disconnect restore delayed");
        a.Tick(500);Need(a.g.moves==1&&!a.g.kills,"disconnect instantly rebound desk");
        a.x.player=e::Plan(hub).original;a.Tick();a.x.player=e::Plan(hub).approach;a.Tick();
        Need(a.g.moves==2&&a.g.spawns==1,"fresh approach did not reuse table");
    }
    Seat a(hub);AtExtra(a);a.g.visit=true;a.g.missing=true;a.Tick();
    Need(!a.g.writes&&a.c.restoring,"model loss wrote during entry");
    a.g.visit=false;a.g.delayed=8;a.g.replaced=16;a.Tick();
    Need(a.g.restored==0&&a.c.dirty&&a.g.writes==1,"partial restore");
    a.x.busy=true;a.Tick();a.x.busy=false;a.g.exiting=true;a.Tick();
    Need(a.g.writes==1,"retry wrote during visit");
    a.x.leaving=true;a.Tick();Need(a.g.writes==1&&!a.c.dirty,"retry wrote on unload");
    Seat b(hub);b.Tick();b.Tick();b.x.player=e::Plan(hub).approach;
    b.g.visit=true;b.Tick();b.g.visit=false;b.g.exiting=true;b.Tick();b.g.exiting=false;b.x.busy=true;b.Tick();
    Need(!b.g.moves,"outbound move during visit");
}
struct Floor {
    unsigned probes{},moves{};
    bool blocked{},waiting{};
    standalone::bench::mem::Handle moved{};
    e::Pose first{},placed{};
    bool Project(const e::Pose& at,e::Pose& goal){goal=at;return true;}
    bool Probe(const e::Pose& goal){if(!probes++)first=goal;return true;}
    Outcome Poll(e::Pose&){return waiting?Outcome::Waiting:blocked||probes==1?Outcome::Refused:Outcome::Done;}
    bool Relocate(standalone::bench::mem::Handle owner,const e::Pose& goal){moved=owner;placed=goal;++moves;return true;}
};
inline void Clearance(Hub hub){
    const auto p=e::Plan(hub);
    Seat a(hub);a.x.localReady=false;
    const auto first=e::journal.count;
    a.Tick();a.Tick();
    const auto& row=e::journal.rows[first%e::journal.rows.size()];
    Need(e::journal.count==first+1&&row.action==e::Action::WaitSpawn&&row.why==e::Why::Local&&
         row.hub==a.x.hub&&!a.g.calls,"first missing-body wait not scoped or repeated");
    // Stand 65 cm beyond a flat edge, then try a narrow and an unreadable shape.
    auto point=p.center;
    point.v[0]+=1.19f*2*p.center.v[5]*p.center.v[7];
    point.v[2]+=1.19f*(1-2*p.center.v[5]*p.center.v[5]);
    Need(!e::Overlap(p,point,.60f)&&e::Overlap(p,point,.70f),"wide capsule geometry");
    a.x.localReady=true;a.x.measured=.70f;a.x.player=point;a.Tick();
    Need(!a.g.spawns,"wide capsule clipped by spawn");
    e::Landing land;Floor floor;
    land.Step(a.x,p,floor);++a.x.local.generation;
    for(int i=0;i<8;++i)land.Step(a.x,p,floor);
    Need(floor.moves==1&&!e::Overlap(p,floor.placed,.70f),"wide landing correction missed");
    a.x.player=floor.placed;a.Tick();Need(a.g.spawns==1,"wide capsule clear");
    Seat b(hub);b.x.player=point;b.Tick();Need(b.g.spawns==1,"unreadable radius fallback");
    Seat c(hub);c.x.player=p.approach;c.Tick();Need(!c.g.spawns,"fixed radius missing");
    c.x.measured=.30f;c.Tick();Need(c.g.spawns==1,"fixed floor overrode narrow radius");
}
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
    ++x.local.generation;floor.waiting=true;landing.Step(x,p,floor);
    landing.Step(x,p,floor);landing.Step(x,p,floor);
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
inline void Lamps(Hub room){
    using namespace native_join;
    using standalone::bench::Lamp;
    for(bool guest:{false,true})for(bool negotiated:{false,true}){
        Control tx,rx;join_flow::Bytes32 key{};key[3]=7;
        tx.Start(key,guest);rx.Start(key,!guest);
        namespace tw=standalone::tw_state;
        auto hello=[&](bool sender,Control& receiver){
            auto h=tw::BenchHello(1);
            if(!negotiated)h.owner.place.start=0;
            auto wire=tw::Wrap(h,sender,key,{});
            tw::Header opened{};join_flow::Span payload;
            wire[40]^=1;
            Need(!tw::Open(wire,!sender,key,opened,payload),"unsigned lamp capability");
            wire[40]^=1;
            Need(tw::Open(wire,!sender,key,opened,payload)&&tw::AcceptBenchHello(opened,receiver),"bench hello");
        };
        hello(!guest,tx);
        Presence p;p.body=e::Plan(room).approach;p.bodyReady=true;p.look=4;p.rules=5;p.boardKnown=true;
        p.scene=Scene::Hub;p.place={HubNode,room==Hub::Theater?TheaterTask:AquariumTask,0};
        p.benchSession=tx.BenchSession();ControlMessage message{};
        Id now=1000;
        for(const auto light:{Lamp::On,Lamp::Off,Lamp::Unknown}){
            p.CaptureBench({{Sid("pistol-beretta"),0,e::Plan(room).center},now,light});
            const auto beat=tx.Encode(ControlKind::State,p,now);
            auto page=tx.EncodeBench(p,now);
            const auto expected=negotiated?light:Lamp::Unknown;
            Need(page.size()==96&&page[5]==static_cast<unsigned char>(expected),"lamp negotiation");
            if(negotiated&&light==Lamp::On)Need(!rx.ReceiveBench(page,now),"unnegotiated lamp");
            if(light==Lamp::On)hello(guest,rx);
            page[5]^=1;Need(!rx.ReceiveBench(page,now),"altered lamp");page[5]^=1;
            Need(rx.ReceiveBench(page,now)&&rx.Receive(beat,now,message)&&rx.Peer().bench.lamp==expected,
                 "reordered signed lamp");
            Need(!rx.ReceiveBench(page,now),"replayed lamp");
            now+=50;
        }
        p.CaptureBench({});
        const auto beat=tx.Encode(ControlKind::State,p,now);
        const auto page=tx.EncodeBench(p,now);
        Need(page.size()==96&&!page[5]&&rx.Receive(beat,now,message)&&rx.ReceiveBench(page,now)&&
             !rx.Peer().bench.state.weapon&&rx.Peer().bench.lamp==Lamp::Unknown,"lamp stop");
    }
}
inline void Motion(){
    using standalone::bench::State;
    standalone::bench::Motion motion;
    State value{Sid("pistol-beretta"),0,e::At(0,0,0,0)};
    Need(e::Same(motion.Frame(value,1400,1000).pose,value.pose),"first pose");
    value.pose=e::At(.2f,0,0,90);
    for(unsigned i=0;i<=5;++i){
        const auto current=motion.Frame(value,1450,1050+10*i).pose;
        Need(std::abs(current.v[0]-.04f*i)<.00001f&&native_join::ValidBody(current),"pose cadence");
    }
    value.pose=e::At(.4f,0,0,-270);
    motion.Frame(value,1500,1100);
    Need(e::Same(motion.Frame(value,1500,1125).pose,e::At(.3f,0,0,90)),"shortest arc");
    value.pose=e::At(.5f,0,0,90);
    Need(e::Same(motion.Frame(value,1530,1130).pose,e::At(.32f,0,0,90)),"early page snapped");
    value.pose=e::At(2,0,0,90);
    Need(e::Same(motion.Frame(value,1580,1180).pose,value.pose),"desk jump blended");
    value.pose=e::At(2.2f,0,0,0);
    Need(e::Same(motion.Frame(value,2000,1600).pose,value.pose),"expired blend");
}
inline void TheaterLocator(){
    const auto p=e::Plan(Hub::Theater);
    auto moved=[&](e::Pose point){return e::Shift(point,p.original,p.locator);};
    // Archived auditorium tabletop corners and the matching model vertices.
    for(float x:{-702.190546f,-701.111268f})for(float z:{-112.088335f,-110.168603f}){
        auto local=e::At(z<-111.f?-.020260f:1.899478f,1.007948f,
                         x<-702.f?.033124f:-1.046153f,0);
        const auto target=e::Shift(local,e::At(0,0,0,0),p.model);
        Need(e::Distance(moved(e::At(x,.985695f,z,-90)),target)<.0002f,"Theater tabletop alignment");
    }
    const auto player=moved(e::At(-702.461f,-.027237f,-111.248f,90));
    Need(e::Distance(player,p.approach)<.16f&&player.v[5]*player.v[5]>.9999f,
         "Theater use faces away or misses standing point");
    const auto weapon=moved(e::At(-702.480f,1.157f,-111.268f,90));
    Seat viewer(Hub::Theater);viewer.Tick();viewer.Tick();bool separate=false;
    Need(viewer.Show(player,weapon,separate)&&!separate,"idle viewer created a second display");
    viewer.x.busy=true;
    Need(viewer.Show(player,weapon,separate)&&separate,"Theater partner desk identification");
    const auto aquarium=e::Plan(Hub::Aquarium);
    const auto transferred=e::Shift(player,p.locator,aquarium.locator);
    Need(e::Distance(transferred,aquarium.approach)<.16f&&std::abs(transferred.v[5])<.12f,
         "Aquarium use basis missed desk");
}
inline void Run(){
    const bool old=e::enabled;
    for(auto hub:{Hub::Theater,Hub::Aquarium}){Independent(hub);Travel(hub);Repeat(hub);PendingDisplay(hub);Disconnect(hub);Clearance(hub);Spawn(hub);}
    e::enabled=true;TheaterLocator();Motion();Lamps(Hub::Aquarium);Lamps(Hub::Theater);
    ParentReplacement();e::enabled=old;
    std::puts("PASS r596 borrowed lamp survives room exit and releases only on the same idle bench");
    std::puts("PASS r596 original desk during kit cleanup, late selection change and borrowed lamp parent replacement");
    std::puts("PASS r596 repeat visits, interrupted restore, selected kit unload, removal retries and re-entry in both rooms");
    std::puts("PASS r596 negotiated signed bench light, reordered pages, tamper, replay and stops in both rooms");
    std::puts("PASS r596 continuous tool weapon motion, shortest arc, early page, desk jump and expiry");
    std::puts("PASS r584 Theater stock corners, use pose, partner desk and shared Aquarium basis");
    std::puts("PASS r562 r563 heartbeat and 96-byte selection, three stops, idle silence, both roles");
    std::puts("PASS r562 independent local desks with offset timing, occupied footprint and retry");
    std::puts("PASS r562 disabled baseline, distinct partner targets and no weapon without a verified desk");
    std::puts("PASS r562 travel keeps active guest frames through delayed departure, release or unload, no shared wait");
    std::puts("PASS r562 disconnect idle and busy, fresh approach, entry, exit, model loss and retry protection");
    std::puts("PASS r562 first missing body traced once, measured wide and narrow capsules, fallback and clear landing");
    std::puts("PASS r562 solo host join stays put, physical reconnect moves once, room entry and blocked floor");
    std::puts("PASS r562 capsule and physics waits, facing, tool offset, normalized rotation and precise readback");
}
}
