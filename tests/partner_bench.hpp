#pragma once
#include "../src/lib/join-run/control.hpp"
#include "../src/partner_bench_capture.hpp"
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
    auto invalid=upgraded;invalid.pose.v[0]+=4;Check(!invalid.Valid(world),"out of reach");
    invalid=upgraded;invalid.pose.v[3]=0;Check(!invalid.Valid(world),"invalid homogeneous position");
    invalid=upgraded;invalid.upgrades=UINT64_MAX;Check(!invalid.Valid(world),"unknown upgrade bits");
    for(bool client:{false,true}){
        Control tx,rx;join_flow::Bytes32 key{};key[0]=81;
        tx.Start(key,client);rx.Start(key,!client);
        Presence p;p.body=world;p.bodyReady=true;p.look=111;p.rules=123;p.boardKnown=true;p.board[0]=5;
        p.scene=Scene::Hub;p.place={HubNode,client?AquariumTask:TheaterTask,0};p.fxIncarnation=17;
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
    std::puts("PASS r531 partner bench signed selection, switch, visual upgrade, leave, disconnect, scene and simultaneous use");
}
}
