#pragma once
#include "failed_board.hpp"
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
inline Lifetime lifetime;
inline std::atomic<Id> tutorialFor{};
inline bool supported{};
inline std::atomic<unsigned> heldFrames{},tutorialRetries{},backgroundRequests{},scoreRequests{},showRequests{},focusRequests{};
inline std::atomic<unsigned> offlineBoards{},offlineBacks{},offlineQuits{},offlineQuitRefusals{},offlineReturns{};
inline void Event(Id event,Id encounter,bool paired){
    if(!supported)return;
    if(event==Sid("rogue-run-failed")&&paired)lifetime.Fail(encounter);
    else if(event==Sid("post-flow-complete")){
        const auto token=lifetime.Active();if(!encounter||encounter==token)lifetime.Finish(token);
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
    static bool OnlyResults(Id slot){
        // Retail Process::FirstChild/NextSibling read +30/+38 on the process
        // handle. Include inactive children skipped by the visible-page iterator.
        Id child{};if(!mem::Read(slot+0x30,child))return false;
        for(unsigned i=0;child&&i<12;++i){
            Id body{},parent{},self{},sid{};std::uint8_t flags{};
            if(!mem::Read(child+8,body)||!body||!mem::Read(body+0x80,self)||self!=child||
               !mem::Read(child+0x28,parent)||parent!=slot||!mem::Read(body+0xc0,sid)||
               !mem::Read(body+0xc,flags)||(!(flags&1)&&sid!=ScorePage&&sid!=Background&&
                reinterpret_cast<Id(__fastcall*)(Id)>(mem::game+native_join::pin::PageCast.rva)(body))||
               !mem::Read(child+0x38,child))return false;
        }
        return !child;
    }
    bool Sample(Id token,Frame& f,Incarnation& stack)const{
        Id state{},postState{},top{},cardState{};bool failed{},posting{};
        if(lifetime.Active()!=token||mem::CurrentScene()!=Scene::Hub||
           !Call(retail::State,{Post},postState)||postState!=Sid("show-score")||
           !Bool(retail::Boolean,{Sid("run-failed-post"),Post},failed)||!failed||
           !Bool(retail::Boolean,{Sid("in-post-flow?"),Post},posting)||!posting)return false;
        const auto hud=StackBody();
        if(!hud||!mem::Read(hud+0x80,stack.slot)||!mem::Read(hud+0x94,stack.generation)||!stack.slot||
           !stack.generation||mem::Resolve({stack.slot,stack.generation,0})!=hud)return false;
        int pending{};
        if(!mem::Read(hud+0x1640,pending)||pending<0||pending>10||
           !Call(retail::Top,{Stack,0},top)||!Bool(retail::Contains,{Stack,Score},f.pageOnStack)||
           !Bool(retail::Shown,{Stack},f.stackShown)||
           !Bool(retail::Boolean,{Sid("waiting-for-pause-card?"),Post},f.waitingForCard)||
           !Bool(retail::Boolean,{Sid("allow-continue"),Post},f.allowContinue))return false;
        if(f.waitingForCard&&(!Call(retail::State,{Cards},cardState)||!cardState||
           !Bool(retail::Boolean,{Sid("showing-tutorial"),Cards},f.tutorialShowing)))return false;
        if(!OnlyResults(stack.slot))return false;
        f.transition=pending!=0;f.paused=mem::Paused();f.scoreTop=top==ScorePage;f.backgroundTop=top==Background;f.emptyTop=!top;
        f.tutorialRequest=tutorialFor.load()==token;f.cardsSettled=cardState==Sid("tutorial-pause-cards-completed");
        const auto focused=mem::FocusedWidget();
        const auto topWidget=(f.scoreTop||f.backgroundTop)?Find(top):0;
        if(top&&(!topWidget||!mem::WidgetWithin(topWidget,hud)||!mem::Read(topWidget+0x80,stack.topSlot)||
           !mem::Read(topWidget+0x94,stack.topGeneration)||mem::Resolve({stack.topSlot,stack.topGeneration,0})!=topWidget))return false;
        const bool focusedInside=focused&&mem::WidgetWithin(focused,topWidget);
        f.ourFocus=f.scoreTop&&focusedInside;
        f.foreignFocus=focused&&focused!=hud&&!focusedInside&&
            !mem::WidgetWithin(focused,Find(ScorePage))&&!mem::WidgetWithin(focused,Find(Background));
        return lifetime.Active()==token&&StackBody()==hud&&mem::Resolve({stack.slot,stack.generation,0})==hud&&
            Call(retail::State,{Post},state)&&state==postState;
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
#include "guest_failed_scores_game.inl"

inline bool ExitSurface(const Hud& hud,Id token,Id attempt,Id now,ExitForeground& result){
    const auto signals=guest_scores::signals.Read(token);
    if(!token||!attempt||lifetime.Active()!=token||mem::CurrentScene()!=Scene::Hub||mem::PauseState()!=0||
       !encounter_outcome::journal.FailedScoreTicket(token,attempt,signals.animationStarted))return false;
    Id state{},top{};bool tutorial{},info{};
    if(!hud.Call(retail::State,{Post},state)||(state!=Sid("show-score")&&state!=Sid("run-failed"))||
       !hud.Bool(retail::Boolean,{Sid("showing-tutorial"),Cards},tutorial)||
       !hud.Bool(retail::Boolean,{Sid("waiting-for-score-info?"),Post},info)||
       !hud.Call(retail::Top,{Stack,0},top)||(top&&top!=Background&&top!=ScorePage))return false;
    const auto stack=Hud::StackBody(),page=top?Hud::Find(top):0,focus=mem::FocusedWidget();
    if(!stack||(top&&(!page||!mem::WidgetWithin(page,stack))))return false;
    int pending{};
    const bool foreign=focus&&focus!=stack&&!mem::WidgetWithin(focus,page);
    // An Info pane can be focused inside the score page while that outer page
    // remains in its default state. Its own Back must first close the pane.
    if(!mem::Read(stack+0x1640,pending)||!UnobstructedGuestBoard(tutorial,info,pending,foreign,signals.infoChangedAt,now))return false;
    auto& id=result.widget;
    if(!mem::Read(stack+0x80,id.slot)||!mem::Read(stack+0x94,id.generation)||!id.slot||!id.generation||
       mem::Resolve({id.slot,id.generation,0})!=stack)return false;
    if(page&&(!mem::Read(page+0x80,id.topSlot)||!mem::Read(page+0x94,id.topGeneration)||!id.topSlot||!id.topGeneration||
       mem::Resolve({id.topSlot,id.topGeneration,0})!=page))return false;
    if(top==ScorePage){
        Id pageState{};
        if(!hud.Call(retail::State,{ScorePage},pageState)||pageState!=Sid("default"))return false;
    }
    auto& joinState=native_join::shared;
    std::lock_guard lock(joinState.mutex);
    if(DisconnectedGuestAttempt(joinState.flow,joinState.sessionPresent,joinState.peerFresh,joinState.modalOpen)!=attempt)return false;
    result.top=top;result.postState=state;
    return true;
}
inline void ServiceGuestBack(const Hud& hud,Id token,Id attempt,Id now,bool sample,GuestBack& back,Id& requestedFor){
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
    Id ignored{};
    back.Submitted(now);
    if(hud.Call(retail::QuitToMainMenu,{},ignored)){++offlineQuits;requestedFor=token;}
    else ++offlineQuitRefusals;
}
// Called on the existing single local VM frame after the unowned/retired seat
// check. The stock post-flow is local even if the other PC leaves the session.
inline bool Hold(void* vm,Scene scene,Id encounter,Id now,Id disconnectedGuest=0){
    const auto token=lifetime.Active();
    if(!token)return false;
    if(encounter&&encounter!=token&&scene==Scene::Encounter){lifetime.Finish(token);return false;}
    static Id previous{},nextSample{},requestedFor{};static Recovery recovery;static bool sawFlow{};
    static guest_scores::Watch contents;static GuestBack back;
    if(token!=previous){
        previous=token;nextSample=0;requestedFor=0;back={};recovery={};sawFlow=false;contents.NewAttempt(token);
        guest_scores::lastTab.store(-1);
    }
    ++heldFrames;
    if(!supported||!vm||!r15_context::OwnsIdleFrame())return true;
    Hud hud{vm};
    if(disconnectedGuest&&scene==Scene::Hub)ServiceGuestBack(hud,token,disconnectedGuest,now,now>=nextSample,back,requestedFor);
    else back={};
    if(now<nextSample)return true;
    nextSample=now+200;
    if(scene==Scene::Menu&&requestedFor==token&&Hud::AtFrontMenu()){
        ++offlineReturns;lifetime.Finish(token);return false;
    }
    if(scene==Scene::Menu&&Hud::AtRunMenu()){lifetime.Finish(token);return false;}
    if(scene!=Scene::Hub)return true;
    Id state{};bool on{};
    if(hud.Call(retail::State,{Post},state)&&hud.Bool(retail::Boolean,{Sid("in-post-flow?"),Post},on)){
        if(on)sawFlow=true;
        if(sawFlow&&state==Sid("wait-for-encounter-event")&&!on){lifetime.Finish(token);return false;}
    }
    Frame frame{};Incarnation stack{};
    if(!hud.Sample(token,frame,stack)){recovery={};contents.Interrupt();return true;}
    guest_scores::Service(hud,token,now,frame,stack,contents);
    const auto action=recovery.Step(token,stack,now,frame);
    if(action!=Remedy::None){
        Frame last{};Incarnation again{};
        if(hud.Sample(token,last,again)&&last==frame&&stack==again)hud.Repair(action);
    }
    return true;
}
}
