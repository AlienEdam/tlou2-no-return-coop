#pragma once
#include "setup_menu.hpp"

namespace setup_return_tests {
using namespace native_join;
inline void Wait(){
    std::array<std::uint8_t,0x9c8> bytes{};
    const auto box=reinterpret_cast<std::uintptr_t>(bytes.data());
    std::array<std::uintptr_t,2> slot{0,box};
    Put(bytes.data()+0x80,reinterpret_cast<std::uintptr_t>(slot.data()),8);
    Put(bytes.data()+0x94,3,4);Put(bytes.data()+0x9c0,1,4);
    setup_menu_tests::Widget button;
    button.Init(7);
    const auto ref=native_address::Weak::Capture(button.Address());
    std::memcpy(bytes.data()+0x980,&ref,sizeof(ref));
    ui::panelLife=native_address::Weak::Capture(box);
    unsigned hidden{};
    const auto hide=[&](std::uintptr_t widget,bool show){
        Check(!show&&widget==button.Address(),"hide only the wait button");++hidden;
    };
    const auto within=[&](auto widget,auto page){return widget==button.Address()&&page==box;};
    Check(ui::HideWaitButton(box,within,hide),"single wait button");
    Check(!ui::HideWaitButton(box,[](auto,auto){return false;},hide),"foreign child");
    Put(bytes.data()+0x9c0,2,4);
    Check(!ui::HideWaitButton(box,within,hide),"different template");
    Put(bytes.data()+0x9c0,1,4);button.Init(8);
    Check(!ui::HideWaitButton(box,within,hide)&&hidden==1,"recycled button");
    ui::setupPanel=ui::Panel::WaitHost;ui::modal.page=bytes.data();
    ui::BoxMessageWith(bytes.data(),&setup_menu_tests::ok,[](std::uintptr_t,const void*){return true;});
    ui::SetupResponse(nullptr,&setup_menu_tests::ok);
    Check(!ui::modal.closing,"OK cannot dismiss a passive wait");
    ui::setupPanel=ui::Panel::None;ui::modal={};ui::panelLife={};
    std::cout<<"PASS r732 verified wait button hidden, wrong and recycled widgets refused, OK ignored\n";
}
inline void Start(Shared& s,bool guest){
    s.ready=s.menuHooks=true;
    if(guest){
        s.Apply(s.flow.EnterAddress(true));
        const auto ticket=s.flow.Attempt();
        Check(s.BeginJoining(ticket,*setup::Invite::Read(L"127.0.0.1:28771"),100),"guest reopens Join");
        s.Apply(s.flow.Available(ticket,true,true));
        s.selectionValid=true;s.selectedCharacter=1;
        Check(s.ChooseGuest(),"guest ready");
    }else{
        Check(s.BeginHosting()&&s.flow.OpenSetup(),"host reopens Host");
        s.FirstHub(Hub::Aquarium);
        Check(s.preRun.firstHub==Hub::Unknown,"no stale destination before stock start");
        s.preRun.link.started=true;s.FirstHub(Hub::Theater);
        s.PublishFrameScene(Scene::Loading,Hub::Unknown,0,1);
        Check(!s.StartingHost()&&s.local.hub==Hub::Unknown,"older guest waits for actual hub");
        s.preRun.link.parallelLoad=true;
        s.PublishFrameScene(Scene::Loading,Hub::Unknown,0,2);
        Check(s.StartingHost()&&s.local.hub==Hub::Theater,"first stock destination during load");
    }
    Check(s.flow.StartTogether(200),"promote setup");
    s.preRun.link.promoted=true;
    if(guest){
        Presence p;p.scene=Scene::Loading;p.hub=Hub::Theater;p.boardKnown=p.canJoin=true;
        p.rules=24;p.board[3]=4;
        s.preRun.link.settings={p.mode,p.rules,p.board};
        Check(s.LoadingBoard(p),"admitted load");
        auto bad=p;bad.board[3]=0;Check(!s.LoadingBoard(bad),"different board");
        bad=p;bad.rules++;Check(!s.LoadingBoard(bad),"different rules");
        bad=p;bad.hub=Hub::Unknown;Check(!s.LoadingBoard(bad),"unknown hub");
        bad=p;bad.scene=Scene::Encounter;Check(!s.LoadingBoard(bad),"late encounter");
        Check(s.flow.Rules(s.flow.Attempt(),true,true,250).continueRun&&s.flow.StartRun(),"admitted guest");
        Check(!s.LoadingBoard(p),"no second import");
    }
    s.flow.Observe(Scene::Loading,true,true);Check(!s.flow.ActorAllowed(),"no actors during load");
    s.flow.Observe(Scene::Hub,true,true);s.actorAllowed=s.flow.ActorAllowed();
    Check(s.actorAllowed&&s.flow.State()==Stage::Joined,"joined");
    s.preRun.link.finished=true;
}
inline void Run(){
    const bool old=setup::enabled;setup::enabled=true;
    Wait();
    for(bool guest:{false,true})for(unsigned exit=0;exit<5;++exit){
        auto ptr=std::make_unique<Shared>();auto& s=*ptr;
        Start(s,guest);
        const auto ticket=s.flow.Attempt();
        for(auto scene:{Scene::Encounter,Scene::Loading,Scene::Hub,Scene::Loading}){
            s.PublishFrameScene(scene,Hub::Unknown,1,1000);
            s.Apply(s.flow.Observe(scene,false,true));s.FinishAtMenu(false);
            Check(s.flow.Paired()&&s.actorAllowed&&!s.resetPending,"results and streaming keep pairing");
        }
        Presence peer;peer.scene=Scene::Menu;
        if(exit==0){
            setup::enabled=false;s.FinishAtMenu(true);setup::enabled=true;
            Check(s.flow.Paired(),"disabled flow unchanged");
            s.FinishAtMenu(true);s.FinishAtMenu(true);
        }else{
            if(exit==2)peer.scene=Scene::Encounter;
            if(exit==3)s.local.boardKnown=true;
            if(exit==4)s.entryInProgress=true;
            s.PeerLeft(peer);
        }
        Check(s.resetPending&&!s.actorAllowed&&!s.preRun.Active()&&!s.flow.Paired()&&
              s.preRun.firstHub==Hub::Unknown&&!s.preRun.link.parallelLoad&&s.endCount==1&&
              !s.flow.Rules(ticket,true,true,1200).continueRun,"old attempt fenced exactly once");
        if(exit>=2){
            Check(s.failurePending&&s.flow.Error()==(exit==4?Failure::EntryPeerLeft:Failure::Disconnected),
                  "real departure stays visible");
            continue;
        }
        Check(!s.failurePending&&s.flow.Error()==Failure::None&&s.flow.State()==Stage::Solo&&
              s.leavePending==(exit==0),"quiet close in either order");
        s.resetPending=s.leavePending=false;
        Start(s,guest);
        Check(s.flow.Attempt()>ticket&&s.flow.Paired(),"next run without New Run workaround");
        s.FinishAtMenu(true);
    }
    setup::enabled=old;
    std::cout<<"PASS r732 both return orders, both roles, second setup, stale replies, streaming, real loss and entry leave\n";
}
}
