// Included in native_join::ui. The host box uses the existing copy field.
// Other setup boxes carry no editable fields and own their Cancel action.
enum class Panel {None,TryingPublic,TryingLocal,ConnectedPublic,ConnectedLocal,WaitHost,WaitGuest,WaitArrival};
inline Panel setupPanel{};
inline std::uint64_t panelTicket{};
inline constexpr auto SetupBody=menu::Sid("NATIVE_COOP_SETUP_BODY");
inline bool ChoicePanel(Panel p){
    return p==Panel::ConnectedPublic||p==Panel::ConnectedLocal;
}
inline const char* PanelText(Panel p){
    switch(p){
    case Panel::TryingPublic:return "Trying the public address...";
    case Panel::TryingLocal:return "Trying the local address...";
    case Panel::ConnectedPublic:return "Connected through the public address.<br>Choose your character.";
    case Panel::ConnectedLocal:return "Connected through the local address.<br>Choose your character.";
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
    std::lock_guard guard(shared.mutex);
    auto& s=shared.preRun;
    if(s.Active()&&panelTicket==s.ticket){
        if(ChoicePanel(setupPanel)&&id==menu::Sid("messageBoxOk")){
            s.proceed=true;
        }else shared.Cancel();
    }
    modal.closing=true;modal.closeAt=GetTickCount64();
}
inline bool OpenSetupPanel(Panel p,std::uint64_t ticket){
    __try{
        auto* stack=Stack();if(!stack)return false;
        setupPanel=p;panelTicket=ticket;
        const bool choice=ChoicePanel(p);
        auto* box=reinterpret_cast<Box>(native::game+pin::MessageBox.rva)(stack,
            choice?native_address::PageName:"menu/message-box-ok",SetupBody,SetupBody,&SetupResponse,2);
        if(!box)return false;
        modal={stack,box,false,shared.frames.load(),0};shared.modalOpen=true;
        reinterpret_cast<void(__fastcall*)(void*,std::uint64_t)>(native::game+pin::MessageTitle.rva)(
            box,p==Panel::WaitGuest||p==Panel::WaitArrival?menu::CopyLabel:menu::JoinLabel);
        using Button=void(__fastcall*)(void*,int,std::uint64_t,std::uint64_t);
        auto set=reinterpret_cast<Button>(native::game+pin::MessageButton.rva);
        set(box,0,0,menu::Sid(choice?"MENU_OK":"MENU_CANCEL"));
        if(choice)set(box,1,0,menu::Sid("MENU_CANCEL"));
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline void CloseSetupPanel(){
    if(!modal.page||modal.closing||setupPanel==Panel::None)return;
    __try{
        modal.closing=true;modal.closeAt=GetTickCount64();
        reinterpret_cast<void(__fastcall*)(void*,std::uint64_t)>(native::game+pin::PopPage.rva)(
            modal.stack,menu::Sid(ChoicePanel(setupPanel)?native_address::PageName:"menu/message-box-ok"));
    }__except(EXCEPTION_EXECUTE_HANDLER){modal.closing=false;++shared.menuFaults;}
}
inline void RefreshHosting(native_address::Prompt& prompt,std::uintptr_t field){
    const auto now=GetTickCount64();
    if(now<nextDialogRefresh)return;
    nextDialogRefresh=now+200;
    const auto result=setup::gateway.load();
    setup::Code secret{};Failure warning{};std::uint16_t base{};
    {
        std::lock_guard guard(shared.mutex);
        auto& s=shared.preRun;
        if(!s.Active()||s.ticket!=dialogTicket||shared.flow.State()!=Stage::Hosting)return;
        if(setup::gatewayFailed||(result&&result->ticket==s.ticket&&!result->address)){
            shared.Fail(Failure::NoAdapter);return;
        }
        secret=s.code;base=s.base;warning=s.Warning();
        if(result&&result->ticket==dialogTicket)
            shared.setupHistory.Current().Ports(setup::Advertise(result->address,base,result->mapping,secret));
    }
    if(!result||result->ticket!=dialogTicket||secret==setup::Code{})return;
    const auto invite=setup::Advertise(result->address,base,result->mapping,secret);
    const auto code=invite.Text();
    if(code.empty()){
        std::lock_guard guard(shared.mutex);shared.Apply(shared.flow.Fail(dialogTicket,Failure::NoAdapter));return;
    }
    if(code!=displayedCode||directCopy.requested){
        if(!native_address::SetText(native_address::Member(field,0x880),code.c_str()))return;
        displayedCode=code;
        const bool copied=directCopy.Show(code,native_address::Clipboard{native_address::GameWindow()});
        prompt.copyCode.emplace(code,copied);
    }
    std::string body=prompt.copyCode->DisplayOnly()?"Code copied. Send it privately.":"Select COPY CODE or press Ctrl+C.";
    if(!invite.outside.port)body+="<br>UPnP failed. Only the local address works.";
    else if(result->mapping.state==internet::State::Ready)body+="<br>UPnP opened both UDP ports.";
    else body+="<br>Using the adapter's public address.";
    if(invite.inside.port)body+="<br>Local address "+setup::Display(invite.inside);
    if(warning!=Failure::None)body+="<br>"+std::string(FailureText(warning));
    body+="<br>Waiting for a partner...";
    if(body!=directMessage){
        directMessage=body;body=address_editor::DirectBody(body);
        copyMessage.store(std::make_shared<const std::string>(body));
        native_address::SetText(native_address::Member(reinterpret_cast<std::uintptr_t>(prompt.page),0x950),body.c_str());
    }
}
