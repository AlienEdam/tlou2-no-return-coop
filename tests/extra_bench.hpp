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
using standalone::bench::Desk;
using standalone::bench::Table;
using native_join::Hub;
inline void Need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Stock {
    unsigned calls{},spawns{},moves{},kills{},restored{},replaced{},delayed{};
    bool noBind{},fail{},noState{},visit{},hold{},gone{},missing{},unreadable{},failMove{};
    e::Pose spawned{};
    bool Bind(const e::Layout& p,e::Binding& b){
        ++calls;b.bench={1,18,1};b.original.fill(p.original);return !noBind;
    }
    Id Spawn(e::Pose p){++calls;++spawns;spawned=p;return fail?0:35;}
    Outcome Check(Id id,e::Token& t,e::Pose p,e::Pose& read){
        Need(id==35&&e::Same(p,spawned),"wrong model pivot");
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
    bool Remove(Id id,e::Token){
        Need(id==35&&(!moves||(restored|replaced)==31),"removal before restore");
        if(hold)return false;
        ++kills;return true;
    }
};
struct Seat {
    e::Control c;
    native_join::BenchControl wire;
    Id sequence{};
    Stock g;
    e::Scene x;
    explicit Seat(Hub hub){
        x.room=hub;x.hub=hub==Hub::Theater?native_join::TheaterTask:native_join::AquariumTask;
        x.local={1,1,0};x.session=8;x.ticket=12;x.active=x.ready=x.localReady=true;
        x.now=1000;x.player=x.copy=x.peer=e::Plan(hub).original;
    }
    void Tick(Id delta=150){x.now+=delta;c.Step(x,g);}
    Table Signal()const{auto v=c.offer;v.until=x.now+350;return v;}
};
inline void Pair(Seat& a,Seat& b){
    auto exchange=[](Seat& sender,Seat& receiver,bool client){
        native_join::Presence p;
        p.scene=native_join::Scene::Hub;p.place={native_join::HubNode,sender.x.hub,0};
        p.look=11;p.boardKnown=true;p.rules=3;p.body=sender.x.player;p.bodyReady=true;
        p.table=sender.Signal();p.tableScope=p.Context();
        const auto seq=++sender.sequence;
        join_flow::Bytes32 key{};key[0]=42;
        const auto bytes=sender.wire.Encode(p,seq,sender.x.now,client,key);
        p.table={};receiver.wire.Anchor(p,seq,sender.x.now,true);
        if(!bytes.empty())Need(receiver.wire.Receive(bytes,sender.x.now,!client,key,p),"two-seat signed exchange");
        receiver.x.remote=p.table;
    };
    exchange(a,b,false);exchange(b,a,true);a.Tick();b.Tick();
}
inline void Start(Seat& a,Seat& b){
    for(int i=0;i<9;++i)Pair(a,b);
    Need(a.c.agreed&&b.c.agreed&&a.g.spawns==1&&b.g.spawns==1,"both placements required");
}
inline void Signed(Hub hub){
    using namespace native_join;
    for(bool client:{false,true}){
        Control tx,rx;join_flow::Bytes32 key{};key[0]=93;tx.Start(key,client);rx.Start(key,!client);
        Presence p;p.body=e::Plan(hub).original;p.bodyReady=true;p.look=4;p.rules=5;p.boardKnown=true;
        p.scene=Scene::Hub;p.place={HubNode,hub==Hub::Theater?TheaterTask:AquariumTask,0};
        p.benchSession=tx.BenchSession();p.tableScope=p.Context();ControlMessage message{};
        Id now=1000;
        for(auto phase:{Desk::Waiting,Desk::Ready,Desk::Placed,Desk::UsingExtra,Desk::Failed}){
            now+=50;p.table={8,9,now+200,phase};
            if(phase==Desk::UsingExtra)p.CaptureBench({{Sid("pistol-beretta"),0,p.body},now});
            else p.CaptureBench({});
            const auto heartbeat=tx.Encode(ControlKind::State,p,now);
            const auto page=tx.EncodeBench(p,now);
            Need(page.size()==112,"no signed receipt");
            for(unsigned byte:{5u,64u,72u}){
                auto tampered=page;tampered[byte]^=1;
                Need(!rx.ReceiveBench(tampered,now),"tampered agreement accepted");
            }
            Need(!tx.ReceiveBench(page,now)&&rx.ReceiveBench(page,now),"signed direction or early receipt");
            Need(rx.Receive(heartbeat,now,message)&&!rx.ReceiveBench(page,now),"anchor or replay");
            const auto& r=rx.Peer();
            Need(r.table.phase==phase&&r.table.echo==9&&r.table.visit==8&&r.table.Current(now)&&
                !r.table.Current(now+400)&&bool(r.bench.state.weapon)==(phase==Desk::UsingExtra),"wrong signed table");
        }
        ++p.look;now+=50;
        Need(rx.Receive(tx.Encode(ControlKind::State,p,now),now,message)&&!rx.Peer().table.visit,"stale scope");
        const auto stale=tx.EncodeBench(p,now);
        Need(stale.empty()||stale.size()==96,"stale scope relabelled");
        rx.Clear();Need(!rx.Peer().table.visit,"session reset");
    }
}
inline void Agreement(Hub hub){
    const auto p=e::Plan(hub);
    Seat a(hub),b(hub);
    e::enabled=false;Pair(a,b);Need(!a.g.calls&&!b.g.calls,"off called stock");e::enabled=true;
    b.x.busy=true;for(int i=0;i<5;++i)Pair(a,b);
    b.x.busy=false;b.g.noBind=true;for(int i=0;i<4;++i)Pair(a,b);
    b.g.noBind=false;
    for(auto* who:{&a.x.player,&a.x.peer,&a.x.copy}){*who=p.center;Pair(a,b);*who=p.original;}
    Need(!a.g.spawns&&!b.g.spawns,"created before agreement");
    Need(e::journal.Json().find("\"reason\":\"busy\"")!=std::string::npos,"busy trace");
    b.g.unreadable=true;for(int i=0;i<7;++i)Pair(a,b);
    a.x.player=p.approach;Pair(a,b);
    Need(a.c.placed&&!a.c.agreed&&!a.g.moves,"offered unconfirmed table");
    bool separate{};
    auto denied=b.Signal();denied.phase=Desk::UsingExtra;
    Need(!a.c.Display(denied,false,a.x.now,separate),"orphan weapon");
    b.g.unreadable=false;Start(a,b);Need(a.c.atExtra,"local approach");
    Need(a.c.Display(b.Signal(),true,a.x.now,separate)&&separate,"distinct use suppressed");
    a.x.ready=false;a.x.remote={};a.x.player=p.original;a.Tick(2000);
    Need(!a.c.atExtra&&a.g.restored==31,"gap froze return");
    Need(a.c.Display(b.Signal(),true,a.x.now,separate)&&!separate,"same table");
    a.x.player=p.approach;a.Tick();Need(a.c.atExtra,"gap froze approach");
    a.g.visit=true;a.x.player=p.original;a.Tick();Need(a.c.atExtra,"moved in visit");
    a.g.visit=false;a.Tick();Need(!a.c.atExtra&&a.c.placed&&a.g.spawns==1,"removed on walk away");
    Seat left(hub),right(hub);right.g.fail=true;
    for(int i=0;i<14;++i)Pair(left,right);
    Need(!left.c.agreed&&!right.c.agreed&&!left.g.moves&&!right.g.moves&&
         left.c.Drained()&&right.c.Drained()&&right.g.spawns==1,"one-sided failure");
}
inline void Cleanup(Hub hub){
    const auto p=e::Plan(hub);
    for(unsigned mode=0;mode<7;++mode){
        Seat a(hub),b(hub);Start(a,b);
        a.g.failMove=mode==6;a.x.player=p.approach;a.Tick();
        if(mode==0)a.x.active=false;
        if(mode==1)e::enabled=false;
        if(mode==2)++a.x.local.generation;
        if(mode==3){a.g.gone=true;a.g.replaced=7;}
        if(mode==4){a.g.replaced=8;a.x.leaving=true;}
        if(mode==5){a.g.replaced=16;a.g.missing=true;}
        a.Tick();e::enabled=true;
        Need(a.c.Drained()&&a.g.kills==1&&a.g.restored==(31u^a.g.replaced),"surviving frames or cleanup");
    }
    Seat a(hub),b(hub);Start(a,b);a.x.player=p.approach;a.Tick();
    standalone::Departure trip;
    Need(trip.Begin(12,0,3,a.x.now,1,false,2),"departure setup");
    a.x.travel=true;a.x.active=false;a.x.busy=true;
    auto ready=[&](Id frame){
        const auto local=trip.Observe(3,a.x.now,frame,standalone::ReadyToTravel(true,false),a.c.Drained());
        return trip.MayIssue(local,3);
    };
    Need(!ready(1),"issued before cleanup tick");a.Tick(16000);Need(!ready(2)&&a.c.atExtra,"busy departure");
    a.x.busy=false;a.g.noState=true;a.Tick();Need(!ready(3)&&!a.g.restored,"state read failure");
    a.g.noState=false;a.g.delayed=2;a.Tick();Need(!ready(4)&&a.g.restored==29,"lost saved frame");
    const auto log=e::journal.Json();
    Need(log.find("\"frame\":\"saved\"")!=std::string::npos,"missing frame trace");
    a.g.delayed=0;a.g.hold=true;a.Tick();Need(!ready(5)&&!a.c.dirty,"removal pending");
    a.g.hold=false;a.Tick(350);
    Need(!ready(6)&&!ready(6)&&ready(7)&&a.c.Drained(),"two quiet frames after restore");
    Need(e::journal.Json().find("\"reason\":\"travel\"")!=std::string::npos,"travel reason");
}
struct Floor {
    unsigned probes{},moves{};
    bool blocked{};
    e::Pose first{},placed{};
    float Width(standalone::bench::mem::Handle)const{return .45f;}
    bool Project(const e::Pose& at,e::Pose& goal){goal=at;return true;}
    bool Probe(const e::Pose& goal){if(!probes++)first=goal;return true;}
    Outcome Poll(e::Pose&){return blocked||probes==1?Outcome::Refused:Outcome::Done;}
    bool Relocate(standalone::bench::mem::Handle,const e::Pose& goal){placed=goal;++moves;return true;}
};
inline void Spawn(Hub hub){
    const auto p=e::Plan(hub);Seat a(hub);auto& x=a.x;
    const auto marker=e::At(-703.564514f,-.027219f,-113.737297f,37);
    Need(e::Overlap(p,marker,.60f)==(hub==Hub::Theater)&&std::abs(e::Distance(p.center,p.approach)-.9f)<.001f,"geometry");
    e::Landing landing;Floor floor;
    x.remote={1,2,5000,Desk::Waiting};
    landing.Step(x,p,floor);x.player=hub==Hub::Theater?marker:p.center;
    landing.Step(x,p,floor);Need(!floor.probes,"walking into desk moved player");
    ++x.session;x.guest=true;x.peer=p.center;
    landing.Step(x,p,floor);Need(!floor.probes,"both owners racing for same landing");
    x.peer=p.original;
    for(int i=0;i<8;++i)landing.Step(x,p,floor);
    Need(floor.moves==1&&!e::Overlap(p,floor.placed,.60f)&&
         e::Distance(floor.first,x.player)<=e::Distance(floor.placed,x.player)&&
         std::equal(x.player.v.begin()+4,x.player.v.end(),floor.placed.v.begin()+4),"one clear landing or facing");
    ++x.local.generation;floor.blocked=true;
    for(int i=0;i<50;++i)landing.Step(x,p,floor);
    Need(floor.moves==1,"blocked destination accepted");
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
    for(auto hub:{Hub::Theater,Hub::Aquarium}){Signed(hub);Agreement(hub);Cleanup(hub);Spawn(hub);}
    e::enabled=old;
    std::puts("PASS r562 signed desk receipts, role, tampering, replay, expiry and session scope");
    std::puts("PASS r562 two seats with delayed binding, occupied spawn, one-sided failure and no orphan display");
    std::puts("PASS r562 local switching across a two second gap, busy visit and distinct partner target");
    std::puts("PASS r562 travel waits for visit, frame verification, removal and two quiet frames");
    std::puts("PASS r562 independent restoration with replacements, normalized rotation, precise position and trace reasons");
    std::puts("PASS r562 one local spawn correction per lifetime, clearance, preserved facing and no ordinary walk correction");
}
}
