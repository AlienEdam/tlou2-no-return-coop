#pragma once
#include "grapple_rescue_input.hpp"
#include "rescue_successors_native.hpp"
#include "bystander_performers.hpp"
#include "tw_player_dodge_root.hpp"

namespace standalone::grapple_rescue {
using Action=victim_roots::Action;

inline bool GrabRoles(const Cast& cast,const Action& action){
    std::array<mem::Handle,4> h{};
    return action.instance&&mem::Read(action.instance+0x1108,h)&&SameActor(h[0],cast.actor[2].handle)&&
        SameActor(h[1],cast.actor[1].handle)&&victim_roots::NoActor(h[2])&&victim_roots::NoActor(h[3]);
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
// A diagnostic hypothesis only. Align the two successor tracks to the infected
// at its observed phase. A signed reference, when present, takes precedence.
inline void CompareTurn(rescue_turn::Row& row,const Move& move,unsigned& seen){
    const auto& infected=row.roles[2];
    if(infected.clip==move.clips[2]&&infected.offset&&infected.rendered)
        row.derived=bystander::Solve(*infected.rendered,*infected.offset);
    const auto& reference=row.reference?row.reference:row.derived;
    if(!reference||!bystander::ValidPose(*reference))return;
    for(unsigned i=0;i<3;++i){
        auto& role=row.roles[i];
        if(!role.rendered||!role.offset||(role.clip!=move.clips[i]&&(i||role.clip!=move.intro)))continue;
        role.predicted=bystander::Compose(*reference,*role.offset);
        role.errorDegrees=bystander::Degrees(bystander::Yaw(*role.predicted)-bystander::Yaw(*role.rendered));
        if(role.errorDegrees>=90.f&&!(seen&(1u<<i)))row.firstMismatch|=1u<<i;
    }
    seen|=row.firstMismatch;
}
template<class Controller>
inline bool MovedRoles(const Cast& c,const NativeSync& receipt,bool authority,const Action* held,Controller read){
    const auto& move=receipt.id.grab.Stock(receipt.family);
    bool active=false;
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
               (authority&&(!receipt.entryGeneration||receipt.entryGeneration!=action->generation))))return false;
            active=true;
        }else{
            if(!i||!GrabRoles(c,*action))return false;
            const auto struggle=held?Struggle{held->name,held->generation}:receipt.struggle;
            if(!struggle.Matches(*action))return false;
        }
        if(action!=read(c.actor[i],c.body[i]))return false;
    }
    // Signed playback can be layer-only. The authority needs a live stock role.
    return active||!authority;
}
// Only the mapped resolver may supply a new body. Keep the original identities,
// attempt and deadline, and publish only after a second complete validation.
template<class Resolve,class RolesCurrent,class Route>
inline bool RefreshCast(Cast& prior,bool localVictim,const Attempt& id,Id scope,
        std::atomic<std::shared_ptr<const NativeSync>>& slot,Resolve resolve,RolesCurrent roles,Route route){
    auto receipt=slot.load();
    if(!id.press||!receipt||receipt->scope!=scope||receipt->id!=id||receipt->cast.actor!=prior.actor||
       GetTickCount64()>receipt->through||!route())return false;
    const auto next=resolve();
    if(next.actor!=prior.actor||next==prior||!next.Bound(localVictim)||next!=prior.Resolved()||
       !roles(next,*receipt)||!route()||resolve()!=next||!next.Bound(localVictim)||
       !roles(next,*receipt)||!next.Bound(localVictim)||GetTickCount64()>receipt->through)return false;
    auto refreshed=std::make_shared<NativeSync>(*receipt);
    refreshed->cast=next;
    if(!slot.compare_exchange_strong(receipt,refreshed))return false;
    prior=next;
    return true;
}
template<class Clock,class Controller,class Launch>
inline void RetryVictimSolo(Clock clockNow,Controller controller,Launch launch){
    const auto retry=successors::victimRetry.exchange({});
    if(!retry)return;
    struct Consume {
        std::shared_ptr<const successors::VictimRetry> row;
        ~Consume(){successors::removedRow.compare_exchange_strong(row,{});}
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
    const auto reason=now<retry->requested?"retry clock reversed":now-retry->requested>150?"saved row expired":
        !reservation||!retry->CurrentSource()?"saved row superseded or changed":nullptr;
    if(reason){
        predicate(reason);
        successors::records.VictimPresentation(retry->event.serial,reason,retry->source.move);return;
    }
    auto move=reservation->id.grab.Stock(reservation->family);
    move.entry=reservation->Entry();move.victim=retry->source.move;move.clips[1]=retry->victimClip;
    const auto cast=reservation->cast.Resolved();
    if(!cast.Bound(!reservation->reverse)){
        predicate("seats or generation changed");
        successors::records.VictimPresentation(retry->event.serial,"retry seats or life changed",move.victim);return;
    }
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
