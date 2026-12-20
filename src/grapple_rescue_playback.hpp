#pragma once
#include "grapple_rescue_input.hpp"
#include "rescue_observation.hpp"
#include "rescue_camera_trace.hpp"
#include "rescue_successors_native.hpp"
#include "bystander_performers.hpp"
#include "tw_player_dodge_root.hpp"

namespace standalone::grapple_rescue {
using Action=victim_roots::Action;

inline bool GrabRoles(const Cast& cast,const Action& action,bool allowUnreadable=false,bool* unreadable=nullptr){
    std::array<mem::Handle,4> h{};
    if(unreadable)*unreadable=false;
    if(!action.instance)return false;
    if(!mem::Read(action.instance+0x1108,h)){
        if(unreadable)*unreadable=true;
        return allowUnreadable;
    }
    return SameActor(h[0],cast.actor[2].handle)&&
        SameActor(h[1],cast.actor[1].handle)&&victim_roots::NoActor(h[2])&&victim_roots::NoActor(h[3]);
}
// Included in grapple_rescue. Only the script thread advances playback.
// A constructor can withdraw its exact receipt between script samples.
struct LocalPause {
    using Receipt=std::shared_ptr<const NativeSync>;
    Attempt id{};
    Id lastIntro{};
    bool retired{},playing{};
    std::atomic<bool> paired{};
    std::atomic<Receipt> published;
    std::atomic<Id> through{};
    void Interrupt(Receipt current){published.compare_exchange_strong(current,{});}
    void Stop(){published.store({});retired=true;}
    void Reset(){Stop();id={};lastIntro=0;paired=playing=retired=false;}
    void Sample(const Receipt& receipt,Id now,Id end,bool intro,bool successor,bool interrupted){
        if(!receipt){if(id.press&&!retired)Stop();return;}
        if(id!=receipt->id){Reset();id=receipt->id;}
        if(retired)return;
        if(interrupted||now>end||(playing&&(!published.load()||now>through.load())))return Stop();
        if(successor)paired=true;
        else if(paired)return Stop();
        else if(intro)lastIntro=now;
        else if(!lastIntro)return; // START or allocation alone never starts a grace period.
        else if(now-lastIntro>120)return Stop();
        through.store((std::min)(end,paired?now+350:lastIntro+120));
        if(!playing){published.store(RescueOrigin(receipt));playing=true;}
        else if(published.load()!=RescueOrigin(receipt))Stop();
    }
};
inline LocalPause ownerPause,observerPause;
inline std::mutex witnessChange;

struct HeldObserver {
    Grab grab{};Cast cast{};Action hold{};Attempt active{};
    Id seen{},seq{},retired{},gateSequence{};
    std::string_view gateReason{};
    bool assisted{},victimIssued{};
    unsigned enemyGeneration{},tries{};
    Family family{};
    Id pending{},deadline{},scope{},loop{},episode{},enemyAction{};
    Grab alternate{};
    bool sent{},freed{};
    void Retire(Id press){
        retired=(std::max)(retired,press);
        pending=deadline=tries=0;sent=false;
    }
    bool Released(const Message& m){
        if(m.step!=Step::Released)return false;
        if(m.id.press>=pending)Retire(m.id.press);
        seq=m.sequence;return true;
    }
    std::optional<Pose> signedStart{};
    std::array<Id,3> clips{},ours{},adjusted{};
};
inline bool SameHeldGeneration(const Action& recorded,const Action& current){
    return recorded.instance&&current.instance&&recorded.name==current.name&&recorded.generation&&
        recorded.generation==current.generation;
}
// The physical victim witnessed this hold. Resolve only its original infected
// handle. A scene lookup alone cannot substitute another body or renew a save.
inline bool SameWitness(const HeldObserver& p,const Cast& resolved){
    return p.grab&&p.hold.generation&&p.cast.actor==resolved.actor&&
        resolved.Bound(true);
}
inline bool OwnsWitness(const HeldObserver& p,Id scope,const std::shared_ptr<const NativeSync>& current){
    return current&&current->reverse&&current->scope==scope&&current->id==p.active&&
        current->cast==p.cast&&p.active.grab==p.grab;
}
inline bool MoveReceipt(std::atomic<LocalPause::Receipt>& slot,LocalPause::Receipt current,const Cast& cast){
    auto next=*current;next.cast=cast;next.pauseOrigin=RescueOrigin(current);
    const auto moved=std::make_shared<const NativeSync>(next);
    std::lock_guard change(witnessChange);
    return slot.compare_exchange_strong(current,moved);
}
inline bool PublishWitness(const HeldObserver& p,const Cast& resolved,Id scope,std::atomic<LocalPause::Receipt>& published){
    if(!SameWitness(p,resolved))return false;
    if(!p.active.press||p.cast==resolved)return true;
    const auto current=published.load();
    return OwnsWitness(p,scope,current)&&MoveReceipt(published,current,resolved);
}
inline bool FollowWitness(HeldObserver& p,const Cast& resolved,Id scope,
                          std::atomic<std::shared_ptr<const NativeSync>>& published){
    if(!PublishWitness(p,resolved,scope,published))return false;
    p.cast=resolved;
    return true;
}

// Resolve a moved grabber before deciding whether to continue or fade.
// A final lookup is local to cleanup. It never republishes the reservation.
template<class Resolve,class Controller,class Fade>
inline void ServiceHeldObserver(HeldObserver& p,Id scope,Id now,const Message& reply,
        std::atomic<std::shared_ptr<const NativeSync>>& published,bool liveRoute,
        Resolve resolve,Controller controller,Fade fade){
    if(!p.active.press)return;
    const bool ending=!liveRoute||now-p.seen>350||
        (reply.hostDecision&&reply.id==p.active&&reply.step==Step::Released);
    auto cleanup=p.cast;
    if(liveRoute&&!p.cast.Bound(true)){
        const auto resolved=resolve();
        if(!ending){
            if(FollowWitness(p,resolved,scope,published))return;
        }else if(SameWitness(p,resolved)&&OwnsWitness(p,scope,published.load())){
            cleanup=resolved;
        }
    }else if(!ending)return;
    turn::Lost(p.cast,p.active,scope,true,"phase","physical victim playback ended");
    for(unsigned i=0;i<3;++i){
        const auto& actor=cleanup.actor[i];
        const auto body=cleanup.body[i];
        if(!p.ours[i]||!actor.Matches(body))continue;
        const auto action=controller(actor,body);
        if(action&&!action->instance&&actor.Matches(body))fade(actor.id,p.ours[i],.12f);
    }
    rescue_camera_trace::history.End({scope,p.active.grab.token,p.active.press,true},GetTickCount64(),"victim-end");
    journal.Note("physical victim released presentation",scope,p.active);
    p.retired=(std::max)(p.retired,p.active.press);
    ChangeRescue(GetTickCount64(),{p.active.grab},[&]{
        p.active={};p.victimIssued=false;p.signedStart.reset();p.clips={};p.ours={};p.adjusted={};published.store({});
    });
}

inline bool RoleAction(const Cast& c,unsigned i,const Action& a,const Move& m,Id& clip){
    const unsigned slot=i==2?1:0;
    if(!a.instance||!(i==0?(a.name==m.sync||a.name==m.entry):i==1?a.name==m.victim:a.name==m.sync))return false;
    const auto def=tw_player_dodge_root::CurrentDefinition(a);std::array<mem::Handle,4> handles{};
    const auto expected=i==0&&a.name==m.entry?m.intro:m.clips[i];
    return mem::Read(a.instance+0x1108,handles)&&SameActor(handles[slot],c.actor[i].handle)&&
        (i!=1||(SameActor(handles[1],c.actor[2].handle)&&!handles[2].slot&&!handles[2].generation&&!handles[3].slot&&!handles[3].generation))&&
        (a.name!=m.sync||(SameActor(handles[0],c.actor[0].handle)&&SameActor(handles[1],c.actor[2].handle)))&&
        bystander::DefinitionTrack(def,slot,clip)==bystander::TrackState::Authored&&clip==expected;
}
template<class Controller>
inline bool RetryRoles(const Cast& c,const NativeSync& receipt,Controller read){
    const auto& move=receipt.id.grab.Stock(receipt.family);
    for(unsigned i=0;i<3;++i){
        const auto action=read(c.actor[i],c.body[i]);
        if(!action)return false;
        if(!action->instance)continue;
        Id clip{};
        if(RoleAction(c,i,*action,move,clip)){
            std::array<mem::Handle,4> slots{};
            if(!action->generation||!mem::Read(action->instance+0x1108,slots)||
               !victim_roots::NoActor(slots[2])||!victim_roots::NoActor(slots[3]))return false;
            if(!i&&action->name==move.entry&&(!SameActor(slots[1],c.actor[2].handle)||
               !receipt.entryGeneration||receipt.entryGeneration!=action->generation))return false;
        }else{
            if(!i||!GrabRoles(c,*action))return false;
            if(!receipt.struggle.Matches(*action))return false;
        }
        if(action!=read(c.actor[i],c.body[i]))return false;
    }
    return true;
}
// Handback can leave all slots empty. Any occupied slot must still be
// an exact role from this fight, including the original intro generation.
template<class Controller>
inline bool RetryCastCurrent(const successors::VictimRetry& retry,const Cast& cast,const Action& before,Controller read){
    const auto& receipt=*retry.owner;
    if(!retry.CurrentSource()||cast.actor!=receipt.cast.actor||!cast.Bound(!receipt.reverse)||
       !RetryRoles(cast,receipt,read))return false;
    const auto action=read(cast.actor[1],cast.body[1]);
    return action&&*action==before&&(!before.instance||(receipt.struggle.Matches(before)&&GrabRoles(cast,before)))&&
           cast.Bound(!receipt.reverse)&&retry.CurrentSource();
}
template<class Clock,class Controller,class Launch>
inline void RetryVictimSolo(Clock clockNow,Controller controller,Launch launch){
    const auto retry=successors::victimRetry.exchange({});
    if(!retry)return;
    struct Consume {
        std::shared_ptr<const successors::VictimRetry> row;
        ~Consume(){
            auto expected=row;
            successors::watchedRow.compare_exchange_strong(expected,{});
            successors::removedRow.compare_exchange_strong(row,{});
        }
    } consume{retry};
    // A constructor can publish during this script tick, after its initial clock read.
    const Id now=clockNow();
    const auto& reservation=retry->owner;
    const auto predicate=[&](const char* why){
        successors::records.Update(retry->event,[&](successors::Row& row){
            row.retryAge=now>=retry->requested?now-retry->requested:0;
            row.retryPredicate=why;row.afterRemoval=successors::removedRow.load()==retry;
        });
    };
    const auto cast=reservation?reservation->cast.Resolved():Cast{};
    if(reservation&&!cast.Bound(!reservation->reverse)){
        turn::Lost(reservation->cast,reservation->id,reservation->scope,!reservation->reverse,
            "saved retry","saved-player retry refused");
        predicate("saved cast no longer bound");
        successors::records.VictimPresentation(retry->event.serial,"retry cast changed",retry->source.move);return;
    }
    const auto reason=now<retry->requested?"retry clock reversed":now-retry->requested>150?"saved row expired":
        !reservation||!retry->CurrentSource()?"saved row superseded or changed":nullptr;
    if(reason){
        predicate(reason);
        successors::records.VictimPresentation(retry->event.serial,reason,retry->source.move);return;
    }
    auto move=reservation->id.grab.Stock(reservation->family);
    move.entry=reservation->Entry();move.victim=retry->source.move;move.clips[1]=retry->victimClip;
    const auto current=controller(cast);
    Id clip{};
    const auto blocked=!retry->CurrentSource()?"source changed after controller read":
        !current?"saved controller unreadable":
        !current->instance||RoleAction(cast,1,*current,move,clip)?nullptr:
        !reservation->struggle.Matches(*current)?"other action or struggle generation":
        !GrabRoles(cast,*current)?"struggle participants changed":nullptr;
    predicate(blocked?blocked:"admitted to saved-player checks");
    if(blocked){
        successors::records.VictimPresentation(retry->event.serial,blocked,move.victim);return;
    }
    launch(*retry,move,retry->event.serial,retry->requested+150);
}
}
