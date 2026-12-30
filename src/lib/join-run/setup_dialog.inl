// Included in native_join::ui. The host box uses the existing copy field.
// Other setup boxes carry no editable fields and own their Cancel action.
enum class Panel {None,TryingPublic,TryingLocal,WaitHost,WaitGuest,WaitArrival,TryingDirect,TryingFallback};
inline Panel setupPanel{};
inline native_address::Weak panelLife;
inline std::uint64_t panelTicket{};
inline constexpr auto SetupBody=menu::Sid("NATIVE_COOP_SETUP_BODY");
inline const char* PanelText(Panel p){
    switch(p){
    case Panel::TryingDirect:return "Checking all host addresses...";
    case Panel::TryingFallback:return "Invite service unavailable. Trying the addresses in the code...";
    case Panel::TryingPublic:return "Checking the host...";
    case Panel::TryingLocal:return "Trying the local address...";
    case Panel::WaitArrival:return "Waiting for the other player";
    case Panel::WaitHost:return "Waiting for the host to start the run";
    case Panel::WaitGuest:return "Waiting for your partner to choose a character";
    default:return "";
    }
}
inline void __fastcall SetupResponse(void*,const void* message){
    std::uint64_t id{};
    if(setupPanel==Panel::None||modal.closing||!native::Read(reinterpret_cast<std::uintptr_t>(message),id)||
       (id!=menu::Sid("messageBoxOk")&&id!=menu::Sid("messageBoxCancel")))return;
    if(setupPanel==Panel::WaitHost&&id==menu::Sid("messageBoxOk"))return;
    std::lock_guard guard(shared.mutex);
    // The worker can commit arrival while stock still owns this dialog.
    // Its response closes the box, but only a still-loading guest may cancel.
    if(shared.preRun.Active()&&panelTicket==shared.preRun.ticket&&
       (setupPanel!=Panel::WaitArrival||!shared.preRun.guest||shared.flow.LoadingGuest(panelTicket)))
        shared.Cancel();
    modal.closing=true;modal.closeAt=GetTickCount64();
}
// The one-button template owns an OK action even if its label says Cancel.
// Hide only this box's verified button and leave native Back available.
template<class Within,class Visible>
inline bool HideWaitButton(std::uintptr_t box,Within within,Visible visible){
    unsigned count{};
    if(!box||panelLife.Get()!=box||!native::Read(box+0x9c0,count)||count!=1)return false;
    const auto button=native_address::Member(box,0x980);
    if(!button||!within(button,box))return false;
    visible(button,false);
    return true;
}
inline bool OpenSetupPanel(Panel p,std::uint64_t ticket){
    __try{
        auto* stack=Stack();if(!stack)return false;
        setupPanel=p;panelTicket=ticket;
        auto* box=reinterpret_cast<Box>(native::game+pin::MessageBox.rva)(stack,
            "menu/message-box-ok",SetupBody,SetupBody,&SetupResponse,2);
        if(!box)return false;
        modal={stack,box,false,shared.frames.load(),0};shared.modalOpen=true;
        panelLife=native_address::Weak::Capture(reinterpret_cast<std::uintptr_t>(box));
        reinterpret_cast<void(__fastcall*)(void*,std::uint64_t)>(native::game+pin::MessageTitle.rva)(
            box,p==Panel::WaitGuest||p==Panel::WaitArrival?menu::CopyLabel:menu::JoinLabel);
        using Button=void(__fastcall*)(void*,int,std::uint64_t,std::uint64_t);
        auto set=reinterpret_cast<Button>(native::game+pin::MessageButton.rva);
        if(p==Panel::WaitHost){
            using Visible=void(__fastcall*)(std::uintptr_t,bool);
            if(!HideWaitButton(reinterpret_cast<std::uintptr_t>(box),&native::WidgetWithin,
                reinterpret_cast<Visible>(native::game+pin::WidgetVisible.rva)))++shared.menuFaults;
        }else set(box,0,0,menu::Sid("MENU_CANCEL"));
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline std::uint64_t firstCodeAt{};
struct Hosting {
    setup::Invite invite;
    Failure warning{};
    internet::Snapshot mapping;
    bool pending{},fallback{};
    unsigned base{};
    std::string code;
};
// False while there is nothing to show. A missing adapter ends the attempt.
inline bool ReadHosting(std::uint64_t ticket,std::uint64_t now,Hosting& h){
    const auto result=setup::gateway.load();
    auto& [invite,warning,mapping,pending,fallback,base,code]=h;
    {
        std::lock_guard guard(shared.mutex);
        auto& s=shared.preRun;
        if(!s.Active()||s.ticket!=ticket||shared.flow.State()!=Stage::Hosting)return false;
        const auto& svc=direct::service;
        const bool current=result&&result->ticket==s.ticket;
        if(current&&!result->address){shared.Fail(Failure::NoAdapter);return false;}
        const bool failed=setup::gatewayFailed.load();
        if(s.code==setup::Code{}||(!current&&!failed))return false;
        const bool currentDirect=s.directStarted&&svc.guestTicket==s.ticket;
        fallback=currentDirect&&svc.lobby.MenuUnavailable();
        const auto observed=currentDirect?svc.path.advertised:setup::Endpoint{};
        warning=s.Warning();
        base=s.base;
        if(current)mapping=result->mapping;
        // Show usable routes immediately. Only spend the automatic copy once
        // the router has replied (including timeout) and STUN has had its turn.
        const bool routerPending=!failed&&mapping.state==internet::State::Waiting;
        const bool stunPending=setup::internetAllowed&&(!currentDirect||svc.InitialCheckPending(s.discoveryAt,now));
        pending=routerPending||stunPending;
        invite=setup::Advertise(current?result->address:0,s.base,mapping,s.code,observed,s.tag);
        if(!invite.First().port){
            if(!pending)shared.Fail(current?Failure::NoAdapter:Failure::Unavailable);
            return false;
        }
        shared.setupHistory.Current().Ports(invite);
    }
    code=invite.Text();
    if(code.empty()){
        std::lock_guard guard(shared.mutex);shared.Apply(shared.flow.Fail(ticket,Failure::NoAdapter));return false;
    }
    return true;
}
inline void RefreshHosting(native_address::Prompt& prompt,std::uintptr_t field){
    const auto now=GetTickCount64();
    if(now<nextDialogRefresh)return;
    nextDialogRefresh=now+200;
    Hosting hosting;
    if(!ReadHosting(dialogTicket,now,hosting))return;
    const auto& [invite,warning,mapping,pending,fallback,base,code]=hosting;
    prompt.hostChecking=pending;
    const bool copy=directCopy.Ready(pending);
    if(code!=displayedCode||copy){
        if(!native_address::SetText(native_address::Member(field,0x880),code.c_str()))return;
        if(displayedCode.empty()||copy)firstCodeAt=now;
        displayedCode=code;
        // Both full and partial Ctrl+C consume the same one-shot request.
        // directCopy lives on the UI thread for the lifetime of the menu.
        prompt.shortcuts.pendingCopy=&directCopy.requested;
        native_address::Clipboard clipboard{native_address::GameWindow()};
        clipboard.unchangedSince=prompt.hostClipboardSequence;
        const bool copied=copy&&directCopy.Show(code,clipboard);
        prompt.copyCode.emplace(code,copied);
        prompt.copyCode->Shown([&](address_editor::Cursor c){native_address::NativeField{field}.Select(c);});
        join_observation::Context(dialogTicket,invite.tag);
        join_observation::Note(join_observation::Menu,copied?"copied":"displayed",0,0,unsigned(code.size()));
        join_observation::Endpoints(invite);
        join_observation::Context(0);
    }
    std::string body=prompt.copyCode->DisplayOnly()?"Code copied. Send it privately.":"Select COPY CODE or press Ctrl+C.";
    if(!invite.outside.port&&!invite.observed.port)body=prompt.copyCode->DisplayOnly()?
        "Local code copied. Use it on this network only.":"Local code only. Select COPY CODE or press Ctrl+C.";
    const bool quiet=now>=firstCodeAt+setup::NoContactMs;
    if(pending){
        body=invite.inside.port?"LAN is ready. Checking internet routes...":"Checking internet routes...";
        if(directCopy.requested)body+="<br>Wait for automatic copy or copy the code shown now.";
        else if(prompt.copyCode->DisplayOnly())body+="<br>Current code copied.";
    }else if(fallback){
        body+="<br>Invite service unavailable. Listening for direct connections.";
        if(quiet)body+="<br>No partner connected. Check the network and UDP ports.";
    }else body+="<br>"+setup::HostAdvice(mapping,invite,base,quiet);
    if(invite.inside.port)body+="<br>Local address "+setup::Display(invite.inside);
    if(warning!=Failure::None)body+="<br>"+std::string(FailureText(warning));
    else if(!quiet&&!fallback&&invite.outside.port&&mapping.CheckedPair())body+="<br>Waiting for a partner...";
    if(body!=directMessage){
        directMessage=body;body=address_editor::DirectBody(body);
        copyMessage.store(std::make_shared<const std::string>(body));
        native_address::SetText(native_address::Member(reinterpret_cast<std::uintptr_t>(prompt.page),0x950),body.c_str());
    }
}
