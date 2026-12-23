#pragma once
#include "fight_release.hpp"

namespace shared_melee_tests::fight_draw {
enum class GapCase { Unseen, Numbered, Visible, Ordinary, NativeFirst, Expired };

inline motion::Pose NativeGap(U step,bool attached,bool inspected,bool grant,GapCase control){
    auto scene=std::make_unique<Transition>();auto& f=*scene;
    const U stride=((28+step-1)/step)*step;
    const U end=(control==GapCase::Expired?6:3)*stride;
    f.frame=29396;
    f.phase.name=nr_runner::Sid("switchblade-light-attack-2-hit-inf");
    f.Physical(control==GapCase::Numbered?dir::Read::Paired:dir::Read::Unknown,false,attached);
    f.Native(attached);f.Draw(first);
    for(U t=step;t<end;t+=step){
        f.Tick(step);
        if(t<stride){
            f.Physical(dir::Read::Released);
            const bool ordinary=control==GapCase::Ordinary;
            if(inspected||ordinary)
                root::Select(f.s,f.frame,ordinary?O::Ordinary:O::Unknown,ordinary,f.now*1000,f.now*1000);
            continue;
        }
        f.phase.name=nr_runner::Sid("switchblade-light-attack-1-hit-inf");
        f.phase.episode=14;
        const bool approved=grant&&t>=stride+2*step;
        f.Physical(dir::Read::Paired,approved,attached,true);
        const auto open=control==GapCase::NativeFirst?2*stride:stride;
        if(t==open)f.Poll(Visual);
        if(approved)f.Select(root::Directing);
        else if(t>=open)f.Select(root::VisualOwner);
        else f.Native(attached,402,42);
        if(t+step==end&&control==GapCase::Visible)f.Draw(second);
    }
    f.Tick(step);
    return f.Finish();
}

template<class Result> void NativeGaps(Result result){
    for(U step:{14,15,16,17,18,20,22,24})for(bool attached:{true,false})
    for(bool inspected:{true,false})for(bool grant:{false,true})
    for(auto control:{GapCase::Unseen,GapCase::Numbered,GapCase::Visible,GapCase::Ordinary,GapCase::NativeFirst,GapCase::Expired})
        result(step,attached,inspected,grant,control,NativeGap(step,attached,inspected,grant,control));
}

struct HumanResult {
    float same{},next{};
    unsigned started{};
    bool active{};
};
inline HumanResult HumanEndpoint(unsigned cm,unsigned stamp,bool after,bool another){
    auto scene=std::make_unique<Transition>();auto& f=*scene;auto& s=f.s;
    s.body.human=true;
    f.frame=10;f.now=1063;
    const motion::Pose from{},target{{float(cm)/100.f,0,0}};
    for(unsigned i=0;i<3;++i){
        const motion::Source sample{target,i+1,1000000+i*30000,0,100000+i*30000};
        Check(s.stream.Push(sample),"three host samples at a stationary target");
        s.timed.clock.Packet(sample);
    }
    f.Grant(true);f.Select(root::Directing);f.Draw(from);
    dir::channel.Commit(f.map.scope,{},{},0);
    for(unsigned t:{130000u,160000u})s.timed.clock.Clip(1,1,t);
    f.Tick();
    const auto us=f.now*1000;
    const auto selected=root::Select(s,f.frame,O::Ordinary,true,us,us);
    Check(selected.Ready()&&selected.capture==136400&&s.timed.canConfirm,"human selection before animation");
    const auto confirm=[&]{
        const bool changed=s.timed.Confirm(s.stream,s.render.choice,f.frame,stamp);
        if(changed)++s.render.serial;
        Check(changed==(stamp==130000)&&s.render.choice.capture==(changed?stamp:136400),
              "only a valid changed endpoint corrects the animation time");
    };
    if(!after)confirm();
    const auto initial=f.Write(us);
    Check(initial==from&&s.timed.handback.started==1,"first successful submission uses the pair pose once");
    if(after)confirm();
    const auto same=another?f.Write(us+1000):initial;
    const auto& h=s.timed.handback;
    HumanResult result{same.position[0],0,h.started,h.active&&h.directed&&h.start==us&&h.last==us&&h.origin==from};
    f.Draw(same);f.Tick();
    result.next=f.Write(f.now*1000).position[0];
    Check(s.render.choice.capture==152400,"ordinary movement advances on the original clock");
    return result;
}
template<class Result> void Endpoints(Result result){
    const bool previous=standalone::host_timing::humanAllStates.exchange(true);
    for(unsigned cm:{20u,30u,40u,50u})for(unsigned stamp:{130000u,136400u,99999u})
    for(bool after:{false,true})for(bool another:{false,true})
        result(cm,stamp,after,another,HumanEndpoint(cm,stamp,after,another));
    standalone::host_timing::humanAllStates=previous;
}

inline void NativeExits(){
    unsigned gaps{},controls{};
    NativeGaps([&](U,bool,bool,bool,GapCase control,const motion::Pose& pose){
        Check(pose==(control==GapCase::Visible?second:goal),"B cannot inherit A through the native-only gap");
        ++(control==GapCase::Unseen?gaps:controls);
    });
    Check(gaps==64&&controls==320,"all eight native-only frame intervals and five controls");
    for(bool attached:{true,false}){
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        auto& p=f.s.timed.pair;
        f.frame=29396;f.Native(attached);f.Draw(first);
        const root::PairWriter writer{root::PairWriter::Controller,51,32,302};
        Check(p.displayed.owner==writer&&!p.seed.frame,"native draw records the exact writer before local proof");
        f.Tick();f.Physical(dir::Read::Released);
        Check(!p.held&&p.released==1016000&&p.seed.owner==writer&&p.seed.frame==29396,
              "a witnessed exit immediately finds the unnumbered controller");
        root::Select(f.s,f.frame,O::Unknown,false,1016000,1016000);
        f.Tick();f.Physical(dir::Read::Paired,false,attached,true);
        Check(!p.seed.frame&&!p.displayed.frame,"an unseen proposal invalidates the return before selection");
        f.Poll(Visual);f.Select(root::VisualOwner);f.Tick(64);
        Check(f.Finish()==goal,"the first successful write at 96 ms uses the ordinary target");
    }
    std::puts("PASS r796 B7 64 native-only exits and 320 controls across eight frame intervals");
}

inline void WriterChanges(){
    unsigned trials{};
    // Move a takeover one millisecond at a time, including both endpoints,
    // while A is held and while a failed ordinary submission retains A's seed.
    for(bool released:{false,true})for(U gap=0;gap<=150;++gap)for(unsigned kind=0;kind<18;++kind){
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        auto& s=f.s;auto& p=s.timed.pair;
        f.Native(true);f.Draw(first);
        const U draw=f.now*1000;
        Check(s.stream.Push({goal,1,draw,0,100000}),"ordinary target for the next writer");
        if(released){
            f.Physical(dir::Read::Released);
            Check(f.Write(draw,false)==first&&p.seed.frame,"a failed first submission retains A");
        }
        if(gap)f.Tick(gap);
        const auto us=f.now*1000,serial=s.render.serial;
        const auto select=[&](O who,root::PairSource source={}){
            root::Select(s,f.frame,who,false,us,us,false,source);
        };
        switch(kind){
        case 0:f.Native(true,402,42);break;
        case 1:f.Native(false,302,33);break;
        case 2:select(O::Attached,{nullptr,52,32,302});break;
        case 3:f.Physical(dir::Read::Paired,false,false,true);break;
        case 4:f.Poll(Visual);break;
        case 5:f.defending=true;f.Poll(Visual);break;
        case 6:++f.phase.name;f.Poll(Local);break;
        case 7:select(O::Signed,{root::ByEnemy,51});break;
        case 8:select(O::Signed,{root::GrabRoot,51});break;
        case 9:select(O::Signed,{root::NativeSigned,51,32,302});break;
        case 10:select(O::Signed,{root::PairedProtection,51});break;
        case 11:select(O::Signed,{root::VisualOwner,51});break;
        case 12:select(O::Reaction);break;
        case 13:select(O::Physics);break;
        case 14:select(O::Ordinary);break;
        case 15:select(O::Space);break;
        case 16:select(O::Signed,{"playback hold"});break;
        case 17:f.Physical(dir::Read::Paired,true,false,true);f.Select(root::Directing);break;
        }
        Check(!p.seed.frame&&!p.displayed.frame&&!s.timed.handback.drawFrame&&s.render.serial!=serial,
              "the new writer retires both A's draw and any prepared return immediately");
        f.Physical(dir::Read::Released);f.Poll(Visual,false);
        Check(f.Write(us)==goal&&!s.timed.handback.started,"an unseen writer cannot return the old pose");
        ++trials;
    }
    Check(trials==5436,"both states at every millisecond for all replacement writers");
    for(bool attached:{false,true}){
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        f.Native(attached);f.Draw(first);f.Tick();
        f.Physical(dir::Read::Paired,false,attached);f.Poll(Visual);f.Select(root::VisualOwner);
        Check(f.s.timed.pair.displayed.frame==29393,"later proof verifies the original controller");
        f.Tick();f.Physical(dir::Read::Paired,false,attached,true);
        Check(!f.s.timed.pair.displayed.frame&&!f.s.timed.pair.seed.frame,
              "same actors with different controllers cancel before a visual poll or selection");
        f.Tick();Check(f.Finish()==goal,"new controller needs its own draw");
    }
    {
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        f.Native(false);f.Draw(first);
        auto ending=f.s.timed.pair.owner;++ending.slot;
        f.s.timed.ReleasePair(f.now*1000,ending);
        Check(!f.s.timed.pair.seed.frame,"a different releasing slot cannot seed the displayed pose");
    }
    {
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        f.Grant(true);f.Select(root::Directing);f.Tick();f.Grant(false);f.Native(false);f.Draw(first);
        const root::PairWriter nativeWriter{root::PairWriter::Controller,51,32,302};
        Check(f.s.timed.pair.displayed.source==nativeWriter,"the draw records the selected writer after a grant");
        f.Tick();f.Grant(true);f.Select(root::Directing);f.Tick();f.Grant(false);
        const auto different=root::ControllerSource(f.s.body,f.map,f.now,nullptr,en::SharedAction{true,f.phase.name,52,32,302});
        root::Select(f.s,f.frame,O::Attached,false,f.now*1000,f.now*1000,false,different);
        Check(!f.s.timed.pair.displayed.frame,"an intervening approval cannot hide a new slot");
        f.Tick();Check(f.Finish()==goal,"only the same slot can reclaim a native draw");
    }
    // The first successful ordinary write stays on frame 29402. Move B
    // through every frame, including after A's last draw in the same frame
    // and immediately before submission. B never supplies a visible draw.
    for(unsigned at=0;at<=6;++at)for(bool attached:{false,true})for(unsigned kind=0;kind<4;++kind){
        auto scene=std::make_unique<Transition>();auto& f=*scene;
        f.frame=29396;f.Native(attached);f.Draw(first);
        Check(f.s.stream.Push({goal,1,1000000,0,100000}),"target for the fixed six-frame gap");
        for(unsigned i=0;i<=6;++i){
            if(i)f.Tick();
            if(i==1)f.Physical(dir::Read::Released);
            if(i==at){
                switch(kind){
                case 0:f.Native(!attached,402,42);break;
                case 1:f.Physical(dir::Read::Paired,false,attached,true);f.Physical(dir::Read::Released);break;
                case 2:f.Poll(Visual);f.Poll(Visual,false);break;
                case 3:root::Select(f.s,f.frame,O::Signed,false,f.now*1000,f.now*1000,false,{root::ByEnemy,51});break;
                }
                Check(!f.s.timed.pair.displayed.frame&&!f.s.timed.pair.seed.frame,"immediate cancellation on frame B");
            }
            if(i&&i<6)root::Select(f.s,f.frame,O::Unknown,false,f.now*1000,f.now*1000);
        }
        Check(f.Write(1096000)==goal&&!f.s.timed.handback.started,"no delayed reuse at 96 ms");
    }
    std::puts("PASS r796 B7 56 takeovers across every frame from the last draw to the ordinary write at 96 ms");
    std::puts("PASS r796 B7 5436 writer changes before and after release from 0 through 150 ms");
}

inline void HumanReturns(){
    unsigned cases{};
    Endpoints([&](unsigned cm,unsigned,bool,bool,HumanResult r){
        Check(r.active&&r.started==1&&r.same==0.f,"endpoint confirmation preserves the first pose and blend");
        Check(std::abs(r.next-.104f*float(cm)/100.f)<.000001f&&r.next<=.096f,
              "the next ordinary write obeys easing and the 6 m/s speed limit");
        ++cases;
    });
    Check(cases==48,"four distances, three endpoints, both orders, with and without a second writer");
    const bool previous=standalone::host_timing::humanAllStates.exchange(true);
    for(bool after:{false,true}){
        const auto capped=HumanEndpoint(100,130000,after,true);
        Check(capped.active&&capped.same==0.f&&std::abs(capped.next-.096f)<.000001f,
              "a full metre would ease 10.4 cm, so the speed limit binds at 9.6 cm");
    }
    standalone::host_timing::humanAllStates=previous;
    std::puts("PASS r796 B8 48 human returns at 20/30/40/50 cm with early and late animation confirmation");
}
}
