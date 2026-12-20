// Included in native_join::ui. Stock calls run on the UI thread outside
// Shared::mutex. The worker can withdraw an attempt while a dialog settles.
inline Page startHostPage{};
struct SetupStack {
    struct PageRef {native_address::Weak life;std::uint64_t name{};};
    std::array<PageRef,16> pages{};
    std::uint64_t ticket{},requestedAt{},lastPop{};
    unsigned count{},atRoot{};
    bool pending{},leftRoot{};
    void Request(std::uint64_t attempt){
        if(ticket!=attempt){*this={};ticket=attempt;}
        pending=true;requestedAt=GetTickCount64();
    }
    static std::uintptr_t Top(void* stack){
        __try{
            int changing{};
            if(!stack||!native::Read(reinterpret_cast<std::uintptr_t>(stack)+0x1640,changing)||changing)return 0;
            using One=void*(__fastcall*)(void*);
            auto* widget=reinterpret_cast<One>(native::game+pin::TopPage.rva)(stack);
            return widget?reinterpret_cast<std::uintptr_t>(reinterpret_cast<One>(native::game+pin::PageCast.rva)(widget)):0;
        }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
    }
    bool Known(std::uintptr_t top,std::uint64_t name)const{
        for(unsigned i=0;i<count;++i)if(pages[i].life.Get()==top&&pages[i].name==name)return true;
        return false;
    }
    // Remember only pages requested through the stock New Run or summary path.
    // Never pop a different dialog, a recycled widget or the user's root menu.
    bool Observe(std::uintptr_t top,std::uintptr_t root){
        if(!top||!root)return false;
        if(top==root){
            if(!leftRoot||pending||!native::WidgetWithin(native::FocusedWidget(),root))return false;
            return ++atRoot>=3;
        }
        atRoot=0;
        std::uint64_t name{};
        if(!native::Read(top+0x128,name)||!name)return false;
        if(pending&&Known(top,name)&&GetTickCount64()>=requestedAt+300)pending=false;
        if(pending&&!Known(top,name)){
            const auto weak=native_address::Weak::Capture(top);
            if(weak.Get()&&count<pages.size()){pages[count++]={weak,name};pending=false;leftRoot=true;}
        }
        return false;
    }
    bool Unwind(){
        const auto root=rootLife.Get();
        if(!root)return true;
        auto* stack=Stack();const auto top=Top(stack);
        if(!top)return false;
        if(top==root)return true;
        Observe(top,root);
        std::uint64_t name{};
        if(!native::Read(top+0x128,name)||!Known(top,name))return false;
        if(GetTickCount64()<lastPop+250)return false;
        lastPop=GetTickCount64();
        reinterpret_cast<void(__fastcall*)(void*,std::uint64_t)>(native::game+pin::PopPage.rva)(stack,name);
        return false;
    }
};
inline SetupStack setupStack;
inline void TrackSetupPage(){
    if(!setup::enabled)return;
    std::lock_guard guard(shared.mutex);
    if(shared.Choosing())setupStack.Request(shared.flow.Attempt());
}
inline std::uintptr_t CurrentSetupPage(){
    auto* stack=Stack();
    return modal.page&&modal.stack!=stack?0:SetupStack::Top(stack);
}
inline void PopSetupDialog(bool host,std::uintptr_t top,PopAddress pop){
    auto& prompt=native_address::prompt;
    if(!top||top!=reinterpret_cast<std::uintptr_t>(modal.page)||modal.closing||
       (host?prompt.pageLife:panelLife).Get()!=top)return;
    if(host&&(prompt.page!=modal.page||prompt.closing||prompt.attempt.ticket!=dialogTicket))return;
    // Stock can call back synchronously during PopPage. This is not a user Cancel.
    modal.closing=true;modal.closeAt=GetTickCount64();
    if(host)prompt.closing=true;
    __try{
        pop(modal.stack,menu::Sid(host||ChoicePanel(setupPanel)?native_address::PageName:"menu/message-box-ok"));
        ++shared.modalPops;
    }__except(EXCEPTION_EXECUTE_HANDLER){modal.closing=false;if(host)prompt.closing=false;++shared.menuFaults;}
}
inline void SetupFrameWith(Scene scene,const char* (*blocker)(void*),std::uintptr_t (*top)(),
                           PopAddress pop,bool (*panel)(Panel,std::uint64_t)){
    if(!modal.page&&setupPanel!=Panel::None){
        setupPanel=Panel::None;panelTicket=0;
    }
    Panel wanted=Panel::None;
    std::uint64_t ticket{};void* root{};
    bool openHost{},confirm{},watch{},unwind{},ended{};
    {
        std::lock_guard guard(shared.mutex);
        auto& s=shared.preRun;
        const auto stage=shared.flow.State();
        ticket=shared.flow.Attempt();root=shared.rogue;
        if(shared.Choosing()){
            if(s.link.verified&&!s.link.promoted&&!s.link.started){
                auto& row=shared.setupHistory.Current();
                const auto now=GetTickCount64();
                if(!row.menuFrames++){row.firstMenu=now;row.menuThread=GetCurrentThreadId();}
                row.lastMenu=now;row.pops=shared.modalPops.load()-row.initialPops;
                row.dialog=modal.page?modalGate:"none";
                const auto& prompt=native_address::prompt;
                if(s.guest)row.menu=StageName(stage);
                else if(s.hostPage){
                    if(setupStack.ticket==ticket&&setupStack.leftRoot&&!row.pageSeen)row.pageSeen=now;
                    row.menu=row.pageSeen?"child_observed":"awaiting_child";
                }else if(modal.page){
                    row.menu=prompt.page!=modal.page?"other_modal":
                        directDialog!=DirectDialog::SetupHost?"other_dialog":
                        dialogTicket!=ticket?"stale_dialog":!prompt.copyCode?"no_copy_field":
                        prompt.closing?(row.pops?"pop_pending":"closing_without_pop"):"host_dialog";
                }else row.menu=shared.unwindSetup?"unwinding":scene!=Scene::Menu?"outside_menu":"checking_root";
            }
            if(s.link.started&&scene==Scene::Hub)s.hostArrived=true;
            if(s.hostArrived&&scene==Scene::Menu)shared.Cancel();
            else if(scene!=Scene::Menu&&!shared.InSetupRun())shared.Cancel();
            else if(stage==Stage::CheckingHost)wanted=s.targets.Outside()?Panel::TryingPublic:Panel::TryingLocal;
            else if(stage==Stage::Selecting){
                if(!s.proceed)wanted=s.targets.Outside()?Panel::ConnectedPublic:Panel::ConnectedLocal;
            }else if(stage==Stage::WaitingHost||(s.guest&&stage==Stage::AwaitingRules))wanted=Panel::WaitHost;
            else if(stage==Stage::HostSetup&&!s.link.started){
                openHost=!s.hostPage;
                if(s.confirmPending){
                    if(s.link.other.kind==setup::Kind::Ready)confirm=true;
                    else wanted=Panel::WaitGuest;
                }
            }
            watch=(s.guestPage||s.hostPage)&&!shared.InSetupRun();
        }
        if(scene==Scene::Hub&&shared.WaitingForGuest()&&(!shared.actorAllowed||s.blockedStart))wanted=Panel::WaitArrival;
        else s.blockedStart=false;
        unwind=shared.unwindSetup;ended=!s.Active();
        if(!ended&&s.ticket!=ticket)return;
    }
    if(modal.page){
        if(setupPanel!=Panel::None){
            if(wanted!=setupPanel&&(ended||ticket==panelTicket))PopSetupDialog(false,top(),pop);
        }else if(directDialog==DirectDialog::SetupHost&&(ended||(openHost&&ticket==dialogTicket)))
            PopSetupDialog(true,top(),pop);
        return;
    }
    if(unwind){
        if(scene!=Scene::Menu||setupStack.Unwind()){
            std::lock_guard guard(shared.mutex);
            shared.unwindSetup=false;setupStack={};
            focusReturn.Request(root,ticket,shared.frames);
        }
        return;
    }
    if(wanted==Panel::WaitArrival){panel(wanted,ticket);return;}
    if(scene!=Scene::Menu)return;
    if(watch&&setupStack.ticket==ticket){
        const auto back=setupStack.Observe(top(),rootLife.Get());
        const bool timedOut=setupStack.pending&&GetTickCount64()>=setupStack.requestedAt+5000;
        if(back||timedOut){
            std::lock_guard guard(shared.mutex);
            if(shared.flow.Attempt()==ticket){
                if(back)shared.Cancel();
                else shared.Fail(Failure::MenuTransition);
            }
            return;
        }
    }
    if(wanted!=Panel::None){
        if(!panel(wanted,ticket)){
            std::lock_guard guard(shared.mutex);shared.Apply(shared.flow.Fail(ticket,Failure::PromptUnavailable));
        }
        return;
    }
    if(!(openHost||confirm))return;
    const char* reason=blocker(root);
    {
        std::lock_guard guard(shared.mutex);
        if(shared.flow.Attempt()!=ticket||shared.flow.State()!=Stage::HostSetup)return;
        auto& row=shared.setupHistory.Current();
        if(reason){row.menu=reason;return;}
        auto& s=shared.preRun;
        if(openHost){s.hostPage=true;row.pageRequest=GetTickCount64();row.menu="request_new_run";}
        if(confirm)s.confirmPending=false;
    }
    if(openHost){
        setupStack.Request(ticket);
        startHostPage(1);
    }else if(confirm){
        // As on the original guest path, replay the stock character confirmation
        // after its wait. The host still answers the real summary and overwrite.
        alignas(16) std::array<std::uint8_t,0x130> message{};
        std::memcpy(message.data(),&CharacterChosen,8);
        originalMessage(root,message.data());
    }
}
inline void SetupFrame(Scene scene){
    SetupFrameWith(scene,&MenuBlocker,&CurrentSetupPage,reinterpret_cast<PopAddress>(native::game+pin::PopPage.rva),&OpenSetupPanel);
}
