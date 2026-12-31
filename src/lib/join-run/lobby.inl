// Included in native_join::ui, after setup_menu.inl. JoinFlow=3 only.
// One page holds the whole setup. The run settings and the character selector are
// stock pages on top of it, and closing them returns here. All of this runs on the
// menu thread. Stock calls are made outside Shared::mutex.
struct LobbyUi {
    std::uint64_t ticket{},asked{},nextText{},nextCode{},codeAt{};
    native_address::Weak page;
    SetupStack above; // Pages opened from the lobby. setupStack holds the lobby itself.
    enum class Want {None,Select,Start} want=Want::None;
    bool selecting{},starting{},confirm{},back{},focused{},pending{true},copied{};
    unsigned atPage{},atRoot{};
    const char* notice{};
    std::string code,advice;
    std::array<std::string,menu::LobbyTexts> text;
    std::array<std::array<const char*,2>,2> picture{};
    bool Busy()const{return selecting||starting||back||want!=Want::None;}
    void Begin(std::uint64_t attempt){*this={};ticket=attempt;}
    void Closed(){above={};selecting=starting=confirm=back=false;atPage=0;}
};
inline LobbyUi lobbyUi;
inline bool LobbyCurrent(){ // Under Shared::mutex.
    return setup::lobby&&lobbyUi.ticket&&lobbyUi.ticket==shared.flow.Attempt()&&shared.preRun.ticket==lobbyUi.ticket;
}
inline SetupStack& TrackedStack(){return setup::lobby&&lobbyUi.page.Get()?lobbyUi.above:setupStack;}
// Close the pages above the host's lobby, keep the lobby. A guest only gets run pages
// after it left the lobby, so declining one of those ends its join.
inline bool LobbyBack(const char* notice){ // Under Shared::mutex.
    if(!LobbyCurrent()||shared.preRun.guest||shared.preRun.link.started)return false;
    lobbyUi.back=true;lobbyUi.confirm=false;if(notice)lobbyUi.notice=notice;
    return true;
}
// The run settings are done and stock wants the character page. The lobby already has the answer.
inline bool LobbySkipsSelector(){
    std::lock_guard guard(shared.mutex);
    if(!LobbyCurrent()||shared.preRun.guest||!lobbyUi.starting||lobbyUi.back||shared.preRun.link.started||
       shared.flow.State()!=Stage::HostSetup)return false;
    lobbyUi.confirm=true;return true;
}
inline bool LobbyUnwind(StackGetter current,PopAddress pop){
    // A closed page can outlive its place on the stack. The root on top means nothing is left above it.
    const auto root=rootLife.Get();
    return (root&&Foreground(current()).page==root)||lobbyUi.above.Unwind(lobbyUi.page.Get(),current,pop);
}
inline void LobbyEnded(){lobbyUi={};}
inline bool WidgetOff(std::uintptr_t widget,bool off) {
    std::uint8_t state{};
    if(!widget||!native::Read(widget+0x22d,state))return false;
    if(((state&0x20)!=0)==off)return true;
    __try {
        // Only the stock focusable widgets own this setter. It greys the button and refuses its press.
        const auto table=*reinterpret_cast<const std::uintptr_t*>(widget);
        const auto set=*reinterpret_cast<const std::uintptr_t*>(table+0x3d0);
        if(set!=native::game+pin::WidgetDisable.rva)return false;
        reinterpret_cast<void(__fastcall*)(std::uintptr_t,bool)>(set)(widget,off);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline void LobbyPress(unsigned button);
// A press goes from the button up through its own page and no further. The run menu is
// beside that page, not above it, so the lobby page needs a handler of its own.
inline void __fastcall LobbyEvent(void* page,const void* message) {
    std::uint64_t id{};
    if(!native::Read(reinterpret_cast<std::uintptr_t>(message),id))return;
    ++shared.lobbyEvents;
    const int button=menu::LobbyButton(id);
    if(button<0||reinterpret_cast<std::uintptr_t>(page)!=lobbyUi.page.Get())return;
    ++shared.lobbyPresses[static_cast<unsigned>(button)];
    LobbyPress(static_cast<unsigned>(button));
}
inline bool PushLobby(void* stack) {
    __try {
        reinterpret_cast<void(__fastcall*)(void*,const char*,int,void(__fastcall*)(void*,const void*))>
            (native::game+pin::PushPage.rva)(stack,menu::LobbyPageName,1,&LobbyEvent);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline void ShowWidget(std::uintptr_t widget,bool show) {
    __try {reinterpret_cast<void(__fastcall*)(std::uintptr_t,bool)>(native::game+pin::WidgetVisible.rva)(widget,show);}
    __except(EXCEPTION_EXECUTE_HANDLER){}
}
inline bool SetPicture(std::uintptr_t widget,const char* path) {
    if(!widget)return false;
    __try {
        // Only the stock image widget owns this setter. It loads the picture by itself and ignores a repeat.
        const auto source=widget+0x4c0;
        const auto set=*reinterpret_cast<const std::uintptr_t*>(*reinterpret_cast<const std::uintptr_t*>(source)+8);
        if(set!=native::game+pin::ImagePath.rva)return false;
        reinterpret_cast<void(__fastcall*)(std::uintptr_t,const char*)>(set)(source,path);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline std::uintptr_t SelectionList(){
    __try{return reinterpret_cast<std::uintptr_t(__fastcall*)()>(native::game+pin::SelectionList.rva)();}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
// Pictures found so far. The card compares addresses, so a path keeps its own.
struct SkinPictures {
    struct Entry {std::uint32_t character;std::uint64_t look;std::string path;std::uint64_t next;};
    std::list<Entry> entries;
    template<class Find> const char* Get(const setup::Seat& s,std::uint64_t now,Find find){
        if(!s.Chosen()||!s.look||setup::KnownLook(s.look))return nullptr;
        auto at=std::find_if(entries.begin(),entries.end(),[&](const Entry& e){return e.character==s.character&&e.look==s.look;});
        if(at==entries.end()){
            if(entries.size()>=64)return nullptr;
            at=entries.insert(entries.end(),{s.character,s.look,{},0});
        }
        if(at->path.empty()&&now>=at->next){at->next=now+1000;at->path=find(s.character,s.look);}
        return at->path.empty()?nullptr:at->path.c_str();
    }
};
inline SkinPictures skinPictures; // Game menu thread only.
inline std::string FindSkinPicture(std::uint32_t character,std::uint64_t look){
    return setup::LivePicture(SelectionList(),character,look,[](std::uintptr_t at,auto& value){return native::Read(at,value);});
}
struct LobbyOps {
    StackGetter stack=&Stack;
    const char* (*blocker)(void*)=&MenuBlocker;
    bool (*push)(void*)=&PushLobby;
    PopAddress pop{};
    std::uintptr_t (*find)(std::uintptr_t,const char*)=&native::WidgetFind;
    bool (*text)(std::uintptr_t,const char*)=&native_address::SetText;
    bool (*off)(std::uintptr_t,bool)=&WidgetOff;
    void (*show)(std::uintptr_t,bool)=&ShowWidget;
    bool (*focus)(std::uintptr_t)=&native::TakeFocus;
    bool (*picture)(std::uintptr_t,const char*)=&SetPicture;
    std::string (*skin)(std::uint32_t,std::uint64_t)=&FindSkinPicture;
};
inline const char* LobbyLabel(std::uint64_t id){
    for(unsigned i=0;i<menu::LobbyLabels.size();++i)if(id==menu::Sid(menu::LobbyLabels[i])){
        std::lock_guard guard(shared.mutex);
        setup::LobbyInput in;in.guest=shared.preRun.guest;in.mine=shared.preRun.seat;
        return setup::DescribeLobby(in).label[i];
    }
    return nullptr;
}
inline void LobbyCode(std::uint64_t now){
    if(now<lobbyUi.nextCode)return;
    lobbyUi.nextCode=now+200;
    Hosting h;
    if(!ReadHosting(lobbyUi.ticket,now,h))return;
    if(h.code!=lobbyUi.code){lobbyUi.code=h.code;lobbyUi.copied=false;lobbyUi.codeAt=now;}
    lobbyUi.pending=h.pending;
    const bool quiet=now>=lobbyUi.codeAt+setup::NoContactMs;
    lobbyUi.advice=h.pending?"Checking internet routes...":
        h.fallback?"Invite service unavailable. Listening for direct connections.":setup::HostAdvice(h.mapping,h.invite,h.base,quiet);
    if(h.warning!=Failure::None)lobbyUi.advice+="<br>"+std::string(FailureText(h.warning));
}
inline void DrawLobby(const LobbyOps& ops,std::uintptr_t page,std::uint64_t now){
    if(now<lobbyUi.nextText)return;
    lobbyUi.nextText=now+100;
    setup::LobbyInput in;
    {
        std::lock_guard guard(shared.mutex);
        if(!LobbyCurrent())return;
        const auto& s=shared.preRun;
        in.guest=s.guest;in.joined=s.link.verified;in.mine=s.seat;in.theirs=s.link.theirs;
    }
    in.busy=lobbyUi.Busy();in.codeReady=!lobbyUi.pending&&!lobbyUi.code.empty();in.copied=lobbyUi.copied;
    in.advice=lobbyUi.advice;in.notice=lobbyUi.notice;
    in.myPicture=skinPictures.Get(in.mine,now,ops.skin);in.theirPicture=skinPictures.Get(in.theirs,now,ops.skin);
    const auto view=setup::DescribeLobby(in);
    for(unsigned i=0;i<menu::LobbyTexts;++i)if(view.text[i]!=lobbyUi.text[i]){
        if(ops.text(ops.find(page,menu::LobbyTextNames[i]),view.text[i].c_str()))lobbyUi.text[i]=view.text[i];
        else ++shared.progressLabelFailures;
    }
    for(unsigned card=0;card<2;++card)for(unsigned i=0;i<2;++i){
        if(const auto mark=ops.find(page,menu::LobbyReady[card][i]))ops.show(mark,view.ready[card]);
        const auto path=view.picture[card][i];
        if(path==lobbyUi.picture[card][i])continue;
        if(ops.picture(ops.find(page,menu::LobbyPictures[card][i]),path))lobbyUi.picture[card][i]=path;
        else ++shared.progressLabelFailures;
    }
    for(unsigned i=0;i<menu::LobbyButtons.size();++i){
        const auto button=ops.find(page,menu::LobbyButtons[i]);
        if(!button)continue;
        const auto label=ops.find(button,"label0");
        std::array<char,65> current{};
        // Stock can write its own label again after a language or state change.
        if(label&&(!native_address::ReadWidgetText(label,current)||std::strcmp(current.data(),view.label[i])))ops.text(label,view.label[i]);
        // Unselected buttons are grey too, so one that cannot be used also has the lock.
        if(const auto lock=ops.find(button,"lock"))ops.show(lock,!view.usable[i]);
        ops.show(button,view.shown[i]);
        ops.off(button,!view.usable[i]);
    }
}
inline void LobbyFrameWith(Scene scene,const LobbyOps& ops){
    if(!setup::lobby)return;
    const auto now=GetTickCount64();
    std::uint64_t ticket{};void* root{};bool guest{},peerGone{};Stage stage{};
    {
        std::lock_guard guard(shared.mutex);
        if(shared.InSetupRun()||shared.unwindSetup)return; // Loading, or SetupFrame is closing the pages.
        if(!shared.Choosing()||!LobbyCurrent()){if(lobbyUi.ticket)lobbyUi={};return;}
        ticket=lobbyUi.ticket;root=shared.rogue;guest=shared.preRun.guest;stage=shared.flow.State();
        peerGone=!guest&&lobbyUi.starting&&!shared.preRun.link.theirs.ready;
    }
    if(scene!=Scene::Menu||modal.page)return;
    if(guest&&stage!=Stage::Selecting&&stage!=Stage::WaitingHost)return; // The ordinary flow owns the pages now.
    const auto fail=[&](Failure why){std::lock_guard guard(shared.mutex);if(shared.flow.Attempt()==ticket)shared.Fail(why);};
    if(!guest&&stage==Stage::Hosting)LobbyCode(now);
    if(!lobbyUi.asked){
        if(ops.blocker(root))return;
        {
            std::lock_guard guard(shared.mutex);
            if(!LobbyCurrent())return;
            (guest?shared.preRun.guestPage:shared.preRun.hostPage)=true;
            lobbyUi.asked=now;setupStack.Request(ticket);
        }
        if(!ops.push(ops.stack()))fail(Failure::MenuTransition);
        return;
    }
    const auto top=CurrentSetupPage(ops.stack).page;
    const auto base=rootLife.Get();
    if(!lobbyUi.page.slot){
        setupStack.Observe(top,base);
        std::uint64_t name{};
        if(top&&top!=base&&native::Read(top+0x128,name)&&name==menu::Sid(menu::LobbyPageName)&&setupStack.Known(top,name)&&
           ops.find(top,menu::LobbyButtons[0]))lobbyUi.page=native_address::Weak::Capture(top);
        else if(now>=lobbyUi.asked+5000)fail(Failure::MenuTransition);
        return;
    }
    const auto page=lobbyUi.page.Get();
    if(!page||top==base){
        // Back closes the lobby. Its popped message normally cancels first.
        if(!page||++lobbyUi.atRoot>=3){std::lock_guard guard(shared.mutex);if(LobbyCurrent())shared.Cancel();}
        return;
    }
    if(top)lobbyUi.atRoot=0;
    if(top==page)++lobbyUi.atPage;
    else {if(top)lobbyUi.atPage=0;lobbyUi.above.Observe(top,page);}
    if(peerGone&&!lobbyUi.back){
        std::lock_guard guard(shared.mutex);
        LobbyBack("Your partner is no longer ready.");
    }
    if(lobbyUi.back){
        if(lobbyUi.above.pending&&now<lobbyUi.above.requestedAt+5000&&top==page){} // It has not appeared yet.
        else if(lobbyUi.above.Unwind(page,ops.stack,ops.pop))lobbyUi.Closed();
    }else if(lobbyUi.selecting||lobbyUi.starting){
        const bool late=lobbyUi.above.pending&&now>=lobbyUi.above.requestedAt+5000;
        if(lobbyUi.atPage>=3&&!lobbyUi.confirm&&(late||(lobbyUi.above.leftRoot&&!lobbyUi.above.pending)))lobbyUi.Closed();
    }
    {
        std::lock_guard guard(shared.mutex);
        if(!LobbyCurrent())return;
        auto seat=shared.preRun.seat;seat.starting=!guest&&lobbyUi.starting;
        shared.preRun.SetSeat(seat);
    }
    if(lobbyUi.confirm&&!lobbyUi.back&&!ops.blocker(root)){
        std::array<std::uint8_t,28> selection{};
        {
            std::lock_guard guard(shared.mutex);
            if(!LobbyCurrent()||!shared.selectionValid||shared.flow.State()!=Stage::HostSetup)return;
            selection=shared.selection;
            shared.preRun.link.Choose(shared.selectedCharacter,shared.selectedLook);
        }
        lobbyUi.confirm=false;
        // As if the selector had just been answered. Stock then opens its summary.
        alignas(16) std::array<std::uint8_t,0x130> message{};
        std::memcpy(message.data(),&CharacterChosen,8);
        if(native::Write(native::game+0x4162cec,selection))originalMessage(root,message.data());
        else fail(Failure::NativeRefused);
        return;
    }
    if(top!=page){if(top)DrawLobby(ops,page,now);return;}
    DrawLobby(ops,page,now);
    if(!lobbyUi.focused&&lobbyUi.atPage>=3){
        // Start on SELECT CHARACTER: the first button cannot be used yet.
        lobbyUi.focused=true;ops.focus(ops.find(page,menu::LobbyButtons[1]));
    }
    if(lobbyUi.want==LobbyUi::Want::None||lobbyUi.back)return;
    const auto want=std::exchange(lobbyUi.want,LobbyUi::Want::None);
    lobbyUi.Closed();lobbyUi.notice=nullptr;
    if(want==LobbyUi::Want::Select){
        lobbyUi.selecting=true;lobbyUi.above.Request(ticket);
        if(native::Write(native::game+0x4144614,std::uint32_t{0}))pageFunction(5);
        else fail(Failure::NativeRefused);
        return;
    }
    {
        std::lock_guard guard(shared.mutex);
        const auto& s=shared.preRun;
        if(!LobbyCurrent()||shared.flow.State()!=Stage::HostSetup||!shared.selectionValid||!s.seat.Chosen()||!s.link.verified||
           !s.link.theirs.ready)return;
        auto seat=s.seat;seat.starting=true;shared.preRun.SetSeat(seat);
        shared.setupHistory.Current().pageRequest=now;
        lobbyUi.starting=true;lobbyUi.above.Request(ticket);
    }
    startHostPage(1);
}
inline void LobbyFrame(Scene scene){
    LobbyOps ops;ops.pop=reinterpret_cast<PopAddress>(native::game+pin::PopPage.rva);
    LobbyFrameWith(scene,ops);
}
inline void LobbyPress(unsigned button){
    if(!lobbyUi.page.Get()||modal.page)return;
    bool copy{};
    {
        std::lock_guard guard(shared.mutex);
        if(!LobbyCurrent()||shared.InSetupRun()||shared.unwindSetup)return;
        auto& s=shared.preRun;
        const bool leaving=s.guest&&(s.link.theirs.starting||s.link.theirs.launched);
        if(button==(s.guest?2u:3u)){shared.Cancel();return;}
        if(button==2&&!s.guest)copy=shared.flow.State()==Stage::Hosting&&!lobbyUi.pending&&!lobbyUi.code.empty();
        if(button<2){
            if(lobbyUi.Busy()||leaving||(s.guest&&shared.flow.State()!=Stage::Selecting))return;
            if(button==1)lobbyUi.want=LobbyUi::Want::Select;
            else if(!s.seat.Chosen())return;
            else if(s.guest){auto seat=s.seat;seat.ready=!seat.ready;s.SetSeat(seat);lobbyUi.nextText=0;}
            else if(s.link.verified&&s.link.theirs.ready)lobbyUi.want=LobbyUi::Want::Start;
        }
    }
    if(!copy)return;
    lobbyUi.copied=native_address::Clipboard{native_address::GameWindow()}.Copy(lobbyUi.code);
    lobbyUi.nextText=0;
}
// The selector answered. Keep the choice and close it. A Back before it wins.
inline void LobbyChose(){ // Under Shared::mutex.
    if(!lobbyUi.selecting||lobbyUi.back)return;
    // After the host's game started loading, this guest's last choice already counts.
    if(shared.preRun.guest&&shared.flow.State()!=Stage::Selecting)return;
    if(!CaptureSelection()){shared.Fail(Failure::NativeRefused);return;}
    auto seat=shared.preRun.seat;
    seat.character=shared.selectedCharacter;seat.look=shared.selectedLook;
    if(!shared.preRun.guest)seat.ready=true;
    shared.preRun.SetSeat(seat);
    lobbyUi.back=true;
}
