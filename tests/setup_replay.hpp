#pragma once
#include "setup_menu.hpp"

namespace setup_menu_tests {
// One sanitized setupAttempts row per process. Preserve the route, response,
// attempt and number of menu polls. No address or packet is needed.
inline void Replay(std::istream& in,std::string_view control){
    std::string role,stage,response,dialog,menuState;
    unsigned attempt{},frames{},oldPops{},typed{},outside{},local{};
    std::uint64_t began{},verified{},first{},last{},requested{};
    Check(bool(in>>role>>attempt>>stage>>typed>>outside>>local>>began>>verified>>first>>last
                 >>frames>>dialog>>response>>oldPops>>menuState>>requested),"read setup attempt");
    const bool host=role=="host",copied=response=="ok";
    Check(attempt&&attempt<=99&&(attempt&1)&&frames>=12&&frames<=100000&&began<verified&&verified<=first&&
          first<=last&&dialog=="on_stack"&&!oldPops&&!requested,"verified stalled attempt");
    Check(host?(stage=="host_setup"&&!outside&&!local&&!typed&&(copied||response=="none")&&
                menuState==(copied?"closing_without_pop":"host_dialog")):
          (role=="guest"&&stage=="selecting"&&menuState==stage&&response=="none"&&outside+local==1&&typed==local),
          "recorded route and response");
    WSADATA data{};Check(!WSAStartup(MAKEWORD(2,2),&data),"Winsock startup");
    setup::enabled=true;shared.menuHooks=shared.ready=true;shared.local.scene=Scene::Menu;
    static std::array<std::uint8_t,0x4162cec-0x4144614+28> settings{};
    native::game=reinterpret_cast<std::uintptr_t>(settings.data())-0x4144614;
    menuThread=GetCurrentThreadId();root.Init(1);box.Init(2);child.Init(3);
    shared.rogue=root.bytes.data();ui::rootLife=native_address::Weak::Capture(root.Address());
    ui::setupForeground=&Front;ui::pageFunction=ui::startHostPage=&Open;
    for(unsigned n=1;n<attempt;n+=2){shared.flow.EnterAddress(true);shared.flow.Cancel();}
    if(host){
        Check(shared.BeginHosting(),"host begins");
        auto& prompt=native_address::prompt;
        ui::directDialog=ui::DirectDialog::SetupHost;ui::dialogTicket=shared.flow.Attempt();
        prompt.attempt.ticket=ui::dialogTicket;prompt.copyCode.emplace("synthetic",true);
        prompt.page=visible=box.bytes.data();prompt.pageLife=native_address::Weak::Capture(box.Address());
        ui::modal={stack.data(),visible,false,shared.frames,0};
        ui::originalBoxMessage=&ui::AddressCallback;
        if(copied)ui::BoxMessageWith(visible,&ok,[](std::uintptr_t,const void*){return false;});
    }else{
        shared.Apply(shared.flow.EnterAddress(true));
        setup::Invite invite{};invite.typed=typed!=0;invite.inside={0x7f000001,28771};
        if(outside)invite.outside={0x7f000002,28771};
        Check(shared.BeginJoining(attempt,invite,began),"guest begins");
    }
    auto& row=shared.setupHistory.Current();
    Check(row.ticket==attempt&&response==row.response,"same attempt and stock callback");
    Frame();Frame();
    Check(!pops&&!opens&&ui::modal.page==box.bytes.data(),"wait before verification");
    if(!host)Check(ui::setupPanel==(outside?ui::Panel::TryingPublic:ui::Panel::TryingLocal),"original checking panel");
    shared.preRun.link.verified=true;
    if(host)Check(shared.flow.OpenSetup(),"verified host");
    else shared.Apply(shared.flow.Available(attempt,true,true));
    row.Poll(shared.preRun,shared.flow.State(),GetTickCount64());
    Check(stage==StageName(shared.flow.State())&&row.triedPublic==bool(outside)&&row.triedLocal==bool(local),"verified route");
    Check(!Cast(First(stack.data()))&&Top()==box.Address(),"first widget differs from foreground");
    if(control=="guards"){
        covered=true;Frame();covered=false;
        otherStack=true;Frame();otherStack=false;
        stack[0x1640]=1;Frame();stack[0x1640]=0;
        Check(!pops&&!opens&&row.firstCloseFailure&&std::string_view(row.firstCloseFailure)=="covered_dialog",
              "covered, wrong stack and pending cannot pop or overwrite the first reason");
    }else if(control=="recycled"){
        box.Init(77);Frame();Frame();
        Check(!pops&&!opens&&row.firstCloseFailure&&std::string_view(row.firstCloseFailure)==
              (host?"page_lifetime":"panel_lifetime"),"reject same address with new generation");
        row.Write(std::cout);std::cout<<"\nPASS r700 recycled setup box refused\n";return;
    }else Check(control=="recorded","known replay");
    Frame();Frame();
    Check(pops==1&&!opens&&ui::modal.setupPopSent&&std::string_view(row.dialog)=="on_stack",
          "pop the verified box exactly once while it is still listed");
    visible=root.bytes.data();Frame();
    if(!host){
        Check(ui::setupPanel==(outside?ui::Panel::ConnectedPublic:ui::Panel::ConnectedLocal)&&!opens,
              "replace checking panel with matching Connected prompt");
        ui::SetupResponse(nullptr,&ok);
        if(control=="guards"){
            Frame();Frame();Check(pops==2&&!opens,"one pop if stock leaves Connected open after OK");
        }
        visible=root.bytes.data();Frame();Frame();
        Check(!ui::modal.page&&ui::OpenSelector(Scene::Menu)&&!ui::OpenSelector(Scene::Menu),"one selector request");
    }
    for(auto n=row.menuFrames;n<frames;++n)Frame();
    Check(row.menuFrames==frames&&opens==1&&ui::setupStack.leftRoot&&!ui::modal.page&&shared.preRun.Active()&&
          row.pops==1u+unsigned(!host&&control=="guards")&&bool(row.pageRequest)==host&&
          (host?bool(row.pageSeen):shared.preRun.guestPage),"one page after removal across all recorded polls");
    Check(bool(row.firstCloseFailure)==(control=="guards"),"normal dismissal has no blocked condition");
    row.Write(std::cout);
    std::cout<<"\nPASS r700 "<<role<<" attempt "<<attempt<<" "<<control<<" page="<<(host?1:5)<<" opens="<<opens<<"\n";
}
}
