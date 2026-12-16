#pragma once
#include "../src/lib/join-run/control.hpp"
#include "../src/partner_bench_object.hpp"
#include <stdexcept>
#include <cstdio>

namespace partner_bench_tests {
namespace b=standalone::bench;
using namespace native_join;
using b::Id;
using b::Outcome;
inline void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Game {
    Id next{10},live{},retired{},shown{},mask{},weapon{};
    bool blocked{},failKill{};
    bool Live(Id h,Id id)const{return h==live&&id==weapon;}
    b::Existence Probe(Id h)const{return h==live?b::Existence::Present:b::Existence::Absent;}
    Outcome Spawn(const b::State& s,Id& handle){
        Check(!live,"bench spawned twice");
        if(blocked)return Outcome::Waiting;
        weapon=s.weapon;handle=live=++next;return Outcome::Done;
    }
    Outcome Retire(Id h,Id id){
        Check(Live(h,id),"retired foreign process");
        if(failKill)return Outcome::Refused;
        live=0;++retired;return Outcome::Done;
    }
    Outcome Show(Id h,const b::State& s){
        Check(Live(h,s.weapon),"bench moved foreign process");
        ++shown;mask=s.upgrades;return Outcome::Done;
    }
};
// Use the production renderer, route and raw seat checks with movable memory.
// Only the stock entry points and the process registry are substituted.
struct Stock {
    struct alignas(16) Bytes {
        std::array<unsigned char,0x900> raw{};
        Id Ptr(){return reinterpret_cast<Id>(raw.data());}
        template<class T> void Put(unsigned offset,T value){std::memcpy(raw.data()+offset,&value,sizeof(value));}
    } objects[2];
    struct Reader {
        Id fail{};
        template<class T> bool operator()(Id at,T& value){
            if(at==fail)return false;
            return b::mem::Read(at,value);
        }
    } read;
    struct Seat {
        Id slot[2]{};
        alignas(16) unsigned char actor[0x2ee0]{};
        Id inventory[4]{};
    } seats[2];
    b::mem::Handle raw[2]{};
    Id base=reinterpret_cast<Id>(raw)-0x41227b0,slot[2]{},now=1000,process{},weapon{},masks{},kills{},creates{},requests{},otherSlot[2]{};
    unsigned current{};
    Id queries{},queried{},confirmed{};
    bool registeredOnly{},miss{},move{},delayed{},visible=true,readable=true;
    bool refuseKill{},failQuery{},failShow{};
    Stock(){
        for(unsigned i=0;i<2;++i){
            auto& s=seats[i];
            s.slot[1]=reinterpret_cast<Id>(s.actor);
            raw[i]={reinterpret_cast<Id>(s.slot),7,0};
            std::memcpy(s.actor+0x94,&raw[i].generation,4);
            const auto inv=reinterpret_cast<Id>(s.inventory);
            std::memcpy(s.actor+0x2ec8,&inv,8);s.inventory[0]=base+0x2cb9600;
        }
    }
    void Move(){
        const unsigned old=current;current^=1;objects[current]=objects[old];slot[1]=objects[current].Ptr();
        // Repopulate A with an unrelated, independently live object.
        otherSlot[1]=objects[old].Ptr();
        objects[old].Put(0x80,reinterpret_cast<Id>(otherSlot));
        objects[old].Put(0x94,99u);objects[old].Put(0xc0,Id{9001});
        Check(b::ident::BodyOf(otherSlot[1]).id==9001,"old address now belongs to another object");
    }
    bool Ready(Id)const{return true;}
    Id Create(const b::State& s){
        Check(!slot[1],"second outstanding creation");
        auto& o=objects[current];o={};slot[1]=o.Ptr();weapon=s.weapon;process=100+(++creates);
        o.Put(0x80,reinterpret_cast<Id>(slot));o.Put(0x94,static_cast<unsigned>(creates));o.Put(0xc0,process);
        return process;
    }
    Id Lookup(Id id)const{return miss||id!=process?0:slot[1];}
    bool Match(Id ptr,Id id)const{return ptr==slot[1]&&id==weapon;}
    bool Invoke(const standalone::pin_match::Pin& fn,std::initializer_list<Id> args,Id& answer){
        Check(args.size()==1,"single process ID");
        const auto id=*args.begin();
        if(fn.rva==b::pin::Exists.rva){
            ++queries;queried=id;
            answer=id==process&&(slot[1]||registeredOnly)&&!failQuery?1:0;
            confirmed=answer?id:0;
            return !failQuery;
        }
        Check(fn.rva==b::pin::Kill.rva,"stock cleanup");
        answer=0;
        Check(id==process&&id==confirmed,"remove only the positively queried ID");
        confirmed=0;
        if(refuseKill){++kills;return true;}
        answer=1;
        return Kill(id);
    }
    bool Kill(Id id){
        Check(id==process&&slot[1],"foreign kill");++kills;
        if(!delayed)slot[1]=0;
        return true;
    }
    bool Mask(Id ptr,b::Object,const b::State&){Check(ptr==slot[1],"moved write");++masks;return true;}
    bool Place(Id,const Body&){if(move){Move();move=false;}return true;}
    bool Visible(Id,bool& value)const{value=visible;return readable;}
    bool Reveal(Id){++requests;return !failShow;}
};
inline void AlreadyGone(const b::State& first,const b::State& second){
    const b::Scope session{1,TheaterTask,7,2,3};
    {
        Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Copy> view;
        view.Step(session,false,first,1400,1000,renderer);
        const auto old=view.handle.id;
        stock.slot[1]=0;
        view.Step(session,false,first,1400,1001,renderer);
        const auto replacement=view.handle.id;
        view.Step(session,false,first,1400,1002,renderer);
        Check(old&&replacement&&replacement!=old&&view.handle.id==replacement&&stock.creates==2&&
              !stock.kills&&stock.weapon==first.weapon&&b::up::displayRoute.Matches(stock.read,stock.slot[1]),
              "same selection gets exactly one replacement after stock cleanup");
        view.Step({},false,{},0,1003,renderer);
    }
    for(bool known:{false,true})for(bool failed:{false,true})for(bool expired:{false,true}){
        Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Copy> view;
        auto tick=[&](const b::State& state,bool fresh=true){
            ++stock.now;
            view.Step(session,false,state,stock.now+(fresh?400:0),stock.now,renderer);
        };
        stock.miss=!known;tick(first);
        const Id id=view.handle.id;
        Check(id&&bool(view.handle.visual)==known,"copy before stock cleanup");
        tick(first);
        Check(stock.queries==1&&stock.queried==id&&!stock.kills,"probe during ordinary presentation");
        stock.slot[1]=0; // Stock removed it before the first switch or leave.
        if(failed){
            stock.failQuery=true;
            tick(second,!expired);
            Check(stock.queries==2&&view.handle.id==id&&!stock.kills&&stock.creates==1,
                  "failed query holds the original ID and blocks removal");
            stock.failQuery=false;
        }
        stock.miss=false;
        const auto before=stock.queries;
        tick(second,!expired);
        Check(stock.queries==before+1&&stock.queried==id&&!stock.kills,"release without asking to remove an absent ID");
        if(expired){
            Check(!view.handle&&stock.creates==1,"expired selection stays cleared");
            tick(second);
        }
        Check(stock.creates==2&&view.handle.id!=id&&view.bound==session&&stock.weapon==second.weapon,
              "same hideout switch or fresh visit after stock cleanup");
        tick({});
        Check(stock.kills==1&&!view.handle&&!stock.slot[1],"only the new copy needs removal");
    }
    for(bool known:{false,true}){
        Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Copy> view;
        stock.miss=!known;
        view.Step(session,false,first,1400,1000,renderer);
        const Id id=view.handle.id;
        stock.refuseKill=true;
        view.Step(session,false,second,1400,1001,renderer);
        Check(stock.kills==1&&view.handle.id==id,"refused removal retains ID");
        stock.slot[1]=0;stock.miss=false;stock.refuseKill=false;
        ++stock.now;
        view.Step(session,false,second,1400,stock.now,renderer);
        Check(stock.queries==2&&stock.kills==1&&stock.creates==2&&view.handle.id!=id,
              "absence overrides removal cooldown after refusal");
        view.Step({},false,{},0,stock.now,renderer);
        Check(!view.handle,"cleanup after refusal");
    }
    Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Copy> view;
    view.Step(session,false,first,1400,1000,renderer);
    const Id original=view.handle.id;
    stock.slot[1]=0;stock.registeredOnly=true;
    view.Step(session,false,second,1400,1001,renderer);
    Check(view.handle.id==original&&!stock.kills&&stock.creates==1,"empty slot alone cannot release a registered ID");
    stock.registeredOnly=false;

    view.Step(session,false,{},0,1002,renderer);
    Check(!view.handle&&!stock.kills,"confirmed absence releases the registered ID");
}
inline void Delays(const b::State& first,const b::State& second){
    const b::Scope session{1,TheaterTask,7,2,3};
    for(unsigned stop=0;stop<6;++stop){
        Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Copy> view;
        auto active=session;
        auto tick=[&](Id elapsed,b::State state,bool local=false,bool paired=true){
            stock.now+=elapsed;
            view.Step(paired?active:b::Scope{},local,state,stock.now+400,stock.now,renderer);
        };
        stock.miss=stop!=5;stock.delayed=true;tick(0,first);
        const Id old=stock.process,refused=b::counts.refused.load(),waiting=b::counts.waiting.load();
        Check(view.handle.id==old&&bool(view.handle.visual)==!stock.miss,"initial display identity");
        stock.refuseKill=true;
        // Switch, local preemption, disconnect, leave, upgrade in a new
        // session, and a switch with a previously resolved model.
        if(stop==4){
            ++active.incarnation;
            auto changed=first;changed.upgrades=1;
            tick(1,changed);
        }else tick(1,stop==3?b::State{}:stop==1||stop==2?first:second,stop==1,stop!=2);
        Check(stock.kills==1&&view.handle.id==old&&b::counts.refused==refused+1,
              "completed stock call returned zero");
        stock.refuseKill=false;
        tick(299,first);
        Check(stock.kills==1&&stock.creates==1&&view.handle.id==old,"no early retry or re-show");
        tick(1,second);
        Check(stock.kills==2&&view.handle.id==old&&stock.creates==1,"accepted removal still pending");
        tick(299,first,true);tick(1,second,false,stop==4);
        Check(stock.kills==3&&stock.creates==1&&view.handle.id==old&&b::counts.waiting==waiting+4&&
              b::counts.refused==refused+1,"bounded retries through local entry and disconnect");
        stock.slot[1]=0;stock.failQuery=true;
        tick(1,second);
        Check(stock.creates==1&&view.handle.id==old,"failed query cannot confirm removal");
        stock.failQuery=false;stock.miss=false;stock.delayed=false;
        auto latest=stop==0||stop==4?first:second;
        latest.upgrades=1;
        tick(1,latest,stop==1,stop!=2);
        if(stop==1||stop==2){
            Check(!view.handle&&stock.creates==1,"no replay during local visit or disconnect");
            tick(1,latest);
        }
        Check(stock.creates==2&&view.handle.id!=old&&stock.weapon==latest.weapon&&view.shown.upgrades==1,
              "only newest selection and upgrade after confirmation");
        if(stop==4)Check(view.bound.incarnation==session.incarnation+1&&view.bound==active,
                         "upgraded replacement bound to the new session");
        tick(1,{});Check(!view.handle&&!stock.slot[1]&&stock.kills==4,"fresh visit cleanup");
    }
    {
        Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Copy> view;
        stock.miss=true;
        view.Step(session,false,first,1400,1000,renderer);
        stock.slot[1]=0;
        view.Step({},false,{},0,1010,renderer);
        Check(!view.handle&&!stock.kills,"stock teardown of unresolved ID");
    }
    {
        Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Copy> view;
        auto tick=[&](Id elapsed){
            stock.now+=elapsed;
            view.Step(session,false,first,stock.now+400,stock.now,renderer);
        };
        const Id refused=b::counts.refused.load(),waiting=b::counts.waiting.load();
        stock.visible=false;stock.failShow=true;tick(0);
        Check(stock.requests==1&&!view.handle.showPending&&b::counts.refused==refused+1,"show refused");
        stock.failShow=false;tick(299);
        Check(stock.requests==1,"no early show retry");
        tick(1);
        for(unsigned i=0;i<30;++i)tick(100);
        Check(stock.requests==2&&view.handle.showPending&&b::counts.waiting==waiting+32&&
              b::counts.refused==refused+1,"accepted show waits without reposting or refusing");
        stock.visible=true;tick(1);stock.visible=false;tick(1);tick(500);
        Check(stock.requests==3&&stock.creates==1,"one post for next hidden transition");
        view.Step({},false,{},0,stock.now,renderer);
        Check(!view.handle&&stock.requests==3,"no pending show after cleanup");
    }
}
inline void Objects(const b::State& first,const b::State& second){
    const b::Scope session{1,TheaterTask,7,2,3};
    for(unsigned stop=0;stop<6;++stop){
        Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Copy> view;
        auto tick=[&](b::State state,bool local=false,bool paired=true){
            stock.now+=350;
            view.Step(paired?session:b::Scope{},local,state,stock.now+400,stock.now,renderer);
        };
        stock.miss=true;tick(first);tick(first);
        Check(view.handle.id==stock.process&&!view.handle.visual&&stock.creates==1&&!stock.masks,"ID retained without lookup");
        stock.Move();
        if(stop==0){
            stock.miss=false;tick(first);
            Check(stock.masks==1&&stock.creates==1&&view.handle.visual,"lookup recovered after move");
            stock.miss=true; // even a previously drawn copy retires by ID
        }
        tick(stop==1?second:stop==5?b::State{}:first,stop==2,stop!=3&&stop!=4);
        if(stop==1)Check(stock.creates==2&&stock.kills==1&&stock.weapon==second.weapon,"retire before switch");
        tick({});
        Check(!stock.slot[1]&&!view.handle&&stock.creates==stock.kills,"ID-only cleanup");
        stock.miss=false;tick(second);
        Check(view.handle.visual&&stock.weapon==second.weapon,"fresh visit after unresolved copy");
        tick({});Check(stock.kills==stock.creates&&!stock.slot[1],"fresh visit cleanup");
    }
    for(const auto end:{b::SceneState{Scene::Menu,{},false,true},
                        b::SceneState{Scene::Hub,{HubNode,AquariumTask,0},true,false},
                        b::SceneState{Scene::Encounter,{1,2,3},true,false}}){
        Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Copy> view;
        view.Step(session,false,first,1400,1000,renderer);
        Check(view.handle.visual.id==stock.process,"known display");
        stock.slot[1]=0; // stock unloaded it before any removal request
        stock.failQuery=true;
        view.Step({},false,{},0,1050,renderer);
        Check(view.handle&&!stock.kills,"uncertain empty slot held");
        Check(end.Left(view.bound.sub),"confirmed scene change");

        view.Step({},false,{},0,1100,renderer);
        Check(view.handle&&!stock.kills,"failed existence query holds ID on departure");
        stock.read.fail=0;stock.failQuery=false;
        view.Step(session,false,second,1500,1150,renderer);
        Check(stock.creates==2&&view.handle.visual.id==stock.process&&!stock.kills,"new visit after stock teardown");
        view.Step({},false,{},0,1200,renderer);
        Check(stock.kills==1&&!stock.slot[1],"only retire the new copy");
    }
    for(unsigned seat=0;seat<2;++seat){
        Stock stock;b::Renderer<Stock> renderer{stock};b::Copy made{};
        Check(renderer.Spawn(first,made)==Outcome::Done,"create display");
        stock.read.fail=reinterpret_cast<Id>(&stock.raw[seat]);
        Check(renderer.Show(made,first)!=Outcome::Done&&renderer.Retire(made,first.weapon)!=Outcome::Done&&!stock.kills&&!stock.masks,"seat read failure");
        stock.read.fail=0;stock.seats[seat].slot[1]=0;
        Check(renderer.Show(made,first)!=Outcome::Done&&renderer.Retire(made,first.weapon)!=Outcome::Done&&!stock.kills&&!stock.masks,"unresolved seat");
        stock.seats[seat].slot[1]=reinterpret_cast<Id>(stock.seats[seat].actor);
        Check(renderer.Show(made,first)==Outcome::Done,"seat recovered");
        stock.raw[seat]={};
        Check(renderer.Show(made,first)!=Outcome::Done&&renderer.Retire(made,first.weapon)==Outcome::Done,"confirmed empty cleanup");
    }
    {
        Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Copy> view;
        auto tick=[&](b::State state){view.Step(session,false,state,1400,1000,renderer);};
        const Id updates=b::counts.updated.load(),failed=b::counts.visibilityReadFailed.load();
        stock.move=true;tick(first);
        Check(stock.creates==1&&!stock.kills&&b::counts.updated==updates,"placement moved");
        Check(b::up::displayRoute.Matches(stock.read,stock.slot[1])&&!b::up::displayRoute.Matches(stock.read,stock.otherSlot[1]),
              "route follows B before another frame and rejects the unrelated live object at A");
        stock.readable=false;tick(first);
        Check(b::counts.visibilityReadFailed==failed+1&&b::counts.updated==updates,"unreadable visibility");
        stock.readable=true;stock.visible=false;
        for(unsigned i=0;i<30;++i)tick(first);
        Check(stock.requests==1&&b::counts.updated==updates,"one request during delayed visibility");
        stock.visible=true;tick(first);Check(b::counts.updated==updates+1&&stock.creates==1&&!stock.kills,"visible after retry");
        stock.visible=false;tick(first);tick(first);
        Check(stock.requests==2,"new hidden transition");
        stock.delayed=true;tick(second);
        Check(stock.kills==1&&stock.creates==1&&view.handle.id==stock.process,"kill acknowledgement is not removal");
        tick(second);
        Check(stock.creates==1&&view.handle,"kill cooldown retains the outstanding ID");
        stock.read.fail=0;stock.slot[1]=0;tick({});
        Check(!view.handle&&stock.requests==2,"retirement while hidden stops requests");
    }
    {
        Stock stock;b::Renderer<Stock> renderer{stock};
        b::Copy made{};
        Check(renderer.Spawn(first,made)==Outcome::Done,"create display");
        Check(renderer.Show(made,first)==Outcome::Done,"verified original");
        stock.objects[0].Put(0xc0,stock.process+1);
        Check(!b::up::displayRoute.Matches(stock.read,stock.slot[1])&&renderer.Retire(made,first.weapon)!=Outcome::Done,"reused process");
        stock.objects[0].Put(0xc0,stock.process);
        stock.objects[0].Put(0x94,77u);
        Check(renderer.Retire(made,first.weapon)==Outcome::Waiting&&!stock.kills,"same ID still registered");
        stock.objects[0].Put(0xc0,++stock.process);
        Check(!b::up::displayRoute.Matches(stock.read,stock.slot[1])&&renderer.Retire(made,first.weapon)==Outcome::Done&&!stock.kills,
              "generation reuse cannot authorize removal");
        Check(stock.slot[1]&&stock.kills==0,"reused name survives retirement");
    }
    for(const Id item:{standalone::equipment::HealthKit,b::Sid("map-compass"),b::Sid("hammer-modern")}){
        auto invalid=first;invalid.weapon=item;
        Stock stock;b::Renderer<Stock> renderer{stock};
        standalone::equipment::Inventory inventory;inventory.valid=true;
        Check(inventory.Add({item,0,true})&&inventory.Sane()&&inventory.Find(item)&&stock.Ready(item),"loaded inventory control");
        b::Copy made{};
        Check(!invalid.Valid(first.pose)&&renderer.Spawn(invalid,made)==Outcome::Refused&&!stock.creates,"ineligible bench item");
    }
}
inline void Changes(Presence p,bool client,const b::State& first,const b::State& second){
    join_flow::Bytes32 key{};key[0]=91;
    for(unsigned field=0;field<6;++field){
        auto before=p;Control tx,rx;tx.Start(key,client);rx.Start(key,!client);ControlMessage out{};
        before.benchSession=tx.BenchSession();before.CaptureBench({first,900});
        Check(rx.Receive(tx.Encode(ControlKind::State,before,900),900,out)&&
            rx.ReceiveBench(tx.EncodeBench(before,900),900)&&rx.Peer().bench.state.weapon,"scope initial");
        if(field==0)before.board[3]^=1;
        if(field==1)++before.rules;
        if(field==2)++before.character;
        if(field==3)++before.place.start;
        if(field==4)++before.fxIncarnation;
        if(field==5)++before.look;
        Check(rx.Receive(tx.Encode(ControlKind::State,before,950),950,out)&&!rx.Peer().bench.state.weapon,
              "scope change with lost page");
        const auto clear=tx.EncodeBench(before,950);
        Check(!clear.empty()&&rx.ReceiveBench(clear,950)&&!rx.Peer().bench.state.weapon,"old pose relabelled");
        before.CaptureBench({second,970});
        Check(rx.Receive(tx.Encode(ControlKind::State,before,970),970,out)&&
              rx.ReceiveBench(tx.EncodeBench(before,970),970)&&rx.Peer().bench.state.weapon==second.weapon,"fresh context");
        tx.Start(key,client);rx.Start(key,!client);
        Check(rx.Receive(tx.Encode(ControlKind::State,before,980),980,out)&&tx.EncodeBench(before,980).empty(),
              "new pairing must not adopt the old sample");
        before.benchSession=tx.BenchSession();before.CaptureBench({first,990});
        Check(rx.Receive(tx.Encode(ControlKind::State,before,990),990,out)&&rx.ReceiveBench(tx.EncodeBench(before,990),990)&&
              rx.Peer().bench.state.weapon==first.weapon,"new session capture");
    }
    for(bool early:{false,true})for(Id delta:{99ull,100ull,150ull}){
        Control tx,rx;tx.Start(key,client);rx.Start(key,!client);ControlMessage out{};
        p.benchSession=tx.BenchSession();p.CaptureBench({first,700});
        const auto heartbeat=tx.Encode(ControlKind::State,p,1000),page=tx.EncodeBench(p,1000);
        if(early){
            Check(rx.ReceiveBench(page,1000),"early page queued");
            if(delta>=100)Check(!rx.ReceiveBench(page,1000+delta),"expired pending duplicate before heartbeat");
        }
        Check(rx.Receive(heartbeat,early?1000+delta:1000,out),"age anchor");
        if(!early)Check(rx.ReceiveBench(page,1000+delta)==(delta<100),"late page expiry");
        Check(!rx.ReceiveBench(page,1001+delta),"late duplicate after heartbeat");
        Check(rx.Peer().bench.at==(delta<100?1100u:0u),"age from earliest arrival");
    }
    b::Watch watch;watch.Begin(19);watch.Select(19,first.weapon,70);
    Check(watch.Observe(Scene::Hub,p.place,true,false),"bind visit");
    for(auto scene:{Scene::Loading,Scene::Menu,Scene::Other}){
        for(unsigned read=0;read<2;++read)
            Check(!watch.Observe(scene,{},false,false)&&watch.Busy(),"uncertain scene must preserve local priority");
    }
    watch.Select(19,second.weapon,71);
    Check(watch.Observe(Scene::Hub,p.place,true,false)&&watch.weapon==second.weapon&&watch.process==71,"same dictionary switch");
    Control tx,rx;tx.Start(key,client);rx.Start(key,!client);ControlMessage out{};
    p.benchSession=tx.BenchSession();p.CaptureBench({second,1500});
    Check(rx.Receive(tx.Encode(ControlKind::State,p,1500),1500,out)&&rx.ReceiveBench(tx.EncodeBench(p,1500),1500)&&
        rx.Peer().bench.state.weapon==watch.weapon,"same visit send recovery");
    Check(!watch.Observe(Scene::Encounter,{4,5,6},true,false)&&!watch.Busy(),"verified departure");
    watch.Begin(20);watch.Observe(Scene::Hub,p.place,true,false);
    p.place.sub=client?TheaterTask:AquariumTask;
    Check(!watch.Observe(Scene::Hub,p.place,true,false)&&!watch.Busy(),"changed hideout");
    watch.Begin(21);Check(!watch.Observe(Scene::Menu,{},false,true)&&!watch.Busy(),"confirmed end of run");
}
inline void Run(){
    constexpr Id a=b::Sid("pistol-beretta"),z=b::Sid("rifle-vepr");
    const Body world{{3,1,2,1,0,0,0,1}};
    const b::State first{a,0,world},second{z,0,world},upgraded{z,1,world};
    Check(b::Creating(464,1131,b::Sid("spawn-weapon-process"),b::Sid("spawned-weapons-by-id"))&&
          !b::Creating(1113,1131,b::Sid("spawn-weapon-process"),b::Sid("spawned-weapons-by-id")),"bench weapon vs parts");
    b::Watch watch;watch.Begin(9);watch.Select(8,a,123);Check(!watch.process,"foreign dictionary");
    watch.Select(9,a,123);watch.Select(9,z,456);
    Check(watch.Busy()&&watch.process==456&&watch.weapon==z,"bench dictionary switch");
    watch.Reset();watch.Select(9,z,456);Check(!watch.Busy()&&!watch.process,"late lookup after exit");
    AlreadyGone(first,second);
    Delays(first,second);
    Objects(first,second);
    auto invalid=upgraded;invalid.pose.v[0]+=4;Check(!invalid.Valid(world),"out of reach");
    invalid=upgraded;invalid.pose.v[3]=0;Check(!invalid.Valid(world),"invalid homogeneous position");
    invalid=upgraded;invalid.upgrades=UINT64_MAX;Check(!invalid.Valid(world),"unknown upgrade bits");
    for(bool client:{false,true}){
        Control tx,rx;join_flow::Bytes32 key{};key[0]=81;
        tx.Start(key,client);rx.Start(key,!client);
        Presence p;p.body=world;p.bodyReady=true;p.look=111;p.rules=123;p.boardKnown=true;p.board[0]=5;
        p.scene=Scene::Hub;p.place={HubNode,client?AquariumTask:TheaterTask,0};p.fxIncarnation=17;
        Changes(p,client,first,second);
        ControlMessage parsed{};Id now=1000;
        b::Scope scope{2,p.place.sub,17,4,5};b::Display<Id> view;Game g;
        auto tick=[&](bool local=false){
            const auto& snapshot=rx.Peer().bench;
            view.Step(scope,local,snapshot.state,snapshot.at,now,g);
        };
        auto exchange=[&](b::State value,bool early=false){
            now+=50;p.benchSession=tx.BenchSession();p.CaptureBench({value,now});
            auto anchor=tx.Encode(ControlKind::State,p,now);
            auto packet=tx.EncodeBench(p,now);
            Check(anchor.size()==PresenceWireSize&&packet.size()==96,"signed bench shape");
            auto damaged=packet;damaged[24]^=1;
            Check(!rx.ReceiveBench(damaged,now)&&!tx.ReceiveBench(packet,now),"authenticated bench direction");
            auto futurePage=packet;
            std::fill_n(futurePage.data()+8,8,std::uint8_t{0xff});
            const auto mac=join_flow::Sha(key,{join_flow::Text("no-return-bench-display-v1"),join_flow::Span(futurePage.data(),64)});
            std::copy(mac.begin(),mac.end(),futurePage.begin()+64);
            Check(!rx.ReceiveBench(futurePage,now),"excessive authenticated sequence lead");
            if(early)Check(rx.ReceiveBench(packet,now),"early page");
            Check(rx.Receive(anchor,now,parsed),"heartbeat rejected");
            if(!early)Check(rx.ReceiveBench(packet,now),"bench rejected");
            Check(!rx.ReceiveBench(packet,now),"duplicate bench packet");
            return packet;
        };
        auto stale=exchange(first,true);tick();
        Check(g.live==11&&g.weapon==a,"enter");tick();Check(g.live==11,"repeat");
        exchange(second);tick();Check(g.retired==1&&g.live==12&&g.weapon==z,"switch");
        exchange(upgraded,true);tick();Check(g.live==12&&g.mask==1,"upgrade in place");
        Check(!rx.ReceiveBench(stale,now),"stale selection");
        exchange({});tick();Check(!g.live&&g.retired==2,"leave");
        exchange(first);tick();scope.attempt=0;tick();Check(!g.live,"disconnect mid bench");
        scope.attempt=3;exchange(second);tick(true);Check(!g.live,"simultaneous local entry");
        tick();Check(g.live,"resume after local exit");
        tick(true);Check(!g.live,"local menu preempts remote");
        g.blocked=true;tick();Check(!g.live,"missing art");
        g.blocked=false;tick();Check(g.live,"art arrives");
        g.failKill=true;exchange(first);tick();Check(g.weapon==z,"failed teardown blocks replacement");
        g.failKill=false;tick();Check(g.weapon==a,"retry teardown");
        now+=b::Lifetime;tick();Check(!g.live,"lost leave expires");
        exchange(second);tick();
        p.scene=Scene::Encounter;p.place={20,21,3};
        Check(rx.Receive(tx.Encode(ControlKind::State,p,now),now,parsed),"scene heartbeat");
        Check(tx.EncodeBench(p,now).empty(),"encounter must not send bench");
        tick();Check(!g.live,"scene clears display");
        rx.Clear();Check(!rx.Peer().bench.state.weapon,"session reset");
    }
    std::puts("PASS r536 signed bench lead cannot silence the next page and the same selection recovers once");
    std::puts("PASS r531 stock absence before removal, same-hideout recovery, failed query, expiry and new session binding");
    std::puts("PASS r531 one outstanding ID, stock confirmation, bounded kill and show retries, waiting versus refusals");
    std::puts("PASS r531 stock ID cleanup, confirmed teardown, expired duplicates, session capture, stock eligibility, delayed show and live address reuse");
    std::puts("PASS r531 bench creation recovery, visit priority, scope, age, seats, moves, eligibility and visibility");
    std::puts("PASS r531 partner bench signed selection, switch, visual upgrade, leave, disconnect, scene and simultaneous use");
}
}
