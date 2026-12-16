#pragma once
#include "../src/lib/join-run/control.hpp"
#include "../src/partner_bench_object.hpp"
#include <stdexcept>
#include <cstdio>

namespace partner_bench_tests {
namespace b=standalone::bench;
using namespace native_join;
using b::Id;
inline void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Game {
    Id next{10},live{},retired{},shown{},mask{},weapon{};
    bool blocked{},failKill{};
    bool Live(Id h,Id id)const{return h==live&&id==weapon;}
    Id Spawn(const b::State& s){
        Check(!live,"bench spawned twice");
        if(blocked)return 0;
        weapon=s.weapon;return live=++next;
    }
    bool Retire(Id h,Id id){
        Check(Live(h,id),"retired foreign process");
        if(failKill)return false;
        live=0;++retired;return true;
    }
    bool Show(Id h,const b::State& s){
        Check(Live(h,s.weapon),"bench moved foreign process");
        ++shown;mask=s.upgrades;return true;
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
        Id fail{},once{};
        template<class T> bool operator()(Id at,T& value){
            if(at==fail)return false;
            if(at==once){once=0;return false;}
            return b::mem::Read(at,value);
        }
    } read;
    struct Seat {
        Id slot[2]{};
        alignas(16) unsigned char actor[0x2ee0]{};
        Id inventory[4]{};
    } seats[2];
    b::mem::Handle raw[2]{};
    Id base=reinterpret_cast<Id>(raw)-0x41227b0,slot[2]{},now=1000,process{},weapon{},masks{},kills{},creates{};
    unsigned current{};
    bool departed{},miss{},move{},delayed{},visible=true,readable=true,unwitnessed{};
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
    }
    bool Ready(Id)const{return true;}
    void Create(const b::State& s,b::Creation& made){
        Check(!slot[1],"second outstanding creation");
        auto& o=objects[current];o={};slot[1]=o.Ptr();weapon=s.weapon;process=100+(++creates);
        o.Put(0x80,reinterpret_cast<Id>(slot));o.Put(0x94,static_cast<unsigned>(creates));o.Put(0xc0,process);
        if(!unwitnessed)made.Witness(read,slot[1]);
        made.Returned(process);
    }
    Id Lookup(Id id)const{return miss||id!=process?0:slot[1];}
    bool Match(Id ptr,Id id)const{return ptr==slot[1]&&id==weapon;}
    bool Kill(Id id){
        Check(id==process&&slot[1],"foreign kill");++kills;
        if(!delayed)slot[1]=0;
        return true;
    }
    bool Mask(Id ptr,b::Object,const b::State&){Check(ptr==slot[1],"moved write");++masks;return true;}
    bool Place(Id,const Body&){if(move){Move();move=false;}return true;}
    bool Visible(Id,bool& value)const{value=visible;return readable;}
    void Reveal(Id){visible=true;}
};
inline void Objects(const b::State& first,const b::State& second){
    const b::Scope session{1,TheaterTask,7,2,3};
    for(unsigned stop=0;stop<6;++stop){
        Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Creation> display;
        auto tick=[&](b::State s,bool local=false,b::Scope scope={}){
            stock.now+=350;
            display.Step(scope,local,s,stock.now+400,stock.now,renderer);
        };
        stock.read.once=stock.objects[0].Ptr()+0x94;
        stock.miss=true;tick(first,false,session);
        Check(display.handle.body.id==stock.process&&stock.creates==1&&!stock.masks,"first lookup missed");
        const auto old=stock.slot[1];stock.Move();
        Check(b::up::displayRoute.Matches(stock.read,stock.slot[1])&&!b::up::displayRoute.Matches(stock.read,old),
              "moved route before next frame and reused old address");
        stock.departed=stop==4;
        const auto next=stop==1?second:stop==5?b::State{}:first;
        const auto scope=stop==3||stop==4?b::Scope{}:session;
        tick(next,stop==2,scope);
        Check(stock.creates==1&&!stock.kills&&display.handle.body.id==stock.process,"pending ID lost");
        stock.miss=false;stock.read.fail=stock.slot[1]+0x94;
        tick(next,stop==2,scope);
        Check(!stock.kills&&stock.creates==1&&display.handle.body.id==stock.process,"missing generation");
        stock.read.fail=0;tick(next,stop==2,scope);
        if(stop==0)Check(stock.masks==1&&!stock.kills&&stock.creates==1,"recovered original");
        if(stop==1)Check(stock.creates==2&&stock.kills==1&&stock.weapon==second.weapon,"recovered switch");
        tick({});
        Check(!stock.slot[1]&&!display.handle&&stock.creates==stock.kills,"orphan after recovery");
    }
    for(unsigned seat=0;seat<2;++seat){
        Stock stock;b::Renderer<Stock> renderer{stock};auto made=renderer.Spawn(first);
        stock.read.fail=reinterpret_cast<Id>(&stock.raw[seat]);
        Check(!renderer.Show(made,first)&&!renderer.Retire(made,first.weapon)&&!stock.kills&&!stock.masks,"seat read failure");
        stock.read.fail=0;stock.seats[seat].slot[1]=0;
        Check(!renderer.Show(made,first)&&!renderer.Retire(made,first.weapon)&&!stock.kills&&!stock.masks,"unresolved seat");
        stock.seats[seat].slot[1]=reinterpret_cast<Id>(stock.seats[seat].actor);
        Check(renderer.Show(made,first),"seat recovered");
        stock.raw[seat]={};
        Check(!renderer.Show(made,first)&&renderer.Retire(made,first.weapon),"confirmed empty cleanup");
    }
    {
        Stock stock;b::Renderer<Stock> renderer{stock};b::Display<b::Creation> view;
        auto tick=[&](b::State state){view.Step(session,false,state,1400,1000,renderer);};
        const Id updates=b::counts.updated.load(),failed=b::counts.visibilityReadFailed.load();
        stock.move=true;tick(first);
        Check(stock.creates==1&&!stock.kills&&b::counts.updated==updates,"placement moved");
        stock.readable=false;tick(first);
        Check(b::counts.visibilityReadFailed==failed+1&&b::counts.updated==updates,"unreadable visibility");
        stock.readable=true;stock.visible=false;tick(first);
        Check(stock.visible&&b::counts.updated==updates,"show event is not readback");
        tick(first);Check(b::counts.updated==updates+1&&stock.creates==1&&!stock.kills,"visible after retry");
        stock.delayed=true;tick(second);
        Check(stock.kills==1&&stock.creates==1&&view.handle.body.id==stock.process,"kill acknowledgement is not removal");
        stock.read.fail=reinterpret_cast<Id>(&stock.slot[1]);tick(second);
        Check(stock.creates==1&&view.handle,"unreadable lifetime after kill");
        stock.read.fail=0;stock.slot[1]=0;tick({});
        Check(!view.handle,"verified removal");
    }
    {
        Stock stock;b::Renderer<Stock> renderer{stock};
        auto made=renderer.Spawn(first);
        stock.objects[0].Put(0xc0,stock.process+1);
        Check(!b::up::displayRoute.Matches(stock.read,stock.slot[1])&&!renderer.Retire(made,first.weapon),"reused process");
        stock.objects[0].Put(0xc0,stock.process);
        stock.objects[0].Put(0x94,77u);
        Check(!b::up::displayRoute.Matches(stock.read,stock.slot[1])&&renderer.Retire(made,first.weapon)&&!stock.kills,
              "generation reuse cannot authorize removal");
        stock.slot[1]=0;stock.unwitnessed=true;made=renderer.Spawn(first);
        Check(made&&!renderer.Show(made,first)&&!renderer.Retire(made,first.weapon)&&!stock.kills,"name alone is not ownership");
    }
    for(const Id item:{standalone::equipment::HealthKit,b::Sid("map-compass"),b::Sid("hammer-modern")}){
        auto invalid=first;invalid.weapon=item;
        Stock stock;b::Renderer<Stock> renderer{stock};
        standalone::equipment::Inventory inventory;inventory.valid=true;
        Check(inventory.Add({item,0,true})&&inventory.Sane()&&inventory.Find(item)&&stock.Ready(item),"loaded inventory control");
        Check(!invalid.Valid(first.pose)&&!renderer.Spawn(invalid)&&!stock.creates,"ineligible bench item");
    }
}
inline void Changes(Presence p,bool client,const b::State& first,const b::State& second){
    join_flow::Bytes32 key{};key[0]=91;
    for(unsigned field=0;field<4;++field){
        auto before=p;Control tx,rx;tx.Start(key,client);rx.Start(key,!client);ControlMessage out{};
        before.bench={first,900};
        Check(rx.Receive(tx.Encode(ControlKind::State,before,900),900,out)&&
            rx.ReceiveBench(tx.EncodeBench(before,900),900)&&rx.Peer().bench.state.weapon,"scope initial");
        if(field==0)before.board[3]^=1;
        if(field==1)++before.rules;
        if(field==2)++before.character;
        if(field==3)++before.place.start;
        Check(rx.Receive(tx.Encode(ControlKind::State,before,950),950,out)&&!rx.Peer().bench.state.weapon,
              "scope change with lost page");
    }
    for(bool early:{false,true})for(Id delta:{99ull,100ull,150ull}){
        Control tx,rx;tx.Start(key,client);rx.Start(key,!client);ControlMessage out{};
        p.bench={first,700};
        const auto heartbeat=tx.Encode(ControlKind::State,p,1000),page=tx.EncodeBench(p,1000);
        if(early)Check(rx.ReceiveBench(page,1000),"early page queued");
        Check(rx.Receive(heartbeat,early?1000+delta:1000,out),"age anchor");
        if(!early)Check(rx.ReceiveBench(page,1000+delta)==(delta<100),"late page expiry");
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
    p.bench={second,1500};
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
            now+=50;p.bench={value,now};
            auto anchor=tx.Encode(ControlKind::State,p,now);
            auto packet=tx.EncodeBench(p,now);
            Check(anchor.size()==PresenceWireSize&&packet.size()==96,"signed bench shape");
            auto damaged=packet;damaged[24]^=1;
            Check(!rx.ReceiveBench(damaged,now)&&!tx.ReceiveBench(packet,now),"authenticated bench direction");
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
    std::puts("PASS r531 bench creation recovery, visit priority, scope, age, seats, moves, eligibility and visibility");
    std::puts("PASS r531 partner bench signed selection, switch, visual upgrade, leave, disconnect, scene and simultaneous use");
}
}
