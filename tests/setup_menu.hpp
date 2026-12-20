#pragma once
#include "../src/lib/join-run/ui.hpp"

namespace setup_menu_tests {
using namespace native_join;

// Substitute only the native stack, widgets and stock calls. The network worker
// and the menu run on different threads, as they do in the plugin.
struct Widget {
    std::array<std::uint8_t,0x140> bytes{};
    std::array<std::uintptr_t,2> slot{};
    std::uintptr_t Address(){return reinterpret_cast<std::uintptr_t>(bytes.data());}
    void Init(unsigned generation){
        slot[1]=Address();
        Put(bytes.data(),native::game+0x2d5eb60,8);
        Put(bytes.data()+0x80,reinterpret_cast<std::uintptr_t>(slot.data()),8);
        Put(bytes.data()+0x94,generation,4);
        Put(bytes.data()+0x128,100+generation,8);
    }
};
inline Widget root,box,child;
inline std::array<std::uint8_t,0x1650> stack{};
inline void* visible{};
inline unsigned pops{},opens{};
inline DWORD menuThread{};
inline bool detached{},reenter{},covered{},otherStack{};
inline unsigned decoration{};
inline constexpr auto ok=menu::Sid("messageBoxOk"),cancel=menu::Sid("messageBoxCancel");
// The first active child can be decoration. The root can precede the dialog
// in the widget walk even though stock gives input to the dialog.
inline void* __fastcall First(void*){return &decoration;}
inline void* __fastcall Cast(void* page){return page==&decoration?nullptr:page;}
inline void* __fastcall Next(void* page){
    if(page==&decoration)return root.bytes.data();
    if(page==root.bytes.data()&&visible!=page)return visible;
    return nullptr;
}
inline void* __fastcall Front(void* owner){
    Check(owner==stack.data(),"query original stack");
    return covered?child.bytes.data():visible;
}
inline void* Current(){return otherStack?static_cast<void*>(&decoration):stack.data();}
inline std::uintptr_t Top(){return ui::CurrentSetupPage(&Current).page;}
inline bool Panel(ui::Panel p,std::uint64_t ticket){
    box.Init(10+pops);
    ui::setupPanel=p;ui::panelTicket=ticket;ui::panelLife=native_address::Weak::Capture(box.Address());
    ui::modal={stack.data(),visible=box.bytes.data(),false,shared.frames,0};return true;
}
inline void __fastcall Pop(void* owner,std::uint64_t name){
    const bool host=ui::setupPanel==ui::Panel::None;
    Check(owner==stack.data()&&name==menu::Sid(host||ui::ChoicePanel(ui::setupPanel)?native_address::PageName:"menu/message-box-ok")&&
          Top()==box.Address()&&GetCurrentThreadId()==menuThread&&ui::modal.closing,"owned pop on menu thread");
    if(reenter)(host?ui::AddressCallback:ui::SetupResponse)(nullptr,&cancel);
    ++pops;
}
inline const char* Blocker(void* page){
    struct Ops {void* Parent(void*)const{return detached?nullptr:stack.data();}} ops;
    Check(page==root.bytes.data()&&ui::rootLife.Get()==root.Address(),"host root lifetime");
    return ui::RootBlocker(page,stack.data(),ops);
}
inline void __fastcall Open(int page){
    std::lock_guard guard(shared.mutex);
    Check((page==1?shared.preRun.hostPage:page==5&&shared.preRun.guestPage)&&Top()==root.Address()&&
          GetCurrentThreadId()==menuThread&&!ui::modal.page,"expected page at settled root outside lock");
    ++opens;visible=child.bytes.data();
}
inline void Frame(){
    ++shared.frames;ui::ModalSettledWith(&First,&Cast,&Next);ui::AddressFrame(Scene::Menu);
    ui::SetupFrameWith(Scene::Menu,&Blocker,&Current,&Pop,&Panel);
}
inline void History(){
    setup::SetupHistory history;
    std::ostringstream out;
    history.Write(out);Check(out.str().empty(),"legacy status has no setup history");
    setup::Session s;
    for(unsigned i=1;i<=10;++i){
        s.Host(i,28771);history.Begin(s,Stage::Hosting,0);s.Stop(Failure::Cancelled);
    }
    history.Write(out);const auto text=out.str();
    Check(text.starts_with(",\"setupAttempts\":[{\"attempt\":3,")&&text.find("\"attempt\":10,")!=text.npos,
          "bounded chronological history");
    std::cout<<"PASS r687 no legacy status bytes and last eight setup attempts retained\n";
}
inline void Run(bool guest,unsigned base,std::string_view mode){
    Check(base>=1024&&base<=65528,"test ports");
    WSADATA wsa{};Check(!WSAStartup(MAKEWORD(2,2),&wsa),"Winsock startup");
    setup::enabled=true;reenter=mode=="reentrant";ui::setupForeground=&Front;
    join_flow::WindowConfig cfg;cfg.window=cfg.codeOff=true;cfg.bindIp=0x7f000001;
    cfg.bridgePort=static_cast<std::uint16_t>(guest?base+5:base);
    Check(network.Start(cfg),"bind local setup socket");
    shared.ready=shared.menuHooks=true;shared.local.scene=Scene::Menu;
    menuThread=GetCurrentThreadId();
    std::array<std::uint8_t,28> selection{};
    Put(selection.data(),5,4);Put(selection.data()+4,101,8);
    static std::array<std::uint8_t,0x4162cec-0x4144614+28> settings{};
    native::game=reinterpret_cast<std::uintptr_t>(settings.data())-0x4144614;
    std::memcpy(settings.data()+settings.size()-28,selection.data(),28);
    root.Init(1);box.Init(2);child.Init(3);shared.rogue=root.bytes.data();
    ui::rootLife=native_address::Weak::Capture(root.Address());
    auto& prompt=native_address::prompt;
    prompt.page=box.bytes.data();prompt.pageLife=native_address::Weak::Capture(box.Address());
    if(guest){
        shared.Apply(shared.flow.EnterAddress(true));prompt.attempt.ticket=shared.flow.Attempt();
        Check(prompt.attempt.Submit(prompt.attempt.ticket,L"127.0.0.1:"+std::to_wstring(base),0),"typed address accepted");
        ui::pageFunction=&Open;Frame();
        Check(ui::setupPanel==ui::Panel::TryingLocal,"guest checks local host");
    }else{
        Check(shared.BeginHosting(),"start HOST");
        ui::directDialog=ui::DirectDialog::SetupHost;ui::dialogTicket=shared.flow.Attempt();
        prompt.attempt.ticket=ui::dialogTicket;prompt.copyCode.emplace("synthetic",true);
        ui::modal={stack.data(),visible=prompt.page,false,0,0};ui::startHostPage=&Open;
        if(mode!="quiet"){
            ui::originalBoxMessage=&ui::AddressCallback;
            if(mode=="closing")ui::BoxMessageWith(prompt.page,&ok,[](std::uintptr_t,const void*){return false;});
            else ui::BoxMessageWith(prompt.page,&ok,[](std::uintptr_t at,const void*){return at==box.Address();});
            Check(ui::directCopy.requested&&!prompt.closing&&Top()==box.Address(),"COPY CODE leaves HOST open");
        }
    }
    std::jthread worker([](std::stop_token stop){
        while(!stop.stop_requested()){network.Before(GetTickCount64());Sleep(2);}
    });
    const auto begin=GetTickCount64();
    bool observed{};std::uint64_t choseAt{};
    for(;;){
        Check(GetTickCount64()-begin<8000,"setup menu deadline");
        Stage stage;
        {std::lock_guard lock(shared.mutex);stage=shared.flow.State();}
        if(guest){
            Frame();
            if(ui::setupPanel==ui::Panel::ConnectedLocal&&!ui::modal.closing){
                ui::SetupResponse(nullptr,&ok);visible=root.bytes.data();
            }else if(pops&&ui::setupPanel==ui::Panel::TryingLocal)visible=root.bytes.data();
            if(!ui::modal.page&&!opens)Check(ui::OpenSelector(Scene::Menu),"guest opens character page");
            else if(opens&&!choseAt){
                std::array<std::uint8_t,0x130> message{};Put(message.data(),ui::CharacterChosen,8);
                ui::MessageHook(shared.rogue,message.data());choseAt=GetTickCount64();
            }else if(choseAt&&GetTickCount64()-choseAt>=850){
                Check(ui::setupPanel==ui::Panel::WaitHost&&opens==1&&pops==1,"one guest page then wait");
                ui::SetupResponse(nullptr,&cancel);break;
            }
        }else if(stage==Stage::HostSetup&&mode!="unpolled"){
            if(mode=="gone"&&!shared.frames){visible=root.bytes.data();stack[0x1640]=1;}
            Frame();
            if((pops&&mode!="on-stack")||mode=="gone"){
                if(shared.frames==2)stack[0x1640]=1;
                if(shared.frames==3)visible=root.bytes.data();
            }
            if(shared.frames==4){Check(!opens,"pending stack prevents page request");stack[0x1640]=0;detached=true;}
            if(shared.frames==5){Check(!opens,"detached root prevents page request");detached=false;}
            if(opens){
                std::lock_guard lock(shared.mutex);
                observed=shared.setupHistory.Current().pageSeen&&shared.preRun.link.other.kind==setup::Kind::Ready;
                if(observed)break;
            }
        }
        if(!guest&&stage==Stage::Failed)break;
        Sleep(8);
    }
    if(guest)Sleep(180);
    worker.request_stop();worker.join();
    const auto& r=shared.setupHistory.Current();
    std::cout<<network.Status()<<'\n';
    Check(r.verified&&r.ready&&r.receives&&r.sends&&!r.sendFailures,"signed setup and choice recorded");
    if(guest)Check(r.stage==Stage::WaitingHost&&r.failure==Failure::Cancelled&&shared.selection==selection,"guest cancelled after choice");
    else{
        Check(r.networkThread!=menuThread&&(!r.menuFrames||r.menuThread==menuThread),"network and UI threads");
        if(mode=="open"||mode=="gone"||mode=="closing"||mode=="quiet"||reenter)
            Check(observed&&opens==1&&pops==unsigned(mode!="gone")&&r.pageRequest&&r.pageSeen,"New Run once after settlement");
        else {
            Check(!opens&&!r.pageRequest&&r.failure==Failure::SetupCancelled&&r.stage==Stage::HostSetup,"cancelled during host setup");
            const std::string_view reason=r.menu;
            Check((mode=="on-stack"&&pops==1&&reason=="pop_pending")||
                  (mode=="unpolled"&&!pops&&!r.menuFrames&&reason=="unpolled"),"distinguish blocked menu steps after cancellation");
        }
    }
    std::cout<<"PASS r687 "<<(guest?"guest character page":"host COPY CODE")<<" setup menu "<<mode<<"\n";
}
}
