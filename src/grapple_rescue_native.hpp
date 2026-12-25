#pragma once
#include "prone_query.hpp"
#include "bystander_native.hpp"
#include "partner_grab_prompt.hpp"
#include "coop_revive.hpp"
#include "encounter_spawn_native.hpp"
#include "rescue_camera_target.hpp"
#include "tw_player_locator.hpp"
#include "tw_player_root_commit.hpp"
#include "human_draw_posture.hpp"
#include "rescue_reference_native.hpp"
#include "rescue_helper_trace.hpp"
#include "rescue_grant_history.hpp"

namespace standalone::grapple_rescue {
namespace bn=bystander::native;
namespace pd=player_dodge;
using Script=bystander::clips::Script;
using Roles=bystander::RescueRole;
inline Id runtimeScope{},lastOffer{},lastPhase{};
inline void WatchDamage(const Attempt& id,const Cast& cast,Family family,bool host,Id now){
    if(!interactions::enabled)return;
    const auto& t=id.grab.target;const auto& move=id.grab.Stock(family);
    rescue_damage::Arm({runtimeScope,id.grab.token,id.press,now,move.entry,move.sync,
        {t.spawner,t.occurrence,t.guest,t.host},cast.actor[2],cast.actor[0],host,id.grab.victimHost,true});
}
#include "rescue_turn_native.inl"
#include "rescue_alignment_native.inl"
inline rescue_camera_trace::Key ViewKey(const Attempt& id,bool victim){
    return {runtimeScope,id.grab.token,id.press,victim};
}
inline void WatchView(const Attempt& id,bool victim,Id now){
    if(impact::ring.enabled)rescue_camera_trace::history.Begin(ViewKey(id,victim),now);
}
inline HoldLifetime lifetime;
inline OwnerChoice owner,hostHelperOwner;
struct Live {
    Grab grab{};Cast cast{};Action action{};Id episode{};
    Family family{Family::Knife};bool localVictim{true};bool guestWitness{};
    Action saveEntry{};partner_grab_prompt::SaveCursor callback{};
    Id witnessWire{},approachEpisode{};
    void BindObserved(HoldLifetime& span,bool sharedAction,bool adjacent){
        grab=span.Bind(grab,cast.actor,action,episode,sharedAction,adjacent);
        approachEpisode=grab?span.approachEpisode:0;
    }
    HostHold Identity(Assist assist)const{
        // Only host-victim assistance needs an echo of the first advertised
        // value. The real owner episode still fences the live commit.
        const Id key=grab.victimHost&&assist!=Assist::Off&&approachEpisode?approachEpisode:
            (episode?episode:grab.token);
        return {key,cast.actor[2].handle.generation};
    }
    RescuePress Offer(HoldLifetime& span,bool assisted){
        const auto mode=assisted?Assist::Admitted:Assist::Off;
        const auto stamp=Identity(mode);
        if(assisted&&grab.victimHost)span.approachEpisode=approachEpisode=stamp.episode;
        return {stamp,0,{},mode};
    }
};
inline Live live,started;
inline Cast ResolveCast(void* vm,const nr_enemy::Link& link,const Target& target,bool localVictim,const char** failure=nullptr){
    const auto fail=[&](const char* why){if(failure)*failure=why;return Cast{};};
    Cast c;const auto v=enemies::book.TrialView(target.spawner,target.occurrence);
    if(!SameRescueLife(v,link,target))return fail("scene life changed");
    const auto enemy=enemies::Resolve(vm,v.key);const unsigned victim=localVictim?0:1;
    c.body={mem::Player(1-victim),mem::Player(victim),enemy.actor};
    for(unsigned i=0;i<3;++i)c.actor[i]=guest_combat::Identify(c.body[i]);
    if(c.actor[2].id!=v.key.id)return fail("scene grabber unresolved");
    if(c.actor[2].handle.generation!=enemy.generation)return fail("scene generation changed");
    if(!r20_off_guard::Infected(c.body[2]))return fail("scene actor not infected");
    if(!c.Bound(localVictim))return fail("scene cast unbound");
    if(!animation::OwnedEncounterPartner(mem::Seat(1),mem::Player(1),link.run))return fail("partner ownership lost");
    return c;
}
inline bool SignedGuestHold(const Live& l,const Message& witness,Id now,Id& episode,Id* wire=nullptr){
    const auto& c=l.cast;
    if(l.localVictim || witness.id.grab!=l.grab || !c.Bound(false))return false;
    const auto lease=bystander::Enemy(c.body[2]);
    if(!lease || lease->scope!=runtimeScope || lease->roles!=3 || lease->victim!=0 || lease->grabReturnStarted ||
       !lease->wire || lease->action!=lease->stage.action ||
       lease->copy!=c.body[1] || lease->playerHandle!=c.actor[1].handle ||
       lease->infectedHandle!=c.actor[2].handle || lease->copyId!=c.actor[1].id ||
       lease->enemyId!=c.actor[2].id || !GuestHoldMatches(witness,lease->stage,now))return false;
    if(wire)*wire=lease->wire;
    episode=lease->stage.action;
    return true;
}
inline bool StillGrabbed(const Live& l,bool* sharedAction=nullptr){
    if(l.guestWitness){
        Id episode{};
        return SignedGuestHold(l,channel.Latest(runtimeScope,0),GetTickCount64(),episode) && episode==l.episode;
    }
    if(!l.cast.Bound(l.localVictim))return false;
    const auto v=pd::StageController(l.cast.actor[1],l.cast.body[1]),e=pd::StageController(l.cast.actor[2],l.cast.body[2]);
    if(!v||!e||!v->instance||v->instance!=l.action.instance||v->generation!=l.action.generation||
       v->name!=l.action.name||e->name!=v->name||!GrabRoles(l.cast,*v)||!GrabRoles(l.cast,*e))return false;
    if(sharedAction)*sharedAction=*v==*e;
    return true;
}
inline Id OwnerEpisode(const nr_enemy::View& v,const Live& hold){
    namespace vr=victim_roots;
    if(v.slot>=vr::Slots)return 0;
    std::lock_guard lock(vr::sourcesLock);
    const auto& source=vr::sources[v.slot];
    if(source.scope!=runtimeScope||source.move.ended||source.move.name!=hold.action.name||
       source.link.host!=hold.grab.victimHost||source.pair.enemy!=v.key||source.pair.peer!=v.peerId||
       source.pair.attacker!=hold.cast.actor[2]||source.pair.defender!=hold.cast.actor[1]||
       source.action.instance!=hold.action.instance||source.action.generation!=hold.action.generation)return 0;
    return source.move.episode;
}
// The stock open and wall saves test the authored struggle events 218 and
// 215. Identify the held role by the current definition and actor handles so
// new infected moves carrying either stock event use the same route.
inline std::optional<Variant> RescueVariant(const Action& action,bool generic,bool* outside=nullptr){
    // Dialogue needs positive evidence of an exit. Failed reads leave it unknown.
    if(outside)*outside=false;
    if(!generic){
        const auto& layouts=partner_grab_prompt::Layouts;
        if(action.name!=layouts[0].move&&action.name!=layouts[1].move){
            if(outside)*outside=true;
            return {};
        }
        partner_grab_prompt::Grab g{};
        if(!partner_grab_prompt::ReadGrab(action.instance,g)||g.layout==&partner_grab_prompt::Layouts[2])return {};
        return g.layout==&partner_grab_prompt::Layouts[1]?Variant::Wall:Variant::Open;
    }
    const auto def=tw_player_dodge_root::CurrentDefinition(action);
    Id list{},rows{},type{};std::uint32_t count{};
    if(!def||!mem::Read(def+0x10,type))return {};
    if(type!=partner_grab_prompt::GrabType){
        if(outside)*outside=true;
        return {};
    }
    if(!mem::Read(def+0xb0,list)||!list||!mem::Read(list,count)||!count||count>256||
       !mem::Read(list+8,rows)||!rows||rows>UINTPTR_MAX-0x38ull*count)return {};
    std::optional<Variant> variant;
    for(unsigned i=0;i<count;++i){
        std::uint8_t kind{};
        if(!mem::Read(rows+0x38ull*i+0x10,kind))return {};
        if(kind!=218&&kind!=215)continue;
        const auto match=kind==218?Variant::Open:Variant::Wall;
        if(variant&&*variant!=match)return {};
        variant=match;
    }
    if(outside)*outside=!variant;
    return variant;
}
inline Live ObserveGrab(void* vm,const nr_enemy::Link& link,bool localVictim=true,bool generic=false,const char** gate=nullptr){
    const auto missing=[&](const char* why){if(gate)*gate=why;return Live{};};
    const auto body=mem::Player(localVictim?0:1);const auto victim=guest_combat::Identify(body);
    const auto action=pd::StageController(victim,body);
    const auto frame=ordinary_transition::Frame();
    const auto priorFrame=std::exchange(lifetime.witnessFrame,0);
    const bool adjacent=priorFrame&&frame>=priorFrame&&frame-priorFrame<=1;
    if(!action||!action->instance){
        // One role can lose its controller for a tick while stock rebuilds the other. This
        // witness may bridge identity only; an offer or commit still needs both live roles.
        if(adjacent&&lifetime.grab&&lifetime.grab.victimHost==(link.host==localVictim)){
            const auto heldCast=ResolveCast(vm,link,lifetime.grab.target,localVictim);
            if(heldCast.actor!=lifetime.actors||!heldCast.Bound(localVictim)){lifetime.End();return missing("held cast changed");}
            const auto infected=pd::StageController(heldCast.actor[2],heldCast.body[2]);
            if(infected&&infected->name==lifetime.action.name&&GrabRoles(heldCast,*infected)&&
               RescueVariant(*infected,generic)){
                lifetime.witnessFrame=frame;return missing(action?"empty victim with holder":"unreadable victim with holder");
            }
        }
        if(action)lifetime.End();
        return missing(action?"empty victim controller":"unreadable victim controller");
    }
    const auto variant=RescueVariant(*action,generic);
    if(!variant){lifetime.End();return missing("struggle definition absent or unverified");}
    std::array<mem::Handle,2> h{};
    if(!mem::Read(action->instance+0x1108,h))return missing("struggle roles unreadable");
    if(!SameActor(h[1],victim.handle))return missing("struggle victim changed");
    const auto enemy=guest_combat::Identify(mem::Resolve(h[0]));if(!enemy.id)return missing("grabber unresolved");
    const auto v=enemies::FindActor(enemy);
    Target target{v.key.spawner,link.host?v.key.id:v.peerId,link.host?v.peerId:v.key.id,v.key.occurrence};
    Live next{{target,0,*variant,link.host==localVictim},ResolveCast(vm,link,target,localVictim),*action};
    next.localVictim=localVictim;
    bool sharedAction=false;
    if(!StillGrabbed(next,&sharedAction)){
        if(adjacent&&lifetime.grab.target==target&&lifetime.actors==next.cast.actor&&
           lifetime.action.name==action->name&&next.cast.Bound(localVictim)&&GrabRoles(next.cast,*action))lifetime.witnessFrame=frame;
        return missing("live struggle pair unverified");
    }
    next.episode=OwnerEpisode(v,next);
    next.BindObserved(lifetime,sharedAction,adjacent);
    if(!next.grab&&gate)*gate="hold identity or owner episode unavailable";
    lifetime.witnessFrame=frame;
    return next;
}
inline Reach BodyReach(const Cast& c,bool* byApproach=nullptr){
    Pose helper{},enemy{};
    if(pd::ReadPlacementBody(c.body[0],helper)&&pd::ReadPlacementBody(c.body[2],enemy))return MeasureReach(helper,enemy,byApproach);
    return Reach::Unmeasured;
}
inline Reach DisplayedReach(const Cast& c,RescueDraws& draws,bool* byApproach=nullptr){
    if(!bn::Displayed(c.actor[0],c.body[0],draws[0].world)||
       !bn::Displayed(c.actor[2],c.body[2],draws[2].world))return Reach::Unmeasured;
    return MeasureReach(draws[0].world,draws[2].world,byApproach);
}
inline Reach OwnerReach(const Cast& c){
    const auto body=BodyReach(c);
    if(body!=Reach::Unmeasured)return body;
    RescueDraws displayed{};
    return DisplayedReach(c,displayed);
}
inline const char* HelperRefusal(const Cast& c,bool* targetOnly=nullptr,Id* actionName=nullptr){
    const auto current=pd::StageController(c.actor[0],c.body[0]);
    if(!current)return "helper melee controller unreadable";
    if(actionName)*actionName=current->name;
    return HelperActionRefusal(c,*current,targetOnly);
}
// A search can try several moves. A later move cannot undo a previous call.
struct PressSearch {
    bool issued{},resample{};
    std::array<search_capture::Key,3> tickets{};
    void Record(const Live& hold,const nr_enemy::Link& link,Id scope,Id press)const{
        for(const auto ticket:tickets)if(ticket)
            rescue_fit::Finish(ticket,rescue_reference::Make(hold,link,scope,press));
    }
    void FinishMove(bool invoked,bool wait){
        issued|=invoked;
        resample=wait;
    }
    bool Wait(OwnerChoice& ownerChoice,const OwnerChoice& previous,Step result,bool granted)const{
        if(issued||!resample||result!=Step::Ordinary||!granted)return false;
        ownerChoice=previous;
        return true;
    }
};
inline bool SprintOccupied(const Message& request,const std::optional<Action>& action){
    return request.step==Step::Request&&request.hostHold&&request.hostHold->sprint&&action&&action->instance;
}
inline const char* SprintController(const std::optional<Action>& action){
    if(!action)return Name(Refusal::Controller);
    return action->instance?Name(Refusal::Occupied):nullptr;
}
struct StartContext {const Live& grab;const nr_enemy::Link& link;Id scope,deadline;Family family;std::optional<RescuePress> press{};std::optional<RangeSample>* range{};
    const Message* request{};
    std::optional<Pose> checkedFloor{};
    mutable std::shared_ptr<const NativeSync> armed{},previousPending{},previousSync{};
    mutable ContactFit fit{};
    mutable bool resample{};
    bool invoked{};
    mutable std::optional<RangeSample> initial{},predicate{};
    mutable const char* missingPredicatePose{};
    mutable const char* missingPlacement{};
    bool checkingAfterRangeFailure{};
    mutable bool promoted{};Action saveEntry{};rescue_event::OwnerOffer ownerOffer{};partner_grab_prompt::SaveCursor callback{};
};
inline std::atomic<std::shared_ptr<const NativeSync>> pendingSync;
inline void SelectedEntry(const void* raw,const Attempt& id){
    const auto& ctx=*static_cast<const StartContext*>(raw);
    ctx.armed=std::make_shared<const NativeSync>(NativeSync{ctx.scope,GetTickCount64()+30000,id,ctx.grab.cast,ctx.family,!ctx.grab.localVictim});
    ctx.previousPending=pendingSync.exchange(ctx.armed);
    journal.Note("stock rescue entry selected",ctx.scope,id,id.grab.Stock(ctx.family).entry,
                 ctx.grab.cast.Ids(),ctx.grab.cast.Gens(),nullptr,nullptr,nullptr,{},true);
}
inline void ArmSync(const void* raw,const Attempt&){
    const auto& ctx=*static_cast<const StartContext*>(raw);
    if(ctx.armed&&pendingSync.load()==ctx.armed&&!ctx.promoted){
        ctx.previousSync=nativeSync.exchange(ctx.armed);ctx.promoted=true;
    }
}
inline bool AllowsStockPair(const std::shared_ptr<const NativeSync>& armed,void* args,Id scope){
    if(!armed||armed->scope!=scope||GetTickCount64()>armed->through||!armed->cast.Bound(!armed->reverse)){
        if(armed&&armed->scope==scope&&SyncDefinition(args,armed->cast,armed->id.grab.Stock(armed->family)))
            turn::Lost(armed->cast,armed->id,scope,!armed->reverse,"row 5","paired exception declined");
        return false;
    }
    const auto& g=armed->id.grab;const auto link=enemies::CurrentLink();
    const auto v=enemies::book.TrialView(g.target.spawner,g.target.occurrence);
    return r97_melee::SameRoute(link,scope,GetTickCount64())&&(link.host==g.victimHost||(link.host&&r97_melee::playerDodges.SupportsHostRescue(scope)))&&r97_melee::Bound(v)&&!v.killed&&!v.peerKilled&&
        v.key.id==armed->cast.actor[2].id&&v.peerId==(link.host?g.target.guest:g.target.host)&&SyncDefinition(args,armed->cast,g.Stock(armed->family));
}
inline bool AllowSync(void* args,Id scope){
    return AllowsStockPair(nativeSync.load(),args,scope)||AllowsStockPair(pendingSync.load(),args,scope);
}
inline const char* VerifyLiveCommit(const StartContext& r,const nr_enemy::View& v,Id now){
    const auto& c=r.grab.cast;
    if(!r97_melee::SameRoute(r.link,r.scope,now))return "rescue encounter changed";
    if(!r97_melee::Bound(v)||v.killed||v.peerKilled||v.key.id!=c.actor[2].id||
       v.peerId!=(r.link.host?r.grab.grab.target.guest:r.grab.grab.target.host))return "infected binding changed";
    if(!StillGrabbed(r.grab)||(!r.grab.guestWitness&&r.grab.episode&&OwnerEpisode(v,r.grab)!=r.grab.episode))return "victim hold changed";
    Reach reach{};
    if(r.press){
        if(!r.link.host||r.press->hold!=r.grab.Identity(r.press->assist))
            return "grab token changed";
        const auto seats=coop_revive::channel.Inspect(now);
        if((r.grab.localVictim?seats.remoteDown:seats.localDown)||seats.terminal)return "helper dead or downed";
        if(r.grab.localVictim?seats.localDown:seats.remoteDown)return "grab ended or unverified";
        Pose enemy{};
        if(!pd::ReadPlacementBody(c.body[2],enemy)){
            if(r.range)r.range->reset();
            r.missingPlacement="infected placement unavailable";
            return r.missingPlacement;
        }
        if(r.checkedFloor){
            Pose helper{};
            if(!pd::ReadPlacementBody(c.body[0],helper)||
               !pair_alignment::SamePlayerPose(helper,*r.checkedFloor,.0001f,.9999f)||
               ApproachBand(helper,enemy)!=Reach::Contact)return RangeRefusal;
            if(!r.invoked){
                if(const auto why=SprintController(pd::StageController(c.actor[0],c.body[0])))return why;
                if(!successors::LivingPlayers(c))return Name(Refusal::HelperDown);
            }
        }
        const bool placed=r.press->assist==Assist::Placed;
        const bool refit=placed&&r.press->sprint;
        std::optional<Pose> current;
        Pose pose{};
        if(placed&&(!r.grab.localVictim||refit)&&pd::ReadPlacementBody(c.body[0],pose))current=pose;
        const auto record=[&](const char* gate){
            if(!r.range)return;
            RangeSample sample{r.press->helper,enemy};
            sample.currentHelper=current;sample.gate=gate;
            if(bn::Displayed(c.actor[0],c.body[0],pose))sample.displayedHelper=pose;
            if(pd::ReadPlacementBody(c.body[1],pose))sample.victim=pose;
            *r.range=sample;
        };
        if(refit){
            if(!r.invoked){
                if(const auto reason=SprintController(pd::StageController(c.actor[0],c.body[0])))return reason;
            }
            if(const auto reason=r.fit.Check(*r.press,r.grab.localVictim,current,enemy)){
                record(reason);
                r.resample=!r.invoked;
                return reason;
            }
            if(r.checkingAfterRangeFailure)record("current stock contact");
            else if(r.range&&!r.initial){
                record("current stock contact");
                r.initial=*r.range;
            }
            return nullptr;
        }
        if(placed&&!r.grab.localVictim&&(!current||
           !pair_alignment::SamePlayerPose(*current,r.press->helper,.10f*.10f,.98f))){
            record(PoseRefusal);return PoseRefusal;
        }
        reach=GrantedContact(*r.press,enemy);
        if(r.checkingAfterRangeFailure&&reach==Reach::Contact)record("current stock contact");
        if(reach==Reach::Distant||reach==Reach::Behind)record(reach==Reach::Behind?"infected outside helper facing":RangeRefusal);
        if(reach==Reach::Distant)return RangeRefusal;
    }else{
        if(const auto reason=HelperRefusal(c))return reason;
        reach=OwnerReach(c);
    }
    switch(reach){
        case Reach::Contact:return nullptr;
        case Reach::Behind:return "infected outside helper facing";
        case Reach::Unmeasured:return "helper or infected placement unavailable";
        default:return "helper outside stock rescue range";
    }
}
template<auto Clock=GetTickCount64,auto Verify=VerifyLiveCommit>
inline const char* CommitRefusal(const StartContext& r){
    const auto v=enemies::book.TrialView(r.grab.grab.target.spawner,r.grab.grab.target.occurrence);
    const auto now=Clock();
    if(r.ownerOffer.sequence&&!r.ownerOffer.Active(r.ownerOffer.kind))return "victim hold changed";
    if(now>r.deadline)return "melee press expired before stock commit";
    return Verify(r,v,now);
}
template<auto Clock=GetTickCount64,auto Verify=VerifyLiveCommit>
inline bool AtCommit(const void* raw){
    return !CommitRefusal<Clock,Verify>(*static_cast<const StartContext*>(raw));
}
inline bool CurrentOwnerOffer(const rescue_event::OwnerOffer& proof){
    return proof.scope==enemies::scopeVersion.load()&&OwnerOfferMatches(proof,channel.Latest(proof.scope,0),GetTickCount64());
}
inline bool SampleOwnerEvent(const Script& api,const Live& hold){
    const auto sameHold=[&]{
        if(!hold.localVictim||!hold.grab||!StillGrabbed(hold))return false;
        const auto enemy=pd::StageController(hold.cast.actor[2],hold.cast.body[2]);
        return enemy&&GrabRoles(hold.cast,*enemy)&&
            hold.grab.token==HoldGenerations(hold.action.generation,enemy->generation);
    };
    if(!sameHold())return false;
    constexpr encounter_start_pin::Target getter{"character-melee-event-active?",0xe6c380,252,0x32577b7c2fbfa615ULL};
    const std::array<Id,3> args{hold.cast.actor[1].id,StruggleKind(hold.grab.variant),0};
    enemies::Game game{api.context};
    const auto active=game.Call(getter,args.size(),args.data());
    return active&&!game.Faulted()&&sameHold();
}
inline unsigned CastFamilies(const Script& api,const Grab& grab,const Cast& cast,unsigned offeredFamilies){
    return ReadyFamilies(grab,offeredFamilies,[&](unsigned role,Id clip){return api.Seconds(cast.actor[role].id,clip)>0;});
}
template<class Check> Trial AfterStockDecline(StartContext& context,const Attempt& id,Id failedLine,Refusal& failure,Check check){
    context.checkingAfterRangeFailure=context.press&&failedLine==1350;
    if(context.checkingAfterRangeFailure&&context.range)context.range->reset();
    const auto reason=check();
    if(context.checkingAfterRangeFailure){
        const auto& cast=context.grab.cast;
        const auto entry=id.grab.Stock(context.family).entry;
        journal.Note("live check after range failure",context.scope,id,entry,cast.Ids(),cast.Gens(),nullptr,
                     reason,nullptr,context.range?*context.range:std::nullopt,true);
        if(context.range)*context.range=context.predicate;
        context.missingPlacement=context.missingPredicatePose;
        if(context.missingPredicatePose)
            journal.Note("final range check failed",context.scope,id,entry,cast.Ids(),cast.Gens(),nullptr,context.missingPredicatePose,nullptr,{},true);
    }
    if(reason){failure=ReasonCode(reason);return Trial::Refused;}
    if(context.press&&(failedLine==1326||failedLine==1334)){failure=Refusal::Behind;return Trial::Refused;}
    if(context.checkingAfterRangeFailure){failure=Refusal::Contact;return Trial::Refused;}
    failure=Refusal::StockFit;return Trial::Next;
}
inline void TrackSearch(Selection& s,const StartContext& context,search_capture::Key& ticket){
    if(!search_capture::rescue)return;
    s.ticket=&ticket;
    if(!s.attempt.grab.victimHost)
        s.reference=rescue_reference::Make(context.grab,context.link,context.scope,s.attempt.press);
}
inline Trial TryStock(const Script& api,const Attempt& id,StartContext& context,Refusal& failure,search_capture::Key& ticket){
    const auto& c=context.grab.cast;
    const auto& move=id.grab.Stock(context.family);
    if(const auto reason=CommitRefusal(context)){
        failure=ReasonCode(reason);return Trial::Refused;
    }
    const Id missing=MissingClip(move,[&](unsigned role,Id clip){return api.Seconds(c.actor[role].id,clip)>0;});
    if(missing){
        if(failure==Refusal::None)failure=Refusal::OwnerClips;
        journal.Note("role clip unavailable",runtimeScope,id,missing,c.Ids(),c.Gens());return Trial::Next;
    }
    // The retail predicate reads its participants again. Put only the verified
    // remote helper at its signed input for the synchronous search. Stock owns
    // it after commit. Restore a declined search only while we still own this pose.
    struct PressPlacement {
        const Cast& cast;bool restore{};Pose previous{},placed{};
        bool Place(const Pose& pose,bool* issued=nullptr,const alignlog::Operation* outer=nullptr)const{
            native_join::Body world{};
            world.v={pose.position[0],pose.position[1],pose.position[2],1.f,
                     pose.rotation[0],pose.rotation[1],pose.rotation[2],pose.rotation[3]};
            alignlog::Operation restoreOp("press restore",outer?0:cast.body[0],tw_player_locator::ObjectSetter.rva);
            const auto& op=outer?*outer:restoreOp;
            alignlog::LocatorScope issuing(op);op.Pose("asked",pose);
            const bool applied=tw_player_locator::Apply(mem::game,cast.body[0],world,[&]{
                return cast.Bound(true) &&
                    tw_player_paired::detail::Observe(mem::game,cast.body[0],true).state==tw_player_paired::State::Ordinary;
            },issued);
            op.Emit("finished",{},applied);
            return applied;
        }
        ~PressPlacement(){
            Pose current{};
            if(restore&&cast.Bound(true)&&pd::ReadPlacementBody(cast.body[0],current)&&
               pair_alignment::SamePlayerPose(placed,current,.0001f,.9999f))
                Place(previous);
        }
    } placement{c};
    // A sprint waits for the ordinary TW receiver. Never correct its locator.
    if(context.press&&context.grab.localVictim&&!context.press->sprint){
        if(!c.Bound(true)||!pd::ReadPlacementBody(c.body[0],placement.previous)){
            journal.Note("rescue helper binding or previous placement unavailable",runtimeScope,id);
            failure=Refusal::Binding;return Trial::Refused;
        }
        placement.placed=context.press->helper;
        if(!pair_alignment::SamePlayerPose(placement.previous,placement.placed,.0001f,.9999f)){
            const auto occupied=tw_player_paired::detail::Observe(mem::game,c.body[0],true);
            if(occupied.state!=tw_player_paired::State::Ordinary){
                failure=Refusal::SwingPartner;return Trial::Refused;
            }
            Pose hostEnemy{};
            const bool natural=context.press->assist==Assist::Placed&&
                pd::ReadPlacementBody(c.body[2],hostEnemy)&&ReplicaAtContact(placement.previous,placement.placed,hostEnemy);
            if(natural)journal.Note("stock search at replicated helper contact",runtimeScope,id);
            else {
                alignlog::Operation op("press placement",c.body[0],tw_player_locator::ObjectSetter.rva);
                if(!placement.Place(placement.placed,&placement.restore,&op)){
                    journal.Note("rescue helper placement declined",runtimeScope,id);
                    failure=Refusal::Binding;return Trial::Refused;
                }
                Pose readback{};
                const bool measured=pd::ReadPlacementBody(c.body[0],readback);
                if(measured)op.Pose("readback",readback);
                if(!measured||!pair_alignment::SamePlayerPose(readback,placement.placed,.0001f,.9999f)){
                    RescueDraws poses{};
                    poses[0].world=placement.placed;poses[1].world=placement.previous;poses[2].world=readback;
                    journal.Note("rescue helper placement readback differed",runtimeScope,id,0,c.Ids(),c.Gens(),
                                 measured?&poses:nullptr,measured?"TW player locator: signed, previous, measured":"TW player locator unreadable");
                    failure=Refusal::Binding;return Trial::Refused;
                }
            }
        }
    }
    enemies::Game game{api.context};
    const auto frame=game.Call(encounter_join_pin::ObjectLocator,1,&c.actor[0].id);
    if(!frame||game.Faulted()){failure=Refusal::StartFrame;return Trial::Refused;}
    if(const auto reason=CommitRefusal(context)){failure=ReasonCode(reason);return Trial::Refused;}
    // Argument five requires the selected definition's own character, weapon, space and struggle checks.
    const std::array<Id,8> args{c.actor[0].id,c.actor[2].id,move.entry,frame,1,0,0,0};
    Selection s{id,runtimeScope,c.Ids(),{c.actor[0].handle,c.actor[1].handle,c.actor[2].handle},args.data(),GetCurrentFiber()};
    if(context.grab.guestWitness&&r97_melee::playerDodges.SupportsGuestEvent(runtimeScope)){
        const auto offer=channel.Latest(runtimeScope,0);Id episode{};
        if(offer.ownerEvent&&SignedGuestHold(context.grab,offer,GetTickCount64(),episode)&&episode==context.grab.episode)
            context.ownerOffer=s.ownerOffer={runtimeScope,offer.sequence,StruggleKind(id.grab.variant),OfferIdentity(id.grab),&CurrentOwnerOffer};
    }
    auto watch=std::make_shared<const ClearWatch>(ClearWatch{runtimeScope,GetTickCount64()+30000,id,c.Ids()});
    const auto previousWatch=clearWatch.exchange(watch);
    s.physicalHelperInput=context.press.has_value()&&context.link.host&&!context.grab.localVictim;
    s.family=context.family;s.binding=&context;s.current=&AtCommit<>;s.armSync=&ArmSync;s.selectedEntry=&SelectedEntry;
    s.capturePredicatePoses=[](const Selection& active){
        const auto& ctx=*static_cast<const StartContext*>(active.binding);
        const auto& cast=ctx.grab.cast;
        RescueDraws poses{};
        ctx.predicate.reset();
        ctx.missingPredicatePose="predicate cast changed";
        if(!cast.Bound(ctx.grab.localVictim))return;
        constexpr const char* missingRole[]{"helper placement unavailable","victim placement unavailable","infected placement unavailable"};
        for(unsigned role=0;role<3;++role){
            if(!pd::ReadPlacementBody(cast.body[role],poses[role].world)){
                ctx.missingPredicatePose=missingRole[role];return;
            }
        }
        ctx.missingPredicatePose=nullptr;
        if(ctx.press)ctx.predicate=RangeSample{ctx.press->helper,poses[2].world,{},poses[1].world,false,poses[0].world,RangeRefusal};
        journal.Note("owner predicate input locators",active.scope,active.attempt,active.witness.predicate,cast.Ids(),cast.Gens(),&poses,nullptr,nullptr,{},true);
    };
    RescueDraws inputs{};bool bodyInputs=true;
    for(unsigned role=0;role<3;++role)bodyInputs&=pd::ReadPlacementBody(c.body[role],inputs[role].world);
    if(bodyInputs){
        bool rearApproach{};
        MeasureReach(inputs[0].world,inputs[2].world,&rearApproach);
        s.witness.rearApproach=rearApproach;
    }
    turn::Capture(c,id,context.grab.localVictim,context.link.host,"before stock entry",frame);
    journal.Note("owner stock input locators",runtimeScope,id,move.entry,c.Ids(),c.Gens(),bodyInputs?&inputs:nullptr);
    constexpr encounter_start_pin::Target start{"start-melee-action",0xe79ec0,40,0x716ef03ff791eac9ULL};
    alignlog::Operation entryOp("stock start",c.body[0],start.rva);
    alignlog::Row entryRow;entryRow.clip=move.intro;entryRow.detail=move.entry;
    entryRow.flags|=alignlog::Critical;
    if(bodyInputs)alignlog::Value("stock entry body",c.body[0],inputs[0].world);
    entryOp.Emit("asked",entryRow);
    Id scriptResult{};
    std::optional<Action> before;
    const char* beforeCall="victim script context not entered";auto& invoked=context.invoked;
    Refusal superseded=Refusal::None;
    const auto invoke=[&]{
        if(const auto reason=CommitRefusal(context))beforeCall=reason;
        else if(!tw_player_inputs::detail::IsLocalContext(c.body[1]))beforeCall="victim is outside local script context";
        else{
            before=pd::StageController(c.actor[0],c.body[0]);
            if(context.checkedFloor||(context.press&&context.press->sprint)){
                if(const auto blocked=SprintController(before)){beforeCall=blocked;return true;}
            }
            context.callback=partner_grab_prompt::BeforeSave();
            if(context.request){
                superseded=channel.CheckSprint(context.scope,!context.grab.localVictim,*context.request,context.resample);
                if(superseded!=Refusal::None){beforeCall=Name(superseded);return true;}
            }
            if(context.checkedFloor){
                const auto latest=channel.Published(context.scope,1);
                if(!context.request||latest.id!=id||latest.sequence!=context.request->sequence||latest.step!=Step::Request){
                    superseded=Refusal::Changed;beforeCall=Name(superseded);return true;
                }
            }
            TrackSearch(s,context,ticket);
            entryOp.Emit("issued",entryRow);
            invoked=true;scriptResult=game.Call(start,args.size(),args.data());
        }
        return true;
    };
    WithSelection(s,[&]{
        if(tw_player_inputs::detail::IsLocalContext(c.body[1]))invoke();
        else{equipment::Context actorContext;equipment::InScope(actorContext,c.body[1],invoke);}
    });
    if(invoked)turn::Capture(c,id,context.grab.localVictim,context.link.host,"after stock entry");
    if(s.selected&&!s.committing){
        if(game.Faulted())s.commitStep="stock script fault after selection";
        else if(scriptResult)s.commitStep="stock script reported success without a bound constructor";
        else if(s.commitStep==std::string_view("script did not present the selected entry"))
            s.commitStep="stock script returned false before the bound constructor";
    }
    bool controllerReceipt=false;
    if(s.selected&&!s.committing&&scriptResult&&!game.Faulted()&&context.armed&&pendingSync.load()==context.armed&&
       r97_melee::SameRoute(context.link,context.scope,GetTickCount64())&&
       ResolveCast(api.context,context.link,id.grab.target,context.grab.localVictim)==c){
        const auto after=pd::StageController(c.actor[0],c.body[0]);
        std::array<mem::Handle,4> slots{};
        if(after&&after->instance&&mem::Read(after->instance+0x1108,slots)&&
           ConfirmStartedSave(s,before,*after,tw_player_dodge_root::CurrentDefinition(*after),slots)&&
           after==pd::StageController(c.actor[0],c.body[0])){
            ArmSync(&context,id);
            controllerReceipt=context.promoted;
            if(controllerReceipt)s.accepted=after->instance;
        }
    }
    // A fault after entering the native constructor is an interruption; a second action is unsafe.
    const bool submitted=s.accepted||(s.committing&&game.Faulted());
    entryOp.Emit("finished",entryRow,s.accepted!=0);
    if(submitted||(s.selected&&scriptResult))placement.restore=false;
    if(!submitted){
        clearWatch.compare_exchange_strong(watch,previousWatch);
        if(context.promoted){auto ours=context.armed;nativeSync.compare_exchange_strong(ours,context.previousSync);}
    }
    if(context.armed)pendingSync.compare_exchange_strong(context.armed,context.previousPending);
    if(!submitted&&!s.searched)++noStockSearch;
    if(s.searched&&!s.predicateSeen&&!s.witness.found)++noStockPredicate;
    if(s.searched&&s.witness.rearApproach.value_or(false))++ownerRearApproachSearches;
    if(controllerReceipt)journal.Note("stock start confirmed on helper controller",runtimeScope,id,move.entry,c.Ids(),c.Gens(),nullptr,nullptr,nullptr,{},true);
    journal.Note(submitted?(s.accepted?"stock start accepted":"stock commit interrupted"):"stock start declined",
                 runtimeScope,id,move.entry,c.Ids(),c.Gens(),nullptr,submitted?nullptr:
                 !invoked?beforeCall:!s.searched?"named search not observed":s.witness.preparationRefusal?s.witness.preparationRefusal:
                 s.witness.found?s.commitStep:
                 !s.predicateSeen?MissingPredicate(s):
                 !s.passedPredicate?"entry predicate returned false":!s.selected?"selected definition or roles refused":"constructor did not accept",&s.witness);
    if(submitted){
        context.callback.accepted=s.accepted;
        unsigned generation{};
        if(s.accepted&&mem::Read(s.accepted+0x94,generation)){
            if(generation&&context.promoted&&context.armed){
                auto committed=std::make_shared<NativeSync>(*context.armed);
                const auto& hold=context.grab.action;
                if(hold.instance)committed->struggle={hold.name,hold.generation};
                committed->entryGeneration=generation;committed->entryMove=move.entry;
                auto expected=context.armed;
                if(nativeSync.compare_exchange_strong(expected,committed)){
                    successors::removedRow.store({});successors::watchedRow.store({});
                    victimSync.store(committed);
                    const auto& physical=c.actor[context.grab.localVictim?1:0];
                    if(c.Bound(context.grab.localVictim))
                        prone_query::Rescue(id.press,{runtimeScope,physical.id,physical.handle.slot,physical.handle.generation});
                    else prone_query::Clear();
                }
            }
            const auto serial=successors::records.Stock(runtimeScope,s.accepted,generation,move.entry,c.actor[0].id,c.actor[2].id);
            successors::records.Edit(serial,[&](successors::Intro& intro){
                intro.press=id.press;intro.grab=id.grab.token;intro.victimHost=id.grab.victimHost;intro.cast=c.Ids();
            });
        }
        const auto action=pd::StageController(c.actor[0],c.body[0]);
        if(action&&action->instance&&action->instance==s.accepted&&action->name==move.entry)
            context.saveEntry=*action;
        return Trial::Started;
    }
    if(s.witness.preparationRefusal){failure=Refusal::Binding;return Trial::Refused;}
    if(s.committing||scriptResult||game.Faulted()){failure=Refusal::StockFault;return Trial::Refused;}
    if(superseded!=Refusal::None){failure=superseded;return Trial::Refused;}
    if(!invoked&&context.press&&context.press->sprint){
        const auto refusal=ReasonCode(beforeCall);
        if(refusal==Refusal::Occupied||refusal==Refusal::Controller){
            failure=refusal;return Trial::Refused;
        }
    }
    if(context.resample){failure=Refusal::Contact;return Trial::Refused;}
    return AfterStockDecline(context,id,s.failedLine,failure,[&]{return CommitRefusal(context);});
}
template<class Read> const char* MissingDisplay(Read read){
    constexpr const char* missing[]{"helper display unavailable","victim display unavailable","infected display unavailable"};
    for(unsigned i=0;i<3;++i)if(!read(i))return missing[i];
    return nullptr;
}
inline bool Worlds(const Cast& c,RescueDraws& draws,const char** missing=nullptr){
    const auto reason=MissingDisplay([&](unsigned i){return bn::Displayed(c.actor[i],c.body[i],draws[i].world);});
    if(missing)*missing=reason;
    return !reason;
}
// A successor can start after the owner has released the intro. Follow its own
// allocation and participants until the first measured phase, even after release.
inline void PollSuccessorSamples(const Script& api,Id now){
    if(!successors::records.pendingSamples.load(std::memory_order_relaxed))return;
    successors::Records::ProbesBuffer pending;
    const auto count=successors::records.Probes(runtimeScope,pending);
    for(size_t k=0;k<count;++k){
        const auto& p=pending[k];const mem::Handle h{p.slot,p.actorGen};
        const auto body=mem::Resolve(h);
        const auto actor=body?guest_combat::Identify(body):guest_combat::Actor{};
        if(!body||actor.id!=p.actor||!actor.Matches(body)){
            successors::records.Update(p.e,[&](successors::Row& r){r.retiredSamples|=1u<<p.role;});continue;
        }
        const auto current=pd::StageController(actor,body);
        if(!current||current->name!=p.move||current->generation!=p.generation){
            unsigned generation{};
            if(!mem::Read(p.instance+0x94,generation)||generation!=p.generation)
                successors::records.Update(p.e,[&](successors::Row& r){r.retiredSamples|=1u<<p.role;});
            continue;
        }
        Id clip{};
        if(bystander::DefinitionTrack(tw_player_dodge_root::CurrentDefinition(*current),p.role==2?1:0,clip)!=
                bystander::TrackState::Authored||clip!=p.clip)continue;
        const auto phase=api.CurrentPhase(actor.id,clip);
        if(phase&&current==pd::StageController(actor,body))successors::records.Update(p.e,[&](successors::Row& r){
            if(!r.samples[p.role].ms)r.samples[p.role]={now,actor.id,clip,*phase};
        });
    }
}
inline unsigned SampleRoles(const Script& api,const Cast& c,const Attempt& attempt,const Move& move,RescueDraws& draws,unsigned& nativeMask){
    unsigned mask{};
    for(unsigned i=0;i<3;++i){
        auto action=pd::StageController(c.actor[i],c.body[i]);Id clip{};
        if(!action||!RoleAction(c,i,*action,move,clip))continue;
        nativeMask|=1u<<i;
        const auto phase=api.CurrentPhase(c.actor[i].id,clip);
        if(phase&&action==pd::StageController(c.actor[i],c.body[i])){
            successors::records.Measured(runtimeScope,attempt,move,i,{action->instance,action->name,action->generation},
                {GetTickCount64(),c.actor[i].id,clip,*phase},false);
            draws[i].clip=clip;draws[i].phase=*phase;mask|=1u<<i;
        }
    }
    return mask;
}
struct ExitSample {Attempt id{};Cast cast{};Id frame{},until{};bool localVictim{},first{};RescueDraws last{};unsigned stepped{};Family family{Family::Knife};};
struct PendingSave {
    scoreboard::Room room{};Attempt id{};Cast cast{};partner_grab_prompt::SaveCursor callback{};
    Family family{};Id releasedFrame{},until{};bool localVictim{};
};
inline PendingSave pendingSave;
// A signed start can precede playback or survive a failed rescue. Bind it to local lives.
struct SaveBinding {
    Attempt id{};Cast cast{};Id loop{};
    bool SameHold(const Live& held,const HoldLifetime& span)const{
        const auto& g=id.grab;
        return held.cast.actor==cast.actor&&held.grab.target==g.target&&held.grab.variant==g.variant&&held.grab.victimHost==g.victimHost&&
            (loop?loop==span.grab.token:held.grab.token==g.token);
    }
};
inline SaveBinding saveWitness,waitingPhase;
struct HostVoiceRetry {Attempt id{};Cast cast{};Id until{};SaveNotice notice{};};
inline HostVoiceRetry hostVoiceRetry;
inline bool WonRescue(bool newPress,const Attempt& id,const OwnerChoice& decision,Step outcome){
    return newPress&&decision.last==id&&outcome==Step::Started;
}
// Only a deferral before the queue call can leave the request pending.
inline SaveResult TrySaveVoice(const nr_enemy::Link& link,const Attempt& id,const Cast& original,Id now,SaveNotice& note){
    const auto& g=id.grab;speech::Key k{link.hostBoot,link.joinBoot,runtimeScope,link.run,link.encounter,g.token,id.press,0,0,5,link.host,g.victimHost};
    const auto skip=[&](const char* why){speech::Skip(k,why);return SaveResult::Skipped;};
    if(!speech::ready||!speech::enabled||!r97_melee::playerDodges.SupportsExactSpeech(runtimeScope,true))return skip("save speech unavailable");
    static Cast c;c=original.Resolved();
    const auto refusal=[](const speech::Key& key,bool& busy)->const char*{
        const auto l=enemies::CurrentLink();const bool helper=key.host!=key.victimHost;
        if(l.host!=key.host||l.hostBoot!=key.hostBoot||l.joinBoot!=key.guestBoot||l.run!=key.run||l.encounter!=key.encounter||
           !r97_melee::SameRoute(l,key.scope,GetTickCount64()))return "save route changed";
        if(!animation::OwnedEncounterPartner(mem::Seat(1),mem::Player(1),l.run))return "partner ownership changed";
        for(unsigned i=0;i<2;++i){
            if(!SameActor(mem::Seat(helper?i:1-i),c.actor[i].handle))return i?"victim seat changed":"helper seat changed";
            if(!c.actor[i].Matches(c.body[i]))return i?"victim life changed":"helper life changed";
            const auto a=pd::StageController(c.actor[i],c.body[i]);
            if(!a){busy=true;return i?"victim controller unreadable":"helper controller unreadable";}
            // At entry the victim can still be struggling with this exact grabber.
            if(a->instance&&RescueVariant(*a,true)){
                if(!i)return "helper grabbed";
                if(!c.actor[2].Matches(c.body[2]))return "grabber life changed";
                if(!GrabRoles(c,*a,false,&busy))return busy?"hold participants unreadable":"hold participants changed";
            }
        }
        return successors::PlayerRefusal(c,busy);
    };
    bool busy{};if(const auto why=refusal(k,busy))return busy?SaveResult::Retry:skip(why);
    speech::Direct d{c.body[0],c.Gens()[0],0,c.body[1]};
    if(!speech::SelectDirect(d,k))return SaveResult::Skipped;
    if(link.host&&!note.press){
        note=Notice(link,id,0,d.line);
        channel.Announce(runtimeScope,now,note);
    }else if((!link.host&&!note.Fresh(now))||note!=Notice(link,id,note.echo,d.line))return skip("stale or different save");
    if(speech::SubmitDirect(d,k,g.victimHost!=link.host,refusal))return SaveResult::Issued;
    return d.defer?SaveResult::Retry:SaveResult::Skipped;
}
inline void ServiceHostVoice(const nr_enemy::Link& link,Id now,const Grab& held){
    auto& r=hostVoiceRetry;
    if(!r.until)return;
    if(now>r.until||(held&&held!=r.id.grab)||TrySaveVoice(link,r.id,r.cast,now,r.notice)!=SaveResult::Retry)r={};
}
inline void ObserveSavedPartner(Id now){
    auto& p=pendingSave;
    if(!p.room)return;
    if(now>p.until){p={};return;}
    if(ordinary_transition::Frame()<=p.releasedFrame)return;
    const auto& actor=p.cast.actor[1];const auto body=mem::Resolve(actor.handle);
    const auto seat=p.localVictim?0:1;
    if(!SameActor(mem::Seat(seat),actor.handle)||!actor.Matches(body))return;
    Id clip{};const auto action=pd::StageController(actor,body);
    if(!action||RoleAction(p.cast,1,*action,p.id.grab.Stock(p.family),clip)||(action->instance&&RescueVariant(*action,true)))return;
    std::uintptr_t component{};float hp{};
    if(!guest_combat::ReadHealth(mem::game,actor,body,0,component,hp)||hp<=0||
       !partner_grab_prompt::FinishedSave(p.callback,p.id.grab.Stock(p.family).entry,p.cast.actor[0].id,p.cast.actor[2].id)||
       !SameActor(mem::Seat(seat),actor.handle)||!actor.Matches(body))return;
    scoreboard::ledger.Freed(p.room,p.id.grab.victimHost?scoreboard::Seat::Guest:scoreboard::Seat::Host,p.id.press);
    p={};
}
inline bool victimPlayedSave{};
inline ExitSample exitSample;
inline void AfterRelease(const Attempt& id,const Cast& cast,bool localVictim,Id now,Family family){
    exitSample={id,cast,ordinary_transition::Frame(),now+2000,localVictim};exitSample.family=family;
}
inline void ObserveExit(Id now){
    auto& e=exitSample;const auto frame=ordinary_transition::Frame();
    if(!e.id.press||frame<=e.frame)return;
    if(now>e.until){e={};return;}
    e.cast=e.cast.Resolved();
    if(!e.cast.Bound(e.localVictim))return;
    RescueDraws draw{};if(!Worlds(e.cast,draw))return;
    for(unsigned i=0;i<3;++i){
        Id clip{};const auto a=pd::StageController(e.cast.actor[i],e.cast.body[i]);
        if(!a||RoleAction(e.cast,i,*a,e.id.grab.Stock(e.family),clip))return;
    }
    if(!e.first){e.first=true;e.last=draw;e.frame=frame;journal.Note("first ordinary sample",runtimeScope,e.id,frame,{}, {},&draw);return;}
    for(unsigned i=0;i<3;++i)if(!(e.stepped&(1u<<i))&&
        !pair_alignment::SamePlayerPose(e.last[i].world,draw[i].world,.02f*.02f,.99996f)){
        e.stepped|=1u<<i;journal.Note("first ordinary movement",runtimeScope,e.id,i,{}, {},&draw);
    }
    if(e.stepped==7)e={};
}
inline Id ownerStart{},lastNative{},lastRequest{},waitingRequest{};inline unsigned lastMask{},landmarks{};
struct StockWait {
    Attempt id{};Id retryAt{};unsigned attempts{};
    bool unresolved{};const char* lastGate{};
    Grab Active() const{return unresolved?id.grab:Grab{};}
};
inline std::array<StockWait,2> stockWait{};
inline ApproachGrant grant;
inline Cast grantCast;
inline bool grantSprint{};
// Both callbacks run on the script thread. Latch the end on this grant only,
// even when the display has already disappeared or several frames arrive together.
inline void GuestGrabEnd(Id scope,const bystander::Frame& frame){
    const auto& s=frame.move;
    const auto& grab=grant.id.grab;
    if(!scope||scope!=runtimeScope||!grant.witnessWire||frame.sequence<=grant.witnessWire||
       !frame.released||s.victim||grab.victimHost||s.target!=grab.target||s.action!=grant.hold.episode||
       HoldGenerations(s.ticket.generation[0],s.ticket.generation[1])!=grab.token||
       grantCast.actor[2].id!=s.target.host||grantCast.actor[2].handle.generation!=grant.hold.generation)return;
    const auto lease=bystander::drawing.load();
    if(lease&&(lease->scope!=scope||lease->action!=s.action||lease->stage.target!=s.target||
       lease->playerHandle!=grantCast.actor[1].handle||lease->copyId!=grantCast.actor[1].id||
       lease->infectedHandle!=grantCast.actor[2].handle||lease->enemyId!=grantCast.actor[2].id))return;
    grant.guestEnded=true;
}
inline bool SamePlacedInput(const Message& request){
    std::lock_guard lock(inputLock);
    return inputScope==runtimeScope&&choice.rescueOnly&&choice.deferred&&choice.state==Step::Request&&
        choice.current==request.id&&reservedCast==grantCast&&!InterruptedSprint(runtimeScope,request.id);
}
inline bool PlacedCastReady(const Script& api,const nr_enemy::Link& link,const Message& request){
    if(!SamePlacedInput(request)||grantSprint!=request.hostHold->sprint||
       ResolveCast(api.context,link,grant.id.grab.target,false)!=grantCast||!grantCast.Bound(false)||
       !successors::LivingPlayers(grantCast)||SprintController(pd::StageController(grantCast.actor[0],grantCast.body[0])))return false;
    return true;
}
inline bool CanWaitPlaced(Id now){
    const auto lease=bystander::drawing.load();
    if(lease&&(lease->scope!=runtimeScope||lease->grabReturnStarted||lease->action!=grant.hold.episode||
       lease->copy!=grantCast.body[1]||lease->infected!=grantCast.body[2]||
       lease->playerHandle!=grantCast.actor[1].handle||lease->infectedHandle!=grantCast.actor[2].handle||
       lease->copyId!=grantCast.actor[1].id||lease->enemyId!=grantCast.actor[2].id||lease->victim!=0))return false;
    return SamePlacedWitness(grant,channel.Latest(runtimeScope,0),lease?&lease->stage:nullptr,now);
}
inline Refusal RebindPlaced(const Script& api,const nr_enemy::Link& link,const Message& request,Id now,
                            std::optional<Pose>& checked){
    if(!grant.PlacedCurrent(request,now))return Refusal::Expired;
    if(!live.guestWitness||live.cast!=grantCast||!SamePlacedInput(request)||!StillGrabbed(live)||
       ResolveCast(api.context,link,grant.id.grab.target,false)!=grantCast)return Refusal::Changed;
    if(!successors::LivingPlayers(grantCast))return Refusal::HelperDown;
    if(const auto why=SprintController(pd::StageController(grantCast.actor[0],grantCast.body[0])))return ReasonCode(why);
    Pose helper{},enemy{};
    if(!pd::ReadPlacementBody(grantCast.body[0],helper)||!pd::ReadPlacementBody(grantCast.body[2],enemy))
        return Refusal::Unmeasured;
    const auto result=RecheckContact(helper,enemy,[&](const Pose& pose){
        encounter_spawn::Game game(api.context);
        const encounter_spawn::Point at{pose.position[0],pose.position[1],pose.position[2]};
        encounter_spawn::Point floor{};
        return encounter_spawn::available&&game.Project(encounter_spawn::Boss,at,floor)&&
            encounter_spawn::Near(at,floor,.12f,.18f);
    });
    if(result==Refusal::None)checked=helper;
    return result;
}
enum class Admission { Issue, Pending, Expired, Reserved };
inline Admission ApproachAdmission(const ApproachGrant& active,const Message& request,Id now,bool newPress,bool busy){
    if(!newPress||busy||(active.id.press&&active.id!=request.id&&now<=active.through&&active.id.grab==request.id.grab))
        return Admission::Reserved;
    if(active.id!=request.id&&request.Fresh(now,PressLife))return Admission::Issue;
    return active.Matches(request,now)?Admission::Pending:Admission::Expired;
}
inline RescueDraws lastOwnerDraw{};
inline bystander::MoveReference rescueReference;
inline void OwnerFrame(const Script& api,const nr_enemy::Link& link,Id now,
                       decltype(&PlacedCastReady) placedCastReady=PlacedCastReady){
    const auto prior=live.grab;
    const bool hostMode=r97_melee::playerDodges.SupportsHostRescue(runtimeScope);
    const bool peerWitness=hostMode&&r97_melee::playerDodges.SupportsGuestHold(runtimeScope);
    if(hostMode&&!link.host){
        if(!peerWitness)return;
        live=ObserveGrab(api.context,link,true,true);
        if(live.grab){
            const auto enemy=pd::StageController(live.cast.actor[2],live.cast.body[2]);
            live.grab.token=enemy && GrabRoles(live.cast,*enemy)
                ? HoldGenerations(live.action.generation,enemy->generation) : 0;
            if(live.grab&&live.grab.token!=lifetime.pair)
                lifetime.previousPair=std::exchange(lifetime.pair,live.grab.token);
        }
        if(live.grab)alignment::Observe(live.grab,live.cast,true,link.host,now);
        if(prior&&live.grab&&prior.victimHost!=live.grab.victimHost)
            ChangeRescue(now,{prior},[]{});
        if(live.grab&&(prior!=live.grab||now-lastOffer>=50)){
            const auto available=CastFamilies(api,live.grab,live.cast,AllFamilies);
            const bool ownerEvent=available&&r97_melee::playerDodges.SupportsGuestEvent(runtimeScope)&&SampleOwnerEvent(api,live);
            speech::Bind(live.grab,live.cast,live.episode,live.action.generation);
            channel.Publish(runtimeScope,now,{live.grab,0},Step::Offer,{},false,Family::Knife,ClipDecision{available},{},{},false,ownerEvent);
            if(search_capture::rescue){
                melee_trace::ErrorState preserve;
                rescue_reference::Row row{};
                row.seed=rescue_reference::Make(live,link,runtimeScope,0);
                row.Sample(0);rescue_reference::offers.Add(row);
            }
            lastOffer=now;
        }else if(prior&&!live.grab){
            speech::Milestone(lifetime.witnessFrame?"guest hold gap":"hold ended",runtimeScope,Attempt{prior,0},0,"guest hold absent");
            channel.Publish(runtimeScope,now,{prior,0},Step::Offer,{},false,Family::Knife,ClipDecision{0});
        }
        return;
    }
    const bool localFirst=!hostMode||!prior||prior.victimHost;
    const char* missingVictim[2]{"local hold absent","partner hold absent"};
    live=ObserveGrab(api.context,link,localFirst,hostMode,&missingVictim[!localFirst]);
    if(hostMode&&!live.grab){
        // An idle partner cannot disprove the first victim's witness on this frame.
        const auto first=lifetime;
        live=ObserveGrab(api.context,link,!localFirst,true,&missingVictim[localFirst]);
        if(!live.grab&&first.witnessFrame)lifetime=first;
    }
    unsigned guestFamilies=AllFamilies;
    if(!live.grab && peerWitness && link.host){
        const auto witness=channel.Latest(runtimeScope,0);
        if(witness.step==Step::Offer && !witness.hostDecision && !witness.id.grab.victimHost &&
           witness.decision && witness.decision->families && witness.Fresh(now,OfferLife)){
            Live candidate{};
            candidate.grab=witness.id.grab;
            candidate.localVictim=false;
            candidate.guestWitness=true;
            candidate.cast=ResolveCast(api.context,link,candidate.grab.target,false);
            if(SignedGuestHold(candidate,witness,now,candidate.episode,&candidate.witnessWire)){
                live=candidate;
                guestFamilies=witness.decision->families;
            }else missingVictim[1]="signed guest cast or stage unverified";
        }
    }
    if(prior&&live.grab&&prior.victimHost!=live.grab.victimHost)
        ChangeRescue(now,{prior},[]{});
    if(!live.grab)lifetime.sharedLastFrame=false;
    if(live.grab&&(prior!=live.grab||now-lastOffer>=50)){
        std::optional<ClipDecision> available;
        if(r97_melee::playerDodges.SupportsRescueReadiness(runtimeScope))
            available=ClipDecision{CastFamilies(api,live.grab,live.cast,guestFamilies)};
        std::optional<RescuePress> hold;
        if(hostMode)hold=live.Offer(lifetime,r97_melee::playerDodges.SupportsRescueApproach(runtimeScope));
        speech::Bind(live.grab,live.cast,live.episode,live.action.generation);
        channel.Publish(runtimeScope,now,{live.grab,0},Step::Offer,{},false,Family::Knife,available,{},hold);lastOffer=now;
        if(prior!=live.grab)journal.Note(live.guestWitness?"host bound signed guest struggle":"grab owner bound",
                                        runtimeScope,{live.grab,0},live.guestWitness?live.episode:live.action.name,
                                        live.cast.Ids(),live.cast.Gens());
    }else if(prior&&!live.grab){
        // A missing guest witness is not a physical release. The voice frame
        // checks the signed offer and closes the gap on withdrawal or expiry.
        const bool gap=hostMode&&link.host&&!prior.victimHost&&r97_melee::playerDodges.SupportsExactSpeech(runtimeScope);
        speech::Milestone(gap?"copy hold gap":"hold ended",runtimeScope,Attempt{prior,0},0,"owner hold absent");
        channel.Clear(runtimeScope,0);
    }
    if(live.grab)alignment::Observe(live.grab,live.cast,live.localVictim,link.host,now);
    const auto remoteRequest=channel.Latest(runtimeScope,1);
    const auto localRequest=channel.Published(runtimeScope,1);
    static Id lastLocalRequest{};
    if(!localRequest.sequence)lastLocalRequest=0;
    if(grant.waitingSequence&&localRequest.id!=grant.id){
        // A superseding local input owns its own outcome. Never let it inherit this grant.
        ChangeRescue(now,{grant.id.grab},[&]{grant={};stockWait[1]={};});
    }
    const bool pendingLocal=grant.id.press&&!grant.id.grab.victimHost&&localRequest.id==grant.id&&
        (grant.waitingSequence||(localRequest.hostHold&&localRequest.hostHold->assist==Assist::Placed));
    const bool localHelper=hostMode&&((started.grab&&!started.grab.victimHost)||(!started.grab&&pendingLocal)||
        (!started.grab&&((live.grab&&!live.grab.victimHost)||(!live.grab&&localRequest.sequence!=lastLocalRequest&&localRequest.hostDecision))));
    auto& deciding=localHelper?hostHelperOwner:owner;
    auto& lastDecision=localHelper?lastLocalRequest:lastRequest;
    const auto request=localHelper?localRequest:remoteRequest;
    // The signed episode, the live host cast, and the press serial fence the
    // decision. Packet age is measured but cannot turn this press into a swing.
    const bool fresh=request.hostDecision?request.sequence!=0:request.Fresh(now,PressLife);
    // A temporarily unreadable controller cannot authorize a start. Recheck the original request on the next frame.
    const bool waiting=!live.grab&&lifetime.grab&&request.id.grab==lifetime.grab&&fresh&&request.step==Step::Request;
    const bool assisted=request.hostHold&&request.hostHold->assist!=Assist::Off;
    if(waiting&&!assisted&&request.sequence!=lastDecision)ReadPress(request,runtimeScope,now,localHelper,"waiting for live cast");
    if(request.sequence&&request.sequence!=lastDecision&&(!waiting||assisted)){
        auto& pending=stockWait[localHelper?1:0];
        if(request.id!=pending.id)ChangeRescue(now,{pending.Active(),request.id.grab},[&]{
            pending={request.id};pending.unresolved=true;
        });
        // Check before waiting for a display, fresh packet or replicated pose.
        const auto& bound=grant.id==request.id?grantCast:live.cast;
        const bool interrupted=request.hostHold&&request.hostHold->sprint&&
            ((localHelper&&InterruptedSprint(runtimeScope,request.id))||
             (bound.body[0]&&bound.actor[0].Matches(bound.body[0])&&
              SprintOccupied(request,pd::StageController(bound.actor[0],bound.body[0]))));
        GrantRecord record(runtimeScope,request);
        record.currentToken=live.grab.token;record.observed=live.episode;
        if(live.grab&&request.hostHold){
            const auto current=live.Identity(request.hostHold->assist);
            record.current=current.episode;record.currentGeneration=current.generation;
        }
        const auto trace=[&](const char* why){
            if(!assisted&&request.step!=Step::Cancel)return;
            record.Save(now,why);
        };
        if(grant.id==request.id){record.grantThrough=grant.through;record.admittedThrough=grant.admittedThrough;}
        const bool placedLocal=localHelper&&request.hostHold&&request.hostHold->assist==Assist::Placed;
        const bool ended=placedLocal&&grant.guestEnded&&grant.id==request.id&&grant.hold==request.hostHold->hold;
        const bool waitingOnGrant=grant.WaitForGuestObservation(request,prior,now);
        if(!ended&&!interrupted&&peerWitness&&localHelper&&!live.grab&&!started.grab&&
           (waitingOnGrant||(grant.id!=request.id&&AwaitGuestRebind(request,now)))){
            const auto seats=coop_revive::channel.Inspect(now);
            if(!seats.terminal&&!seats.localDown&&!seats.remoteDown&&
               (!placedLocal||(CanWaitPlaced(now)&&placedCastReady(api,link,request)))){
                if(placedLocal)grant.waitingSequence=request.sequence;
                trace(placedLocal?"placed contact awaiting guest observation":"awaiting guest observation");
                ReadPress(request,runtimeScope,now,true,placedLocal?"placed contact awaiting guest observation":waitingOnGrant?
                          "granted approach awaiting guest observation":"awaiting same signed guest struggle");
                return;
            }
        }
        if(!ended&&!interrupted&&request.hostHold&&pending.retryAt>now&&request.id.grab==live.grab){
            const auto seats=coop_revive::channel.Inspect(now);
            if(!seats.terminal&&!seats.localDown&&!seats.remoteDown){
                ReadPress(request,runtimeScope,now,localHelper,"pending retry delay");return;
            }
        }
        std::optional<Pose> checkedFloor;
        const bool newPress=request.id.press>(std::max)(deciding.last.press,deciding.rejectedWhileBusy);
        const char* detail=nullptr;
        Refusal failure=Refusal::None;
        if(hostMode&&!request.hostDecision)failure=Refusal::Changed;
        else if(!fresh)failure=Refusal::Expired;
        else if(request.step==Step::Cancel)failure=Refusal::Canceled;
        else if(ended){failure=Refusal::Ended;detail="signed guest release";}
        else if(interrupted)failure=Refusal::Occupied;
        else if(!live.grab){failure=Refusal::Ended;detail=missingVictim[request.id.grab.victimHost!=link.host];}
        else if(request.id.grab!=live.grab){failure=Refusal::Changed;detail="different live grab";}
        else if(request.decision)failure=request.decision->refusal;
        else if(r97_melee::playerDodges.SupportsRescueReadiness(runtimeScope))failure=Refusal::NoReadiness;
        if(assisted&&failure==Refusal::None){
            const auto seats=coop_revive::channel.Inspect(now);
            const auto current=live.Identity(request.hostHold->assist);
            if(!r97_melee::playerDodges.SupportsRescueApproach(runtimeScope)){
                failure=Refusal::Changed;detail="approach support unavailable";
            }else if(current!=request.hostHold->hold){
                failure=Refusal::Changed;
                detail=current.generation!=request.hostHold->hold.generation?"grabber generation changed":"offer episode changed";
            }else if(seats.terminal||seats.localDown||seats.remoteDown)failure=Refusal::HelperDown;
            else if(grant.id==request.id&&grant.waitingSequence&&!grant.PlacedCurrent(request,now))failure=Refusal::Expired;
            else if(request.hostHold->assist==Assist::Admitted){
                const auto admission=ApproachAdmission(grant,request,now,newPress,deciding.result==Step::Started);
                if(admission==Admission::Issue){
                    ChangeRescue(now,{grant.id.grab,request.id.grab},[&]{grant={request.id,current,now+1500,request.received+1400-request.age};});
                    grant.witnessWire=live.witnessWire;
                    grantCast=live.cast;grantSprint=request.hostHold->sprint;
                    channel.Publish(runtimeScope,now,request.id,Step::Approach,{},false,Family::Knife,{},{},{},true);
                    journal.Note("host granted rescue approach",runtimeScope,request.id);
                    record.grantThrough=grant.through;record.admittedThrough=grant.admittedThrough;
                    trace("issued");return;
                }
                if(admission==Admission::Pending){trace("awaiting contact");return;}
                failure=admission==Admission::Reserved?Refusal::Reserved:Refusal::Expired;
            }else if(!grant.Matches(request,now))failure=Refusal::Expired;
            else if(grantSprint!=request.hostHold->sprint||(grantSprint&&grantCast!=live.cast))failure=Refusal::Changed;
            else if(grant.waitingSequence)
                failure=RebindPlaced(api,link,request,now,checkedFloor);
            else if(grantSprint&&live.localVictim&&!request.Fresh(now,OfferLife)){
                trace("awaiting fresh sprint contact");
                ReadPress(request,runtimeScope,now,false,"awaiting fresh sprint contact");return;
            }
            else if(live.localVictim&&!grantSprint){
                // Owner movement already travels through TW. Wait for the copy
                // before applying the small final stock-search correction.
                Pose replica{};
                if(!pd::ReadPlacementBody(live.cast.body[0],replica)||
                   !pair_alignment::SamePlayerPose(replica,request.hostHold->helper,.10f*.10f,.98f)){
                    trace("waiting for helper copy");return;
                }
            }
        }
        const bool approaching=!request.hostHold&&failure==Refusal::None&&newPress&&fresh&&request.step==Step::Request&&request.id.grab==live.grab&&
            OwnerReach(live.cast)==Reach::Approach&&!HelperRefusal(live.cast);
        RescueDraws entry{};bool placed=false;
        std::optional<RangeSample> range;
        PressSearch search;
        const char* missingDisplay=nullptr;
        const char* missingPlacement=nullptr;
        const auto previousDecision=deciding;
        const auto start=[&]{
            if(failure!=Refusal::None)return false;
            placed=Worlds(live.cast,entry,&missingDisplay);
            if(assisted&&!placed){
                if(request.hostHold->sprint){
                    search.resample=true;failure=Refusal::Binding;return false;
                }
                journal.Note("rescue entry role placement unavailable",runtimeScope,request.id);
                failure=Refusal::Binding;return false;
            }
            const auto deadline=checkedFloor?(std::min)(grant.through,grant.admittedThrough):assisted?grant.through:(request.hostDecision?UINT64_MAX:request.received+PressLife-request.age);
            const auto chosen=SelectForPress(r97_melee::playerDodges.SupportsRescueFamilies(runtimeScope),request.decision,[&](Family family){
                range.reset();
                const auto blocked=channel.CheckSprint(runtimeScope,localHelper,request,search.resample);
                if(blocked!=Refusal::None){failure=blocked;return Trial::Refused;}
                StartContext context{live,link,runtimeScope,deadline,family,request.hostHold,&range,&request};
                context.checkedFloor=checkedFloor;
                const auto trial=TryStock(api,request.id,context,failure,search.tickets[unsigned(family)]);
                search.FinishMove(context.invoked,context.resample);
                missingPlacement=context.missingPlacement;
                if(context.initial&&trial==Trial::Refused&&(!range||range->gate!=context.initial->gate))
                    journal.Note("initial rescue contact",runtimeScope,request.id,MoveIndex(live.grab.variant,family),
                                 live.cast.Ids(),live.cast.Gens(),nullptr,nullptr,nullptr,context.initial,true);
                if(trial==Trial::Started){
                    live.saveEntry=context.saveEntry;live.callback=context.callback;
                    if(context.fit.origin&&!live.localVictim)entry[0].world=*context.fit.origin;
                }
                return trial;
            });
            if(chosen){
                live.family=*chosen;
                if(assisted){
                    if(!request.hostHold->sprint||live.localVictim)entry[0].world=request.hostHold->helper;
                    journal.Note("save started at owner contact pose",runtimeScope,request.id,MoveIndex(live.grab.variant,*chosen),
                        live.cast.Ids(),live.cast.Gens(),&entry,nullptr,nullptr,range,request.hostHold->sprint);
                }
            }
            return chosen.has_value();
        };
        const auto outcome=ChangeRescue(now,{request.id.grab},[&]{
            return deciding.Decide(request.id,live.grab,fresh,request.step==Step::Cancel,start,approaching);
        });
        // A sprint may still recheck its grant or restore the previous decision.
        // Publish only on leaving this request, including the pending paths.
        struct RecordSearch {
            const PressSearch& result;
            const nr_enemy::Link& route;
            Id scope,press;
            ~RecordSearch(){result.Record(live,route,scope,press);}
        } recordSearch{search,link,runtimeScope,request.id.press};
        if(!checkedFloor&&search.resample&&search.Wait(deciding,previousDecision,outcome,grant.Matches(request,GetTickCount64()))){
            const auto gate=missingDisplay?missingDisplay:range?range->gate:Name(failure);
            trace(gate);
            ReadPress(request,runtimeScope,now,localHelper,gate);
            if(pending.lastGate!=gate){
                pending.lastGate=gate;
                journal.Note("sprint rescue awaiting current contact",runtimeScope,request.id,grant.through,
                             live.cast.Ids(),live.cast.Gens(),nullptr,gate,nullptr,range,true);
            }
            return;
        }
        ReadPress(request,runtimeScope,now,localHelper,
                  outcome==Step::Started?"started":outcome==Step::Request?"waiting for range":Name(failure));
        if(!assisted&&!(request.step==Step::Cancel&&r97_melee::playerDodges.SupportsRescueApproach(runtimeScope))&&request.hostDecision&&outcome==Step::Ordinary&&newPress&&
           failure!=Refusal::Ended&&failure!=Refusal::Changed&&failure!=Refusal::Behind&&
           failure!=Refusal::Contact&&failure!=Refusal::HelperDown){
            // A missing native witness or asset cannot authorize an ordinary swing or
            // a fabricated gameplay refusal. Recheck the live hold on the script thread.
            ChangeRescue(now,{request.id.grab},[&]{
                deciding=previousDecision;
                if(!pending.attempts++)journal.Note("stock rescue pending",runtimeScope,request.id,0,{}, {},nullptr,Name(failure));
                // Stock may take longer than two retries to finish the helper's swing.
                // A fault inside native evaluation has an unknown outcome and cannot be retried.
                pending.retryAt=failure==Refusal::StockFault?UINT64_MAX:now+(pending.attempts<3?120u:500u);
            });
            return;
        }
        if(outcome==Step::Request){
            if(waitingRequest!=request.sequence){
                ChangeRescue(now,{request.id.grab},[&]{waitingRequest=request.sequence;});
                journal.Note("waiting for stock rescue range",runtimeScope,request.id,0,live.cast.Ids(),live.cast.Gens());
            }
            return; // Recheck the same packet with its original age on the next frame.
        }
        if(grant.id==request.id)ChangeRescue(now,{grant.id.grab},[&]{grant={};});
        ChangeRescue(now,{request.id.grab},[&]{pending.unresolved=false;lastDecision=request.sequence;});
        if(WonRescue(newPress,request.id,deciding,outcome)){
            if(link.host)hostVoiceRetry={request.id,live.cast,now+500};
            WatchView(request.id,live.localVictim,now);
            turn::Begin(request.id,live.cast,live.family,live.localVictim,link.host,now);
            speech::Milestone("accepted rescue",runtimeScope,request.id,0,nullptr);
            ChangeRescue(now,{started.grab,live.grab},[&]{
                started=live;ownerStart=lastNative=now;lastPhase=0;lastMask=landmarks=0;
                lastOwnerDraw={};rescueReference={};victimPlayedSave=false;
            });
            if(placed)journal.Note("owner start placement",runtimeScope,request.id,0,live.cast.Ids(),live.cast.Gens(),&entry);
        }
        if(newPress){
            std::optional<ClipDecision> decision;
            if(outcome==Step::Ordinary){
                if(deciding.last!=request.id)failure=Refusal::Reserved;
                if(failure==Refusal::None)failure=Refusal::StockFit;
                if(request.decision)decision=ClipDecision{0,failure};
                if(request.hostHold)++hostRefusals[static_cast<unsigned>(failure)];
                journal.Note("rescue refused",runtimeScope,request.id,live.grab.token,live.cast.Ids(),live.cast.Gens(),nullptr,
                             missingPlacement?missingPlacement:range&&range->gate&&failure==Refusal::Contact?range->gate:Name(failure),
                             nullptr,range,request.hostHold&&request.hostHold->sprint);
            }
            if(deciding.last==request.id)channel.Clear(runtimeScope,3);
            channel.Publish(runtimeScope,now,request.id,outcome,entry,placed&&outcome==Step::Started,
                outcome==Step::Started?started.family:Family::Knife,decision,{},{},hostMode);
            trace(outcome==Step::Started?"started":detail?detail:Name(failure));
            rescue_fit::Outcome(runtimeScope,now,request.id,link.host,request.sequence,false,
                outcome==Step::Started?"started":Name(failure));
        }
    }
    if(deciding.result!=Step::Started)return;
    RescueDraws draws{};unsigned mask{},nativeMask{};const auto& c=started.cast;const auto& g=started.grab;
    const Cast resolved=ResolveCast(api.context,link,g.target,started.localVictim);
    if(resolved!=c&&resolved.actor==c.actor&&resolved.Bound(started.localVictim)){
        auto ownerReceipt=nativeSync.load();
        if(ownerReceipt&&ownerReceipt->scope==runtimeScope&&ownerReceipt->id==deciding.last&&ownerReceipt->cast==c)
            MoveReceipt(nativeSync,ownerReceipt,resolved);
        started.cast=resolved;
    }
    const bool original=c.Bound(started.localVictim),bound=original&&resolved==c;
    if(bound){
        mask=SampleRoles(api,c,deciding.last,g.Stock(started.family),draws,nativeMask);
        victimPlayedSave|=(mask&2)!=0;
        if(nativeMask)lastNative=now;
        if(mask){
            unsigned readMask{};
            mask=SampleWorlds(mask,draws,[&](unsigned role,Pose& pose){
                const bool ok=bn::Displayed(c.actor[role],c.body[role],pose);
                if(ok)readMask|=1u<<role;
                return ok;
            });
            if(alignlog::Watching()){
                alignlog::Row row("owner read mask");row.detail=readMask;row.sequence=mask;
                row.key=AlignmentKey(runtimeScope,deciding.last.grab);row.press=deciding.last.press;
                alignlog::journal.Add(row);
            }
        }
    }
    if(mask){
        lastNative=now;
        const auto phase=draws[0].phase;const unsigned mark=phase>=.95f?4u:phase>=.5f?2u:1u;
        if(mask!=lastMask||!(landmarks&mark)){journal.Note("owner evaluated roles",runtimeScope,deciding.last,mask,c.Ids(),c.Gens(),&draws);landmarks|=mark;}
        if(mask!=lastMask||now-lastPhase>=25){
            std::optional<Pose> ref;
            if((mask&6)==6&&r97_melee::playerDodges.PeerWantsReference(runtimeScope)){
                const auto& d=draws[bystander::Grabbed];float solved=-1;
                if(bystander::SamplePlacedReference(rescueReference,d.world,d.phase,api.Seconds(c.actor[1].id,d.clip),solved,
                    [&](float t,Pose& out){return api.Aligned(c.actor[1].id,d.clip,{},t,out);}))ref=rescueReference.world;
            }
            turn::Sample(deciding.last,draws,"owner sample",ref);
            channel.Publish(runtimeScope,now,deciding.last,Step::Phase,draws,false,started.family,{},ref,{},hostMode);lastPhase=now;
        }
        lastMask=mask;lastOwnerDraw=draws;
    }
    if(!bound||(!nativeMask&&now-lastNative>(lastMask?120u:350u))||now-ownerStart>30000){
        const bool sameLife=SameRescueLife(enemies::book.TrialView(g.target.spawner,g.target.occurrence),link,g.target);
        // The scene lookup or the phase sample can drop while stock still owns the intro.
        // Keep the receipt only while the exact native action and signed life can be rechecked.
        if(original&&(bound||!resolved.body[2])&&started.saveEntry.instance&&now-ownerStart<30000&&
           sameLife){
            const auto action=pd::StageController(c.actor[0],c.body[0]);
            std::array<mem::Handle,4> slots{};
            if(action&&action->instance&&mem::Read(action->instance+0x1108,slots)&&
               SameStartedEntry(started.saveEntry,*action,g.Stock(started.family).entry,slots,c)&&
               action==pd::StageController(c.actor[0],c.body[0]))return;
        }
        if(sameLife&&now>=ownerStart&&now-ownerStart<=1000&&(!resolved.body[2]||resolved==c)&&
           partner_grab_prompt::CommittedIntroActive(started.callback,deciding.last,c,started.family,
               started.localVictim,runtimeScope,now))return;
        // The setter can run before the post-constructor controller is readable. Its
        // matching removal closes this short grace even when scene lookup is incomplete.
        const auto helperAction=pd::StageController(c.actor[0],c.body[0]);
        const auto helperBody=mem::Player(started.localVictim?1:0),victimBody=mem::Player(started.localVictim?0:1);
        if((!helperAction||!helperAction->instance||(helperAction->name==g.Stock(started.family).entry&&helperAction->generation))&&
           (!helperBody||helperBody==c.body[0])&&(!victimBody||victimBody==c.body[1])&&
           now>=ownerStart&&now-ownerStart<=1000&&(!resolved.body[2]||resolved==c)&&
           sameLife&&
           c.actor[0].Matches(c.body[0])&&c.actor[1].Matches(c.body[1])&&c.actor[2].Matches(c.body[2])&&
           partner_grab_prompt::EntryCallbackActive(started.callback,g.Stock(started.family).entry,c.actor[0].id,c.actor[2].id,
               helperAction&&helperAction->instance?helperAction->generation:0))return;
        const char* release=!original?"cast no longer bound":!resolved.body[2]?"grabber unresolved":
            !bound?"resolved cast changed":now-ownerStart>30000?"owner deadline":
            lastMask?"native roles absent after sample":"native roles never sampled";
        rescue_camera_trace::history.End(ViewKey(deciding.last,started.localVictim),now,release);
        ChangeRescue(now,{deciding.last.grab},[&]{deciding.Release();});
        const auto endReference=(lastMask&6)==6&&lastNative&&now>=lastNative&&now-lastNative<=150?rescueReference.world:std::nullopt;
        channel.Publish(runtimeScope,endReference?lastNative:now,deciding.last,Step::Released,lastOwnerDraw,lastMask!=0,started.family,{},endReference,{},hostMode);
        journal.Note("owner released",runtimeScope,deciding.last,lastMask,c.Ids(),c.Gens(),lastMask?&lastOwnerDraw:nullptr,release);
        if(!original)turn::Lost(c,deciding.last,runtimeScope,started.localVictim,lastMask?"sampled":"intro","owner release",&lastOwnerDraw);
        if(grab_replay::standingPlayback&&started.localVictim&&victimPlayedSave&&coop_revive::channel.CanStartRescueLine(true))
            deadly_bite::Saved(runtimeScope,started.cast,started.action);
        AfterRelease(deciding.last,c,started.localVictim,now,started.family);
        if(link.host&&victimPlayedSave)pendingSave={scoreboard::From(link),deciding.last,c,started.callback,started.family,
            ordinary_transition::Frame(),now+4000,started.localVictim};
        ChangeRescue(now,{started.grab},[&]{started={};clearWatch.store({});nativeSync.store({});});
    }
}

// Run the authored saved-player action on the physical victim. The receiving
// machine supplies its own locator. Only a sampled, signed victim track can
// authorize playback. A local authority retry requires its exact rejected row.
struct VictimStartBinding {
    std::shared_ptr<const NativeSync> reservation;
    nr_enemy::Link link;
    Id through{};
    bool authority{},localVictim{};
    Action before{};
    const successors::VictimRetry* source{};
    Cast cast{};
    bool Current() const{
        const auto now=GetTickCount64();
        if(!reservation||now>through||runtimeScope!=reservation->scope||now>reservation->through||
           (authority?(!source||source->owner!=reservation||!source->CurrentSource()):observerSync.load()!=reservation)||
           !r97_melee::SameRoute(link,runtimeScope,now)||!cast.Bound(localVictim))return false;
        const auto& target=reservation->id.grab.target;
        if(!SameRescueLife(enemies::book.TrialView(target.spawner,target.occurrence),link,target))return false;
        const auto& c=cast;
        if(authority)return RetryCastCurrent(*source,c,before,pd::StageController)&&GetTickCount64()<=through;
        const auto action=pd::StageController(c.actor[1],c.body[1]);
        return action&&*action==before&&(!before.instance||GrabRoles(c,*action));
    }
};
inline void StartVictimSolo(const Script& api,const nr_enemy::Link& link,const std::shared_ptr<const NativeSync>& reservation,
        bool localVictim,bool authority,Struggle witnessedHold,const Move& move,Id serial,Id through,bool& issued,
        const successors::VictimRetry* source=nullptr){
    const auto note=[&](const char* why){successors::records.VictimPresentation(serial,why,move.victim);};
    const auto c=reservation?reservation->cast.Resolved():Cast{};
    if(!c.Bound(localVictim)){note("saved player or grabber binding changed");return;}
    if(authority&&ResolveCast(api.context,link,reservation->id.grab.target,localVictim)!=c){note("saved player or grabber binding changed");return;}
    const auto before=pd::StageController(c.actor[1],c.body[1]);
    if(!before){note("saved player controller unreadable");return;}
    Id clip{};
    if(RoleAction(c,1,*before,move,clip)){
        const auto phase=api.CurrentPhase(c.actor[1].id,clip);
        if(phase&&before==pd::StageController(c.actor[1],c.body[1])){
            successors::records.Measured(runtimeScope,reservation->id,move,1,{before->instance,before->name,before->generation},
                {GetTickCount64(),c.actor[1].id,clip,*phase},!authority);
            note("stock saved-player action sampled");
        }else note("stock saved-player action awaiting first sample");
        return;
    }
    if(issued)return;
    if(before->instance&&(!witnessedHold.Matches(*before)||!GrabRoles(c,*before))){
        note("saved player occupied by another action");return;
    }
    if(!api.Seconds(c.actor[1].id,move.clips[1])){note("saved player clip unavailable");return;}
    VictimStartBinding binding{reservation,link,through,authority,localVictim,*before,source,c};
    if(!binding.Current()){note("victim start no longer current");return;}
    enemies::Game game{api.context};
    // Use only the local victim's body. Sending the body's own heading as
    // the action reference applies the victim track's turn a second time.
    Pose local{};
    if(!pd::ReadPlacementBody(c.body[1],local)){note("saved player local locator unavailable");return;}
    const auto reference=SavedPlayerReference(local,[&](const Pose& ap,Pose& out){
        return binding.Current()&&api.Aligned(c.actor[1].id,move.clips[1],ap,0.f,out);
    });
    if(!reference){note("saved player clip reference unavailable");return;}
    bystander::clips::BoundFrame frame{};
    frame.local=*reference;
    const Id locator=reinterpret_cast<Id>(&frame);
    Pose checked{};
    if(!binding.Current()||!pd::ReadPlacementBody(c.body[1],checked)||
       !pair_alignment::SamePlayerPose(checked,local,.01f*.01f,.9999f)){
        note("saved player moved during reference solve");return;
    }
    turn::Capture(c,reservation->id,localVictim,link.host,"before saved action",locator);
    successors::VictimScript script{c,localVictim,move.victim,
        [](const void* raw){return static_cast<const VictimStartBinding*>(raw)->Current();},&binding};
    constexpr encounter_start_pin::Target start{"start-melee-action",0xe79ec0,40,0x716ef03ff791eac9ULL};
    Id result{};
    standalone::rescue_alignment::Operation savedOp("saved action",c.body[1],start.rva);
    savedOp.Pose("asked",*reference);
    auto invoke=[&]{
        return IssueSavedPlayerAction(c.actor[1].id,c.actor[2].id,move.victim,locator,issued,
            [&]{return binding.Current()&&tw_player_inputs::detail::IsLocalContext(c.body[1]);},
            [&](const auto& args){script.arguments=args.data();savedOp.Pose("issued",*reference);result=game.Call(start,args.size(),args.data());script.arguments=nullptr;});
    };
    auto scoped=[&]{
        if(tw_player_inputs::detail::IsLocalContext(c.body[1]))invoke();
        else{equipment::Context context;equipment::InScope(context,c.body[1],invoke);}
    };
    successors::victimScript.Within(&script,[](void* raw){(*static_cast<decltype(scoped)*>(raw))();},&scoped);
    if(issued)turn::Capture(c,reservation->id,localVictim,link.host,"after saved action");
    const char* reason=!issued?"saved player script context or binding changed":game.Faulted()?"stock victim script fault":
        script.check.gate?script.check.gate:script.allocation?"stock saved-player action allocated":
        script.consumed?"stock saved-player constructor returned null":result?"victim script returned without observed constructor":
        script.searched?"stock victim search declined before constructor":"stock victim script did not enter matching search";
    if(savedOp.id){
        standalone::rescue_alignment::Row outcome("saved result",1,reason);outcome.op=savedOp.id;
        outcome.clip=move.clips[1];outcome.detail=result;
        savedOp.Emit("finished",{},issued&&script.allocation&&!script.check.gate);
        standalone::rescue_alignment::journal.Add(outcome,c.body[1]);
    }
    successors::records.VictimPresentation(serial,reason,move.victim,result,issued);
    const auto allocation=successors::ReadAllocation(script.allocation);
    if(!authority&&script.consumed&&!script.check.gate)successors::SignedVictim(reservation,allocation);
    if(script.consumed||script.check.gate)successors::records.Update({serial,0},[&](successors::Row& row){
        row.presentationAllocation=script.allocation;row.presentationCheck=script.check;row.localAllocation=allocation;
        if(allocation.generation)successors::records.pendingSamples.store(true,std::memory_order_relaxed);
    });
}
inline void RetryVictimSolo(const Script& api,const nr_enemy::Link& link){
    RetryVictimSolo([]{return GetTickCount64();},[](const Cast& cast){return pd::StageController(cast.actor[1],cast.body[1]);},
        [&](const successors::VictimRetry& retry,const Move& move,Id serial,Id through){
            const auto& reservation=retry.owner;
            bool issued=false;
            StartVictimSolo(api,link,reservation,!reservation->reverse,true,reservation->struggle,move,serial,through,issued,&retry);
        });
}
inline Presentation showing;
inline Id retiredPresentation{};
inline bool OwnsPair(Id scope,const Target& target){return (showing.lease||(playback_options::reference.load()&&showing.id.press))&&scope==runtimeScope&&target==showing.id.grab.target;}
inline bool OtherGrip(Id name,Variant expected){return name==partner_grab_prompt::Layouts[expected==Variant::Open?1:0].move;}
inline const char* ObserverRefusal(const Cast& c,const Move& m,std::optional<Variant> expected={}){
    constexpr const char* missing[]{"helper controller unreadable","victim controller unreadable","grabber controller unreadable"};
    for(unsigned i=0;i<3;++i){
        const auto a=pd::StageController(c.actor[i],c.body[i]);Id clip{};
        if(!a)return missing[i];
        if(i&&a->instance&&expected&&OtherGrip(a->name,*expected))return "struggle changed";
        const bool grip=a->name==partner_grab_prompt::Layouts[0].move||a->name==partner_grab_prompt::Layouts[1].move;
        const auto busy=i==0?HelperActionRefusal(c,*a):nullptr;
        if(i==0&&!busy)continue;
        if(a->instance&&!RoleAction(c,i,*a,m,clip)&&(i==0||!grip||!GrabRoles(c,*a)))
            return busy?busy:i==1?"victim action changed":"grabber action changed";
    }
    return nullptr;
}
inline bool CompatibleObserver(const Cast& c,const Move& m){return !ObserverRefusal(c,m);}
// The final visual sample can outlive the physical helper reservation by one render.
inline std::atomic<std::shared_ptr<const NativeSync>> finalReferenceCast;
inline bool ReferenceCastCurrent(const bn::TerminalDraw& draw,Id now){
    auto castSnapshot=observerSync.load();
    if(!castSnapshot)castSnapshot=finalReferenceCast.load();
    return castSnapshot&&castSnapshot->scope==draw.scope&&now<=castSnapshot->through&&LeaseAction(castSnapshot->id)==draw.stage.action&&
        castSnapshot->id.grab.target==draw.stage.target&&castSnapshot->cast.actor[1]==draw.pair.attacker&&castSnapshot->cast.actor[2]==draw.pair.defender&&
        castSnapshot->cast.Bound(false)&&CompatibleObserver(castSnapshot->cast,castSnapshot->id.grab.Stock(castSnapshot->family));
}
inline HeldObserver heldObserver;
#include "rescue_pause.inl"

// The owner runs the helper/infected sync. A signed observer can instead
// run only the saved player's action. Verify the actual constructor and
// live roles with cached reads, without invoking engine getters here.
inline bool OwnsHealthSet(Id component,bool host){
    const auto scope=enemies::scopeVersion.load();
    const auto matches=[&](bool authority){
        auto& published=authority?nativeSync:observerSync;
        auto& returned=authority?successors::sharedReturn:successors::signedVictimReturn;
        const auto r=published.load();
        if(!r||!scope||r->scope!=scope||!r->id.press||!r->id.grab||GetTickCount64()>r->through||
           (authority&&!r->entryGeneration))return false;
        const auto proof=returned.load();
        if(!proof||!proof->generation||RescueOrigin(proof->parent)!=RescueOrigin(r))return false;
        const auto& target=r->id.grab.target;
        const auto c=r->cast.Resolved();
        const bool localVictim=authority?!r->reverse:r->reverse;
        if(c.actor[2].id!=(host?target.host:target.guest)||!c.Bound(localVictim))return false;
        const auto& move=r->id.grab.Stock(r->family);
        rescue_reference::Row row{};row.bodies=c.body;
        const unsigned role=authority?2:1;
        const auto action=rescue_reference::ReadAction(row,role,true);
        if(action.resident!=1||action.generation!=proof->generation||action.move!=(authority?move.sync:move.victim))return false;
        if(authority){
            const auto helper=rescue_reference::ReadAction(row,0,true);
            std::array<mem::Handle,4> roles{};
            if(helper.instance!=action.instance||helper.generation!=action.generation||
               !mem::Read(action.instance+0x1108,roles)||
               !SyncDefinition(action.definition,roles,c.actor[0].handle,c.actor[2].handle,move))return false;
        }else{
            Action victimAction{action.instance,action.move};Id clip{};
            if(!mem::Read(action.instance+0xd18,victimAction.lineage)||!RoleAction(c,1,victimAction,move,clip))return false;
        }
        Id pool{};float hp{};
        return guest_combat::ReadHealth(mem::game,c.actor[2],c.body[2],component,pool,hp)&&pool==component&&hp>1&&
            rescue_reference::ReadAction(row,role,true)==action&&c.Bound(localVictim)&&
            published.load()==r&&returned.load()==proof&&scope==enemies::scopeVersion.load();
    };
    return matches(true)||matches(false);
}
inline void EndPresentation(const Script& api,Id now,const char* reason){
    auto& p=showing;if(!p.id.press)return;
    observerPause.Stop();
    if(bn::referencePlayback.draw.rescue&&!bn::referencePlayback.endFrame)bn::EndReference(api,true);
    observerSync.store({});
    retiredPresentation=(std::max)(retiredPresentation,p.id.press);
    for(unsigned i=0;i<3;++i)if(p.ours[i]&&p.cast.actor[i].Matches(p.cast.body[i])&&
        (i==2||mem::Player(i)==p.cast.body[i])){
        const auto action=pd::StageController(p.cast.actor[i],p.cast.body[i]);Id stockClip{};
        if(action&&!RoleAction(p.cast,i,*action,p.id.grab.Stock(p.family),stockClip))api.Fade(p.cast.actor[i].id,p.ours[i],.12f);
    }
    const auto lease=bystander::drawing.load();
    if(p.lease&&lease&&lease->scope==runtimeScope&&lease->action==LeaseAction(p.id)&&lease->stage.target==p.id.grab.target){
        bystander::Unpublish();
        for(unsigned i=1;i<3;++i)if(lease->roles&i)bn::ArmReturn(runtimeScope,lease->stage,lease->wire,p.cast.actor[i],p.cast.body[i],
            i==1?bystander::Destination::PlayerStream:bystander::Destination::RunnerAI);
    }
    rescue_camera_trace::history.End(ViewKey(p.id,false),now,"helper-end");
    attachmentTrace.Stopped(runtimeScope,p.id,now,reason);
    journal.Note("helper released presentation",runtimeScope,p.id,p.lastMeasured,p.cast.Ids(),p.cast.Gens(),p.lastMeasured?&p.lastDraw:nullptr);
    AfterRelease(p.id,p.cast,false,now,p.family);
    ChangeRescue(now,{p.id.grab},[&]{p={};});
}
struct LocalContactStart {
    Attempt id{};Pose world{};
    bool sprint{};Cast cast{};Id through{};
    // At most one new signed contact per 40 ms in the original 1400 ms.
    // START can echo an earlier sample while a newer one is in flight.
    std::array<Pose,35> updates{};unsigned count{};
    const Pose* Echo(const Pose& signedPose)const{
        const auto matches=[&](const Pose& p){return pair_alignment::SamePlayerPose(p,signedPose,.00001f,.99999f);};
        if(matches(world))return &world;
        for(unsigned i=0;i<count;++i)if(matches(updates[i]))return &updates[i];
        return nullptr;
    }
    bool Opening(const Message& start,const Message& msg,const Cast& c,const Pose& body,const Pose& enemy)const{
        return id==msg.id&&id==start.id&&cast==c&&start.family==msg.family&&
            msg.draws[0].clip==id.grab.Stock(msg.family).intro&&StockPressReach(body,enemy)==Reach::Contact;
    }
    bool CanRefresh(const Message& request,const Message& offer,const Cast& c,Id now)const{
        return sprint&&id==request.id&&cast==c&&request.step==Step::Request&&request.hostHold&&
            request.hostHold->sprint&&request.hostHold->assist==Assist::Placed&&
            now<=through&&now>=request.received+40&&count<updates.size()&&
            offer.id.grab==id.grab&&offer.hostHold&&offer.hostHold->hold==request.hostHold->hold&&
            offer.Fresh(now,OfferLife);
    }
};
inline LocalContactStart localContact;
inline void IntroNote(const Message& m,const char* event,const char* why,const Pose* pose=nullptr){
    if(!alignlog::journal.Open())return;
    alignlog::Row row(event,0,why);row.sequence=m.sequence;row.phase=m.draws[0].phase;row.clip=m.draws[0].clip;
    row.key=AlignmentKey(runtimeScope,m.id.grab);row.press=m.id.press;
    if(!row.Is("start gate"))row.detail=m.id.grab.Stock(m.family).intro;
    if(pose)row.Pose(*pose);
    alignlog::journal.Add(row,0,false,true);
}
inline bool PlayLocalContact(const Script& api,const Message& msg,const Cast& c,Id now,Presentation& p){
    const auto& sample=msg.draws[0];
    if(localContact.id!=msg.id)return true;
    const auto result=[&](const char* why,bool value){IntroNote(msg,"local intro",why);return value;};
    if(!sample.clip)return result("missing helper clip",true);
    const auto start=channel.Latest(runtimeScope,2);
    if(start.id!=msg.id||start.step!=Step::Started||!start.placement)return result("signed start unavailable",false);
    const auto echo=localContact.Echo(start.draws[0].world);
    if(!echo)return result("missing echo",false);
    Pose offset{},currentBody{},enemy{};
    if(!pd::ReadPlacementBody(c.body[0],currentBody))return result("body unreadable",false);
    // A standing helper can still be walking when the echo arrives. Use
    // the same fresh local contact proof as a sprint, never the remote root.
    const bool refit=localContact.sprint||!pair_alignment::SamePlayerPose(currentBody,*echo,.15f*.15f,.98f);
    const auto fits=[&](const Pose& body){
        return bn::Displayed(c.actor[2],c.body[2],enemy)&&localContact.Opening(start,msg,c,body,enemy);
    };
    if(refit&&(!fits(currentBody)||(!localContact.sprint&&now>localContact.through))){
        journal.Note("physical helper left signed start",runtimeScope,msg.id);
        ChangeRescue(now,{localContact.id.grab},[&]{localContact={};});return result("helper left signed start",true);
    }
    if(!api.Aligned(c.actor[0].id,sample.clip,{},refit?sample.phase:0.f,offset))return result("offset unavailable",false);
    // Use the physical rescuer's own completed transform. The echo identifies
    // the matching native stage, it cannot supply a new local-player position.
    const auto ref=bystander::Solve(refit?currentBody:*echo,offset);
    const auto current=[&]{
        if(runtimeScope!=enemies::scopeVersion.load()||!c.Bound(false))return false;
        if(!refit)return true;
        Pose check{};
        return msg.Fresh(GetTickCount64(),OfferLife)&&pd::ReadPlacementBody(c.body[0],check)&&
            pair_alignment::SamePlayerPose(check,currentBody,.0001f,.9999f)&&fits(check);
    };
    if(!current())return result("stale cast or route",false);
    const bool opened=api.PlayLayer(c.actor[0].id,sample.clip,&ref,sample.phase,.08f,current);
    result(opened?"accepted":"play refused",opened);
    alignlog::Value("local reference",c.body[0],ref,opened,msg.sequence);
    if(!opened){
        if(refit)ChangeRescue(now,{localContact.id.grab},[&]{localContact={};});
        return false;
    }
    if(refit)journal.Note("physical helper refit rescue opening",runtimeScope,msg.id,sample.clip,c.Ids(),c.Gens(),
                           nullptr,nullptr,nullptr,RangeSample{*echo,enemy,{},{},false,currentBody,"current stock contact"},true);
    p.clips[0]=p.ours[0]=sample.clip;p.adjusted[0]=now;ChangeRescue(now,{localContact.id.grab},[&]{localContact={};});
    journal.Note("physical helper presented signed rescue start",runtimeScope,msg.id,sample.clip);
    return true;
}
// A sample of the host's saved player is sufficient to draw that role on
// the partner copy. A shared pair reference still controls paired placement.
struct CopyVictimTrack {Attempt id{};Id scope{},clip{},ours{},adjusted{},sequence{};};
inline CopyVictimTrack copyVictim;
inline void PresentCopyVictim(const Script& api,const nr_enemy::Link& link,const Message& msg,const Cast& cast,Id now){
    if(msg.step!=Step::Phase||!msg.id.grab.victimHost||link.host)return;
    auto& track=copyVictim;
    if(track.id!=msg.id||track.scope!=runtimeScope)ChangeRescue(now,{msg.id.grab},[&]{track={msg.id,runtimeScope};});
    if(track.sequence==msg.sequence)return;
    track.sequence=msg.sequence;
    const auto& move=msg.id.grab.Stock(msg.family);
    const auto serial=successors::records.Presentation(runtimeScope,msg.id,move,cast.Ids());
    const auto note=[&](const char* why){successors::records.VictimPresentation(serial,why,move.victim);};
    if(const auto reason=VictimSampleGate(msg,move,now)){note(reason);return;}
    const auto current=[&]{return msg.Fresh(GetTickCount64(),150)&&runtimeScope==enemies::scopeVersion.load()&&
        cast.Bound(false)&&ResolveCast(api.context,link,msg.id.grab.target,false)==cast;};
    if(!current()){turn::Lost(cast,msg.id,runtimeScope,false,"phase","saved copy sample declined",&msg.draws);note("copy victim sample expired or cast changed");return;}
    const auto& savedActor=cast.actor[1];
    const auto action=pd::StageController(savedActor,cast.body[1]);
    if(!action){note("copy victim controller unreadable");return;}
    Id clip{};
    if(action->instance&&!RoleAction(cast,1,*action,move,clip)&&(OtherGrip(action->name,msg.id.grab.variant)||!GrabRoles(cast,*action))){
        note("copy saved player occupied by another action");return;
    }
    if(!api.Seconds(savedActor.id,move.clips[1])){note("copy victim clip unavailable");return;}
    const auto phase=SignedCopyVictim(api,savedActor.id,msg.draws[1],now,track.clip,track.ours,track.adjusted,current);
    if(phase&&current()){
        attachmentTrace.CopySample(runtimeScope,msg.id,now,*phase);
        successors::records.Measured(runtimeScope,msg.id,move,1,{},{now,savedActor.id,move.clips[1],*phase},true);
        note("partner copy sampled signed victim solo");
    }else note("partner copy awaiting victim clip sample");
}
inline bool NewHelperPhase(const Presentation& p,const Message& msg){
    return msg.step==Step::Phase&&(p.id!=msg.id||msg.sequence>p.lastPacket);
}
// Offers can stop during a save. Match the latest identity and age the phase itself.
inline bool HelperPhaseCurrent(const Message& msg,const Message& offer,HostHold hold,Id now,bool accepted=false){
    return msg.step==Step::Phase&&msg.hostDecision&&msg.id.grab.victimHost&&offer.id==Attempt{msg.id.grab,0}&&
        offer.step==Step::Offer&&offer.sequence&&offer.hostDecision&&offer.hostHold&&offer.hostHold->hold==hold&&
        (accepted||msg.Fresh(now,OfferLife));
}
// Only the script thread moves the presentation. Keep the original press,
// clips, sequence and pause deadline. A recycled slot cannot join the save.
inline bool FollowHelper(Presentation& p,LocalContactStart& contact,Cast& cast,const Cast& next,
                         const Message& msg,Id scope,Id now,std::atomic<RescueReceipt>& published){
    if(!scope||!msg.id.press||!msg.sequence||!msg.hostDecision||msg.step!=Step::Phase||
       !msg.id.grab.victimHost||(NewHelperPhase(p,msg)&&!msg.Fresh(now,OfferLife))||
       cast.actor!=next.actor||!next.Bound(false))return false;
    if(p.id.press){
        const auto receipt=published.load();
        if(p.id!=msg.id||p.cast!=cast||p.family!=msg.family||!receipt||receipt->reverse||
           receipt->id!=msg.id||receipt->scope!=scope||receipt->cast!=cast||
           receipt->family!=msg.family||now>receipt->through)return false;
        const auto lease=p.lease?bystander::drawing.load():nullptr;
        if(p.lease&&(!lease||lease->scope!=scope||lease->action!=LeaseAction(p.id)||
           lease->stage.target!=p.id.grab.target||lease->copy!=cast.body[1]||lease->infected!=cast.body[2]||
           lease->playerHandle!=cast.actor[1].handle||lease->infectedHandle!=cast.actor[2].handle))return false;
        if(!MoveReceipt(published,receipt,next))return false;
        if(lease&&(cast.body[1]!=next.body[1]||cast.body[2]!=next.body[2])){
            // Keep only uninterrupted placements until the next measured pair.
            auto kept=*lease;
            kept.roles&=(cast.body[1]==next.body[1]?1u:0u)|(cast.body[2]==next.body[2]?2u:0u);
            kept.copy=next.body[1];kept.infected=next.body[2];
            if(kept.roles)bystander::PublishLease(kept);else bystander::Unpublish();
            p.lease=kept.roles!=0;p.drift={};
        }
        p.cast=next;
    }
    if(contact.id==msg.id&&contact.cast.actor==next.actor)contact.cast=next;
    cast=next;
    return true;
}
inline void BindSavePhase(const Message& msg,const Cast& reserved,const Cast& resolved){
    if(resolved.actor==reserved.actor&&resolved.Bound(false)){saveWitness={msg.id,resolved};waitingPhase={};}
}
inline void BindHelperStart(const Message& msg,const HelperChoice& input,const Cast& reserved,Id now){
    if(msg.hostDecision&&msg.step==Step::Started&&msg.id.grab.victimHost&&msg.id==input.current&&
       input.state==Step::Started&&msg.Fresh(now,PressLife)&&saveWitness.id!=msg.id)
        BindSavePhase(msg,reserved,reserved.Resolved());
}
inline void Present(const Script& api,const nr_enemy::Link& link,const Message& msg,const Cast& c,Id now,bool eligible){
    auto& p=showing;
    if(msg.id.press<=retiredPresentation){
        // The first phase may have arrived after this tick sampled its clock. Never restart playback.
        if(msg.id.press==retiredPresentation&&waitingPhase.id==msg.id&&msg.step==Step::Phase&&msg.Fresh(now,OfferLife))
            BindSavePhase(msg,waitingPhase.cast,ResolveCast(api.context,link,msg.id.grab.target,false));
        return;
    }
    successors::records.Presentation(runtimeScope,msg.id,msg.id.grab.Stock(msg.family),c.Ids());
    const bool fresh=msg.Fresh(now,OfferLife),bound=fresh&&c.Bound(false);
    const bool first=!p.id.press&&msg.step==Step::Phase;
    const auto resolved=bound||(fresh&&first)?ResolveCast(api.context,link,msg.id.grab.target,false):Cast{};
    if(first)waitingPhase={msg.id,c};
    if(fresh&&first)BindSavePhase(msg,c,resolved);
    const auto refused=!eligible?"hold changed or phase expired":!fresh?"phase outside offer window":!bound?"cast unbound":resolved!=c?"scene cast changed":
        ObserverRefusal(c,msg.id.grab.Stock(msg.family),msg.id.grab.variant);
    if(refused){
        IntroNote(msg,"helper exit",refused);
        turn::Lost(c,msg.id,runtimeScope,false,msg.step==Step::Released?"release":p.id.press?"phase":"first phase","helper presentation retired",&msg.draws);
        retiredPresentation=(std::max)(retiredPresentation,msg.id.press);EndPresentation(api,now,msg.Fresh(now,OfferLife)?"cast or controller unavailable":"phase outside offer window");return;
    }
    if(!p.id.press){
        WatchView(msg.id,false,now);
        turn::Begin(msg.id,c,msg.family,false,link.host,now);
        turn::Capture(c,msg.id,false,link.host,"before helper playback",0,&msg.draws,"signed",msg.reference);
        ChangeRescue(now,{msg.id.grab},[&]{p.id=msg.id;p.cast=c;p.family=msg.family;});
        finalReferenceCast.store({});
        observerSync.store(std::make_shared<const NativeSync>(NativeSync{runtimeScope,now+30000,msg.id,c,msg.family}));
    }
    if(p.id!=msg.id||p.family!=msg.family||p.cast!=c)return;
    turn::Sample(msg.id,msg.draws,"signed",msg.reference);
    if(msg.step==Step::Phase&&!PlayLocalContact(api,msg,c,now,p)){
        if(msg.sequence!=p.lastPacket)p.seen=now;
        return;
    }
    if(playback_options::reference.load()){
        const bool freshPacket=msg.sequence!=p.lastPacket;
        if(freshPacket){p.seen=now;p.lastPacket=msg.sequence;}
        if(msg.reference)++bn::referencePresent;else ++bn::referenceMissing;
        const auto transit=static_cast<Id>(tw_state::frames.oneWayMs.load());
        const auto life=bystander::SampleLife(transit);
        // Read the clock here, after anything that can wait, and only once for the helper and the pair.
        const auto pass=GetTickCount64();
        const auto& move=msg.id.grab.Stock(msg.family);
        const auto currentCast=[&]{return transit<=life&&msg.Fresh(pass,life-transit)&&c.Bound(false)&&
            runtimeScope==enemies::scopeVersion.load()&&ResolveCast(api.context,link,msg.id.grab.target,false)==c&&CompatibleObserver(c,move);};
        if(freshPacket&&msg.step==Step::Phase&&currentCast()){
            const auto& helper=msg.draws[0];
            const auto phase=NativePresentationLayer(api,c.actor[0].id,helper,now,p.clips[0],p.ours[0],p.adjusted[0],currentCast);
            Pose displayed{};
            if(phase&&currentCast()&&bn::Displayed(c.actor[0],c.body[0],displayed)){
                successors::records.Measured(runtimeScope,msg.id,move,0,{}, {now,c.actor[0].id,helper.clip,*phase},true);
                p.lastDraw[0]={helper.clip,*phase,displayed};p.lastMeasured|=1u;
                ++bn::rescuePhysicalHelper[bool(msg.reference)];
            }
        }
        if(!msg.reference||transit>life||!msg.Fresh(pass,life-transit)){
            ++bn::referenceDeclines;
            if(bn::referencePlayback.draw.rescue)bn::EndReference(api,false);
            return;
        }
        const auto view=enemies::book.TrialView(msg.id.grab.target.spawner,msg.id.grab.target.occurrence);
        bn::Pair pair{view.key,view.peerId,c.actor[1],c.actor[2],c.body[1],c.body[2]};
        bystander::Stage stage{};stage.target=msg.id.grab.target;stage.action=LeaseAction(msg.id);stage.stage=msg.id.grab.token;
        stage.move=move.victim;stage.enemyMove=move.sync;
        stage.clips={msg.draws[1].clip,msg.draws[2].clip};stage.victim=0;stage.reference=*msg.reference;stage.solved=true;
        stage.ticket.allocation=msg.id.grab.token;stage.ticket.generation={c.actor[1].handle.generation,c.actor[2].handle.generation};
        stage.seconds={api.Seconds(c.actor[1].id,stage.clips[0]),api.Seconds(c.actor[2].id,stage.clips[1])};
        const auto age=msg.age+pass-msg.received+transit;
        const auto why=bn::DrawReference(api,runtimeScope,msg.sequence,pass+life-age,stage,pair,
            {msg.draws[1].phase,msg.draws[2].phase},msg.step==Step::Released?0.f:float(age)*.001f,life,true,currentCast);
        if(why)++bn::referenceDeclines;
        else{
            ++bn::rescueReferenceFrames;
            if(currentCast())for(unsigned role:{1u,2u}){
                const auto clip=msg.draws[role].clip;
                if(clip!=move.clips[role])continue;
                if(const auto phase=api.CurrentPhase(c.actor[role].id,clip))
                    successors::records.Measured(runtimeScope,msg.id,move,role,{},
                        {GetTickCount64(),c.actor[role].id,clip,*phase},true);
            }
            if(msg.step==Step::Released){
                const auto& d=bn::referencePlayback.draw;
                finalReferenceCast.store(std::make_shared<const NativeSync>(NativeSync{d.scope,d.through,msg.id,c,msg.family}));
                bn::referencePlayback.endFrame=ordinary_transition::Frame();
            }
        }
        return;
    }
    p.lastPacket=msg.sequence;p.seen=now;
    const auto current=[&]{return c.Bound(false)&&runtimeScope==enemies::scopeVersion.load()&&
        r97_melee::SameRoute(link,runtimeScope,GetTickCount64());};
    RescueDraws observed{};unsigned mask{};
    for(unsigned i=0;i<3;++i){
        const auto& d=msg.draws[i];
        const auto phase=NativePresentationLayer(api,c.actor[i].id,d,now,p.clips[i],p.ours[i],p.adjusted[i],current);
        if(phase){
            successors::records.Measured(runtimeScope,msg.id,msg.id.grab.Stock(msg.family),i,{}, {now,c.actor[i].id,d.clip,*phase},true);
            observed[i].clip=d.clip;observed[i].phase=*phase;mask|=1u<<i;
        }
    }
    if(mask&&!Worlds(c,observed))mask=0;
    if(mask){
        p.lastDraw=observed;p.lastMeasured=mask;
        for(unsigned i=0;i<3;++i)if(mask&(1u<<i))++bn::rescueNativeObserved[i];
    }
    if((mask&7)==7&&!p.returnedPair&&current()){
        auto drift=p.drift;
        const auto plan=PlanCopies(msg.draws,observed,!p.drift.valid,&drift);
        if(alignlog::Watching())for(unsigned role=1;role<3;++role){
            alignlog::Row proposal("copy plan",role,plan.refusal?plan.refusal:"eligible");
            if(!plan.refusal)proposal.Pose(plan.proposed[role-1]);proposal.sequence=msg.sequence;alignlog::journal.Add(proposal);
        }
        continuity::placements.Add({{runtimeScope,msg.id.grab.token,msg.id.press,ordinary_transition::Frame(),
            now,false,link.host},msg.sequence,msg.draws[0].world,observed[0].world,
            {observed[1].world,observed[2].world},plan});
        if(current()){
            if(!p.lease){
                const auto existing=bystander::drawing.load();
                if((existing&&existing->stage.target!=msg.id.grab.target)||
                   (bn::active.playing&&bn::active.stage.target!=msg.id.grab.target))return;
                if(bn::active.playing)bn::Drop(api,true);
                if(bn::current&&bn::current->frame.move.target==msg.id.grab.target)bn::current.reset();
                bystander::handbacks.Cancel(c.body[1]);bystander::handbacks.Cancel(c.body[2]);
            }
            bystander::Lease lease;lease.scope=runtimeScope;lease.action=LeaseAction(msg.id);lease.wire=msg.sequence;
            lease.stage.action=lease.action;lease.stage.stage=msg.sequence;lease.stage.target=msg.id.grab.target;
            lease.stage.move=msg.id.grab.Stock(msg.family).victim;lease.stage.enemyMove=msg.id.grab.Stock(msg.family).sync;
            lease.stage.clips={p.clips[1],p.clips[2]};lease.clips=lease.stage.clips;
            lease.copy=c.body[1];lease.copyId=c.actor[1].id;lease.playerHandle=c.actor[1].handle;
            lease.infected=c.body[2];lease.enemyId=c.actor[2].id;lease.infectedHandle=c.actor[2].handle;
            if(plan.refusal){
                // Keep measuring the signed clips. Never reacquire the roots
                // during this attempt, even if the helper turns back later.
                const auto active=bystander::drawing.load();
                if(active&&(active->scope!=runtimeScope||active->action!=lease.action||
                   active->stage.target!=lease.stage.target||active->copy!=lease.copy||active->infected!=lease.infected))return;
                if(!current())return;
                if(active)bystander::Unpublish();
                p.lease=false;p.returnedPair=true;
                for(unsigned i=1;i<3;++i)bn::ArmReturn(runtimeScope,lease.stage,lease.wire,c.actor[i],c.body[i],
                    i==1?bystander::Destination::PlayerStream:bystander::Destination::RunnerAI,observed[i].world);
                journal.Note(plan.refusal,runtimeScope,p.id,mask,c.Ids(),c.Gens(),&observed,nullptr,nullptr,{},true);
            }else if(current()&&api.Place(c.actor[1].id,plan.proposed[0])){
                if(!current()||!api.Place(c.actor[2].id,plan.proposed[1])){
                    if((!p.lease||bystander::leasedCopy.load()!=c.body[1])&&c.actor[1].Matches(c.body[1])&&mem::Player(1)==c.body[1])
                        bn::ArmReturn(runtimeScope,lease.stage,lease.wire,c.actor[1],c.body[1],bystander::Destination::PlayerStream,plan.proposed[0]);
                    journal.Note("copy placement interrupted",runtimeScope,p.id,0,{},{},nullptr,nullptr,nullptr,{},true);EndPresentation(api,now,"copy placement interrupted");return;
                }
                lease.root=plan.proposed[1];lease.grabbedPlayerRig=plan.proposed[0];lease.grabRigThrough=now+100;
                lease.writer=bystander::Writer::Authored;bystander::PublishLease(lease);p.lease=true;p.drift=drift;
            }
        }
    }
    const unsigned mark=observed[0].phase>=.95f?4u:observed[0].phase>=.5f?2u:1u;
    if(mask!=p.previousMask||!(p.marks&mark)){
        journal.Note("helper evaluated roles",runtimeScope,p.id,mask,c.Ids(),c.Gens(),&observed);p.marks|=mark;p.previousMask=mask;
    }
}
inline void ServiceHeldObserver(const Script& api,const nr_enemy::Link* link=nullptr,Id now=0,const Message& reply={}){
    ServiceHeldObserver(heldObserver,runtimeScope,now,reply,observerSync,link!=nullptr,
        [&]{return link?ResolveCast(api.context,*link,heldObserver.grab.target,true):Cast{};},
        pd::StageController,[&](Id actor,Id clip,float duration){api.Fade(actor,clip,duration);});
}
// The injury callback is the only place that opens a bite. A committed
// down keeps its ticket. Never hold a health lock across a stock call.
inline bool VictimStanding(const coop_revive::Channel& patient=coop_revive::channel,Id scope=0,Id hold=0){
    // The actual down and a verified exit are ordered on the patient.
    // An unrelated hit on the helper cannot consume the last usable phase.
    if(deadly_bite::SupportedHold(scope,hold))return patient.CanStartRescueLine(true);
    return !player_feedback::activeHit.Any()&&patient.CanStartRescueLine(true)&&!player_feedback::activeHit.Any();
}
// A delayed offer may identify the previous pair of the same physical struggle.
inline void WitnessHold(HeldObserver& p,Id scope,const Grab& g,const Cast& c,const Action& a,std::optional<Action> e,
                        bool assisted,const HoldLifetime& span){
    const Id loop=span.actors==c.actor&&span.grab.target==g.target&&span.grab.variant==g.variant&&
        !span.grab.victimHost&&SameHeldGeneration(span.action,a)?span.grab.token:0;
    // Allow incomplete grabber evidence only here. Recheck both at exit.
    if(e&&!e->instance&&!e->generation)e.reset();
    const unsigned enemy=e?e->generation:(g.token>>32?unsigned(g.token):0);
    if(!a.generation||(e&&(!enemy||e->name!=a.name||!GrabRoles(c,*e,true))))return;
    if((g.token>>32)&&g.token!=HoldGenerations(a.generation,enemy)&&(!loop||span.previousPair!=g.token)&&
       (span.actors!=c.actor||span.pair!=g.token||!span.pairEpisode||
        OwnerEpisode(enemies::FindActor(c.actor[2]),Live{g,c,a})!=span.pairEpisode))return;
    p.assisted=assisted;
    if(g==p.grab){
        if(!p.loop&&loop&&e&&p.cast.actor==c.actor&&SameHeldGeneration(p.hold,a)&&
           p.enemyGeneration==enemy){p.loop=loop;p.episode=span.episode;}
        return;
    }
    if(loop&&(loop==p.loop||(p.episode&&p.episode==span.episode&&p.cast.actor==c.actor)))p.alternate=g;
    else{
        p.Retire(p.pending);p.freed=false;p.alternate={};p.loop=loop;p.episode=loop?span.episode:0;
        p.scope=scope;p.grab=g;p.cast=c;
    }
    p.hold=a;p.enemyGeneration=enemy;p.enemyAction=e?e->instance:0;
}
inline bool SavedBeforeHit(HeldObserver& p,Id press,const coop_revive::Channel& patient){
    if(!VictimStanding(patient,p.scope,p.hold.name))return false;
    if(grab_replay::standingPlayback)deadly_bite::Saved(p.scope,p.cast,p.hold);
    p.freed=true;p.retired=press;return true;
}
inline bool SignedStart(const Message& start,const Message& m,Id now){
    return start.hostDecision&&start.id==m.id&&start.family==m.family&&start.step==Step::Started&&start.placement&&start.Fresh(now,1500);
}

template<class Resolve,class Controller,class Abort,class Current,class Capture>
inline const char* SettleSave(HeldObserver& p,const Message& m,Id scope,Id now,
        Resolve resolve,Controller read,Abort abort,Current current,Capture capture,const Message& start,
        const HoldLifetime& span,Id liveToken,const coop_revive::Channel& patient=coop_revive::channel){
    if(!m.hostDecision||m.id.grab.victimHost||!m.id.press)return "wrong rescue authority";
    if(!m.id.grab||(m.id.grab!=p.grab&&m.id.grab!=p.alternate))return "no matching physical grab witness";
    if(!scope||p.scope!=scope)return "rescue scope changed";
    const Id press=m.id.press;
    if(!m.Fresh(now,PressLife))return "signed victim start expired";
    if(p.deadline&&now>p.deadline&&!p.freed)p.Retire(p.pending);
    if(p.freed||press<=p.retired||press<p.pending)return "physical victim attempt retired";
    if(press==p.pending&&p.family!=m.family)return "rescue family changed";
    if(m.step!=Step::Started&&m.step!=Step::Phase)return "no signed rescue start";
    if(p.assisted&&!SignedStart(start,m,now))
        if(const auto why=VictimSampleGate(m,p.grab.Stock(m.family),now))return why;
    if(press>p.pending&&p.pending)p.Retire(p.pending);
    if(m.id.grab!=p.grab)std::swap(p.grab,p.alternate);
    for(unsigned pass=0;;++pass){
        const char* why{};const auto c=resolve(&why);
        if(why)return why;
        constexpr const char* changed[]{"helper changed","victim changed","grabber changed"};
        for(unsigned i=0;i<3;++i)if(c.actor[i]!=p.cast.actor[i])return changed[i];
        if(!FollowWitness(p,c,scope,observerSync))return "hold binding unavailable";
        if(!current())return "rescue route changed";
        if(!VictimStanding(patient,p.scope,p.hold.name))return "victim down or hit in progress";
        const auto v=read(c.actor[1],c.body[1]),e=read(c.actor[2],c.body[2]);
        if(!v)return "victim controller unreadable";
        if(!e)return "grabber controller unreadable";
        if(p.sent&&!v->instance&&!e->instance){
            if(!c.Bound(true))return "exit binding changed";
            if(!current())return "exit route changed";
            return SavedBeforeHit(p,press,patient)?nullptr:"victim down or hit in progress";
        }
        if(!v->instance)return "victim left hold";
        if(v->name!=p.hold.name)return "victim move changed";
        const bool witnessed=span.grab&&span.actors==c.actor&&span.grab.target==p.grab.target&&
            span.grab.variant==p.grab.variant&&!span.grab.victimHost&&SameHeldGeneration(span.action,*v)&&
            liveToken==HoldGenerations(v->generation,e->generation);
        if(p.episode&&span.grab&&span.episode&&p.episode!=span.episode)return "physical hold ended";
        const bool continuing=witnessed&&p.loop&&p.loop==span.grab.token;
        if(!continuing&&!SameHeldGeneration(p.hold,*v))return "victim hold generation changed";
        if(!continuing&&p.hold.lineage.Valid()&&(!v->lineage.Valid()||p.hold.lineage.id!=v->lineage.id||
           p.hold.lineage.context!=v->lineage.context))return "victim hold lineage changed";
        if(!GrabRoles(c,*v))return "victim hold participants changed";
        if(e->name!=v->name)return "grabber move changed";
        if(!e->generation||(!continuing&&p.enemyGeneration&&e->generation!=p.enemyGeneration))return "grabber hold generation changed";
        if(!GrabRoles(c,*e))return "grabber hold participants changed";
        if(!continuing&&p.loop&&p.loop!=span.grab.token&&
           (p.hold.instance!=v->instance||(p.enemyAction&&p.enemyAction!=e->instance)))return "physical hold ended";
        if(witnessed){p.loop=span.grab.token;if(span.episode)p.episode=span.episode;}
        if(pass)return "stock hold still running";
        if(p.tries>=3)return "stock abort retry limit";
        capture();
        if(read(c.actor[1],c.body[1])!=v)return "victim changed before abort";
        if(read(c.actor[2],c.body[2])!=e)return "grabber changed before abort";
        if(!GrabRoles(c,*v))return "victim roles changed before abort";
        if(!GrabRoles(c,*e))return "grabber roles changed before abort";
        if(!c.Bound(true))return "abort binding changed";
        if(!current())return "abort route changed";
        if(!VictimStanding(patient,p.scope,p.hold.name))return "victim down or hit in progress";
        if(!p.pending){p.pending=press;p.family=m.family;p.deadline=now+120;}
        p.hold=*v;p.enemyGeneration=e->generation;p.enemyAction=e->instance;++p.tries;
        if(!abort(c.actor[2],c.body[2],*e))return "stock abort refused";
        p.sent=true;
    }
}
// Read only the physical seat. Ignore turns and motion inside an authored action.
struct ControlWatch {
    Attempt id{};Actor victim{};Id start{};unsigned next{};bool moved{};std::optional<Pose> from{};
    void Sample(Id now){
        if(!start||now<start||now-start>3000)return;
        const auto body=mem::Resolve(victim.handle);
        if(!victim.Matches(body)||!SameActor(mem::Seat(0),victim.handle))return;
        const auto action=pd::StageController(victim,body);
        Pose pos{};float distance=-1;
        if(!action||action->instance)from.reset();
        else if(!moved&&pd::ReadPlacementBody(body,pos)){
            if(!from)from=pos;
            distance=std::hypot(pos.position[0]-from->position[0],pos.position[2]-from->position[2]);
        }
        const bool step=distance>.02f;
        constexpr unsigned times[]{0,500,2750};
        if(next<std::size(times)&&now-start>=times[next])++next;else if(!step)return;
        moved|=step;
        victim_camera::View view{};victim_camera::Stack(victim_camera::Viewport(body).manager,view);
        const auto weapon=equipment::Selected(victim.handle,body);
        tw_player_inputs::Flags flags{};float dt{};int bits=-1;
        if(tw_player_inputs::ReadLocal(body,native_join::shared.frames.load(),flags,dt)){
            bits=0;for(unsigned i=0;i<8;++i)bits|=flags[i]<<i;
        }
        if(victim.Matches(body))handbacks.Observe(now,{runtimeScope,id.grab.token,id.press,now-start,view.head.table,
            view.head.selector,weapon.id,action?action->name:~Id{},bits,weapon.valid?int(weapon.switching):-1,distance,step},nullptr);
    }
};
inline ControlWatch controls;
inline void ObserveHostRescue(const Script& api,const nr_enemy::Link& link,Id now,const Message& offer){
    auto& p=heldObserver;
    const auto reply=channel.Reply(runtimeScope);
    ServiceHeldObserver(api,&link,now,reply);
    if(!p.active.press&&offer.hostHold&&!offer.id.grab.victimHost&&offer.Fresh(now,OfferLife)){
        const auto c=ResolveCast(api.context,link,offer.id.grab.target,true);
        const auto a=c.Bound(true)?pd::StageController(c.actor[1],c.body[1]):std::nullopt;
        if(a&&a->instance&&GrabRoles(c,*a)&&RescueVariant(*a,true)==offer.id.grab.variant){
            alignment::Observe(offer.id.grab,c,true,link.host,now);
            WitnessHold(p,runtimeScope,offer.id.grab,c,*a,pd::StageController(c.actor[2],c.body[2]),
                        offer.hostHold->assist==Assist::Admitted,lifetime);
        }
    }
    if(!reply.hostDecision||!reply.id.press||reply.id.grab.victimHost||reply.sequence==p.seq)return;
    if(p.Released(reply))return;
    if(reply.step!=Step::Started&&reply.step!=Step::Phase)return;
    const auto& stockMove=reply.id.grab.Stock(reply.family);
    const auto serial=successors::records.Presentation(runtimeScope,reply.id,stockMove,p.grab==reply.id.grab?p.cast.Ids():std::array<Id,3>{});
    const auto gate=[&](const char* why){
        if((!p.active.press&&reply.id.press<=p.retired)||(!reply.Fresh(now,PressLife)&&reply.received<=now))p.seq=reply.sequence;
        if(p.gateSequence!=reply.sequence||p.gateReason!=why){
            p.gateSequence=reply.sequence;p.gateReason=why;IntroNote(reply,"start gate",why);
        }
        successors::records.VictimPresentation(serial,why,stockMove.victim);
    };
    if(!p.active.press){
        // A failed local exit must not erase the host's winning start.
        if(p.scope==runtimeScope&&!p.freed&&reply.id.press>p.retired&&reply.id.press>=p.pending&&
           (reply.id.grab==p.grab||reply.id.grab==p.alternate)&&reply.Fresh(now,PressLife)){
            const auto actors=p.cast.Bound(true)?p.cast:ResolveCast(api.context,link,p.grab.target,true);
            if(SameWitness(p,actors))saveWitness={reply.id,actors,p.loop};
        }
        const auto start=reply.step==Step::Started?reply:channel.Latest(runtimeScope,2);
        const auto resolve=[&](const char** why){return ResolveCast(api.context,link,p.grab.target,true,why);};
        const auto current=[&]{return r97_melee::SameRoute(link,runtimeScope,GetTickCount64());};
        const auto abort=[&](const Actor& e,Id body,Action a){
            const auto admit=deadly_bite::SupportedHold(p.scope,p.hold.name)?
                +[]{return coop_revive::channel.CanStartRescueLine(true);}:+[]{return VictimStanding();};
            return victim_roots::AbortExact(e,body,a,false,admit);
        };
        const auto before=[&]{turn::Capture(p.cast,reply.id,true,link.host,"before hold release",0,&reply.draws,"signed",reply.reference);};
        if(const auto why=SettleSave(p,reply,runtimeScope,now,resolve,pd::StageController,abort,current,before,start,lifetime,live.grab.token))
            return gate(why);
        controls={reply.id,p.cast.actor[1],now};controls.Sample(now);
        journal.Note("physical rescue exit verified",runtimeScope,reply.id,p.tries,p.cast.Ids(),p.cast.Gens());
        if(p.assisted&&SignedStart(start,reply,now))
            ChangeRescue(now,{reply.id.grab},[&]{p.signedStart=start.draws[0].world;});
        WatchView(reply.id,true,now);
        turn::Begin(reply.id,p.cast,reply.family,true,link.host,now);
        ChangeRescue(now,{reply.id.grab},[&]{p.active=reply.id;});
        saveWitness={p.active,p.cast,p.loop};
        observerSync.store(std::make_shared<const NativeSync>(NativeSync{runtimeScope,now+30000,p.active,p.cast,reply.family,true}));
        journal.Note("physical victim accepted host rescue",runtimeScope,p.active,0,p.cast.Ids(),p.cast.Gens());
    }else{
        if(!reply.Fresh(now,PressLife)){gate("signed victim start expired");return;}
        if(p.active!=reply.id||reply.family!=p.family){gate("active rescue changed");return;}
        const char* why{};const auto c=ResolveCast(api.context,link,p.grab.target,true,&why);
        if(!FollowWitness(p,c,runtimeScope,observerSync)){gate(why?why:"active reservation changed");return;}
    }
    p.seen=now;p.seq=reply.sequence;
    turn::Sample(reply.id,reply.draws,"signed",reply.reference);
    if(reply.step!=Step::Phase)return;
    const auto current=[&]{return p.cast.Bound(true)&&r97_melee::SameRoute(link,runtimeScope,GetTickCount64());};
    for(unsigned i=0;i<3;++i){
        const auto& draw=reply.draws[i];
        if(i==0&&p.signedStart&&!draw.clip)IntroNote(reply,"start gate","missing signed helper clip");
        if(i==0&&p.signedStart&&draw.clip){
            // Only this seat's remote helper is rendered from the owner's
            // signed start. A PHASE can arrive before START on another lane.
            Pose offset{};
            auto introResult=[&](const char* reason,const Pose* wanted=nullptr){
                if(alignlog::Watching())IntroNote(reply,"signed intro",reason,wanted);
            };
            if(!api.Aligned(p.cast.actor[0].id,draw.clip,{},0,offset)){introResult("offset unavailable");continue;}
            const auto reference=bystander::Solve(*p.signedStart,offset);
            Pose expected{},displayed{};
            if(!api.Aligned(p.cast.actor[0].id,draw.clip,reference,draw.phase,expected)){introResult("projection unreadable");continue;}
            if(!bn::Displayed(p.cast.actor[0],p.cast.body[0],displayed)){introResult("draw unreadable",&expected);continue;}
            if(!pair_alignment::SamePlayerPose(displayed,expected,.18f*.18f,.96f)){
                introResult("distance or heading",&expected);
                alignlog::Value("intro guard draw",p.cast.body[0],displayed,false,reply.sequence);continue;
            }
            if(!current()){introResult("stale cast or route",&expected);continue;}
            if(!api.PlayLayer(p.cast.actor[0].id,draw.clip,&reference,draw.phase,.08f,current)){introResult("play refused",&expected);continue;}
            introResult("accepted",&expected);
            p.clips[0]=p.ours[0]=draw.clip;p.adjusted[0]=now;
            ChangeRescue(now,{p.active.grab},[&]{p.signedStart.reset();});
            if(const auto phase=api.CurrentPhase(p.cast.actor[0].id,draw.clip))
                successors::records.Measured(runtimeScope,p.active,stockMove,0,{},
                    {GetTickCount64(),p.cast.actor[0].id,draw.clip,*phase},true);
            journal.Note("replica applied signed rescue start",runtimeScope,p.active,draw.clip);
        }else if(i==1){
            if(const auto reason=VictimSampleGate(reply,stockMove,now))gate(reason);
            else StartVictimSolo(api,link,observerSync.load(),true,false,{p.hold.name,p.hold.generation},stockMove,serial,reply.received+150-reply.age,p.victimIssued);
        }else if(const auto phase=NativePresentationLayer(api,p.cast.actor[i].id,draw,now,p.clips[i],p.ours[i],p.adjusted[i],current))
            successors::records.Measured(runtimeScope,p.active,stockMove,i,{},
                {now,p.cast.actor[i].id,draw.clip,*phase},true);
    }
}
#include "rescue_approach_play.inl"

inline void RecordGuestCamera(const nr_enemy::Link& link,Id now,const Presentation& p,const Message& m,const char* reason){
    // The script still has to validate playback. Share the existing journal's
    // clock sample, including an unavailable frame, until that check is over.
    const auto frame=ordinary_transition::Frame();
    camera::Record(runtimeScope,now,frame,p,m,reason);
    if(!camera_history::On())return;
    camera_history::Event event{};event.kind=camera_history::Kind::Rescue;
    auto& r=event.row;r.site=impact::Site::Set;r.scope=runtimeScope;r.tick=now;r.frame=frame;
    r.caller=retail::rescue_camera::Target.rva;r.host=link.host;r.room=link.encounter;r.run=link.run;
    r.episode=p.id.press;r.wire=m.sequence;r.subject=p.cast.actor[0].id;r.target=p.cast.actor[2].id;
    r.seat=1;r.known=true;r.result=reason&&std::string_view(reason)=="target submitted";
    r.skipped=!r.result&&(!reason||std::string_view(reason)!="target dispatch failed");
    camera_history::Publish(event);
}

// Twelve Weeks renews force-melee-camera-target on the local script frame.
// No look lock or global reset: both could outlive or cancel another view.
inline void GuestCamera(const Script& api,const nr_enemy::Link& link,const Message& m,Id now){
    melee_trace::ErrorState preserve;
    const auto& p=showing;
    const auto& c=p.cast;
    const auto ready=[&]()->const char*{
        if(const auto why=successors::PlayerRefusal(c))return why;
        if(!c.Bound(false))return "cast changed after health check";
        const auto physical=pd::StageController(c.actor[0],c.body[0]);
        if(!physical)return "helper controller unreadable";
        if(physical->instance)return "helper controller occupied";
        return camera::SceneRefusal(m,runtimeScope,link,enemies::book,enemies::channel,channel,
            p,[]{return GetTickCount64();},[&]{return tw_player_inputs::detail::IsLocalContext(c.body[0]);});
    };
    const auto submit=[&](Id enemy){
        alignas(16) Id result[2]{};
        return nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(
            mem::game+retail::rescue_camera::Target.rva),result,1,&enemy,api.context);
    };
    const auto* reason=!camera::available?"stock command unavailable":
        camera::Frame(p,m,link.host,now,[&](Id actor,Id clip){return api.CurrentPhase(actor,clip);},ready,submit);
    RecordGuestCamera(link,now,p,m,reason);
}
// The dog's hold on this PC's own player, read from both seats of the action.
inline dog_release::Reading ReadDogHold(const Actor& dog,std::optional<Action>& held){
    using dog_release::Look;
    held.reset();
    const auto body=mem::Resolve(dog.handle);
    if(!dog.Matches(body))return {Look::Free};
    const auto action=pd::StageController(dog,body);
    std::array<mem::Handle,2> roles{};
    if(!action)return {Look::Unreadable};
    if(!action->instance)return {Look::Free};
    if(!mem::Read(action->instance+0x1108,roles))return {Look::Unreadable};
    if(!SameActor(roles[0],dog.handle)||!SameActor(roles[1],mem::Seat(0)))return {Look::Other};
    held=action;return {Look::Holding,{action->instance,action->generation}};
}
inline const bool dogHoldReader=[]{
    guest_combat::readDogHold=[](const Actor& dog){std::optional<Action> held;return ReadDogHold(dog,held);};
    return true;
}();
// The stock exit is the one a verified rescue uses. It changes no health.
inline void ReleaseDogHold(Id now){
    std::optional<Action> held;
    guest_combat::dogShots.Service(runtimeScope,now,[&](const Actor& dog){return ReadDogHold(dog,held);},
        []{return VictimStanding();},[&](const Actor& dog){
        return held&&victim_roots::AbortExact(dog,mem::Resolve(dog.handle),*held,false,+[]{return VictimStanding();});
    });
}
inline void HelperFrame(const Script& api,const nr_enemy::Link& link,Id now){
    const bool hostMode=r97_melee::playerDodges.SupportsHostRescue(runtimeScope);
    const bool localDecision=hostMode&&link.host;
    const auto offer=localDecision?channel.Published(runtimeScope,0):channel.Latest(runtimeScope,0);
    if(hostMode&&!link.host)ObserveHostRescue(api,link,now,offer);
    if(offer.sequence&&offer.Fresh(now,OfferLife)&&(!hostMode||(offer.hostHold&&offer.id.grab.victimHost!=link.host))){
        const auto previous=offered.load();
        const auto stamp=offer.received-offer.age;
        const bool reuse=previous&&previous->at==stamp&&previous->grab==offer.id.grab&&previous->cast.Bound(false);
        const auto c=reuse?previous->cast:ResolveCast(api.context,link,offer.id.grab.target,false);
        Candidate candidate{runtimeScope,stamp,offer.id.grab,c};
        if(c.Bound(false)){
            if(!reuse)speech::Bind(offer.id.grab,c,offer.hostHold?offer.hostHold->hold.episode:0,0);
            candidate.reach=DisplayedReach(c,candidate.placement,&candidate.admittedByApproach);
            if(candidate.reach==Reach::Unmeasured)candidate.reach=BodyReach(c,&candidate.admittedByApproach);
            else candidate.measured=bn::Displayed(c.actor[1],c.body[1],candidate.placement[1].world);
            candidate.helperRefusal=HelperRefusal(c,&candidate.soloTarget);
        }
        if(offer.hostHold){
            candidate.hostHold=offer.hostHold->hold;
            candidate.assist=offer.hostHold->assist==Assist::Admitted&&r97_melee::playerDodges.SupportsRescueApproach(runtimeScope);
            candidate.sprintRefit=candidate.assist&&(localDecision||r97_melee::playerDodges.SupportsSprintRefit(runtimeScope));
            candidate.displayedPair=[](const Cast& cast,Pose& helper,Pose& enemy){
                return cast.Bound(false)&&bn::Displayed(cast.actor[0],cast.body[0],helper)&&bn::Displayed(cast.actor[2],cast.body[2],enemy);
            };
            candidate.samplePress=[](const Cast& cast,Pose& helper){
                if(!cast.Bound(false)||!bn::Displayed(cast.actor[0],cast.body[0],helper))return false;
                for(unsigned i:{2u,1u}){
                    Pose other{};
                    if(bn::Displayed(cast.actor[i],cast.body[i],other)&&RescuePressNear(helper,other))return true;
                }
                return false;
            };
        }
        if(offer.decision){
            candidate.clipOfferSequence=offer.sequence;
            if(reuse&&previous->clipOfferSequence==offer.sequence)candidate.decision=previous->decision;
            else{
                const bool bound=c.Bound(false);
                candidate.decision=HelperClips(offer.id.grab,offer.decision->families,[&](unsigned role,Id clip){
                    return bound&&api.Seconds(c.actor[role].id,clip)>0;
                });
            }
        }
        if(c.body[2])alignment::Observe(offer.id.grab,c,false,link.host,now);
        offered.store(std::make_shared<const Candidate>(candidate));
    }else offered.store({});
    const auto entry=localDecision?channel.Published(runtimeScope,2):channel.Latest(runtimeScope,2);
    const auto approachRequest=channel.Published(runtimeScope,1);
    // The helper can start another action between refreshes or while the
    // victim is missing. Check the reserved helper independently of the offer.
    bool interrupted=false;
    bool idle=false;
    if(approachRequest.step==Step::Request&&approachRequest.hostHold&&approachRequest.hostHold->sprint&&
       (entry.id!=approachRequest.id||entry.step==Step::Approach)){
        Cast reserved{};
        {std::lock_guard lock(inputLock);if(choice.current==approachRequest.id)reserved=reservedCast;}
        if(reserved.body[0]&&reserved.actor[0].Matches(reserved.body[0])){
            const auto action=pd::StageController(reserved.actor[0],reserved.body[0]);
            interrupted=CancelBusySprint(channel,runtimeScope,now,approachRequest,action);
            idle=action&&!action->instance;
        }
    }
    if(interrupted){
        approachMove={};localContact={};
    }else if(approachRequest.hostHold&&approachRequest.hostHold->assist==Assist::Admitted&&approachRequest.step==Step::Request){
        if(entry.id==approachRequest.id&&entry.step==Step::Approach){
            // OwnerFrame keeps the original grant on the first missing observation.
            // The physical helper can move again only after the live hold is verified.
            if(!localDecision||live.grab||!grant.Matches(approachRequest,now))
                AdvanceApproach(api,approachRequest,offer,now,entry.sequence);
        }else if(!approachRequest.Fresh(now,1500)){
            GrantRecord(runtimeScope,approachRequest,true).Save(now,"no matching grant before timeout");
            Canceled(approachRequest.id,now,"host grant expired",0,{});
            journal.Note("rescue approach stopped",runtimeScope,approachRequest.id,0,{}, {},nullptr,"host grant expired");
            channel.Publish(runtimeScope,now,approachRequest.id,Step::Cancel,{},false,Family::Knife,
                            ClipDecision{0,Refusal::Expired},{},{},true);
        }
    }else{
        if(approachMove.id.press)ChangeRescue(now,{approachMove.id.grab},[&]{approachMove={};});
        if(idle&&!localDecision&&entry.step==Step::Approach&&entry.id==approachRequest.id&&
           approachRequest.hostHold&&approachRequest.hostHold->sprint)
            RefreshSprintContact(approachRequest,offer,now);
    }
    if(entry.id==approachRequest.id&&entry.step==Step::Ordinary&&approachRequest.hostHold&&
       approachRequest.hostHold->assist!=Assist::Off){
        GrantRecord replyRecord(runtimeScope,approachRequest,true);
        replyRecord.currentToken=offer.id.grab.token;replyRecord.offerSequence=offer.sequence;
        replyRecord.Save(now,entry.decision?Name(entry.decision->refusal):"ordinary reply");
    }
    HelperChoice observedInput{};
    static Attempt seenEntry{};
    Cast cast;HostHold hold{};Message reply{};bool play=false,ended=false;
    {std::lock_guard lock(inputLock);
     if(localDecision){
         const auto phase=channel.Published(runtimeScope,3);
         if(entry.id==choice.current)reply=entry;
         if(phase.id==choice.current&&phase.sequence>reply.sequence)reply=phase;
     }else reply=channel.Reply(runtimeScope,choice.current);
     if(entry.step==Step::Started&&entry.placement&&entry.id==choice.current&&entry.id!=seenEntry){
         seenEntry=entry.id;journal.Note("signed start placement",runtimeScope,entry.id,0,{}, {},&entry.draws);
     }
     if(reply.sequence&&reply.id==choice.current){
         auto next=choice;
         if(next.Reply(reply.id,reply.step)){
             ChangeRescue(now,{reply.id.grab},[&]{choice=next;sprintReservation.Clear();});
             if(!localDecision){
                 if(choice.state==Step::Started)WatchView(reply.id,false,now);
                 if(choice.state==Step::Released)rescue_camera_trace::history.End(ViewKey(reply.id,false),now,"signed-end");
             }
             if(reply.step==Step::Released&&reply.placement)
                 journal.Note("signed final placement",runtimeScope,reply.id,reply.RoleMask(),{}, {},&reply.draws);
             if(reply.step==Step::Ordinary)NoteRefusal(runtimeScope,reply);
             else journal.Note(reply.step==Step::Released?"signed release":"rescue authorized",runtimeScope,reply.id);
             channel.Clear(runtimeScope,1);
         }
         play=choice.state==Step::Started&&reply.step==Step::Phase;
         ended=choice.state==Step::Released;cast=reservedCast;hold=reservedHold;
     }
     if(choice.state==Step::Request){
         if(!choice.rescueOnly&&choice.Message(now)==Step::Cancel){
             std::optional<ClipDecision> decision;
             if(reservedWithReadiness)decision=ClipDecision{0,Refusal::Expired};
             channel.Publish(runtimeScope,now,choice.current,Step::Cancel,{},false,Family::Knife,decision,{},{},choice.rescueOnly);
         }
     }else if(!choice.deferred&&!choice.down&&choice.state!=Step::Started&&now>traceUntil)watching=false;
     observedInput=choice;
    }
    if(!link.host)BindHelperStart(reply,observedInput,cast,now);
    if(showing.id.press&&now>=showing.seen&&now-showing.seen>350)observerPause.Stop();
    if(!localDecision&&showing.id==reply.id&&showing.id.press)cast=showing.cast;
    const bool update=play&&NewHelperPhase(showing,reply);
    const bool rebind=!localDecision&&play&&reply.id.press>retiredPresentation&&
        (update?reply.Fresh(now,OfferLife):reply.sequence==showing.lastPacket)&&!cast.Bound(false);
    const bool eligible=localDecision||(!update&&!rebind)||(!observedInput.rescueOnly&&!reply.hostDecision)||
        HelperPhaseCurrent(reply,channel.Latest(runtimeScope,0),hold,now,!update);
    if(rebind&&eligible){
        const auto next=ResolveCast(api.context,link,reply.id.grab.target,false);
        const auto reason=next.actor!=cast.actor?"different participant":!next.Bound(false)?"unresolved seats":
            ObserverRefusal(next,reply.id.grab.Stock(reply.family),reply.id.grab.variant);
        if(!reason&&runtimeScope==enemies::scopeVersion.load()&&r97_melee::SameRoute(link,runtimeScope,now)&&
           FollowHelper(showing,localContact,cast,next,reply,runtimeScope,now,observerSync)){
            if(turn::window.id==reply.id)turn::window.cast=cast;
            IntroNote(reply,"helper rebound","same three lives");
        }else IntroNote(reply,"rebind refused",reason?reason:"route or receipt changed");
    }
    if(!localDecision&&(update||(ended&&playback_options::reference.load()&&reply.reference&&showing.id==reply.id)))Present(api,link,reply,cast,now,eligible);
    if(!localDecision&&update&&eligible)PresentCopyVictim(api,link,reply,cast,now);
    if(showing.id.press&&(ended||now-showing.seen>350))EndPresentation(api,now,ended?"signed release":"presentation timed out");
    attachmentTrace.Observe(runtimeScope,observedInput,showing.id,now);
    if(play&&!link.host&&reply.id.grab.victimHost&&showing.id==reply.id)GuestCamera(api,link,reply,now);
    if(!localDecision&&reply.sequence&&reply.id==observedInput.current&&
       (reply.step==Step::Ordinary||reply.step==Step::Started)){
        static Id seenScope{},seenSequence{};
        if(runtimeScope!=seenScope||reply.sequence!=seenSequence){
            seenScope=runtimeScope;seenSequence=reply.sequence;
            rescue_fit::Outcome(runtimeScope,now,reply.id,link.host,reply.sequence,true,
                reply.step==Step::Started?"started":reply.decision?Name(reply.decision->refusal):"no reason on wire");
        }
    }
}
inline void ScriptTick(void* vm,Id now,bool held){
    const Id scope=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();const Script api{mem::game,vm};
    static Id servicedFrame{};
    if(!vm||!r15_context::OwnsIdleFrame()){
        if(held||scope!=runtimeScope||!link.connected)alignment::Reset();
        return;
    }
    speech::quiet.ObserveConnection(scope,link.connected,now);
    speech::Context(link,scope);
    if(scope!=runtimeScope){
        alignment::Reset();
        ownerPause.Reset();observerPause.Reset();successors::sharedReturn.store({});successors::signedVictimReturn.store({});
        rescue_camera_trace::history.Stop(now,"scope-end");
        turn::Stop();
        pendingSave={};saveWitness={};waitingPhase={};hostVoiceRetry={};
        if(showing.id.press)ChangeRescue(now,{showing.id.grab},[&]{
            observerSync.store({});bystander::Unpublish();showing={};
        });
        ServiceHeldObserver(api);
        // Placement can be staged before the controller accepts playback.
        ChangeRescue(now,{heldObserver.signedStart?heldObserver.grab:Grab{}},[]{heldObserver={};});
        prone_query::Clear();attachmentTrace={};ResetInput(scope);
        ChangeRescue(now,{grant.id.grab,approachMove.id.grab,localContact.id.grab,live.grab,started.grab,
                          stockWait[0].Active(),stockWait[1].Active()},[&]{
            pendingSync.store({});nativeSync.store({});victimSync.store({});
            successors::removedRow.store({});successors::watchedRow.store({});successors::victimRetry.store({});
            owner={};hostHelperOwner={};stockWait={};grant={};approachMove={};localContact={};
            lifetime={};live=started={};exitSample={};controls={};
            lastRequest=waitingRequest=servicedFrame=retiredPresentation=0;runtimeScope=scope;
        });
    }
    if(!scope||native_join::practiceProfile){alignment::Reset();return;}
    if(held||!r97_melee::SameRoute(link,scope,now)||!r97_melee::playerDodges.SupportsRescue(scope)){
        alignment::Reset();
        ownerPause.Stop();observerPause.Stop();
        rescue_camera_trace::history.Stop(now,"route-or-pause");
        if(turn::window.id.press)turn::Stop();
        inputEnabled=false;
        ChangeRescue(now,{approachMove.id.grab,localContact.id.grab,grant.id.grab},[&]{
            approachMove={};localContact={};grant={};lifetime.End();
        });
        ServiceHeldObserver(api);
        if(playback_options::rescueHostDecides.load()||r97_melee::playerDodges.SupportsRescueApproach(scope)){
            std::lock_guard guard(inputLock);
            if(choice.rescueOnly){
                ChangeRescue(now,{ReservedGrab(),rescueEdge?mappedPress.grab:Grab{}},[&]{
                    sprintReservation.Clear();choice={};rescueEdge.reset();edgeOffer.reset();saved={};reservedCast={};reservedHold={};
                    channel.Clear(scope,1);
                });
            }
        }
        if(live.grab)ChangeRescue(now,{live.grab},[&]{live={};channel.Clear(scope,0);});
        offered.store({});
        if(showing.id.press)EndPresentation(api,now,"route unavailable or paused");
        return;
    }
    alignment::Connect(link);
    if(!inputEnabled.load()){
        std::lock_guard lock(inputLock);comboKnown=false;inputEnabled=true;
    }
    const auto frame=ordinary_transition::Frame();
    if(frame&&frame==servicedFrame)return;servicedFrame=frame;
    PollSuccessorSamples(api,now);
    ReleaseDogHold(now);controls.Sample(now);ObserveSavedPartner(now);ObserveExit(now);RetryVictimSolo(api,link);OwnerFrame(api,link,now);HelperFrame(api,link,now);
    if(link.host){
        ServiceHostVoice(link,now,live.grab);
    }else{
        if(live.grab&&!saveWitness.SameHold(live,lifetime))saveWitness={};
        if(live.grab&&!waitingPhase.SameHold(live,lifetime))waitingPhase={};
        if(auto n=channel.Voice(scope,now);n.press&&n.press==saveWitness.id.press&&n.token==saveWitness.id.grab.token)
            channel.FinishVoice(scope,n,TrySaveVoice(link,saveWitness.id,saveWitness.cast,now,n));
    }
    CheckLocalPlayback(api,link,GetTickCount64());
    if(turn::window.id.press){
        const auto& w=turn::window;
        alignment::Observe(w.id.grab,w.cast,w.local,w.host,now);
    }
    turn::Tick(now);
    alignment::Tick(now);
}
}

namespace standalone::victim_roots {
inline bool PauseLocalStart(void* args,const char* path){
    using namespace grapple_rescue;
    if(!ownerPause.published.load()&&!observerPause.published.load())return false;
    melee_trace::ErrorState preserve;
    if(native_join::practiceProfile||!enemies::worldActive.load()||
       (expected.Any()&&expected.Current())||(melee::incomingNpc.Any()&&melee::incomingNpc.Current()))return false;
    const auto d=ReadDescriptor(args,false,0,0,true);
    if(!d.a||!d.b||!(melee::VictimAttack(d.name)||melee::ClickerFrenzy(d.name)||GrabOpening(d.name)))return false;
    const auto link=enemies::CurrentLink();
    const auto scope=enemies::scopeVersion.load(),now=GetTickCount64();
    if(!melee::SameRoute(link,scope,now))return false;
    for(auto* pause:{&ownerPause,&observerPause}){
        const auto origin=pause->published.load();
        if(!origin)continue;
        const auto& source=pause==&ownerPause?nativeSync:observerSync;
        const auto active=source.load();
        if(!active||RescueOrigin(active)!=origin||active->scope!=scope||
           !SameActor(d.attacker,active->cast.actor[2].handle))continue;
        const bool physical=active->id.grab.victimHost==link.host;
        const auto c=active->cast.Resolved();
        if(c.body[2]!=d.a)continue;
        if(now>pause->through.load()||!c.Bound(physical)||
           !CompatibleObserver(c,active->id.grab.Stock(active->family))||
           (pause==&ownerPause&&pause->paired.load()&&!SharedRoles(active))){
            std::unique_lock change(witnessChange,std::try_to_lock);
            if(change&&source.load()==active)pause->Interrupt(origin);
            continue;
        }
        if(pause->published.load()!=origin||source.load()!=active)continue;
        pausedStarts.Add({{scope,active->id.grab.token,active->id.press,ordinary_transition::Frame(),now,physical,link.host},
            c.actor[2].id,d.name,c.actor[2].handle.generation,path});
        return true;
    }
    return false;
}
}
