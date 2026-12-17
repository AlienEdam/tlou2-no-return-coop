#pragma once
#include "grapple_rescue_input.hpp"
#include "rescue_successors_native.hpp"
#include "bystander_performers.hpp"
#include "bystander_clips.hpp"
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
// Only an unparented frame is already in the requested space. Never call
// the cache-updating native world getter on an observed return address.
template<class Api>
inline rescue_turn::Sample ObserveOffset(const Api& api,Id entity,Id clip,float phase){
    bystander::clips::BoundFrame input{},value{};
    Id result{};
    if(!api.ExpectedFrame(entity,clip,input,phase,result)||!result||!mem::Read(result,value)||
       value.tag[0]!=0x7fcccccc||value.tag[1]!=0x7fcccccc||value.binding||!bystander::ValidPose(value.local))return {};
    return value.local;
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
inline bool MovedRoles(const Cast& c,const NativeSync& receipt,bool authority,const Action* held,Controller read,bool requireActive=true){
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
    return active||!authority||!requireActive;
}
inline bool SameRescueLife(const nr_enemy::View& v,const nr_enemy::Link& link,const Target& target){
    return r97_melee::Bound(v)&&!v.killed&&!v.peerKilled&&v.key.spawner==target.spawner&&v.key.occurrence==target.occurrence&&
        v.key.run==link.run&&v.key.encounter==link.encounter&&
        v.key.id==(link.host?target.host:target.guest)&&v.peerId==(link.host?target.guest:target.host);
}
// Constructor callback: use the signed occurrence and guarded controller/handle
// reads. No script VM or writes to the script thread's presentation state.
template<class Route,class View,class Controller>
inline bool AdmitStockPair(const std::shared_ptr<const NativeSync>& armed,void* args,Id scope,
        const nr_enemy::Link& link,Route route,View view,Controller read){
    if(!armed||!armed->id.press||armed->scope!=scope)return false;
    const auto& g=armed->id.grab;
    const auto valid=[&](const Cast& c){
        return GetTickCount64()<=armed->through&&route()&&SameRescueLife(view(g.target),link,g.target)&&
            c.actor[2].id==(link.host?g.target.host:g.target.guest)&&c.Bound(!armed->reverse)&&
            SyncDefinition(args,c,g.Stock(armed->family));
    };
    const auto* event=successors::activeRequest.Any()?successors::activeRequest.Current():nullptr;
    const auto exact=[&]{
        if(!event||!event->pairOwner||event->descriptor!=args)return false;
        const auto& from=*event->pairOwner;
        return from.id==armed->id&&from.scope==scope&&from.entryGeneration==armed->entryGeneration&&
            from.Entry()==armed->Entry()&&from.reverse==armed->reverse&&from.family==armed->family&&
            from.cast.actor==armed->cast.actor&&nativeSync.load()==armed&&event->PairedSource(*armed,scope);
    };
    if(event&&event->pairOwner&&!exact())return false;
    if(armed->cast.Bound(!armed->reverse))return valid(armed->cast);
    // The verified row itself witnesses the live intro through normal slot
    // handback. Do not require a successor that is still being constructed.
    if(!exact())return false;
    const auto fresh=armed->cast.Resolved();
    return valid(fresh)&&MovedRoles(fresh,*armed,true,nullptr,read,false)&&
        fresh==armed->cast.Resolved()&&valid(fresh)&&MovedRoles(fresh,*armed,true,nullptr,read,false)&&
        exact()&&fresh.Bound(!armed->reverse);
}
// Handback can leave all slots empty. Any occupied slot must still be
// an exact role from this fight, including the original intro generation.
template<class Controller>
inline bool RetryCastCurrent(const successors::VictimRetry& retry,const Cast& cast,const Action& before,Controller read){
    const auto& receipt=*retry.owner;
    if(!retry.CurrentSource()||cast.actor!=receipt.cast.actor||!cast.Bound(!receipt.reverse)||
       !MovedRoles(cast,receipt,true,nullptr,read,false))return false;
    const auto action=read(cast.actor[1],cast.body[1]);
    return action&&*action==before&&(!before.instance||(receipt.struggle.Matches(before)&&GrabRoles(cast,before)))&&
           cast.Bound(!receipt.reverse)&&retry.CurrentSource();
}
struct Presentation {
    Attempt id{};Cast cast{};std::array<Id,3> clips{},ours{};
    Id seen{},lastPacket{};std::array<Id,3> adjusted{};unsigned previousMask{},marks{};
    RescueDraws lastDraw{};unsigned lastMeasured{};
    bool lease{};Family family{Family::Knife};
};
template<class Resolve,class Compatible,class Begin>
inline bool OpenHelperPresentation(Presentation& visual,const Cast& c,const Message& msg,Id scope,Id now,
        Resolve resolve,Compatible compatible,Begin begin){
    if(!msg.Fresh(now,OfferLife)||!c.Bound(false)||resolve()!=c||!compatible())return false;
    if(!visual.id.press){
        if(msg.step!=Step::Phase)return false;
        begin();
        visual.id=msg.id;visual.cast=c;visual.family=msg.family;
        observerSync.store(std::make_shared<const NativeSync>(NativeSync{scope,now+30000,msg.id,c,msg.family}));
    }
    return true;
}
// Only the mapped resolver may supply a new body. Repeat all checks
// before using the result. A first phase has no visual publication yet.
template<class Resolve,class RolesCurrent,class Route>
inline std::optional<Cast> VerifiedMove(const Cast& prior,bool localVictim,const NativeSync& receipt,
        Resolve resolve,RolesCurrent roles,Route route){
    if(!receipt.id.press||receipt.cast.actor!=prior.actor||GetTickCount64()>receipt.through||!route())return {};
    const auto next=resolve();
    if(next.actor!=prior.actor||next==prior||!next.Bound(localVictim)||next!=prior.Resolved()||
       !roles(next,receipt)||!route()||resolve()!=next||!next.Bound(localVictim)||
       !roles(next,receipt)||!next.Bound(localVictim)||GetTickCount64()>receipt.through||!route())return {};
    return next;
}
template<class Resolve,class RolesCurrent,class Route>
inline bool RefreshCast(Cast& prior,bool localVictim,const Attempt& id,Id scope,
        std::atomic<std::shared_ptr<const NativeSync>>& slot,Resolve resolve,RolesCurrent roles,Route route){
    auto receipt=slot.load();
    if(!receipt||receipt->scope!=scope||receipt->id!=id)return false;
    const auto next=VerifiedMove(prior,localVictim,*receipt,resolve,roles,route);
    if(!next)return false;
    auto refreshed=std::make_shared<NativeSync>(*receipt);
    refreshed->cast=*next;
    if(!slot.compare_exchange_strong(receipt,refreshed))return false;
    prior=*next;
    return true;
}
// Use one checked cast for both consumers. START alone never opens a visual
// lease. RELEASE may carry one last reference for the already playing attempt.
template<class Resolve,class Roles,class Route,class PresentPair,class PresentSolo,class Refuse>
inline void HelperPresentation(const HelperChoice& input,const Cast& reserved,Presentation& visual,
        const Message& reply,Id now,Id scope,bool reference,Resolve resolve,Roles roles,Route route,
        PresentPair pair,PresentSolo solo,Refuse refuse){
    if(!reply.sequence||!reply.id.press||reply.id!=input.current)return;
    const bool phase=input.state==Step::Started&&reply.step==Step::Phase;
    const bool final=input.state==Step::Released&&reply.step==Step::Released&&reference&&reply.reference&&visual.id==reply.id;
    if(!phase&&!final)return;
    const bool active=visual.id==reply.id;
    if(active&&(visual.cast.actor!=reserved.actor||visual.family!=reply.family)){refuse();return;}
    Cast current=active?visual.cast:reserved;
    if(!current.Bound(false)){
        if(!reply.Fresh(now,OfferLife)){refuse();return;}
        if(active){
            if(!RefreshCast(current,false,reply.id,scope,observerSync,resolve,roles,route)){refuse();return;}
            visual.cast=current;
        }else{
            const NativeSync first{scope,now+OfferLife,reply.id,reserved,reply.family};
            const auto next=VerifiedMove(reserved,false,first,resolve,roles,route);
            if(!next){refuse();return;}
            current=*next;
        }
    }
    pair(current);
    if(phase)solo(current);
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
