// Included inside standalone::failed_board, after the stock HUD adapter.
namespace guest_scores {
inline SignalJournal signals;
inline std::atomic<unsigned> reveals{},rowFocus{},runFocus{},pageReloads{},ackRepairs{},nextSignals{},readySamples{},actionRefusals{};
inline std::atomic<unsigned> contentSamples{},continueRepairs{},pageAnimationRepairs{};
inline std::atomic<int> lastTab{-1};
inline bool Signal(Id event){
    return event==Sid("jump-focus-to-run-tab")||event==Sid("started-animating-post-scores")||
           event==Sid("done-animating-post-scores")||event==Sid("started-score-info")||event==Sid("done-score-info");
}
inline void Signal(Id event,Id now){
    namespace end=retirement::run_end;
    // Record the stock controller's acknowledgement separately from a
    // sampled button. Merely pressing Continue is not proof it was accepted.
    if(const auto watch=end::observing.load()){
        if(event==Sid("jump-focus-to-run-tab"))end::Record(watch,"accepted Next to Run");
        if(event==Sid("started-score-info"))end::Record(watch,"accepted Inspect");
        if(event==Sid("done-score-info"))end::Record(watch,"Info closed");
        if(event==Sid("done-animating-post-scores"))end::Record(watch,"Statistics animation done");
    }
    if(event==Sid("started-animating-post-scores"))
        retirement::run_end::Event(encounter_outcome::Event::Statistics,encounter_outcome::journal.Active());
    const auto token=lifetime.Active();
    if(!token)return;
    if(event==Sid("jump-focus-to-run-tab")){signals.Record(token,Notice::Next,now);++nextSignals;}
    else if(event==Sid("started-animating-post-scores"))signals.Record(token,Notice::AnimationStart,now);
    else if(event==Sid("done-animating-post-scores"))signals.Record(token,Notice::AnimationDone,now);
    else if(event==Sid("started-score-info"))signals.Record(token,Notice::InfoStart,now);
    else if(event==Sid("done-score-info"))signals.Record(token,Notice::InfoDone,now);
}
inline Id WidgetName(Id widget,Id page){
    Id name{};
    return widget&&mem::WidgetWithin(widget,page)&&mem::Read(widget+0xc0,name)&&name&&Hud::Find(name)==widget?name:0;
}
inline bool SelectedEncounterFinished(const Hud& hud,Id page,Content& c){
    const auto tabs=mem::WidgetFind(page,"tab-container");
    const auto name=WidgetName(tabs,page);
    Id index{},row{},state{};
    if(!name||!hud.Call(retail::CurrentTab,{name},index)||index>=6||
       !hud.Call(retail::TabAt,{name,index},row)||!row)return false;
    // The selected encounter tab enters navigation only after its original
    // navigation-entering track delivers the three done-animating notifications.
    const auto selected=Hud::Find(row);
    Id slot{};unsigned generation{};
    if(!selected||WidgetName(selected,tabs)!=row||!hud.Call(retail::State,{row},state)||state!=Sid("navigation")||
       !mem::Read(selected+0x80,slot)||!mem::Read(selected+0x94,generation)||!slot||!generation||
       mem::Resolve({slot,generation,0})!=selected)return false;
    c.completedRow=slot;c.completedRowGeneration=generation;
    return true;
}
inline bool ContentOf(const Hud& hud,Id token,const Frame& outer,const Incarnation& owner,Content& c){
    auto& log=contentReader;
    if(!token||lifetime.Active()!=token)return log.Reject("encounter changed");
    if(!outer.scoreTop)return log.Reject("scores not foreground");
    if(!outer.pageOnStack)return log.Reject("scores off stack");
    if(!outer.stackShown)return log.Reject("stack hidden");
    if(outer.waitingForCard)return log.Reject("waiting for card");
    if(outer.tutorialShowing)return log.Reject("tutorial open");
    if(outer.paused)return log.Reject("paused");
    if(outer.transition)return log.Reject("pages pending");
    if(outer.foreignFocus)return log.Reject("other focus owner");
    const auto page=mem::Resolve({owner.topSlot,owner.topGeneration,0});
    if(!page||Hud::Find(ScorePage)!=page)return log.Reject("score widget changed");
    bool pageAnimating{},postAnimating{},info{},pageRun{},postRun{};Id state{};
    if(!hud.Call(retail::State,{ScorePage},state))return log.Reject("page state unreadable");
    if(state!=Sid("default"))return log.Reject("page outside default");
    if(!hud.Bool(retail::Boolean,{Sid("waiting-for-post-score-anims?"),ScorePage},pageAnimating))return log.Reject("page animation flag unreadable");
    if(!hud.Bool(retail::Boolean,{Sid("waiting-for-post-score-anims?"),Post},postAnimating))return log.Reject("post animation flag unreadable");
    if(!hud.Bool(retail::Boolean,{Sid("waiting-for-score-info?"),Post},info))return log.Reject("Info flag unreadable");
    if(!hud.Bool(retail::Boolean,{Sid("run-total-focused"),ScorePage},pageRun))return log.Reject("page run focus unreadable");
    if(!hud.Bool(retail::Boolean,{Sid("run-total-focused"),Post},postRun))return log.Reject("post run focus unreadable");
    c.page=ScorePage;c.pageSlot=owner.topSlot;c.pageGeneration=owner.topGeneration;c.pageRun=pageRun;c.postRun=postRun;
    const auto seen=signals.Read(token);
    const bool rowFinished=seen.animationStarted&&(pageAnimating||(postAnimating&&!seen.animationDone))&&SelectedEncounterFinished(hud,page,c);
    ObserveAnimation(c,pageAnimating,postAnimating,info,seen,rowFinished);
    c.continueTimerMissing=!outer.allowContinue;
    if(!c.ready||c.missingPageAnimationAck||c.missingAnimationAck||c.missingInfoAck||c.continueTimerMissing||(pageRun&&postRun))return true;
    const auto tabs=mem::WidgetFind(page,"tab-container");
    if(!(c.tabs=WidgetName(tabs,page)))return true;
    Id run{};
    if(!hud.Call(retail::TabAt,{c.tabs,6},run))return log.Reject("run tab unreadable");
    if(run){
        const auto body=Hud::Find(run);
        if(body&&mem::WidgetFind(tabs,"run-tab")==body)c.runTab=WidgetName(body,tabs);
    }
    Id index{},selected{};
    if(!hud.Call(retail::CurrentTab,{c.tabs},index))return log.Reject("selected index unreadable");
    if(index==UINT64_MAX)return true;
    if(index>6||!hud.Call(retail::TabAt,{c.tabs,index},selected))return log.Reject("selected tab invalid");
    c.index=static_cast<int>(index);
    const auto active=selected?Hud::Find(selected):0;
    if(!(c.active=WidgetName(active,tabs)))return true;
    if(index==6&&c.runTab!=c.active)return log.Reject("run tab identity changed");
    // A child can be visible in isolation while its score panel is hidden.
    // Submit at most the outermost hidden ancestor of the selected tab.
    Id widget=active;
    for(unsigned i=0;i<24&&widget;++i){
        const auto name=WidgetName(widget,page);bool visible{};
        if(!name||!hud.Bool(retail::Visible,{name},visible))return log.Reject("ancestor visibility unreadable");
        if(!visible)c.hidden=name;
        if(widget==page)break;
        widget=mem::WidgetParent(widget);
    }
    if(widget!=page)return log.Reject("ancestry changed");
    if(index==6)return true;
    const auto focus=mem::FocusedWidget(),sink=mem::WidgetFind(active,"noFocus");
    c.noFocus=!focus||focus==Hud::StackBody()||focus==page||focus==tabs||focus==active||
              (sink&&mem::WidgetWithin(focus,sink));
    if(c.noFocus){
        Id tabState{};
        if(!hud.Call(retail::State,{c.active},tabState))return log.Reject("tab state unreadable");
        c.settledEncounter=tabState==Sid("navigation")||tabState==Sid("not-focused");
        // ss-score-encounter/navigation-entering selects the first widget in
        // the selected encounter tab's stats-list-view.contents.
        const auto list=mem::WidgetFind(active,"stats-list-view");
        const auto contents=list?mem::WidgetFind(list,"contents"):0;
        const auto contentsName=WidgetName(contents,active);
        if(contentsName){
            Id symbol{};
            using First=Id*(__fastcall*)(Id*,Id);
            reinterpret_cast<First>(mem::game+retail::FirstScoreChild)(&symbol,contentsName);
            const auto child=symbol?Hud::Find(symbol):0;
            c.row=WidgetName(child,contents);
        }
    }
    return true;
}
inline bool Apply(const Hud& hud,Id token,const Content& c,Repair action){
    if(!token||lifetime.Active()!=token)return false;
    Id out{};
    switch(action){
    case Repair::RestoreInfo:
        if(!hud.Call(static_cast<unsigned>(assault_waves::SendEvent.rva),{Sid("done-score-info"),Post},out))return false;
        ++ackRepairs;return true;
    case Repair::RestoreAnimation:
        if(!hud.Call(static_cast<unsigned>(assault_waves::SendEvent.rva),{Sid("done-animating-post-scores"),Post},out))return false;
        ++ackRepairs;return true;
    case Repair::RestorePageAnimation:
        if(!hud.Call(static_cast<unsigned>(assault_waves::SendEvent.rva),{Sid("done-animating-post-scores"),ScorePage},out))return false;
        ++pageAnimationRepairs;return true;
    case Repair::RestoreContinue:
        // The stock one-second timer only re-enables the stock input handler. The
        // post-flow still owns the subsequent genuine press, Info and daily results.
        if(!hud.Call(static_cast<unsigned>(assault_waves::SendEvent.rva),{Sid("allow-continue-button-timer"),Post},out))return false;
        ++continueRepairs;return true;
    case Repair::Reveal:{
        bool visible{};
        if(!hud.Call(retail::SetVisible,{c.hidden,1},out)||!hud.Bool(retail::Visible,{c.hidden},visible)||!visible)return false;
        ++reveals;return true;
    }
    case Repair::FocusRow:
        if(!hud.Call(retail::FocusComponent,{c.row,1},out)||!mem::WidgetWithin(mem::FocusedWidget(),Hud::Find(c.row)))return false;
        ++rowFocus;return true;
    case Repair::ShowRunTab:{
        Id current{},target{};
        if(!hud.Call(retail::TabAt,{c.tabs,6},target)||!c.SameRunTab(target)||
           !mem::WidgetWithin(Hud::Find(target),Hud::Find(c.tabs))||
           !hud.Call(retail::ShowTab,{c.tabs,6},out)||!hud.Call(retail::CurrentTab,{c.tabs},current)||current!=6)return false;
        ++runFocus;return true;
    }
    case Repair::ResumeRunTab:{
        const auto tab=Hud::Find(c.active);
        if(!tab||!hud.Call(retail::FocusComponent,{c.active,1},out)||!mem::WidgetWithin(mem::FocusedWidget(),tab))return false;
        Id index{},front{},state{};bool pageRun{},postRun{},info{};
        if(lifetime.Active()!=token||Hud::Find(c.active)!=tab||
           !hud.Call(retail::Top,{Stack,0},front)||front!=ScorePage||
           !hud.Call(retail::CurrentTab,{c.tabs},index)||index!=6||
           !hud.Call(retail::State,{ScorePage},state)||state!=Sid("default")||
           !hud.Bool(retail::Boolean,{Sid("waiting-for-score-info?"),Post},info)||info||
           !hud.Bool(retail::Boolean,{Sid("run-total-focused"),ScorePage},pageRun)||
           !hud.Bool(retail::Boolean,{Sid("run-total-focused"),Post},postRun))return false;
        // ShowTab exits early when its native index already equals 6. Its
        // original selected child owns tab-focus-gained and broadcasts the
        // run-tab acknowledgement itself. Only a genuine pending Next can get here.
        if((!pageRun||!postRun)&&!hud.Call(static_cast<unsigned>(assault_waves::SendEvent.rva),{Sid("tab-focus-gained"),c.active},out))return false;
        ++runFocus;return true;
    }
    case Repair::ReplayPage:
        // The stock stack closes just this foreground and the r254 failed UI
        // repushes its score resource after the normal exit animation.
        if(!hud.Call(retail::Pop,{Stack,Score},out))return false;
        ++pageReloads;return true;
    default:return false;
    }
}
struct ScoreDecision {
    Id token{},nextPress{};
    bool paused{},foreignFocus{},pendingPages{},allowContinue{},ready{},read{},waitingCard{},waitingTutorial{};
    int tab{},repair{};
    bool operator==(const ScoreDecision&)const=default;
};
inline interaction_history::History<ScoreDecision,int> scoreDecisions;
inline void Service(const Hud& hud,Id token,Id now,const Frame& frame,const Incarnation& owner,Watch& watch){
    Content c{};
    const bool read=ContentOf(hud,token,frame,owner,c);
    const auto press=signals.Read(token).nextAt;
    auto record=[&](Repair action){
        scoreDecisions.Observe(now,{token,press,frame.paused,frame.foreignFocus,frame.transition,frame.allowContinue,
            c.ready,read,frame.waitingForCard,frame.tutorialShowing,c.index,static_cast<int>(action)},0);
    };
    if(!read){record(Repair::None);watch.Interrupt();return;}
    ++contentSamples;
    if(c.ready){++readySamples;lastTab.store(c.index);}
    const auto requested=watch.Step(now,c,press);
    record(requested);
    if(requested==Repair::None)return;
    Frame last{};Incarnation current{};Content checked{};
    if(!hud.Sample(token,last,current)||last!=frame||current!=owner||
       !ContentOf(hud,token,last,current,checked)||checked!=c||press!=signals.Read(token).nextAt)return;
    if(Apply(hud,token,c,requested))watch.Submitted(now,requested,press);
    else{++actionRefusals;watch.Rejected(now,press);}
}
inline void WriteStatus(std::ostream& out,bool guest){
    // Old paired-report readers use the guest-prefixed keys on the guest machine.
    auto legacy=[guest](const auto& count){return guest?count.load():0u;};
    out<<",\"guestPanelReveals\":"<<legacy(reveals)<<",\"guestRowFocus\":"<<legacy(rowFocus)
       <<",\"guestRunFocus\":"<<legacy(runFocus)<<",\"guestPageReloads\":"<<legacy(pageReloads)
       <<",\"guestScoreAcknowledgements\":"<<legacy(ackRepairs)<<",\"guestNextSignals\":"<<legacy(nextSignals)
       <<",\"guestReadySamples\":"<<legacy(readySamples)<<",\"guestLastTab\":"<<(guest?lastTab.load():-1)
       <<",\"guestActionRefusals\":"<<legacy(actionRefusals)
       <<",\"localContentSamples\":"<<contentSamples.load()<<",\"localReadySamples\":"<<readySamples.load()
       <<",\"localNextSignals\":"<<nextSignals.load()<<",\"localLastTab\":"<<lastTab.load()
       <<",\"localRunFocus\":"<<runFocus.load()<<",\"localContinueTimerRepairs\":"<<continueRepairs.load()
       <<",\"localActionRefusals\":"<<actionRefusals.load()<<",\"localPageAnimationAcknowledgements\":"<<pageAnimationRepairs.load()
       <<",\"disconnectedGuestBoardSamples\":"<<offlineBoards.load()<<",\"disconnectedGuestBackPresses\":"<<offlineBacks.load()
       <<",\"disconnectedGuestQuitRequests\":"<<offlineQuits.load()<<",\"disconnectedGuestQuitRefusals\":"<<offlineQuitRefusals.load()
       <<",\"disconnectedGuestMenuReturns\":"<<offlineReturns.load();
    out<<",\"sampleReader\":";sampleReader.Write(out);
    out<<",\"exitReader\":";exitReader.Write(out);
    out<<",\"contentReader\":";contentReader.Write(out);
    out<<",\"unavailableVmCallbacks\":"<<unavailableVmCallbacks.load();
    out<<",\"returnReader\":";returnReader.Write(out);
    out<<",\"automaticQuitRequests\":"<<automaticQuits.load()<<",\"returnForegroundSamples\":{";
    constexpr std::array names{"stranded","scores","info","tutorial","dialog","otherResults","menu","unreadable"};
    static_assert(names.size()==foregroundCounts.size());
    for(unsigned i=0;i<names.size();++i){
        if(i)out<<',';
        out<<'"'<<names[i]<<"\":"<<foregroundCounts[i].load();
    }
    out<<'}';
    out<<",\"detachedNextMenuRequests\":"<<detachedRequests.load()<<",\"detachedNextRefusals\":"<<detachedRefusals.load();
    WriteFailedHistory(out);
    out<<",\"scoreDecisions\":";
    scoreDecisions.Write(out,[](auto& o,const ScoreDecision& s,int){
        o<<",\"token\":"<<s.token<<",\"lastNextMs\":"<<s.nextPress<<",\"paused\":"<<s.paused
         <<",\"foreignFocus\":"<<s.foreignFocus<<",\"pendingPages\":"<<s.pendingPages
         <<",\"allowContinue\":"<<s.allowContinue<<",\"contentRead\":"<<s.read<<",\"ready\":"<<s.ready
         <<",\"waitingCard\":"<<s.waitingCard<<",\"tutorial\":"<<s.waitingTutorial
         <<",\"tab\":"<<s.tab<<",\"proposedRepair\":"<<s.repair;
    });
}
}
