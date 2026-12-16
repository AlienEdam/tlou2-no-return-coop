// SPDX-License-Identifier: GPL-3.0-only
// Included inside standalone. The join UI owns the stack, localization,
// native OK/Back dispatch and modal retirement for both controller and mouse.
namespace reports {
inline constexpr auto BodyId=nj::menu::Sid("NR_REPORT_BODY"),TitleId=nj::menu::Sid("NR_REPORT_TITLE"),
    AcceptId=nj::menu::Sid("NR_REPORT_ACCEPT"),BackId=nj::menu::Sid("NR_REPORT_BACK");
inline nj::native_address::Weak pageLife;
inline Panel visible{};
inline bool armed{};
inline unsigned focusFrames{};
inline std::atomic<DWORD> menuThread{};
inline constexpr unsigned FocusLimit=5;
inline bool VerifyMenu(){
    if(!observing.load())return false;
    DWORD unset{};
    const auto thread=GetCurrentThreadId();
    if(!menuThread.compare_exchange_strong(unset,thread)&&unset!=thread)return false;
    __try {
        std::uint8_t active{};
        if(callbacksReady&&failed_board::returnSupported&&
           nj::native::Read(nj::native::game+0x4162d50,active)&&
           startup.Observe(true,nj::native::CurrentScene()==nj::Scene::Menu,active!=0,
                           failed_board::return_ui::MenuTaskState()))return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){}
    StopMenu();return false;
}
inline bool Focus(){
    const auto window=nj::native_address::GameWindow();
    if(!window||IsIconic(window))return false;
    return IsWindowVisible(window)&&GetAncestor(window,GA_ROOTOWNER)==window;
}
inline const char* Label(std::uint64_t id){
    if(id==TitleId)return "NO RETURN CO-OP";
    if(id==BodyId){
        thread_local std::shared_ptr<const std::string> keep;
        keep=prompts.text.load();return keep?keep->c_str():"";
    }
    if(id==AcceptId){
        switch(visible){
        case Panel::Question:return "Yes";
        case Panel::Folder:return "Open report folder";
        case Panel::GitHub:return "Report on GitHub";
        default:return "OK";
        }
    }
    if(id==BackId)return visible==Panel::Question?"No":visible==Panel::Folder?"Next":"Close";
    return nullptr;
}
inline bool Top(void* stack,void* box){
    __try {
        std::int32_t pending{};
        if(!stack||!box||!nj::native::Read(reinterpret_cast<std::uintptr_t>(stack)+0x1640,pending)||pending)return false;
        using One=void*(__fastcall*)(void*);
        auto* top=reinterpret_cast<One>(nj::native::game+nj::pin::TopPage.rva)(stack);
        return top&&reinterpret_cast<One>(nj::native::game+nj::pin::PageCast.rva)(top)==box;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool Dispatch(void* page,const void* message){
    auto& modal=nj::ui::modal;
    const auto box=reinterpret_cast<std::uintptr_t>(page);
    if(visible==Panel::None||!box||modal.page!=page||pageLife.Get()!=box)return false;
    std::uint64_t id{};
    if(!nj::native::Read(reinterpret_cast<std::uintptr_t>(message),id)||
       (id!=nj::menu::Sid("messageBoxOk")&&id!=nj::menu::Sid("messageBoxCancel"))||
       !nj::native_address::MessageFor(box,message))return false;
    const bool ok=id==nj::menu::Sid("messageBoxOk");
    const bool accepted=!modal.closing&&VerifyMenu()&&
        prompts.Pick(startup,visible,ok,Focus(),Top(modal.stack,page),armed);
    if(!accepted&&ok)return true;
    // Never consume Back. If this cannot be a deliberate choice, preserve
    // the pending notice/consent and let stock perform the normal pop.
    if(!accepted&&menuThread.load()==GetCurrentThreadId())StopMenu();
    modal.closing=true;
    return false;
}
inline void Withdraw(){
    auto& modal=nj::ui::modal;
    if(!modal.page||modal.closing||pageLife.Get()!=reinterpret_cast<std::uintptr_t>(modal.page)){
        visible=Panel::None;armed=false;return;
    }
    if(visible==Panel::None||!Top(modal.stack,modal.page))return;
    __try {
        modal.closing=true;
        reinterpret_cast<void(__fastcall*)(void*,std::uint64_t)>(nj::native::game+nj::pin::PopPage.rva)
            (modal.stack,nj::menu::Sid(nj::native_address::PageName));
    }__except(EXCEPTION_EXECUTE_HANDLER){}
}
inline void Present(Panel panel,bool solo){
    auto& modal=nj::ui::modal;
    __try {
        if(modal.page){
            if(visible==Panel::None||modal.closing||armed)return;
            if(++focusFrames>FocusLimit){StopMenu();Withdraw();return;}
            if(!Focus()||!Top(modal.stack,modal.page))return;
            const auto box=pageLife.Get();
            if(!box||box!=reinterpret_cast<std::uintptr_t>(modal.page))return;
            // The stock yes/no page owns both actions. Arm only after the
            // negative button has actually received the initial focus.
            const auto back=nj::native_address::Member(box,0x980+sizeof(nj::native_address::Weak));
            if(!back||!nj::native::WidgetWithin(back,box))return;
            nj::native::TakeFocus(back);
            armed=nj::native::WidgetWithin(nj::native::FocusedWidget(),back);
            return;
        }
        visible=Panel::None;armed=false;focusFrames=0;pageLife={};
        if(panel==Panel::None||!Prompts::CanShow(Focus(),nj::ui::stockBox.Get()!=0,
            nj::native_address::prompt.page!=nullptr,solo))return;
        auto* stack=nj::ui::Stack();
        std::int32_t pending{};
        if(!stack||!nj::native::Read(reinterpret_cast<std::uintptr_t>(stack)+0x1640,pending)||pending)return;
        visible=panel;
        auto* box=nj::ui::originalBox(stack,nj::native_address::PageName,BodyId,BodyId,&nj::ui::ModalCallback,2);
        if(!box){visible=Panel::None;return;}
        modal={};modal.stack=stack;modal.page=box;modal.created=nj::shared.frames.load();
        nj::shared.modalOpen=true;
        const auto ptr=reinterpret_cast<std::uintptr_t>(box);
        pageLife=nj::native_address::Weak::Capture(ptr);
        std::int32_t count{};
        if(pageLife.Get()!=ptr||!nj::native::Read(ptr+0x9c0,count)||count!=2){StopMenu();return;}
        reinterpret_cast<void(__fastcall*)(void*,std::uint64_t)>(nj::native::game+nj::pin::MessageTitle.rva)(box,TitleId);
        using Set=void(__fastcall*)(void*,int,std::uint64_t,std::uint64_t);
        const auto set=reinterpret_cast<Set>(nj::native::game+nj::pin::MessageButton.rva);
        set(box,0,0,AcceptId);set(box,1,0,BackId);
    }__except(EXCEPTION_EXECUTE_HANDLER){StopMenu();}
}
inline void NativeFrame(){
    if(!VerifyMenu()){Withdraw();return;}
    // The game thread owns both permission and asynchronous dispatch. No
    // queued worker can start a send between two scene observations.
    startup.Dispatch();
    const auto panel=prompts.panel.load();
    if(panel==Panel::None&&visible==Panel::None)return;
    bool solo{};
    {
        std::lock_guard lock(nj::shared.mutex);
        solo=nj::shared.flow.State()==nj::Stage::Solo&&!nj::shared.failurePending&&!nj::shared.selectPending;
    }
    Present(panel,solo);
}
}
