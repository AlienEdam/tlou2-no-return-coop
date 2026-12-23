#pragma once
#include "fight_restart.hpp"

namespace shared_melee_tests::fight_draw {
struct Transition : Scene {
    void Physical(dir::Read state,bool approved=false,bool sharedController=false,bool newController=false){
        dir::Observation sample{state};
        if(state==dir::Read::Paired){
            const U base=newController?400:300,gen=newController?40:30;
            const auto playerIndex=sharedController?2u:1u;
            sample={state,{map.spawner,map.occurrence,map.id,map.peerId},{map.handle,map.generation,row.key.book},
                {map.actor,phase.playerActor,phase.playerId,phase.playerGeneration,phase.name,
                 {base+playerIndex,gen+playerIndex},{base+2,gen+2}}};
        }
        Sample(sample);
        const dir::Table table{action.seat,{}};
        dir::channel.Commit(map.scope,approved?table:dir::Table{},table,0,0,0,action.actors);
    }
    void Native(bool attached,U instance=302,unsigned generation=32){
        Check(!root::Observed(s.body,map,now,nullptr),"a proposal alone cannot direct the enemy");
        const auto src=attached?
            root::ControllerSource(s.body,map,now,nullptr,en::SharedAction{true,phase.name,51,generation,instance}):
            root::ControllerSource(s.body,map,now,root::ParticipantOwner,
                standalone::enemy_motion::RootAction{standalone::enemy_motion::RootAuthority::Participant,
                                                    phase.name,51,generation,instance});
        Check(!root::Select(s,frame,attached?O::Attached:O::Signed,false,now*1000,now*1000,false,src).Ready(),
              "native participant owns the pair");
    }
    motion::Pose Finish(){
        Physical(dir::Read::Released);
        Poll(Visual,false);
        const auto us=now*1000;
        Check(!root::Observed(s.body,map,now,nullptr)&&s.stream.Push({goal,1,us,0,static_cast<unsigned>(us)}),
              "fresh ordinary target with both observers clear");
        return Write(us);
    }
};

enum class Crossing { Plain, PlayerChanged, Numbered, Redraw, Immediate };
inline motion::Pose Cross(U step,U missed,bool approval,Crossing control){
    auto scene=std::make_unique<Transition>();auto& f=*scene;
    f.frame=29396;
    const U stride=((28+step-1)/step)*step,end=(missed+3)*stride;
    const U begin=missed*stride+(control==Crossing::Immediate?stride:2*step);
    f.phase.name=nr_runner::Sid("switchblade-light-attack-2-hit-inf");
    for(U t=0;t<end;t+=step){
        if(t==begin){
            f.phase.name=nr_runner::Sid("switchblade-light-attack-1-hit-inf");
            if(control==Crossing::PlayerChanged)++f.phase.playerGeneration;
        }
        const bool approved=approval&&t>=begin+2*step;
        const auto read=!t&&control!=Crossing::Numbered?dir::Read::Unknown:
            t&&t<begin?dir::Read::Released:dir::Read::Paired;
        f.Physical(read,approved,false,t>=begin);
        if(!t)f.Poll(Visual);
        if(t==(missed+1)*stride){
            f.Poll(Visual,false);f.phase.episode=14;f.Poll(Visual);
        }
        f.Select(approved?root::Directing:root::VisualOwner);
        if(!t)f.Draw(first);
        if(t+step==end&&control==Crossing::Redraw)f.Draw(later);
        f.Tick(step);
    }
    return f.Finish();
}
enum class Promotion { Plain, Early, Redraw, Never };
inline motion::Pose Promote(U step,bool attached,U periods,Promotion control){
    auto scene=std::make_unique<Transition>();auto& f=*scene;
    f.frame=29396;
    const U end=periods*((28+step-1)/step)*step;
    for(U t=0;t<end;t+=step){
        const bool known=(t||control==Promotion::Early)&&control!=Promotion::Never;
        f.Physical(known?dir::Read::Paired:dir::Read::Unknown,false,attached);
        f.Native(attached);
        if(!t)f.Draw(first);
        if(t+step==end&&control==Promotion::Redraw)f.Draw(later);
        f.Tick(step);
    }
    return f.Finish();
}
template<class Result> void Timelines(Result result){
    for(U step:{7,8,9,10,11,12,13})for(U missed:{0,1})for(bool approved:{false,true})
    for(auto control:{Crossing::Plain,Crossing::PlayerChanged,Crossing::Numbered,Crossing::Redraw,Crossing::Immediate})
        result(5,step,missed,approved,unsigned(control),Cross(step,missed,approved,control),
               control==Crossing::Redraw?later:goal);
    for(U step:{8,10,12,14,15,16,17,18,20,24})for(bool attached:{true,false})for(U periods:{1,2})
    for(auto control:{Promotion::Plain,Promotion::Early,Promotion::Redraw,Promotion::Never})
        result(6,step,U(attached),periods,unsigned(control),Promote(step,attached,periods,control),
               control==Promotion::Redraw?later:first);
}

inline void CheckTransitions(){
    unsigned cross{},nativeCases{};
    Timelines([&](int issue,U,U,U,unsigned,const motion::Pose& actual,const motion::Pose& expected){
        Check(actual==expected,issue==5?"old visual cannot transfer a pose after a witnessed exit":
                                     "later proof of an existing controller cannot erase its draw");
        ++(issue==5?cross:nativeCases);
    });
    Check(cross==140&&nativeCases==160,"review transition coverage");
    std::puts("PASS r796 B5 140 exits and reentries with overlapping visual polls, delayed approval and new draws");
    std::puts("PASS r796 B6 160 shared and participant controller timelines with early, late and missing proof");
}

inline void ReleaseTimes(){
// Physical release comes first. The visual poll is late and still
    // reports the old action. Without a new start that is the same exit.
    for(bool granted:{false,true})for(bool restart:{false,true}){
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        f.Poll(Visual);f.Grant(granted);f.Select(granted?root::Directing:root::VisualOwner);
        f.Draw(first);f.Tick(8);f.Physical(dir::Read::Released);
        const auto release=f.now*1000;
        f.Select(root::VisualOwner);
        Check(f.s.timed.pair.released==release&&f.s.timed.pair.seed.frame==29393,
              "stale visual protection cannot cancel a physical release");
        f.Tick(8);
        if(restart){
            f.Physical(dir::Read::Paired);f.Select(root::VisualOwner);
            Check(f.s.timed.pair.held&&!f.s.timed.pair.seed.frame,"pending new owner cancels the release");
        }
        f.Tick(16);f.Poll(Visual,false);f.Tick(8);
        Check(f.Finish()==(restart?goal:first),"the last real owner determines the first return");
    }
    // Both native observers can be the first to see the attachment. An
    // intervening approval does not change the controller allocation.
    for(bool attached:{false,true}){
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        f.Native(attached);f.Draw(first);f.Tick(8);
        f.Grant(true);f.Select(root::Directing);f.Tick(8);
        f.Grant(false);f.Native(!attached);f.Tick(8);
        Check(f.Finish()==first,"a change of observer cannot retire the same live allocation");
    }
    {
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        f.Poll(Visual);f.Select(root::VisualOwner);f.Draw(first);f.Tick(8);
        ml::visual.Close(f.map.scope);
        Check(f.s.timed.pair.seed.frame==29393,"closing the active visual releases its last draw");
        Check(f.Finish()==first,"the first submitted pose starts the return");
        f.Physical(dir::Read::Paired);f.Physical(dir::Read::Released);
        Check(!f.s.timed.handback.active&&f.Write(f.now*1000)==goal,
              "a new start between writers cancels even a blend already in progress");
    }
    for(U age:{149000,150000,150001,151000})for(bool drawAgain:{false,true}){
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        f.Poll(Visual);f.Select(root::VisualOwner);f.Draw(first);
        const auto draw=f.now*1000;
        f.Tick(123);f.Physical(dir::Read::Released);
        const auto released=f.now*1000;
        auto& p=f.s.timed.pair;
        Check(!p.held&&p.released==released&&p.seed.frame==29393&&p.seed.us==draw,
              "physical exit stores the original draw and a separate release time");
        f.Select(root::VisualOwner);
        f.Tick(1);f.Poll(Visual,false);
        Check(p.released==released&&p.seed.us==draw,"a late visual END cannot refresh either time");
        auto& s=f.s;
        const auto us=f.now*1000;
        Check(!root::Select(s,f.frame,O::Ordinary,true,us,us).Ready()&&p.seed.us==draw,
              "missing ordinary target leaves the seed available");
        f.Tick(1);
        Check(s.stream.Push({goal,1,us,0,static_cast<unsigned>(us)}),"target after a missed sample");
        const auto preview=root::Select(s,f.frame,O::Ordinary,true,f.now*1000,f.now*1000);
        Check(preview.Ready()&&preview.pose==goal&&p.seed.us==draw&&!s.timed.handback.started,
              "clock selection cannot consume a return");
        Check(f.Write(f.now*1000,false)==first&&p.seed.us==draw&&!s.timed.handback.started,
              "a refused writer leaves the original seed");
        if(drawAgain)f.Draw(later);
        f.Tick();
        const bool use=age<=motion::FreshUs;
        const auto actual=f.Write(draw+age);
        Check(actual==(use?first:goal)&&!p.seed.frame&&!p.released&&s.timed.handback.started==unsigned(use),
              "150 milliseconds inclusive from display, irrespective of release");
        Check(f.Write(draw+age)==actual&&s.timed.handback.started==unsigned(use),
              "multiple writers in one render share a single return");
    }
    for(bool attached:{false,true})for(unsigned change:{0u,1u,2u}){
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        f.Native(attached);f.Draw(first);f.Tick();
        f.Native(!attached,302+(change==1),32+(change==2));f.Tick();
        Check(f.Finish()==(change?goal:first),"native observer change preserves only the live controller");
    }
    std::puts("PASS r796 release time, failed and duplicate writes, controller reuse and 149/150/150.001/151 ms");
}

inline void Takeovers(){
    unsigned count{};
    // Move the next owner from the release frame through every millisecond
    // of the usable window. Some starts have no intervening root selection.
    for(U gap=0;gap<=150;++gap)for(unsigned kind=0;kind<11;++kind){
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        auto& s=f.s;
        f.Poll(Visual);f.Select(root::VisualOwner);f.Draw(first);
        Check(s.timed.pair.held&&!s.timed.pair.seed.frame,"no seed during ownership");
        f.Poll(Visual,false);
        Check(s.timed.pair.seed.frame==f.frame,"visual exit saves one seed");
        if(gap)f.Tick(gap);
        const auto us=f.now*1000;
        Check(s.stream.Push({goal,1,us,0,static_cast<unsigned>(us)}),"target while awaiting a writer");
        Check(f.Write(us,false)==first,"ordinary selection before takeover");
        const auto serial=s.render.serial;
        switch(kind){
        case 0:f.Physical(dir::Read::Paired);f.Physical(dir::Read::Released);break;
        case 1:++f.phase.episode;f.Poll(Visual);f.Poll(Visual,false);break;
        case 2:root::Select(s,f.frame,O::Signed,false,us,us,false,{root::ByEnemy,77});break;
        case 3:f.Native(true);break;
        case 4:f.Native(false);break;
        case 5:root::Select(s,f.frame,O::Reaction,false,us,us);break;
        case 6:root::Select(s,f.frame,O::Physics,false,us,us);break;
        case 7:root::Select(s,f.frame,O::Dead,false,us,us);break;
        case 8:case 9:{
            auto next=s.body;
            if(kind==8)++next.generation;else ++next.handle;
            s.NewBody(next,us,root::State::Generation);
            Check(s.stream.Push({goal,1,us,0,static_cast<unsigned>(us)}),"replacement body target");break;
        }
        case 10:root::Select(s,f.frame,O::Ordinary,false,us,us);break;
        }
        Check(!s.timed.pair.seed.frame&&s.render.serial!=serial,"next owner revokes a prepared write immediately");
        Check(f.Write(us)==goal&&!s.timed.handback.started,"no earlier draw can return after an unseen takeover");
        ++count;
    }
    Check(count==1661,"all start times at millisecond resolution");
    std::puts("PASS r796 1661 takeovers, exits and body changes from the release frame through 150 ms");
}
}
