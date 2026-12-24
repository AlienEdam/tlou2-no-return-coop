#pragma once
#include "failed_board.hpp"
#include "failed_results_return.hpp"
#include "retail_pins.hpp"
#include "failed_board_diagnostics.hpp"
#include "disconnected_failed_board.hpp"
#include "encounter_outcome.hpp"
#include "lib/join-run/shared.hpp"
#include "guest_failed_scores.hpp"
#include "failed_board_pins.hpp"
#include "enemy_ping_stock_pins.hpp"
#include "assault_waves.hpp"
#include "lib/enemy/native.hpp"

namespace standalone::failed_board {
namespace mem=native_join::native;
using encounter_start::Sid;
using Scene=native_join::Scene;
inline constexpr Id Post=Sid("ss-post-encounter-flow-1"),Cards=Sid("ss-pause-card-manager-1");
inline constexpr Id Stack=Sid("hudMenuStack"),Score=Sid("t2r-menu-post/page-scores");
inline constexpr Id ScorePage=Sid("canvas.hudRoot.hudMenuStack.t2r-menu-post/page-scores");
inline constexpr Id Background=Sid("canvas.hudRoot.hudMenuStack.t2r-menu-post/page-bg");
inline constexpr Id DeathCard=Sid("tutorial-pause-card-death");
inline std::atomic<Id> tutorialFor{};
inline bool supported{};
inline std::atomic<unsigned> heldFrames{},tutorialRetries{},backgroundRequests{},scoreRequests{},showRequests{},focusRequests{};
inline std::atomic<unsigned> offlineBoards{},offlineBacks{},offlineQuits{},offlineQuitRefusals{},offlineReturns{};
inline Lifetime returnFailure;
inline PostFlowWatch returnPost;
inline bool returnSupported{};
inline std::atomic<Id> backRequested{};
inline MenuRequest legacyBack;
inline std::atomic<Id> detachedNextToken{},detachedNextAt{};
inline std::atomic<unsigned> detachedRequests{},detachedRefusals{};
inline std::atomic<unsigned> automaticQuits{},unavailableVmCallbacks{};
inline std::array<std::atomic<unsigned>,static_cast<unsigned>(Foreground::Count)> foregroundCounts{};
inline ReaderDiagnostics returnReader;
inline void Event(Id event,Id encounter,Id sequence,bool paired){
    if(event==Sid("rogue-run-failed")||event==Sid("post-flow-complete"))
        retirement::run_end::Event(encounter_outcome::Message(event),encounter);
    if(returnSupported&&(event==Sid("rogue-run-failed")||event==Sid("post-flow-complete"))){
        const auto kind=encounter_outcome::Message(event);
        const auto owner=encounter_outcome::journal.GuestResult(kind,encounter,sequence,returnFailure.Active());
        if(kind==encounter_outcome::Event::PostFlow)returnFailure.Finish(owner);
        else returnFailure.Fail(owner);
    }
    if(!supported)return;
    if(event==Sid("rogue-run-failed")&&paired)lifetime.Fail(encounter);
    else if(event==Sid("post-flow-complete")){
        const auto token=lifetime.Active();
        if((!encounter||encounter==token)&&returnFailure.Active()!=token)lifetime.Finish(token);
    }else if(event==DeathCard)tutorialFor.store(lifetime.Active());
}

struct Hud {
    void* vm{};
    bool Call(unsigned rva,std::initializer_list<Id> args,Id& value)const{
        alignas(16) Id out[2]{};
        if(!nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(mem::game+rva),out,args.size(),args.begin(),vm))return false;
        value=out[0];return true;
    }
    bool Bool(unsigned rva,std::initializer_list<Id> args,bool& result)const{
        Id v{};if(!Call(rva,args,v)||v>1)return false;result=v!=0;return true;
    }
    static Id Find(Id name){
        namespace mark=enemy_ping_stock::retail;
        const auto pool=reinterpret_cast<Id(__fastcall*)(unsigned,unsigned)>(mem::game+mark::Service)(23,0);
        return pool?reinterpret_cast<Id(__fastcall*)(Id,Id)>(mem::game+mark::Lookup)(pool,name):0;
    }
    static Id StackBody(){
        const auto manager=reinterpret_cast<Id(__fastcall*)()>(mem::game+native_join::pin::MenuManager.rva)();
        return manager?reinterpret_cast<Id(__fastcall*)(Id,Id)>(mem::game+retail::ResolveStack)(manager,Stack):0;
    }
    static bool AtRunMenu(){
        const auto manager=reinterpret_cast<Id(__fastcall*)()>(mem::game+native_join::pin::MenuManager.rva)();
        const auto front=manager?reinterpret_cast<Id(__fastcall*)(Id)>(mem::game+native_join::pin::PageStack.rva)(manager):0;
        const auto focus=mem::FocusedWidget();
        if(!front||!focus||!mem::WidgetWithin(focus,front))return false;
        using Asset=Id*(__fastcall*)(Id*,const char*);
        const auto asset=reinterpret_cast<Asset>(mem::game+enemy_ping_stock::retail::AssetId);
        Id menu{},select{};asset(&menu,"menu/page-rogue");asset(&select,"t2r-menu-character-select/t2r-character-select");
        Id cur=focus;
        for(unsigned depth=0;cur&&cur!=front&&depth<24;++depth,cur=mem::WidgetParent(cur)){
            Id type{};if(!mem::Read(cur+0x130,type))return false;
            if(type&&(type==menu||type==select))return true;
        }
        return false;
    }
    static bool AtFrontMenu(){
        const auto manager=reinterpret_cast<Id(__fastcall*)()>(mem::game+native_join::pin::MenuManager.rva)();
        const auto front=manager?reinterpret_cast<Id(__fastcall*)(Id)>(mem::game+native_join::pin::PageStack.rva)(manager):0;
        const auto focus=mem::FocusedWidget();
        return front&&focus&&mem::WidgetWithin(focus,front)&&!mem::WidgetWithin(focus,StackBody());
    }
    BoardObservation Observe(Id token,Id stack)const{
        BoardObservation o{};o.encounter=token;o.tick=GetTickCount64();
        o.readPost=Call(retail::State,{Post},o.post);
        o.readTop=Call(retail::Top,{Stack,0},o.top);
        const auto focus=mem::FocusedWidget();
        o.readFocus=!focus||mem::Read(focus+0xc0,o.focusOwner);
        o.readPending=stack&&mem::Read(stack+0x1640,o.pending);
        return o;
    }
    static bool Identity(Id body,bool top,Incarnation& id,ReaderDiagnostics& log){
        auto& slot=top?id.topSlot:id.slot;
        auto& generation=top?id.topGeneration:id.generation;
        if(!mem::Read(body+0x80,slot))return log.Reject(top?"page slot unreadable":"stack slot unreadable");
        if(!slot)return log.Reject(top?"page slot missing":"stack slot missing");
        if(!mem::Read(body+0x94,generation))return log.Reject(top?"page generation unreadable":"stack generation unreadable");
        if(!generation)return log.Reject(top?"page generation missing":"stack generation missing");
        if(mem::Resolve({slot,generation,0})!=body)return log.Reject(top?"page identity changed":"stack identity changed");
        return true;
    }
    static bool OnlyResults(Id slot,const BoardObservation& observed){
        // Retail Process::FirstChild/NextSibling read +30/+38 on the process
        // handle. Include inactive children skipped by the visible-page iterator.
        Id child{};
        if(!mem::Read(slot+0x30,child))return sampleReader.Reject("first child unreadable");
        for(unsigned i=0;child&&i<12;++i){
            Id body{},parent{},self{},sid{};std::uint8_t flags{};
            if(!mem::Read(child+8,body))return sampleReader.Reject("child body unreadable");
            if(!body)return sampleReader.Reject("child body missing");
            if(!mem::Read(body+0x80,self))return sampleReader.Reject("child slot unreadable");
            if(self!=child)return sampleReader.Reject("child slot changed");
            if(!mem::Read(child+0x28,parent))return sampleReader.Reject("child parent unreadable");
            if(parent!=slot)return sampleReader.Reject("child parent changed");
            if(!mem::Read(body+0xc0,sid))return sampleReader.Reject("child name unreadable");
            if(!mem::Read(body+0xc,flags))return sampleReader.Reject("child flags unreadable");
            if(!(flags&1)&&sid!=ScorePage&&sid!=Background&&
               reinterpret_cast<Id(__fastcall*)(Id)>(mem::game+native_join::pin::PageCast.rva)(body)){
                if(!PassiveScoreSibling(sid,observed.top,ScorePage,Background,
                        sid==WeaponCross&&mem::WidgetWithin(mem::FocusedWidget(),body))){
                    blockingPages.Observe(observed.tick,{observed.encounter,observed.top,sid},0);
                    return sampleReader.Reject("other page on stack");
                }
            }
            if(!mem::Read(child+0x38,child))return sampleReader.Reject("next child unreadable");
        }
        return !child||sampleReader.Reject("child limit");
    }
    bool Sample(Id token,Frame& f,Incarnation& stack,ScoreSurface* surface=nullptr)const{
        auto& log=sampleReader;
        if(lifetime.Active()!=token)return log.Reject("encounter changed");
        if(mem::CurrentScene()!=Scene::Hub)return log.Reject("outside hideout");
        const auto hud=StackBody();
        const auto o=Observe(token,hud);log.Observe(o);contentReader.Observe(o);
        failedPages.Observe(o.tick,{token,o.post,o.top,o.focusOwner,o.pending,o.readPost,o.readTop,o.readFocus,o.readPending},0);
        bool failed{},posting{};Id cardState{};
        if(!o.readPost)return log.Reject("post state unreadable");
        if(o.post!=Sid("show-score")){
            retirement::visibleScoreToken.store(0);
            return log.Reject("post outside show-score");
        }
        if(!Bool(retail::Boolean,{Sid("run-failed-post"),Post},failed))return log.Reject("failed flag unreadable");
        if(!failed)return log.Reject("failed flag clear");
        if(!Bool(retail::Boolean,{Sid("in-post-flow?"),Post},posting))return log.Reject("post flag unreadable");
        if(!posting)return log.Reject("post flag clear");
        if(!hud){
            if(surface&&o.readTop&&!o.top)*surface=ScoreSurface::Missing;
            return log.Reject("stack missing");
        }
        if(!Identity(hud,false,stack,log))return false;
        if(!o.readPending)return log.Reject("pending count unreadable");
        if(o.pending<0||o.pending>10)return log.Reject("pending count out of range");
        if(!o.readTop)return log.Reject("top unreadable");
        if(!Bool(retail::Contains,{Stack,Score},f.pageOnStack))return log.Reject("membership unreadable");
        if(!Bool(retail::Shown,{Stack},f.stackShown))return log.Reject("visibility unreadable");
        // A later missing-stack press needs proof that this failure showed
        // scores, even when an unrelated sibling prevents content repair.
        if(surface&&o.top==ScorePage&&f.pageOnStack&&f.stackShown&&!o.pending)*surface=ScoreSurface::Scores;
        if(!Bool(retail::Boolean,{Sid("waiting-for-pause-card?"),Post},f.waitingForCard))return log.Reject("card wait unreadable");
        if(!Bool(retail::Boolean,{Sid("allow-continue"),Post},f.allowContinue))return log.Reject("continue flag unreadable");
        if(f.waitingForCard){
            if(!Call(retail::State,{Cards},cardState))return log.Reject("tutorial state unreadable");
            if(!cardState)return log.Reject("tutorial state missing");
            if(!Bool(retail::Boolean,{Sid("showing-tutorial"),Cards},f.tutorialShowing))return log.Reject("tutorial flag unreadable");
        }
        if(!OnlyResults(stack.slot,o))return false;
        f.transition=o.pending!=0;f.paused=mem::Paused();f.scoreTop=o.top==ScorePage;f.backgroundTop=o.top==Background;f.emptyTop=!o.top;
        f.tutorialRequest=tutorialFor.load()==token;f.cardsSettled=cardState==Sid("tutorial-pause-cards-completed");
        const auto focused=mem::FocusedWidget();
        Id topWidget{};
        if(o.top){
            if(!f.scoreTop&&!f.backgroundTop)return log.Reject("other foreground page");
            topWidget=Find(o.top);
            if(!topWidget)return log.Reject("top widget missing");
            if(!mem::WidgetWithin(topWidget,hud))return log.Reject("top outside stack");
            if(!Identity(topWidget,true,stack,log))return false;
        }
        const bool focusedInside=focused&&mem::WidgetWithin(focused,topWidget);
        f.ourFocus=f.scoreTop&&focusedInside;
        f.foreignFocus=focused&&focused!=hud&&!focusedInside&&
            !mem::WidgetWithin(focused,Find(ScorePage))&&!mem::WidgetWithin(focused,Find(Background));
        Id current{};
        if(lifetime.Active()!=token)return log.Reject("encounter changed during read");
        if(StackBody()!=hud)return log.Reject("stack replaced during read");
        if(mem::Resolve({stack.slot,stack.generation,0})!=hud)return log.Reject("stack retired during read");
        if(!Call(retail::State,{Post},current))return log.Reject("post recheck unreadable");
        if(current!=o.post)return log.Reject("post changed during read");
        return true;
    }
    void Repair(Remedy action)const{
        Id value{};
        switch(action){
        case Remedy::AskTutorial:
            if(Call(static_cast<unsigned>(assault_waves::SendEvent.rva),{DeathCard,Cards},value))++tutorialRetries;
            break;
        case Remedy::PushBackground:
            if(Call(retail::Push,{Stack,reinterpret_cast<Id>("t2r-menu-post/page-bg"),0},value)&&value==Background)++backgroundRequests;
            break;
        case Remedy::PushScores:
            if(Call(retail::Push,{Stack,reinterpret_cast<Id>("t2r-menu-post/page-scores"),0},value)&&value==ScorePage)++scoreRequests;
            break;
        case Remedy::ShowScores:if(Call(retail::Show,{Stack},value))++showRequests;break;
        case Remedy::FocusScores:if(Call(retail::Focus,{Stack,1},value))++focusRequests;break;
        default:break;
        }
    }
};
#include "failed_results_ui.inl"
#include "guest_failed_scores_game.inl"

inline bool ReadRunEndStack(mem::Handle& handle){
    __try{
        handle=retirement::Identity(Hud::StackBody());
        return handle.slot!=0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

// Observe the local controller only on the existing owned VM callback. No
// page creation, input, failed-board repair or dependency on partner presence.
inline void ObserveRunEnd(void* vm,Id now){
    namespace end=retirement::run_end;
    const auto token=end::observing.load();
    if(!token||!supported||!vm||!r15_context::OwnsIdleFrame()||!interaction_history::enabled.load())return;
    const auto saved=GetLastError();
    const Hud hud{vm};
    end::PostState p{token};
    p.hud=end::Snapshot();
    const auto stack=mem::Resolve(p.hud.stack);
    const auto o=hud.Observe(token,stack);
    if(o.readPost)p.state=o.post;
    if(o.readTop){p.page=o.top;p.pageRead=1;}
    if(o.readFocus){p.focus=o.focusOwner;p.focusRead=1;}
    bool primary{},alternate{};
    if(hud.Bool(retail::CommandActive,{Sid("continue-button"),6},primary)&&
       (primary||hud.Bool(retail::CommandActive,{Sid("continue-button"),0},alternate)))
        p.command=primary||alternate;
    if(o.readPending)p.pending=o.pending;
    auto flag=[&](Id name){
        bool value{};
        return hud.Bool(retail::Boolean,{name,Post},value)?static_cast<int>(value):-1;
    };
    p.card=flag(Sid("waiting-for-pause-card?"));
    p.animation=flag(Sid("waiting-for-post-score-anims?"));
    p.info=flag(Sid("waiting-for-score-info?"));
    p.allow=flag(Sid("allow-continue"));
    p.run=flag(Sid("run-total-focused"));
    end::Post(now,p);
    SetLastError(saved);
}

inline bool ExitSurface(const Hud& hud,Id token,Id attempt,Id now,ExitForeground& result){
    auto& log=exitReader;
    if(!token)return log.Reject("no encounter");
    if(!attempt)return log.Reject("no disconnected guest attempt");
    if(lifetime.Active()!=token)return log.Reject("encounter changed");
    if(mem::CurrentScene()!=Scene::Hub)return log.Reject("outside hideout");
    const auto stack=Hud::StackBody();
    const auto o=hud.Observe(token,stack);log.Observe(o);
    const auto signals=guest_scores::signals.Read(token);
    if(!returnSupported){
        const auto pause=mem::PauseState();
        if(pause<0)return log.Reject("pause unreadable");
        if(pause)return log.Reject("paused");
    }
    if(!encounter_outcome::journal.FailedScoreTicket(token,attempt,signals.animationStarted))return log.Reject("failed score ticket missing");
    if(!o.readPost)return log.Reject("post state unreadable");
    if(o.post!=Sid("show-score")&&o.post!=Sid("run-failed"))return log.Reject("post outside failed scores");
    bool tutorial{},info{};
    if(!hud.Bool(retail::Boolean,{Sid("showing-tutorial"),Cards},tutorial))return log.Reject("tutorial flag unreadable");
    if(!hud.Bool(retail::Boolean,{Sid("waiting-for-score-info?"),Post},info))return log.Reject("Info flag unreadable");
    if(!o.readTop)return log.Reject("top unreadable");
    if(o.top&&o.top!=Background&&o.top!=ScorePage)return log.Reject("other foreground page");
    if(!stack)return log.Reject("stack missing");
    const auto page=o.top?Hud::Find(o.top):0;
    if(o.top&&!page)return log.Reject("top widget missing");
    if(page&&!mem::WidgetWithin(page,stack))return log.Reject("top outside stack");
    if(!o.readPending)return log.Reject("pending count unreadable");
    if(tutorial)return log.Reject("tutorial open");
    if(info)return log.Reject("Info open");
    if(o.pending)return log.Reject("pages pending");
    const auto focus=mem::FocusedWidget();
    if(focus&&focus!=stack&&!mem::WidgetWithin(focus,page))return log.Reject("other focus owner");
    if(signals.infoChangedAt&&(now<signals.infoChangedAt||now-signals.infoChangedAt<750))return log.Reject("Info input settling");
    if(!Hud::Identity(stack,false,result.widget,log))return false;
    if(page&&!Hud::Identity(page,true,result.widget,log))return false;
    if(o.top==ScorePage){
        Id state{};
        if(!hud.Call(retail::State,{ScorePage},state))return log.Reject("page state unreadable");
        if(state!=Sid("default"))return log.Reject("page outside default");
    }
    auto& joinState=native_join::shared;
    std::lock_guard lock(joinState.mutex);
    if(DisconnectedGuestAttempt(joinState.flow,joinState.sessionPresent,joinState.peerFresh,joinState.modalOpen)!=attempt)
        return log.Reject("disconnect changed during read");
    result.top=o.top;result.postState=o.post;
    return true;
}
inline void ServiceGuestBack(const Hud& hud,Id token,Id attempt,Id now,bool sample,GuestBack& back){
    if(sample){
        ExitForeground seen{};
        if(!ExitSurface(hud,token,attempt,now,seen)){back={};return;}
        ++offlineBoards;back.Sample(token,attempt,now,seen);
    }
    if(!back.Ready(token,attempt,now))return;
    // The stock score screen disables Pause and leaves menu-back enabled.
    // Read the same two mapped input modes each VM frame so a short tap survives.
    bool pressed{},alternate{};
    if(!hud.Bool(retail::CommandActive,{Sid("menu-back"),6},pressed)||
       (!pressed&&!hud.Bool(retail::CommandActive,{Sid("menu-back"),0},alternate))){back={};return;}
    if(!back.Press(token,attempt,now,pressed||alternate))return;
    ++offlineBacks;
    ExitForeground current{};
    if(!ExitSurface(hud,token,attempt,now,current)||current!=back.Foreground()){back={};++offlineQuitRefusals;return;}
    back.Submitted(now);
    if(returnSupported)backRequested.store(token);
    else if(legacyBack.Claim(token)){
        Id ignored{};
        if(hud.Call(retail::QuitToMainMenu,{},ignored))++offlineQuits;
        else ++offlineQuitRefusals;
    }
}
inline int StackPresence(){
    __try{return Hud::StackBody()?1:0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
template<bool (*Cleanup)()> void __fastcall ObserveHudCleanup(){
    const auto token=lifetime.Active();
    if(!token||!interaction_history::enabled.load(std::memory_order_relaxed)){Cleanup();return;}
    const auto entryError=GetLastError();
    const auto before=StackPresence();
    SetLastError(entryError);
    const bool preserved=Cleanup();
    const auto resultError=GetLastError();
    if(lifetime.Active()==token)failedCleanups.Observe(GetTickCount64(),{token,before,StackPresence(),preserved},0);
    SetLastError(resultError);
}
// Called on the existing single local VM frame after the unowned/retired seat
// check. The stock post-flow is local even if the other PC leaves the session.
inline bool Hold(void* vm,Scene scene,Id encounter,Id now,Id disconnectedGuest=0){
    const auto token=lifetime.Active();
    if(!token)return false;
    if(encounter&&encounter!=token&&scene==Scene::Encounter){lifetime.Finish(token);return false;}
    static Id previous{},nextSample{};static Recovery recovery;static bool sawFlow{};
    static DetachedScoreInput detached;
    static guest_scores::Watch contents;static GuestBack back;
    if(token!=previous){
        previous=token;nextSample=0;detached={};back={};recovery={};sawFlow=false;contents.NewAttempt(token);
        guest_scores::lastTab.store(-1);
    }
    ++heldFrames;
    const char* blocked=!supported?"unsupported board bindings":!vm?"no VM":!r15_context::OwnsIdleFrame()?"unowned VM frame":nullptr;
    if(blocked){
        detached.Sample(ScoreSurface::Other);
        sampleReader.Reject(blocked);
        if(disconnectedGuest)exitReader.Reject(blocked);
        return true;
    }
    Hud hud{vm};
    if(disconnectedGuest&&scene==Scene::Hub)ServiceGuestBack(hud,token,disconnectedGuest,now,now>=nextSample,back);
    else back={};
    if(scene!=Scene::Hub)detached.Sample(ScoreSurface::Other);
    if(returnSupported&&detached.Watching()){
        bool a{},b{};
        const bool read=hud.Bool(retail::CommandActive,{Sid("continue-button"),6},a)&&
                        (a||hud.Bool(retail::CommandActive,{Sid("continue-button"),0},b));
        if(detached.Press(read,a||b,[]{
            DWORD pid{};
            GetWindowThreadProcessId(GetForegroundWindow(),&pid);
            return pid==GetCurrentProcessId()&&!Hud::StackBody();
        })){
            detachedNextAt.store(now);
            detachedNextToken.store(token);
        }
    }
    if(now<nextSample)return true;
    nextSample=now+200;
    if(scene==Scene::Menu&&!returnSupported&&legacyBack.Claimed(token)&&Hud::AtFrontMenu()){
        ++offlineReturns;lifetime.Finish(token);return false;
    }
    if(scene==Scene::Menu&&Hud::AtRunMenu()){lifetime.Finish(token);return false;}
    if(scene!=Scene::Hub)return true;
    Id state{};bool on{};
    if(hud.Call(retail::State,{Post},state)&&hud.Bool(retail::Boolean,{Sid("in-post-flow?"),Post},on)){
        if(returnFailure.Active()==token&&returnPost.Observe(token,state,on)==PostProgress::Finished)
            returnFailure.Finish(token);
        if(on)sawFlow=true;
        if(sawFlow&&state==Sid("wait-for-encounter-event")&&!on){lifetime.Finish(token);return false;}
    }
    Frame frame{};Incarnation stack{};
    auto surface=ScoreSurface::Other;
    const bool sampled=hud.Sample(token,frame,stack,&surface);
    if(sampled && surface==ScoreSurface::Scores)retirement::Arm(token,stack);
    else if(surface==ScoreSurface::Missing && interaction_history::enabled.load(std::memory_order_relaxed))
        retirement::MissingStack(token,now);
    detached.Sample(surface);
    if(!sampled){recovery={};contents.Interrupt();return true;}
    guest_scores::Service(hud,token,now,frame,stack,contents);
    const auto action=recovery.Step(token,stack,now,frame);
    if(action!=Remedy::None){
        Frame last{};Incarnation again{};
        if(hud.Sample(token,last,again)&&last==frame&&stack==again)hud.Repair(action);
    }
    return true;
}
}
