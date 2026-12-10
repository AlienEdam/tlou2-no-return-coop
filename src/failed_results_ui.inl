// Included in failed_board after Hud. Only the UI frame calls these readers.
namespace return_ui {
namespace pins=::standalone::retail::failed_results;
using Unary=Id(__fastcall*)(Id);
inline Id Object(const pin_match::Pin& pin,Id input){
    return reinterpret_cast<Unary>(mem::game+pin.rva)(input);
}
inline Id Script(Id name){
    const auto registry=reinterpret_cast<Id(__fastcall*)(unsigned,unsigned)>(mem::game+enemy_ping_stock::retail::Service)(19,0);
    if(!registry)return 0;
    auto proc=reinterpret_cast<Id(__fastcall*)(Id,Id)>(mem::game+pins::Named.rva)(registry,name);
    if(!proc)proc=reinterpret_cast<Id(__fastcall*)(Id,Id,bool)>(mem::game+pins::Alternate.rva)(registry,name,false);
    return Object(pins::AsScript,proc);
}
inline Id State(Id script){
    Id value{};
    return script&&mem::Read(script+0x38,value)?value:0;
}
inline bool Flag(Id script,Id variable){
    if(!script)return false;
    const auto read=reinterpret_cast<bool(__fastcall*)(Id,Id,bool*)>(mem::game+pins::ReadBool.rva);
    bool value{};
    if(read(script,variable,&value))return value;
    const auto parent=Object(pins::ParentScript,script);
    return parent&&read(parent,variable,&value)&&value;
}
inline bool Visible(Id widget){
    Id table{},query{};
    return widget&&mem::Read(widget,table)&&table&&mem::Read(table+0x2f0,query)&&query&&
        reinterpret_cast<bool(__fastcall*)(Id)>(query)(widget);
}
inline Id ShownTop(Id stack){
    std::uint8_t shown{};
    return stack&&mem::Read(stack+0x4e5,shown)&&shown?Object(pins::Top,stack):0;
}
inline Id Asset(const char* name){
    Id result{};
    reinterpret_cast<Id*(__fastcall*)(Id*,const char*)>(mem::game+enemy_ping_stock::retail::AssetId)(&result,name);
    return result;
}
inline bool IsTabContainer(Id tabs){
    Id type{},bits{};unsigned index{};
    return tabs&&mem::Read(tabs+0x40,type)&&type&&mem::Read(mem::game+pins::TabType,index)&&index<65536&&
        mem::Read(type+0x28+(index/64)*sizeof(Id),bits)&&(bits&(Id{1}<<(index%64)));
}
inline Foreground Read(Id token,Id now){
    const auto hud=Hud::StackBody(),top=ShownTop(hud);
    const auto manager=reinterpret_cast<Id(__fastcall*)()>(mem::game+native_join::pin::MenuManager.rva)();
    const auto front=manager?reinterpret_cast<Unary>(mem::game+native_join::pin::PageStack.rva)(manager):0;
    const auto frontPage=ShownTop(front),focus=mem::FocusedWidget();
    const auto post=Script(Post),cards=Script(Cards);
    BoardObservation o{};o.encounter=token;o.tick=now;
    o.readPost=post&&mem::Read(post+0x38,o.post);
    o.readTop=!top||mem::Read(top+0xc0,o.top);
    o.readFocus=!focus||mem::Read(focus+0xc0,o.focusOwner);
    o.readPending=hud&&mem::Read(hud+0x1640,o.pending);
    returnReader.Observe(o);

    ResultInputs r{};r.post=o.post;
    const bool hudBox=top&&Object(pins::MessageBox,top);
    r.waitingInfo=Flag(post,Sid("waiting-for-score-info?"));
    r.infoVisible=hudBox&&(r.waitingInfo||State(Script(ScorePage))==Sid("showing-info"));
    r.dialog=(hudBox&&!r.infoVisible)||(frontPage&&Object(pins::MessageBox,frontPage));
    r.tutorial=Flag(cards,Sid("showing-tutorial"))&&State(cards)!=Sid("tutorial-pause-cards-completed");
    Id asset{};if(top)mem::Read(top+0x130,asset);
    static const Id scores=Asset("t2r-menu-post/page-scores"),meta=Asset("t2r-menu-post/page-meta"),
                    leaderboard=Asset("t2r-menu-post/page-leaderboard-post");
    const bool visible=top&&Visible(top);
    r.waitingCard=Flag(post,Sid("waiting-for-pause-card?"));
    r.otherResultVisible=visible&&((meta&&asset==meta&&r.post==Sid("show-meta")&&!r.waitingCard)||
        (leaderboard&&asset==leaderboard&&((r.post==Sid("show-leaderboard")&&!r.waitingCard)||r.post==Sid("show-leaderboard-post-score-failed"))));
    r.scoreVisible=visible&&((scores&&asset==scores)||o.top==ScorePage);
    if(!r.scoreVisible)return ResultForeground(r);

    auto page=Object(pins::AsScript,top);
    if(!page&&o.top)page=Script(o.top);
    r.page=State(page);r.pageAnimating=Flag(page,Sid("waiting-for-post-score-anims?"));r.pageRun=Flag(page,Sid("run-total-focused"));
    r.allowContinue=Flag(post,Sid("allow-continue"));
    r.waitingAnimation=Flag(post,Sid("waiting-for-post-score-anims?"));r.postRun=Flag(post,Sid("run-total-focused"));
    const auto tabs=mem::WidgetFind(top,"tab-container");
    int index{};
    if(IsTabContainer(tabs)&&mem::Read(tabs+0x83c,index)&&index>=0&&index<=6){
        const auto at=reinterpret_cast<Id(__fastcall*)(Id,int)>(mem::game+pins::TabAt.rva);
        const auto run=at(tabs,6),selected=at(tabs,index);
        r.hasRunTab=index<6&&run&&selected&&mem::WidgetWithin(run,tabs)&&mem::WidgetWithin(selected,tabs)&&
                    mem::WidgetFind(tabs,"run-tab")==run;
        if(selected&&mem::WidgetWithin(selected,tabs)){
            auto row=Object(pins::AsScript,selected);
            Id name{};
            if(!row&&mem::Read(selected+0xc0,name)&&name)row=Script(name);
            r.tab=State(row);r.tabAnimating=Flag(row,Sid("animating-post-scores"));
        }
    }
    return ResultForeground(r);
}

inline unsigned MenuTaskState(){
    const auto task=reinterpret_cast<Id(__fastcall*)(Id,Id,Id)>(mem::game+retail::MenuTaskLookup)(
        mem::game+0x933c850,Sid("main-menu"),Sid("menu"));
    unsigned state{};
    return task&&mem::Read(task+0x60,state)?state:UINT_MAX;
}
struct Stock {
    ReturnSession Session(Id token)const{
        const auto ticket=encounter_outcome::journal.TicketOf(token);
        ReturnSession result{ticket,mem::CurrentScene()};
        if(!ticket||returnFailure.Active()!=token)return result;
        auto& join=native_join::shared;
        std::lock_guard lock(join.mutex);
        return SessionOf(join.flow,ticket,result.scene,join.sessionPresent,join.peerFresh,join.modalOpen);
    }
    bool MenuActive()const{return MenuTaskState()==3||Hud::AtRunMenu();}
    bool TaskReady()const{const auto state=MenuTaskState();return state!=UINT_MAX&&state!=3;}
    bool TakeBack(Id token)const{return backRequested.exchange(0)==token;}
    Foreground Surface(Id token,Id now)const{return Read(token,now);}
    void Count(Foreground fg)const{++foregroundCounts[static_cast<unsigned>(fg)];}
    bool Quit()const{Id ignored{};return Hud{nullptr}.Call(retail::QuitToMainMenu,{},ignored);}
};
inline void Frame(Id now){
    const auto token=returnFailure.Active();
    if(!token||!returnSupported)return;
    static GuestMenuReturn recovery;
    Stock source;
    switch(recovery.Frame(token,now,source)){
    case ReturnAction::MenuReached:++offlineReturns;[[fallthrough]];
    case ReturnAction::Retire:returnFailure.Finish(token);lifetime.Finish(token);break;
    case ReturnAction::Automatic:++automaticQuits;[[fallthrough]];
    case ReturnAction::MappedBack:++offlineQuits;break;
    case ReturnAction::CallRefused:++offlineQuitRefusals;break;
    case ReturnAction::TaskUnavailable:returnReader.Reject("menu task unavailable or already active");break;
    default:break;
    }
}
}
