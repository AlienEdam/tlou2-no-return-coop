inline struct SetupStack& TrackedStack();
inline bool LobbyUnwind(void* (*)(),PopAddress);
inline void LobbyEnded();
// Included in native_join::ui. Stock calls run on the UI thread outside
// Shared::mutex. The worker can withdraw an attempt while a dialog settles.
inline Page startHostPage{};
// TopPage/NextPage enumerate child widgets, including non-pages. Stock's
// foreground query selects the page that owns the stack, skipping closing pages.
inline StackPage setupForeground{};
using StackGetter=void*(*)();
struct SetupPage {std::uintptr_t page{};const char* blocked{};};
inline SetupPage Foreground(void* stack){
    __try{
        if(!stack)return {0,"missing_stack"};
        int pending{};
        if(!native::Read(reinterpret_cast<std::uintptr_t>(stack)+0x1640,pending))return {0,"unreadable_stack"};
        if(pending)return {0,"stack_changing"};
        if(!setupForeground)return {0,"missing_foreground_reader"};
        auto* page=setupForeground(stack);
        return {reinterpret_cast<std::uintptr_t>(page),page?nullptr:"no_foreground_page"};
    }__except(EXCEPTION_EXECUTE_HANDLER){return {0,"foreground_fault"};}
}
inline SetupPage CurrentSetupPage(StackGetter current){
    __try{
        auto* stack=current();
        if(modal.page&&modal.stack!=stack)return {0,"different_stack"};
        return Foreground(stack);
    }__except(EXCEPTION_EXECUTE_HANDLER){return {0,"stack_fault"};}
}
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
    bool Unwind(std::uintptr_t root,StackGetter current,PopAddress pop){
        if(!root)return true;
        auto* stack=current();const auto top=Foreground(stack).page;
        if(!top)return false;
        if(top==root)return true;
        Observe(top,root);
        std::uint64_t name{};
        if(!native::Read(top+0x128,name)||!Known(top,name))return false;
        if(GetTickCount64()<lastPop+250)return false;
        lastPop=GetTickCount64();
        pop(stack,name);
        return false;
    }
};
inline SetupStack setupStack;
inline void TrackSetupPage(){
    if(!setup::enabled)return;
    std::lock_guard guard(shared.mutex);
    if(shared.Choosing())TrackedStack().Request(shared.flow.Attempt());
}
inline const char* PopSetupDialog(bool host,StackGetter current,PopAddress pop){
    auto& prompt=native_address::prompt;
    // A complete walk can already show stock removal while the new-box
    // grace frame still prevents us from opening the next page.
    if(modal.setupPopSent||modal.absentDuringGrace)return nullptr;
    if(modal.closing)return "modal_closing";
    if(host){
        if(prompt.page!=modal.page)return "different_prompt";
        if(prompt.attempt.ticket!=dialogTicket)return "prompt_ticket";
        if(prompt.closing)return "prompt_closing";
    }
    const auto top=CurrentSetupPage(current);
    if(top.blocked)return top.blocked;
    if(top.page!=reinterpret_cast<std::uintptr_t>(modal.page))return "covered_dialog";
    if((host?prompt.pageLife:panelLife).Get()!=top.page)return host?"page_lifetime":"panel_lifetime";
    // Stock can call back synchronously during PopPage. This is not a user Cancel.
    modal.setupPopSent=true;modal.closing=true;modal.closeAt=GetTickCount64();
    if(host)prompt.closing=true;
    __try{
        pop(modal.stack,menu::Sid(host?native_address::PageName:"menu/message-box-ok"));
        ++shared.modalPops;
    }__except(EXCEPTION_EXECUTE_HANDLER){
        // The call may have taken effect. Never submit it twice, but leave Back usable.
        modal.closing=false;if(host)prompt.closing=false;
        ++shared.menuFaults;return "pop_fault";
    }
    return nullptr;
}
inline void SetupFrameWith(Scene scene,const char* (*blocker)(void*),StackGetter current,
                           PopAddress pop,bool (*panel)(Panel,std::uint64_t)){
    if(!modal.page&&setupPanel!=Panel::None){
        setupPanel=Panel::None;panelTicket=0;
    }
    Panel wanted=Panel::None;
    std::uint64_t ticket{};void* root{};
    bool openHost{},confirm{},watch{},unwind{},ended{},expectHost{};
    {
        std::lock_guard guard(shared.mutex);
        auto& s=shared.preRun;
        const auto stage=shared.flow.State();
        ticket=shared.flow.Attempt();root=shared.rogue;
        if(shared.Choosing()){
            if(s.link.verified&&!s.link.promoted&&!s.link.started){
                expectHost=!setup::lobby&&!s.guest&&!s.hostPage;
                auto& row=shared.setupHistory.Current();
                const auto now=GetTickCount64();
                if(!row.menuFrames++){row.firstMenu=now;row.menuThread=GetCurrentThreadId();}
                row.lastMenu=now;row.pops=shared.modalPops.load()-row.initialPops;
                row.dialog=modal.page?modalGate:"none";
                const auto& prompt=native_address::prompt;
                if(setup::lobby)row.menu="lobby";
                else if(s.guest)row.menu=StageName(stage);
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
            else if(stage==Stage::CheckingHost){
                const auto& job=direct::service.lobby;
                wanted=job.ticket==ticket&&job.MenuUnavailable()?Panel::TryingFallback:
                    s.targets.invite.observed.port||s.targets.invite.MenuExchange()?Panel::TryingDirect:
                    s.targets.Outside()?Panel::TryingPublic:Panel::TryingLocal;
            }
            else if(setup::lobby){} // LobbyFrame opens and closes the pages and shows the waits.
            else if(stage==Stage::WaitingHost||(s.guest&&stage==Stage::AwaitingRules))wanted=Panel::WaitHost;
            else if(stage==Stage::HostSetup&&!s.link.started){
                openHost=!s.hostPage;
                if(s.confirmPending){
                    if(s.link.other.kind==setup::Kind::Ready)confirm=true;
                    else wanted=Panel::WaitGuest;
                }
            }
            watch=!setup::lobby&&(s.guestPage||s.hostPage)&&!shared.InSetupRun();
        }
        // The host waits without a box. Stock draws only its cursor and buttons
        // in the hideout, and Back there would end the pairing. BlockBoardStart
        // still holds the board until the guest arrives.
        if(scene==Scene::Hub&&shared.WaitingForArrival()&&(!shared.actorAllowed||s.blockedStart)&&
           s.guest&&shared.entryReturnSupported&&s.link.arrivalReturn&&
           // This guest started with the host. A box could stop the script that creates its run.
           (!shared.StartedEarly()||shared.local.boardKnown))wanted=Panel::WaitArrival;
        else s.blockedStart=false;
        unwind=shared.unwindSetup;ended=!s.Active();
        if(!ended&&s.ticket!=ticket){
            if(modal.page)shared.setupHistory.Current().CloseBlocked("session_ticket");
            return;
        }
    }
    if(modal.page){
        const char* reason{};
        if(ended)expectHost=false;
        if(expectHost&&!openHost)reason="host_stage";
        else if(expectHost&&directDialog!=DirectDialog::SetupHost)reason="host_dialog_kind";
        else if(setupPanel!=Panel::None){
            if(expectHost)reason="unexpected_panel";
            else if(wanted!=setupPanel)
                reason=!ended&&ticket!=panelTicket?"panel_ticket":PopSetupDialog(false,current,pop);
        }else if(directDialog==DirectDialog::SetupHost&&(ended||openHost))
            reason=!ended&&ticket!=dialogTicket?"dialog_ticket":PopSetupDialog(true,current,pop);
        if(reason){
            std::lock_guard guard(shared.mutex);
            if(shared.setupHistory.count&&shared.setupHistory.Current().ticket==ticket)
                shared.setupHistory.Current().CloseBlocked(reason);
        }
        return;
    }
    if(unwind){
        if(scene!=Scene::Menu||((!setup::lobby||LobbyUnwind(current,pop))&&setupStack.Unwind(rootLife.Get(),current,pop))){
            std::lock_guard guard(shared.mutex);
            shared.unwindSetup=false;setupStack={};LobbyEnded();
            focusReturn.Request(root,ticket,shared.frames);
        }
        return;
    }
    if(wanted==Panel::WaitArrival){panel(wanted,ticket);return;}
    if(scene!=Scene::Menu)return;
    if(watch&&setupStack.ticket==ticket){
        const auto back=setupStack.Observe(CurrentSetupPage(current).page,rootLife.Get());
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
    SetupFrameWith(scene,&MenuBlocker,&Stack,reinterpret_cast<PopAddress>(native::game+pin::PopPage.rva),&OpenSetupPanel);
}
