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
inline bool Flag(Id script,Id variable,bool& readable){
    const auto read=reinterpret_cast<bool(__fastcall*)(Id,Id,bool*)>(mem::game+pins::ReadBool.rva);
    bool value{};
    if(script&&read(script,variable,&value))return value;
    const auto parent=script?Object(pins::ParentScript,script):0;
    if(parent&&read(parent,variable,&value))return value;
    readable=false;return false;
}
struct Navigation {
    static bool Pending(Id stack,int& count){return mem::Read(stack+0x1640,count);}
    static bool StackShown(Id stack,bool& shown){
        std::uint8_t flag{};
        if(!mem::Read(stack+0x4e5,flag))return false;
        shown=flag!=0;return true;
    }
    static Id Top(Id stack){return Object(pins::Top,stack);}
    static bool Slot(Id widget,unsigned offset,Id& query){
        Id table{};
        return mem::Read(widget,table)&&table&&mem::Read(table+offset,query)&&query;
    }
    static bool Visible(Id widget,bool& visible){
        Id query{};
        if(!Slot(widget,0x2f0,query))return false;
        visible=reinterpret_cast<bool(__fastcall*)(Id)>(query)(widget);return true;
    }
    static bool Within(Id target,Id page){return mem::WidgetWithin(target,page);}
    static bool Eligible(Id target){
        return reinterpret_cast<bool(__fastcall*)(Id)>(mem::game+pins::FocusEligible.rva)(target);
    }
    static bool Destination(Id page,Id& target){
        Id query{};
        if(!Slot(page,0x3f0,query))return false;
        target=reinterpret_cast<Unary>(query)(page);return true;
    }
    static bool HasVisibleChild(Id page,bool& readable){
        auto widget=reinterpret_cast<Unary>(mem::game+native_join::pin::TopPage.rva)(page);
        for(unsigned n=0;widget&&n<128;++n){
            bool visible{};
            if(!Visible(widget,visible)){readable=false;return false;}
            if(visible)return true;
            widget=reinterpret_cast<Unary>(mem::game+native_join::pin::NextPage.rva)(widget);
        }
        if(widget)readable=false;
        return false;
    }
};
inline Id Asset(const char* name){
    Id result{};
    reinterpret_cast<Id*(__fastcall*)(Id*,const char*)>(mem::game+enemy_ping_stock::retail::AssetId)(&result,name);
    return result;
}
inline bool IsTabContainer(Id tabs,bool& readable){
    Id type{},bits{};unsigned index{};
    if(!tabs)return false;
    if(!mem::Read(tabs+0x40,type)||!type||!mem::Read(mem::game+pins::TabType,index)||index>=65536||
       !mem::Read(type+0x28+(index/64)*sizeof(Id),bits)){readable=false;return false;}
    return (bits&(Id{1}<<(index%64)))!=0;
}
struct ScoreTab {
    int boardIndex{-1};Id page{},selected{};bool closed{},found{},left{};
    const char* reason{"menu manager missing"};
};
inline Foreground Read(Id token,Id now,ScoreTab* score=nullptr){
    const auto manager=reinterpret_cast<Id(__fastcall*)()>(mem::game+native_join::pin::MenuManager.rva)();
    if(!manager)return Foreground::Unreadable;
    const auto hud=Hud::StackBody(),front=reinterpret_cast<Unary>(mem::game+native_join::pin::PageStack.rva)(manager);
    const auto active=Object(pins::InputStack,manager),focus=mem::FocusedWidget();
    Navigation navigation;Id top{};
    ResultInputs r{};
    r.readable=ShownPage(navigation,hud,top);
    const auto post=Script(Post),cards=Script(Cards);
    BoardObservation o{};o.encounter=token;o.tick=now;
    o.readPost=post&&mem::Read(post+0x38,o.post);
    o.readTop=r.readable&&(!top||mem::Read(top+0xc0,o.top));
    o.readFocus=!focus||mem::Read(focus+0xc0,o.focusOwner);
    o.readPending=hud&&mem::Read(hud+0x1640,o.pending);
    if(!score)returnReader.Observe(o);

    r.post=o.post;
    if(score&&o.readPost&&o.post&&o.post!=Sid("show-score"))score->closed=true;
    static const Id scores=Asset("t2r-menu-post/page-scores"),background=Asset("t2r-menu-post/page-bg"),meta=Asset("t2r-menu-post/page-meta"),
                    leaderboard=Asset("t2r-menu-post/page-leaderboard-post");
    auto ordinary=[&](Id page,Id asset,Id name){
        if(!page)return;
        if(Object(pins::MessageBox,page)){r.dialog=true;return;}
        if(name==ScorePage||name==Background||asset==scores||asset==background||asset==meta||asset==leaderboard)return;
        if(MenuInput(navigation,page,focus,r.readable))r.menu=true;
    };
    Id previous{};
    for(const auto stack:{front,active}){
        if(!stack||stack==hud||stack==previous)continue;
        previous=stack;
        Id page{},asset{},name{};
        if(!ShownPage(navigation,stack,page)){r.readable=false;continue;}
        if(!page)continue;
        if(!mem::Read(page+0x130,asset)||!mem::Read(page+0xc0,name)){r.readable=false;continue;}
        ordinary(page,asset,name);
    }
    if(score)score->reason=r.menu?"menu open":r.dialog?"dialog open":"score page missing";
    if(r.menu||r.dialog)return ResultForeground(r);
    if(cards)r.tutorial=Flag(cards,Sid("showing-tutorial"),r.readable)&&State(cards)!=Sid("tutorial-pause-cards-completed");
    Id asset{};
    if(top&&(!o.readTop||!mem::Read(top+0x130,asset)))r.readable=false;
    if(top&&Object(pins::MessageBox,top)){
        r.infoVisible=Flag(post,Sid("waiting-for-score-info?"),r.readable)||State(Script(ScorePage))==Sid("showing-info");
        if(score){score->left=r.infoVisible;score->reason=r.infoVisible?"score info":"dialog open";}
        r.dialog=!r.infoVisible;return ResultForeground(r);
    }
    ordinary(top,asset,o.top);
    bool cardKnown=true;
    if(top&&(asset==meta||asset==leaderboard||asset==scores||o.top==ScorePage))
        r.waitingCard=Flag(post,Sid("waiting-for-pause-card?"),cardKnown);
    r.readable=r.readable&&cardKnown;
    if(top&&(asset==meta||asset==leaderboard)&&!o.readPost)r.readable=false;
    r.otherResultVisible=top&&((meta&&asset==meta&&r.post==Sid("show-meta")&&cardKnown&&!r.waitingCard)||
        (leaderboard&&asset==leaderboard&&((r.post==Sid("show-leaderboard")&&cardKnown&&!r.waitingCard)||r.post==Sid("show-leaderboard-post-score-failed"))));
    r.scoreVisible=top&&((scores&&asset==scores)||o.top==ScorePage);
    if(!r.scoreVisible)return ResultForeground(r);

    if(score){score->found=true;score->page=top;score->reason="score tabs unreadable";}
    auto page=Object(pins::AsScript,top);
    if(!page&&o.top)page=Script(o.top);
    r.page=State(page);if(!r.page||!o.readPost)r.readable=false;
    r.pageAnimating=Flag(page,Sid("waiting-for-post-score-anims?"),r.readable);r.pageRun=Flag(page,Sid("run-total-focused"),r.readable);
    r.allowContinue=Flag(post,Sid("allow-continue"),r.readable);
    r.waitingInfo=Flag(post,Sid("waiting-for-score-info?"),r.readable);
    r.waitingAnimation=Flag(post,Sid("waiting-for-post-score-anims?"),r.readable);r.postRun=Flag(post,Sid("run-total-focused"),r.readable);
    const auto tabs=mem::WidgetFind(top,"tab-container");
    int index{};
    if(IsTabContainer(tabs,r.readable)){
        if(!mem::Read(tabs+0x83c,index)||index < -1||index>6){r.readable=false;return ResultForeground(r);}
        if(score){
            score->left=index==6||r.pageRun||r.postRun||r.waitingInfo;
            score->reason=index<0?"no selected tab":index==6?"run tab":"selected tab missing";
        }
        if(index<0)return ResultForeground(r);
        const auto at=reinterpret_cast<Id(__fastcall*)(Id,int)>(mem::game+pins::TabAt.rva);
        const auto run=at(tabs,6),selected=at(tabs,index);
        r.hasRunTab=index<6&&run&&selected&&mem::WidgetWithin(run,tabs)&&mem::WidgetWithin(selected,tabs)&&
                    mem::WidgetFind(tabs,"run-tab")==run;
        if(selected&&mem::WidgetWithin(selected,tabs)){
            auto row=Object(pins::AsScript,selected);
            Id name{};
            if(!row){
                if(!mem::Read(selected+0xc0,name))r.readable=false;
                else if(name)row=Script(name);
            }
            r.tab=State(row);
            if(row&&!r.tab)r.readable=false;
            if(r.tab==Sid("animating-post"))r.tabAnimating=Flag(row,Sid("animating-post-scores"),r.readable);
            if(score)score->reason=row?ScoreDetailsFailure(r,index,o.readPending,o.pending):"tab script missing";
            if(score&&!score->reason){
                const auto readInt=reinterpret_cast<bool(__fastcall*)(Id,Id,int*)>(
                    mem::game+::standalone::retail::scoreboard::ReadInt.rva);
                const auto field=Sid("ddict-encounter-index");
                int value=-1;
                const auto parent=Object(pins::ParentScript,row);
                bool visible{};
                if(!(readInt(row,field,&value)||(parent&&readInt(parent,field,&value)))||value<0)
                    score->reason="encounter index unavailable";
                else if(!Navigation::Visible(selected,visible)||!visible)score->reason="selected tab hidden";
                else *score={value,top,selected,false,true,false,nullptr};
            }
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
        const auto ticket=encounter_outcome::journal.TicketOf(token,true);
        ReturnSession result{ticket,mem::CurrentScene()};
        if(!ticket||returnFailure.Active()!=token)return result;
        auto& join=native_join::shared;
        std::lock_guard lock(join.mutex);
        return SessionOf(join.flow,ticket,result.scene,join.sessionPresent,join.peerFresh,join.modalOpen);
    }
    bool MenuActive()const{return MenuTaskState()==3||Hud::AtRunMenu();}
    bool TaskReady()const{const auto state=MenuTaskState();return state!=UINT_MAX&&state!=3;}
    PostProgress Post(Id token)const{
        __try{
            const auto script=Script(failed_board::Post),state=State(script);
            bool readable=state!=0;
            const bool on=Flag(script,Sid("in-post-flow?"),readable);
            if(readable)return returnPost.Observe(token,state,on);
        }__except(EXCEPTION_EXECUTE_HANDLER){}
        returnReader.Reject("post flow unreadable");return PostProgress::Unreadable;
    }
    bool Detached(Id token)const{
        __try{
            // A stackless HUD cannot serve the original page membership check.
            // Only the owned failed post may use the local stock menu request.
            if(mem::CurrentScene()!=Scene::Hub||mem::PauseState()!=0||Hud::StackBody()||mem::FocusedWidget())return false;
            DWORD pid{};
            GetWindowThreadProcessId(GetForegroundWindow(),&pid);
            if(pid!=GetCurrentProcessId())return false;
            const auto manager=reinterpret_cast<Id(__fastcall*)()>(mem::game+native_join::pin::MenuManager.rva)();
            if(!manager)return false;
            Navigation navigation;
            const auto front=reinterpret_cast<Unary>(mem::game+native_join::pin::PageStack.rva)(manager);
            if(!EmptyInputStacks(navigation,front,Object(pins::InputStack,manager)))return false;
            const auto post=Script(failed_board::Post);
            bool known=true;
            if(State(post)!=Sid("show-score")||!Flag(post,Sid("in-post-flow?"),known)||
               !Flag(post,Sid("run-failed-post"),known)||Flag(post,Sid("waiting-for-score-info?"),known)||
               Flag(post,Sid("waiting-for-pause-card?"),known))return false;
            const auto cards=Script(Cards);
            if(cards&&Flag(cards,Sid("showing-tutorial"),known)&&State(cards)!=Sid("tutorial-pause-cards-completed"))return false;
            if(!known||Hud::StackBody()||lifetime.Active()!=token)return false;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
        return CurrentFailedAttempt(token);
    }
    static bool CurrentFailedAttempt(Id token){
        const auto ticket=encounter_outcome::journal.TicketOf(token);
        if(!encounter_outcome::journal.FailedScoreTicket(token,ticket,false))return false;
        auto& join=native_join::shared;
        std::lock_guard lock(join.mutex);
        return !join.modalOpen&&FailedAttempt(join.flow,ticket)&&lifetime.Active()==token;
    }
    bool TakeBack(Id token)const{return backRequested.exchange(0)==token;}
    Foreground Surface(Id token,Id now)const{
        __try{return Read(token,now);}
        __except(EXCEPTION_EXECUTE_HANDLER){return Foreground::Unreadable;}
    }
    void Count(Foreground fg)const{++foregroundCounts[static_cast<unsigned>(fg)];}
    bool Quit()const{Id ignored{};return Hud{nullptr}.Call(retail::QuitToMainMenu,{},ignored);}
};
inline void Frame(Id now,bool confirmed){
    const auto token=returnFailure.Active();
    const auto watch=token?token:lifetime.Active();
    static Id sampledToken{},nextSample{};
    if(watch&&interaction_history::enabled.load(std::memory_order_relaxed)&&(watch!=sampledToken||now>=nextSample)){
        sampledToken=watch;nextSample=now+ReturnDeadline::SampleMs;
        DWORD pid{};
        const auto window=GetForegroundWindow();
        if(window)GetWindowThreadProcessId(window,&pid);
        failedWindow.Observe(now,{watch,static_cast<int>(mem::CurrentScene()),mem::PauseState(),
                                 !pid?-1:static_cast<int>(pid==GetCurrentProcessId())},0);
    }
    if(!returnSupported)return;
    static GuestMenuReturn recovery;
    if(confirmed){
        if(recovery.ConfirmMenu(returnFailure,lifetime,backRequested,detachedNextToken)==ReturnAction::MenuReached)
            ++offlineReturns;
        return;
    }
    Stock source;
    if(const auto intent=detachedNextToken.exchange(0)){
        const auto action=recovery.DetachedNext(intent,detachedNextAt.load(),GetTickCount64(),source);
        if(action==ReturnAction::MappedNext)++detachedRequests;
        else ++detachedRefusals;
    }
    if(!token)return;
    switch(recovery.Frame(token,now,source)){
    case ReturnAction::MenuReached:++offlineReturns;[[fallthrough]];
    case ReturnAction::Retire:returnFailure.Finish(token);lifetime.Finish(token);break;
    case ReturnAction::Automatic:++automaticQuits;[[fallthrough]];
    case ReturnAction::MappedBack:++offlineQuits;break;
    case ReturnAction::CallRefused:++offlineQuitRefusals;break;
    case ReturnAction::TaskUnavailable:returnReader.Reject("menu task unavailable or already active");break;
    case ReturnAction::UnreadableTimeout:returnReader.Reject("unverified board after one second");break;
    default:break;
    }
}
}
