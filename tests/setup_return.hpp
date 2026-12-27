#pragma once
#include "setup_menu.hpp"
#include "failed_results_return.hpp"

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
inline void Load(Shared& s,bool guest){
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
}
inline void Early(){
    const auto open=[](Flow& f){
        f.EnterAddress(true);Check(f.JoinMenu(f.Attempt()),"join");f.Available(f.Attempt(),true,true);Check(f.WaitForHost(),"guest waits");
    };
    {
        Flow f;open(f);
        Check(f.StartEarly(100).continueRun&&f.Confirming()&&f.Early()&&!f.Paired()&&!f.NeedsRun(),"leave the menu before pairing");
        Check(!f.StartEarly(100).continueRun&&f.StartRun()&&f.LoadingGuest(f.Attempt()),"one start");
        Check(!f.Observe(Scene::Hub,true,true).unpair&&!f.ActorAllowed(),"no actor before the host's run");
        Check(f.StartTogether(200)&&f.State()==Stage::LoadingRun&&f.NeedsRun(),"pair while loading");
        f.RunArrived();Check(!f.NeedsRun()&&!f.Early()&&f.LoadingGuest(f.Attempt()),"one import");
        f.Observe(Scene::Hub,true,true);Check(f.State()==Stage::Joined&&f.ActorAllowed(),"joined");
    }
    {
        Flow f;open(f);f.StartEarly(100);
        Check(f.StartTogether(150)&&f.Confirming()&&f.NeedsRun()&&f.StartRun(),"the run can arrive while the guest is still in its menu");
    }
    {
        Flow f;open(f);f.StartEarly(100);f.StartRun();const auto ticket=f.Attempt();
        Check(!f.Tick(100+Flow::LoadMs-1,true).unpair&&f.Tick(100+Flow::LoadMs,false).unpair&&f.State()==Stage::Failed&&
              !f.LoadingGuest(ticket)&&!f.Early(),"a host run that never comes ends the wait");
    }
    for(unsigned end=0;end<5;++end){
        // Every failure keeps the script from creating a run until the menu is back.
        Shared s;s.entryReturnSupported=true;
        open(s.flow);const auto ticket=s.flow.Attempt();
        s.StartEarly(1,Hub::Aquarium,100);
        Check(s.flow.State()==Stage::WaitingHost&&!s.StartedEarly()&&!s.earlyStarts,"practice keeps the ordinary start");
        s.hostRunWait=true;s.entryReturnSupported=false;s.StartEarly(1,Hub::Aquarium,100);
        Check(s.flow.State()==Stage::WaitingHost,"no early start without a way back to the menu");
        s.entryReturnSupported=true;
        s.preRun.Join(ticket,28771,*setup::Invite::Read(L"192.168.1.9:28771"),100);
        s.StartEarly(1,Hub::Aquarium,100);
        Check(s.StartedEarly()&&s.continuePending&&s.hostType==1&&s.admittedHostHub==Hub::Aquarium&&s.earlyStarts==1,"early start");
        s.flow.StartRun();
        Check(s.HoldRun(false)&&s.HoldRun(true),"wait before the run is imported");
        if(end>1){
            Check(s.flow.StartTogether(300)&&s.HoldRun(true),"paired without a board");
            using Step=Shared::RunStep;
            Check(s.NextRunStep(true,false)==Step::Wait&&s.NextRunStep(true,true)==Step::Wait,"both scripts wait");
            s.flow.RunArrived();Check(s.HoldRun(false)&&!s.HoldRun(true),"release once with matching rules and board");
            Check(s.NextRunStep(true,true)==Step::Create&&s.NextRunStep(true,true)==Step::Create,"the hideout waits for the new run");
            Check(s.NextRunStep(true,false)==Step::Create&&s.NextRunStep(true,false)==Step::Keep&&s.NextRunStep(true,true)==Step::Keep,"made again once");
            s.recreatedTicket=0;s.seededTicket=ticket;
            Check(!s.OwnRunFirst()&&s.NextRunStep(true,false)==Step::Keep,"a run already made with the host's seed is kept");
            s.seededTicket=0;
        }
        if(end==0)s.Cancel();
        else if(end==1)s.Apply(s.flow.Tick(100+Flow::LoadMs,false));
        else if(end==2)s.Apply(s.flow.Tick(400,true));
        else if(end==3)s.Fail(Failure::Incompatible);
        else s.Apply(s.flow.RemoteLeave());
        Check(s.flow.State()==Stage::Failed&&s.EntryReturnCurrent()&&!s.StartedEarly(),"return to the menu");
        // Never quit into a load that is still running, and let that load finish.
        Check(!s.HoldRun(false)&&!s.HoldRun(true)&&!s.MayQuit(Scene::Menu)&&!s.MayQuit(Scene::Loading)&&!s.MayQuit(Scene::Other),"the load finishes first");
        const auto before=setup::enabled;setup::enabled=true;
        Check(s.BlockBoardStart(2)&&s.BlockBoardStart(3)&&!s.BlockBoardStart(1),"no fight alone on the way back");
        setup::enabled=before;
        standalone::entry_wait::MenuReturn back;unsigned quits{};
        const auto frame=[&](std::uint64_t now,Scene scene){back.Step(s.entryReturnAttempt,now,[]{return false;},[&]{++quits;},s.MayQuit(scene));};
        for(unsigned t=1000;t<5000;t+=16)frame(t,Scene::Loading);
        Check(!quits,"no quit during the load");
        frame(5000,Scene::Hub);Check(quits==1,"quit in the first hideout frame");
        frame(5016,Scene::Hub);frame(8000,Scene::Hub);Check(quits==2,"retry after three seconds");
        s.entryReturnAttempt=0;Check(!s.BlockBoardStart(2),"the board is free again in the menu");
    }
    {
        Shared s;Check(!s.HoldRun(false)&&s.MayQuit(Scene::Loading),"solo and host runs never wait");
        open(s.flow);s.entryReturnSupported=true;s.StartEarly(1,Hub::Aquarium,100);
        Check(s.flow.State()==Stage::WaitingHost&&s.flow.StartTogether(200),"the game waits for the host's run in its menu");
        s.flow.Rules(s.flow.Attempt(),true,true,300);
        Check(s.flow.StartRun()&&!s.HoldRun(false)&&!s.HoldRun(true),"and its hideout script is never held");
    }
    for(const bool started:{false,true}){
        // The host quits after its load too. One still choosing in the menu may leave at once.
        Shared s;s.entryReturnSupported=true;Load(s,false);s.preRun.link.started=started;
        s.Fail(Failure::Disconnected);
        Check(s.EntryReturnCurrent()==started&&s.MayQuit(Scene::Loading)==!started&&s.MayQuit(Scene::Hub),"host return waits for its load");
    }
    std::puts("PASS r821 guest leaves with the host, pairs while loading and gives up in time");
}
inline void Start(Shared& s,bool guest){
    Load(s,guest);
    s.flow.Observe(Scene::Hub,true,true);s.actorAllowed=s.flow.ActorAllowed();
    Check(s.actorAllowed&&s.flow.State()==Stage::Joined,"joined");
    s.preRun.link.finished=true;
}
inline void EarlyBoard(){
    for(bool cancel:{false,true}){
        auto ptr=std::make_unique<Shared>();auto& s=*ptr;
        s.entryReturnSupported=true;
        Load(s,true);
        const auto ticket=s.flow.Attempt();
        Check(!s.BlockBoardStart(1)&&!s.BlockBoardStart(4)&&!s.preRun.blockedStart,"unrelated event blocked");
        // Include input before the first scene publication and a gap in peer traffic.
        for(unsigned ms=0;ms<=12500;ms+=100){
            if(ms)s.PublishFrameScene(Scene::Hub,Hub::Theater,0,ms);
            s.peerFresh=ms<5000||ms>8000;
            s.flow.Observe(s.local.scene,false,s.peerFresh);
            s.Apply(s.flow.Tick(250+ms,false));
            Check(!s.actorAllowed&&s.BlockBoardStart(2)&&s.BlockBoardStart(3)&&s.preRun.blockedStart,
                  "guest photo or menu selection escaped during first arrival");
        }
        if(cancel){
            s.Cancel();
            Check(s.EntryReturnCurrent()&&!s.flow.Paired()&&!s.preRun.blockedStart&&!s.WaitingForArrival()&&
                  s.BlockBoardStart(2)&&s.BlockBoardStart(3)&&!s.flow.LoadingGuest(ticket),"no fight alone before the menu is back");
            s.resetPending=s.leavePending=false;
            Start(s,false);
            s.local.hub=s.other.hub=Hub::Theater;s.other.scene=Scene::Hub;
            s.sessionPresent=s.peerFresh=s.boardsMatch=s.rulesMatch=true;
            Check(!s.BlockBoardStart(2)&&!s.BlockBoardStart(3),"next host cannot use the board");
        }else{
            s.flow.Observe(Scene::Hub,true,true);s.actorAllowed=s.flow.ActorAllowed();
            Check(s.flow.Client()&&s.actorAllowed&&!s.WaitingForArrival(),"no handoff to joined guest restriction");
        }
    }
    std::cout<<"PASS r732 guest photo and menu blocked through delayed arrival, cancellation and host restart\n";
}

inline void ArrivalResponse(){
    namespace m=setup_menu_tests;
    ui::setupForeground=&m::Front;
    shared.entryReturnSupported=true;
    for(bool joined:{false,true})for(bool covered:{false,true})for(bool back:{false,true}){
        Load(shared,true);
        const auto ticket=shared.flow.Attempt();
        const auto frame=[](){
            ++shared.frames;
            ui::SetupFrameWith(Scene::Hub,&m::Blocker,&m::Current,&m::Pop,&m::Panel);
        };
        shared.PublishFrameScene(Scene::Hub,Hub::Theater,0,300);
        frame();
        Check(!ui::modal.page&&shared.BlockBoardStart(2)&&shared.BlockBoardStart(3),
              "no unsafe guest cancel or board input with an older host");
        shared.preRun.link.arrivalReturn=true;
        shared.earlyTicket=ticket;shared.local.boardKnown=false;
        frame();
        Check(!ui::modal.page&&ui::setupPanel==ui::Panel::None,"no box before this guest's own run exists");
        shared.local.boardKnown=true;
        frame();
        Check(ui::setupPanel==ui::Panel::WaitArrival&&ui::panelTicket==ticket&&
              m::Top()==m::box.Address()&&!ui::modal.closing,"guest wait missing");
        if(joined){
            shared.Apply(shared.flow.Observe(Scene::Hub,true,true));
            shared.actorAllowed=shared.flow.ActorAllowed();
        }
        if(covered){
            m::covered=true;frame();m::covered=false;
            Check(!ui::modal.closing,"covered arrival popped");
        }
        ui::SetupResponse(nullptr,back?&m::cancel:&m::ok);
        Check(ui::modal.closing,"stock response did not close the box");
        if(joined){
            Check(shared.flow.State()==Stage::Joined&&shared.flow.Paired()&&shared.actorAllowed&&
                  shared.flow.Attempt()==ticket&&!shared.leavePending&&!shared.resetPending&&
                  !shared.EntryReturnCurrent(),"obsolete guest wait ended a joined run");
            shared.Cancel();
            Check(shared.leavePending&&shared.leaveKind==ControlKind::Leave,"ordinary leave changed");
        }else{
            Check(shared.flow.Error()==Failure::SetupCancelled&&shared.EntryReturnCurrent()&&
                  shared.leavePending&&shared.leaveKind==ControlKind::CancelArrival,"lost guest setup cancellation");
        }
        shared.resetPending=shared.leavePending=shared.failurePending=false;
        shared.entryReturnAttempt=0;shared.leaveKind=ControlKind::Leave;
        ui::modal={};ui::setupPanel=ui::Panel::None;ui::panelTicket=0;ui::panelLife={};m::visible=nullptr;
    }
    // The waiting host sees no box, cursor or buttons, before and after trying the board.
    Load(shared,false);
    shared.preRun.link.arrivalReturn=true;
    for(unsigned i=0;i<4;++i){
        shared.PublishFrameScene(Scene::Hub,Hub::Theater,0,300+i);
        ++shared.frames;
        ui::SetupFrameWith(Scene::Hub,&m::Blocker,&m::Current,&m::Pop,&m::Panel);
        Check(shared.WaitingForGuest()&&!ui::modal.page&&ui::setupPanel==ui::Panel::None&&shared.preRun.Active(),
              "the waiting host got a menu box");
        Check(shared.BlockBoardStart(2)&&shared.BlockBoardStart(3),"the waiting host started an encounter alone");
    }
    shared.Cancel();
    shared.resetPending=shared.leavePending=shared.failurePending=false;
    shared.entryReturnAttempt=0;shared.leaveKind=ControlKind::Leave;
    ui::setupForeground=nullptr;
    std::cout<<"PASS r817 waiting host has no menu box and cannot start alone\n";
    std::cout<<"PASS r732 guest arrival Back and button before and after joining, foreground and covered\n";
}
inline void ArrivalControl(){
    join_flow::Bytes32 key{};key[0]=45;
    setup::Exchange offer,receiver;
    const join_flow::Endpoint address{0x7f000001,28773};
    offer.Bind(false,address,28771,key,100);
    receiver.Bind(true,address,28771,key,100);
    const auto hint=setup::Encode(key,offer.Snapshot(setup::Kind::ArrivalReturn));
    receiver.Receive(address,hint,300);
    Check(receiver.arrivalReturn&&!receiver.verified&&!receiver.received&&receiver.seen==100&&
          !receiver.Handoff(),"return support counted as readiness or heartbeat");
    receiver.Forget();receiver.Bind(true,address,28771,key,400);receiver.promoted=true;
    receiver.Receive(address,hint,500);
    Check(!receiver.arrivalReturn,"late capability changed an active control session");
    Control host,guest,legacy;
    host.Start(key,false,true);guest.Start(key,true,true);legacy.Start(key,false);
    ControlMessage msg;
    const auto cancel=guest.Encode(ControlKind::CancelArrival,{});
    Check(!cancel.empty()&&host.Encode(ControlKind::CancelArrival,{}).empty()&&
          !legacy.Receive(cancel,1,msg)&&host.Receive(cancel,1,msg)&&msg.Leaving()&&
          msg.kind==ControlKind::CancelArrival&&!host.Receive(cancel,2,msg),"arrival role, capability or replay");
    auto next=key;++next[0];host.Start(next,false,true);
    Check(!host.Receive(cancel,3,msg),"old cancel carried into a new run");
    for(bool joined:{false,true})for(bool cancelSetup:{false,true}){
        auto ptr=std::make_unique<Shared>();auto& s=*ptr;
        s.entryReturnSupported=true;
        if(joined)Start(s,false);else Load(s,false);
        s.preRun.link.arrivalReturn=true;
        s.local.boardKnown=true;
        s.PeerLeft(msg.presence,cancelSetup);
        Check(!s.flow.Paired()&&!s.leavePending&&!s.preRun.Active()&&
              s.flow.Error()==(cancelSetup?Failure::SetupCancelled:Failure::Disconnected)&&
              s.EntryReturnCurrent()==(cancelSetup||!joined),"wrong return for setup cancel or ordinary loss");
    }
    std::cout<<"PASS r732 signed arrival cancel returns a waiting or joined host, ordinary Leave stays separate\n";
}

namespace fb=standalone::failed_board;
namespace eo=standalone::encounter_outcome;
struct Scores : failed_results_tests::Run {
    fb::Lifetime board;
    bool missing{};
    explicit Scores(bool guest):Run(guest){
        Fail();
        board.Fail(episode);
        journal->Note(episode,eo::Event::Statistics,{});
        scene=Scene::Hub;
        Healthy();
    }
    bool Detached(fb::Id token)const{
        const auto ticket=journal->TicketOf(token);
        return missing&&board.Active()==token&&journal->FailedScoreTicket(token,ticket,false)&&
               fb::FailedAttempt(flow,ticket);
    }
};
inline void StaggeredResults(){
    using A=fb::ReturnAction;
    enum class Screen {Usable,Stranded,Missing};
    for(bool guest:{false,true})for(auto screen:{Screen::Usable,Screen::Stranded,Screen::Missing}){
        auto ptr=std::make_unique<Shared>();auto& s=*ptr;
        Start(s,guest);
        const auto ticket=s.flow.Attempt();
        Scores r(guest);
        const auto token=r.board.Active();
        Check(r.journal->TicketOf(token)==ticket,"wrong initial score ticket");
        if(screen!=Screen::Usable)r.ui={};
        r.missing=screen==Screen::Missing;
        r.ui.scoreVisible=!r.missing;
        r.Step();
        s.PublishFrameScene(Scene::Hub,Hub::Theater,0,r.now);
        Presence peer;peer.scene=Scene::Menu;
        s.PeerLeft(peer);
        Check(!s.failurePending&&!s.leavePending&&!s.actorAllowed&&!s.flow.Paired()&&
              s.flow.Error()==Failure::None&&s.flow.State()==Stage::Solo,"normal return reported loss");
        Check(!s.FinishAtMenu(false)&&fb::FailedAttempt(s.flow,ticket)&&!fb::FailedAttempt(s.flow,ticket+1),
              "quiet return lost local Next or admitted another run");
        r.flow=s.flow;r.journal->Suspend();r.present=r.fresh=false;
        const auto session=fb::SessionOf(r.flow,ticket,Scene::Hub,false,false,false);
        Check(session.current==guest&&session.gone==guest,"wrong seat for Back or automatic return");
        Check(!fb::DisconnectedGuestAttempt(r.flow,true,false,false)&&!fb::DisconnectedGuestAttempt(r.flow,false,true,false)&&
              !fb::DisconnectedGuestAttempt(r.flow,false,false,true),"active peer or modal admitted Back");
        r.now+=200;
        if(guest&&r.missing){
            fb::GuestMenuReturn idle;
            for(unsigned ms=0;ms<4000;ms+=200)
                Check(idle.Frame(token,r.now+ms,r)==A::Wait,"missing stack returned too early");
            Check(idle.Frame(token,r.now+4000,r)==A::Automatic&&r.calls==1,"missing stack lost automatic exit");
            r.calls=0;
        }
        // Only the missing stack may consume a fresh Next. A held press never counts.
        fb::DetachedScoreInput input;
        input.Sample(fb::ScoreSurface::Scores);
        Check(!input.Press(true,true,[]{return false;}),"stole stock Next");
        if(r.missing)input.Sample(fb::ScoreSurface::Missing);
        Check(!input.Press(true,true,[]{return true;}),"held Next survived peer departure");
        input.Press(true,false,[]{return false;});
        const bool press=input.Press(true,true,[&]{return r.missing;});
        Check(press==r.missing,"incorrect stack ownership");
        if(press)Check(r.service.DetachedNext(token,r.now,r.now+1,r)==A::MappedNext,"missing scores lost Next");
        if(guest&&screen!=Screen::Missing){
            fb::GuestMenuReturn manual;
            r.back=true;
            Check(manual.Frame(token,r.now,r)==A::MappedBack&&r.calls==1,"guest Back lost on local scores");
            r.calls=0; // Independent idle path on the same surface.
        }
        r.Through(r.now+3999);
        Check(r.calls==static_cast<unsigned>(r.missing),"early or duplicate request");
        if(guest&&screen==Screen::Stranded)Check(r.Step()==A::Automatic,"missed four-second deadline");
        r.Wait(6000);
        Check(r.calls==static_cast<unsigned>(r.missing||(guest&&screen==Screen::Stranded)),
              "incorrect four-second exit or usable scores interrupted");
        if(screen==Screen::Usable){
            r.PostDone();r.board.Finish(token);
            r.ui={};r.missing=true;r.Wait(6000);
            Check(!r.calls&&!r.failure.Active()&&!r.Detached(token),"finished scores revived");
        }
        std::atomic<fb::Id> back{token},next{token};
        Check(s.FinishAtMenu(true)&&!s.FinishAtMenu(true)&&s.flow.Attempt()==ticket+1&&s.endCount==1&&
              !fb::FailedAttempt(s.flow,ticket),"confirmed menu did not retire exactly once");
        r.service.ConfirmMenu(r.failure,r.board,back,next);
        Check(!back&&!next&&!r.board.Active()&&!r.failure.Active(),"queued exit crossed confirmed menu");
        s.resetPending=false;
        Start(s,guest);r.flow=s.flow;r.present=r.fresh=true;
        Check(!fb::FailedAttempt(r.flow,ticket)&&!r.Session(token).current,"old ticket matched rejoin");
        const auto calls=r.calls;
        r.Begin();r.Fail();r.board.Fail(r.episode);
        r.journal->Note(r.episode,eo::Event::Statistics,{});
        r.missing=true;
        Check(r.service.DetachedNext(token,r.now,r.now+1,r)==A::Wait,"old Next exited a new run");
        r.Wait(6000);
        Check(r.calls==calls&&r.service.DetachedNext(r.episode,r.now,r.now+1,r)==A::MappedNext&&
              r.calls==calls+1,"old exit carried over or new Next blocked");
    }
    std::cout<<"PASS r732 either seat returns first, usable, stranded and missing scores, fresh exits after rejoin\n";
}
inline void Run(){
    const bool old=setup::enabled;setup::enabled=true;
    Wait();
    EarlyBoard();
    Early();
    ArrivalResponse();
    ArrivalControl();
    StaggeredResults();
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
