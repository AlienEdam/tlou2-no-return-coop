#pragma once
#include "grapple_rescue_cast.hpp"
#include "grapple_rescue_wire.hpp"
#include "bystander_wire.hpp"
#include "enemy_transport.hpp"
#include "guest_hit_owners.hpp"
#include "native_melee_action.hpp"
#include "retail_pins.hpp"
#include "tw_player_paired.hpp"

namespace standalone::grapple_rescue {
inline bool OnlySwingTarget(const Cast& cast,const victim_roots::Action& action,const std::array<mem::Handle,4>& roles){
    if(!SameActor(roles[1],cast.actor[2].handle)||roles[2].slot||roles[2].generation||roles[3].slot||roles[3].generation)return false;
    Id def{},move{},first{},clip{},second{};
    if(!mem::Read(action.instance+0xe90,def)||!def||!mem::Read(def,move)||move!=action.name||
       !mem::Read(def+0x68,first)||!first||!mem::Read(first+0x20,clip)||!clip||!mem::Read(def+0x70,second)||second)return false;
    const auto registered=tw_player_paired::detail::Observe(mem::game,cast.body[0],true);
    if(registered.state!=tw_player_paired::State::Ordinary||registered.action.live!=action.instance||
       registered.action.generation!=action.generation)return false;
    unsigned helpers{};
    for(const auto& row:registered.rows){
        if(!row.address)continue;
        if(row.process.live!=cast.body[0]||row.process.generation!=cast.actor[0].handle.generation||row.id!=cast.actor[0].id)return false;
        ++helpers;
    }
    return helpers==1&&cast.actor[0].Matches(cast.body[0])&&cast.actor[2].Matches(cast.body[2]);
}
inline const char* HelperActionRefusal(const Cast& cast,const victim_roots::Action& action,bool* targetOnly=nullptr){
    if(!action.instance)return nullptr;
    if(!r97_melee::FreeSwingName(action.name))return "helper melee action occupied";
    std::array<mem::Handle,4> roles{};
    if(!mem::Read(action.instance+0x1108,roles))return "helper swing roles unreadable";
    if(!SameActor(roles[0],cast.actor[0].handle))return "helper swing performer changed";
    if(OnlySwingTarget(cast,action,roles)){if(targetOnly)*targetOnly=true;return nullptr;}
    for(unsigned i=1;i<roles.size();++i)
        if(roles[i].slot||roles[i].generation)return "helper swing has another participant";
    return nullptr;
}
// The signed victim episode survives stock replacing the struggle loop allocation.
struct HoldLifetime {
    Grab grab{};
    std::array<Actor,3> actors{};
    victim_roots::Action action{};
    Id episode{},serial{},witnessFrame{};
    bool sharedLastFrame{};
    Grab Bind(Grab observed,const std::array<Actor,3>& current,const victim_roots::Action& native,Id ownerEpisode,bool sharedAction,bool witnessed=false){
        const bool sameCast=grab&&grab.target==observed.target&&grab.variant==observed.variant&&
            grab.victimHost==observed.victimHost&&actors==current;
        const bool sameAllocation=action.instance&&action.instance==native.instance&&action.generation&&
            action.generation==native.generation&&action.name==native.name;
        // Once a signed hold is known, require its owner to confirm it again before acting.
        if(sameCast&&episode&&!ownerEpisode)return {};
        const bool nativeSuccessor=sharedLastFrame&&sharedAction&&action.instance!=native.instance&&action.name==native.name&&
            victim_roots::Follows(native.lineage,action.lineage);
        // Both controllers can rebuild the same stock loop between script ticks, independently of
        // allocation or phase numbering. The caller must have witnessed this pair continuously.
        const bool compatibleLineage=!action.lineage.Valid()||!native.lineage.Valid()||
            (native.lineage.id==action.lineage.id&&native.lineage.context==action.lineage.context&&native.lineage.step>=action.lineage.step);
        const bool sameLoop=witnessed&&compatibleLineage&&action.name==native.name&&
            action.generation&&native.generation&&action.instance&&native.instance;
        const bool sameHold=episode&&ownerEpisode?episode==ownerEpisode:(sameAllocation||nativeSuccessor||sameLoop);
        const bool continued=sameCast&&sameHold;
        observed.token=continued?grab.token:++serial;
        if(!continued||ownerEpisode)episode=ownerEpisode;
        actors=current;action=native;grab=observed;sharedLastFrame=sharedAction;
        return grab;
    }
    void End(){grab={};episode=witnessFrame=0;sharedLastFrame=false;}
};
inline bool PlayersOverlap(mem::Handle physical,mem::Handle partner,Id now){
    const auto matches=[&](const std::shared_ptr<const NativeSync>& sync,unsigned local){
        return sync&&sync->scope==enemies::scopeVersion.load()&&now<=sync->through&&
            SameActor(sync->cast.actor[local].handle,physical)&&SameActor(sync->cast.actor[1-local].handle,partner);
    };
    const auto authority=nativeSync.load(),observer=observerSync.load();
    return matches(authority,authority&&authority->reverse?0:1)||
           matches(observer,observer&&observer->reverse?1:0);
}
struct Candidate {
    Id scope{},at{};Grab grab{};Cast cast{};Reach reach{};RescueDraws placement{};bool measured{};
    const char* helperRefusal{};
    std::optional<ClipDecision> decision{};
    Id clipOfferSequence{};
    bool soloTarget{},admittedByApproach{};
    std::optional<HostHold> hostHold{};
    bool assist{};
    bool (*displayedPair)(const Cast&,Pose&,Pose&){};
    bool (*samplePress)(const Cast&,Pose&){};
    bool (*physicalHelper)(const Cast&,Pose&){};
    bool awaitingOffer{};
    const char* Refusal() const{
        if(reach==Reach::Unmeasured)return "helper or infected placement unavailable";
        if(reach==Reach::Behind)return "infected outside helper facing";
        if(reach==Reach::Distant)return "infected outside melee acquisition range";
        return helperRefusal;
    }
};
// The signed pair and the rescue offer travel separately. A current
// struggle can reserve input only. It cannot grant movement or a search.
inline std::optional<Grab> PendingGuestGrab(const bystander::Received& row,Id now,Id transit,
                                           const Message& witness,Id standing,Id wall){
    const auto& f=row.frame;
    const auto& s=f.move;
    // A new signed animation sample can precede its playerWire link.
    // GuestHoldMatches still requires that link before the host may grant.
    if(!bystander::FreshRunnerSample(row,now,transit,OfferLife)||f.released||
       !s.solved||!s.ticket.allocation||!bystander::Valid(f)||
       s.victim!=0||s.move!=s.enemyMove||
       (s.move!=standing&&s.move!=wall))return {};
    const auto token=HoldGenerations(s.ticket.generation[0],s.ticket.generation[1]);
    if(!token)return {};
    const Grab grab{s.target,token,s.move==wall?Variant::Wall:Variant::Open,false};
    if(witness.sequence&&(witness.received>=row.at||witness.id.grab==grab)&&
       (witness.id.grab!=grab||witness.step!=Step::Offer||!witness.decision||!witness.decision->families))return {};
    return grab;
}
// The wrapper returns a boolean. A missed hook needs independent evidence that
// this call installed a new action for the exact selected pair.
inline bool ConfirmStartedSave(const Selection& s,const std::optional<victim_roots::Action>& before,
                              const victim_roots::Action& after,Id definition,const std::array<mem::Handle,4>& slots){
    if(!s.selected||s.committing||!before||!after.instance||!after.generation||
       (before->instance==after.instance&&before->generation==after.generation))return false;
    const auto& move=s.attempt.grab.Stock(s.family);
    if(after.name==move.sync)return SyncDefinition(definition,slots,s.handles[0],s.handles[2],move);
    Id name{},module{},track{},clip{};
    return after.name==move.entry&&definition&&definition==s.returnedDefinition&&
        mem::Read(definition,name)&&name==move.entry&&mem::Read(definition+8,module)&&module==Symbol("buddy-melee-struggle-saves")&&
        mem::Read(definition+0x68,track)&&mem::Read(track+0x20,clip)&&clip==move.intro&&
        SameActor(slots[0],s.handles[0])&&SameActor(slots[1],s.handles[2])&&
        !slots[2].slot&&!slots[2].generation&&!slots[3].slot&&!slots[3].generation;
}
inline bool SyncDefinition(void* args,const Cast& cast,const Move& move){
    const Id at=reinterpret_cast<Id>(args);Id def{};
    std::array<mem::Handle,4> slots{};
    return at&&mem::Read(at,def)&&mem::Read(at+8,slots)&&SyncDefinition(def,slots,cast.actor[0].handle,cast.actor[2].handle,move);
}
inline bool SameStartedEntry(const victim_roots::Action& recorded,const victim_roots::Action& current,Id entry,
                             const std::array<mem::Handle,4>& roles,const Cast& cast){
    return recorded.instance&&recorded.generation&&recorded.name==entry&&current.instance&&
        current.generation==recorded.generation&&current.name==entry&&SameActor(roles[0],cast.actor[0].handle)&&
        SameActor(roles[1],cast.actor[2].handle)&&!roles[2].slot&&!roles[2].generation&&!roles[3].slot&&!roles[3].generation;
}
inline std::atomic<std::shared_ptr<const Candidate>> offered;
using Vector=std::array<float,4>;
using Poll=void(__fastcall*)(Id,Id);
using ReadButton=bool(__fastcall*)(Id,Id,bool);
using Enqueue=void(__fastcall*)(Id,Id,const Vector*,const Vector*,float,unsigned char,unsigned char);
inline Poll stockPoll{};inline ReadButton stockButton{};inline Enqueue stockEnqueue{};
using Clear=Id*(__fastcall*)(Id*,Id,const Id*,void*);
inline Clear stockClear{};
struct Command {
    Actor helper{};Id body{},queue{},scope{};
    Vector direction{},strength{};
    float time{};
    unsigned char merge{},flag{};
};
inline std::mutex inputLock;
inline HelperChoice choice;
inline Command saved;
inline Id nextPress{},mappedAt{},inputScope{},traceUntil{};
inline Attempt tracePress;
inline Attempt mappedPress;
inline std::optional<RescuePress> rescueEdge;
inline std::shared_ptr<const Candidate> edgeOffer;
inline Actor traceHelper;
inline bool comboDown{},comboKnown{};
inline unsigned searchBegins{},searchEnds{};
inline std::atomic<bool> inputEnabled{};
struct ClearWatch { Id scope{},through{};Attempt id{};std::array<Id,3> actors{};};
inline std::atomic<std::shared_ptr<const ClearWatch>> clearWatch;
inline Cast reservedCast;
inline bool reservedWithReadiness{};
inline std::atomic<bool> watching{};
struct PollFrame {Id queue{},body{};bool tested{},pressed{};};
inline thread_local PollFrame* polling{};
inline bool SameQueue(Id body,Id queue){
    Id ctl{},owner{};return body&&body==mem::Player(0)&&mem::Read(body+0x3108,ctl)&&ctl&&
        queue==ctl+0x1a0&&mem::Read(ctl+0x118,owner)&&owner==body;
}
inline void ResetInput(Id scope){
    std::lock_guard lock(inputLock);inputScope=scope;choice={};saved={};reservedCast={};reservedWithReadiness=false;watching=false;traceUntil=0;
    tracePress={};mappedPress={};edgeOffer.reset();rescueEdge.reset();traceHelper={};comboDown=comboKnown=false;inputEnabled=false;offered.store({});clearWatch.store({});
}
inline void (*physicalMeleeSample)(Id,bool){};
// A running helper's displayed root can still be outside when the
// physical body used by AdvanceApproach is already in range.
inline Reach ApproachAtPress(const Candidate& c,Pose& helper,Pose& enemy,bool& physical){
    physical=false;
    if(!c.displayedPair||!c.displayedPair(c.cast,helper,enemy))return Reach::Unmeasured;
    const auto shown=ApproachBand(helper,enemy);
    Pose body{};
    if(shown==Reach::Distant&&c.physicalHelper&&c.physicalHelper(c.cast,body)){
        const auto current=ApproachBand(body,enemy);
        if(InBand(current)){helper=body;physical=true;return current;}
    }
    return shown;
}
inline bool __fastcall Combo(Id pad,Id name,bool mode){
    const bool result=stockButton(pad,name,mode);
    if(physicalMeleeSample&&mode&&name==Symbol("melee-attack-combo")){
        melee_trace::ErrorState preserve;physicalMeleeSample(pad,result);
    }
    if(polling&&mode&&name==Symbol("melee-attack-combo")&&pad==polling->body+0x4cb0){
        melee_trace::ErrorState preserve;polling->tested=true;polling->pressed=result;
        const auto c=offered.load();
        std::lock_guard lock(inputLock);choice.Button(result);
        if(!result&&comboDown){
            if(mappedPress.press)journal.Note("mapped combo released",inputScope,mappedPress);
            edgeOffer.reset();mappedPress={};rescueEdge.reset();
        }
        if(result&&comboKnown&&!comboDown){
            const Id previousPress=choice.deferred?choice.current.press:0;
            bool physical=false;
            const bool otherTarget=c&&c->helperRefusal&&ReasonCode(c->helperRefusal)==Refusal::SwingPartner;
            tracePress={};mappedPress={};edgeOffer.reset();rescueEdge.reset();
            if(c&&c->grab&&c->scope==inputScope){
                edgeOffer=c;mappedPress={c->grab,++nextPress};mappedAt=GetTickCount64();tracePress=mappedPress;
                if(!otherTarget&&c->hostHold&&c->samplePress&&mappedAt>=c->at&&mappedAt-c->at<=OfferLife){
                    Pose pose{};
                    if(c->assist){
                        Pose enemy{};
                        const auto reach=ApproachAtPress(*c,pose,enemy,physical);
                        const bool measured=reach!=Reach::Unmeasured;
                        if(InBand(reach)&&inputScope==enemies::scopeVersion.load()&&c->cast.body[0]==polling->body&&
                           c->cast.Bound(false)&&offered.load()==c){
                            rescueEdge=RescuePress{*c->hostHold,mappedAt,pose,Assist::Admitted};
                            // An admitted edge must not depend on the ordinary attack
                            // insertion later in this poll. Queue sees down until release.
                            if(choice.Reserve(c->grab,mappedPress.press,mappedAt,true)){
                                saved={};reservedCast=c->cast;reservedWithReadiness=true;
                                channel.Publish(inputScope,mappedAt,choice.current,Step::Request,{},false,Family::Knife,
                                                ClipDecision{AllFamilies},{},rescueEdge);
                                journal.Note(c->awaitingOffer?(physical?"physical struggle press awaiting offer":"displayed struggle press awaiting offer"):
                                             physical?"physical approach press reserved":"displayed approach press reserved",
                                             inputScope,mappedPress);
                            }
                        }
                        journal.Note(rescueEdge?"approach press admitted":"approach press outside band",inputScope,mappedPress,
                            static_cast<Id>(reach),c->cast.Ids(),c->cast.Gens(),nullptr,nullptr,nullptr,
                            measured?std::optional<RangeSample>{{pose,enemy,{},{},true}}:std::nullopt,true);
                    }else if(c->samplePress(c->cast,pose))rescueEdge=RescuePress{*c->hostHold,mappedAt,pose};
                }
                traceHelper=c->cast.actor[0];watching=true;traceUntil=mappedAt+1500;
                searchBegins=searchEnds=0;
                journal.Note("mapped combo rose",inputScope,mappedPress,!c->Refusal(),c->cast.Ids(),c->cast.Gens(),c->measured?&c->placement:nullptr);
            }
            if(interaction_history::enabled.load(std::memory_order_relaxed)){
                static Id observedEdges{}; // Serialized by inputLock.
                const auto at=mappedPress.press?mappedAt:GetTickCount64();
                const char* source=!c?"no offer":c->scope!=inputScope?"other scope":!c->grab?"no grab":
                    otherTarget?c->helperRefusal:!c->hostHold?"no signed hold":!c->samplePress?"no pose reader":
                    at<c->at||at-c->at>OfferLife?"offer expired":!rescueEdge?"pose unavailable":
                    c->awaitingOffer?(physical?"physical pose awaiting offer":"displayed pose awaiting offer"):
                    physical?"physical pose sampled":"displayed pose sampled";
                pressSamples.Observe(at,{inputScope,mappedPress.press,c?c->grab.token:0,
                    previousPress,c?c->at:0,++observedEdges,source,
                    c&&c->measured&&rescueEdge?StockPressReach(rescueEdge->helper,c->placement[2].world):Reach::Unmeasured},
                    rescueEdge?std::optional<Pose>{rescueEdge->helper}:std::nullopt);
            }
        }
        comboDown=result;comboKnown=true;
    }
    return result;
}
// The edge and the queue callback can see different offer snapshots.
inline const char* QueueRefusal(const Candidate* edge,const Candidate* current,Id body,Id now){
    if(!edge)return "button held before grab offer";
    if(now<mappedAt||now-mappedAt>PressLife)return "melee press expired before queue";
    if(mappedAt<edge->at||mappedAt-edge->at>OfferLife)return "grab offer expired at press";
    if(!current)return "grab offer ended before queue";
    if(current->scope!=inputScope||current->scope!=enemies::scopeVersion.load())return "encounter changed before queue";
    if(current->grab!=edge->grab)return "grab changed before queue";
    if(now<current->at||now-current->at>OfferLife)return "grab offer expired before queue";
    if(current->cast!=edge->cast||current->cast.body[0]!=body||!current->cast.Bound(false))return "rescue actor binding unavailable or changed";
    return current->Refusal();
}
inline void __fastcall Queue(Id queue,Id sid,const Vector* direction,const Vector* strength,float time,unsigned char merge,unsigned char flag){
    const auto error=GetLastError();
    const auto pass=[&]{SetLastError(error);stockEnqueue(queue,sid,direction,strength,time,merge,flag);};
    if(!polling||polling->queue!=queue||!polling->tested||!polling->pressed||sid!=Symbol("melee-attack")){pass();return;}
    const auto c=offered.load();const auto now=GetTickCount64();
    {std::lock_guard lock(inputLock);
     if(choice.down){SetLastError(error);return;}
     if(choice.rescueOnly&&(choice.deferred||choice.state==Step::Started)){
         // The signed request owns follow-up taps until the host resolves it,
         // including frames where the displayed offer or its pose is unavailable.
         choice.down=true;
         const bool refreshed=choice.state==Step::Request&&rescueEdge&&rescueEdge->assist==Assist::Off&&edgeOffer&&
             edgeOffer->cast==reservedCast&&inputScope==enemies::scopeVersion.load()&&
             channel.RefreshPress(inputScope,choice.current,mappedPress,*rescueEdge);
         journal.Note(refreshed?"pending rescue pose refreshed":"press joined host rescue",
                      inputScope,choice.current,mappedPress.press);
         SetLastError(error);return;
     }
     if(edgeOffer||c){
         const auto& sample=*(edgeOffer?edgeOffer:c);
         const Attempt observed=mappedPress.press?mappedPress:Attempt{sample.grab,++nextPress};
         journal.Note("mapped press before queue",inputScope,observed,sid,sample.cast.Ids(),sample.cast.Gens());
         if(rescueEdge&&edgeOffer&&observed==mappedPress){
             // Once the rising edge belongs to the signed hold, even an intervening END
             // or a refusal cannot restore it to the ordinary melee queue.
             if(choice.Reserve(observed.grab,observed.press,mappedAt,true)){
                 saved={};reservedCast=edgeOffer->cast;reservedWithReadiness=true;
                 channel.Publish(inputScope,mappedAt,choice.current,Step::Request,{},false,Family::Knife,
                                 ClipDecision{AllFamilies},{},rescueEdge);
                 journal.Note("press consumed for host rescue",inputScope,observed);
             }
             SetLastError(error);return;
         }
         const char* reason=edgeOffer&&edgeOffer->hostHold?"outside host rescue reservation":QueueRefusal(edgeOffer.get(),c.get(),polling->body,now);
         Vector d{},s{};
         if(!reason&&choice.current.grab==observed.grab&&(choice.deferred||choice.state==Step::Started)){
             // A follow-up tap on the same grab must not start a swing underneath the reserved command.
             choice.down=true;
             journal.Note("press covered by existing rescue",inputScope,observed,choice.current.press);
             SetLastError(error);return;
         }
         if(!reason&&(!mem::Read(reinterpret_cast<Id>(direction),d)||!mem::Read(reinterpret_cast<Id>(strength),s)))
             reason="original melee command unreadable";
         if(!reason&&!choice.Reserve(c->grab,observed.press,mappedAt))reason="another rescue owns the melee command";
         if(!reason){
             saved={c->cast.actor[0],polling->body,queue,inputScope,d,s,time,merge,flag};reservedCast=c->cast;reservedWithReadiness=c->decision.has_value();
             if(c->soloTarget){++soloTargetPresses;journal.Note("reserved tap during single-performer targeted swing",inputScope,observed,0,c->cast.Ids(),c->cast.Gens());}
             if(c->admittedByApproach){
                 ++rearApproachReservations;
                 journal.Note("reserved by stock rear approach",inputScope,observed,0,c->cast.Ids(),c->cast.Gens(),c->measured?&c->placement:nullptr);
             }
             channel.Publish(inputScope,mappedAt,choice.current,Step::Request,{},false,Family::Knife,c->decision);
             journal.Note("original queue entry reserved",inputScope,choice.current);
             SetLastError(error);return;
         }
         choice.down=true;
         const auto& latest=c?*c:sample;
         const unsigned mask=(latest.reach!=Reach::Contact?1u:0u)|(latest.helperRefusal?2u:0u);
         journal.Note("ordinary queue pass-through",inputScope,observed,mask,latest.cast.Ids(),latest.cast.Gens(),nullptr,reason);
         if(sample.decision&&!sample.hostHold){
             const ClipDecision declined{0,ReasonCode(reason)};
             channel.Publish(inputScope,now,observed,Step::Passed,{},false,Family::Knife,declined);
         }
     }}
    pass();
}
inline float QueueTime(Id body,float original){
    Id clock{};std::int64_t tick{};float unit{};
    if(mem::Read(body+0xd0,clock)&&clock&&mem::Read(clock+0x10,tick)&&
       mem::Read(mem::game+0x2af562c,unit))return static_cast<float>(tick)*unit;
    return original;
}
inline void PollWithReleaseReadback(Id queue,Id body){
    stockPoll(queue,body);
    if(terminal_finisher::releases.Pending()&&terminal_finisher::observePhysicalInput){
        melee_trace::ErrorState preserve;
        if(SameQueue(body,queue))terminal_finisher::observePhysicalInput(body);
    }
}
inline void __fastcall PollInput(Id queue,Id body){
    const auto error=GetLastError();
    if((!inputEnabled.load()&&!watching.load())||!SameQueue(body,queue)){SetLastError(error);PollWithReleaseReadback(queue,body);return;}
    Command replay{};Attempt attempt{};
    {std::lock_guard lock(inputLock);
     if(inputScope==enemies::scopeVersion.load()&&choice.state==Step::Ordinary&&saved.queue==queue&&
        saved.body==body&&saved.helper.Matches(body)&&choice.TakeOrdinary()){
         replay=saved;attempt=choice.current;tracePress=attempt;traceHelper=saved.helper;traceUntil=GetTickCount64()+1500;
         searchBegins=searchEnds=0;
     }}
    if(replay.queue){
        journal.Note("original queue entry restored",replay.scope,attempt);
        stockEnqueue(queue,Symbol("melee-attack"),&replay.direction,&replay.strength,QueueTime(body,replay.time),replay.merge,replay.flag);
    }
    PollFrame frame{queue,body};auto* prior=polling;polling=&frame;
    SetLastError(error);PollWithReleaseReadback(queue,body);polling=prior;
}
inline void ObservedCommit(void* args,Id result){
    if(!watching.load()||!result||!args)return;
    melee_trace::ErrorState preserve;std::lock_guard lock(inputLock);
    Id def{},move{};mem::Handle helper{};const auto at=reinterpret_cast<Id>(args);
    if(tracePress.press&&GetTickCount64()<=traceUntil&&inputScope==enemies::scopeVersion.load()&&
       mem::Read(at,def)&&mem::Read(def,move)&&mem::Read(at+8,helper)&&SameActor(helper,traceHelper.handle)&&traceHelper.Matches(mem::Player(0)))
        journal.Note("physical helper committed move",inputScope,tracePress,move);
}
inline void ObservedSearch(void* params,void* output,bool finished,bool found){
    if(!watching.load()||!params)return;
    melee_trace::ErrorState preserve;std::lock_guard lock(inputLock);
    if(!tracePress.press||GetTickCount64()>traceUntil||inputScope!=enemies::scopeVersion.load()||!traceHelper.Matches(mem::Player(0)))return;
    mem::Handle first{};const Id base=reinterpret_cast<Id>(params);
    if(!mem::Read(base+0x180,first)||!SameActor(first,traceHelper.handle))return;
    auto& count=finished?searchEnds:searchBegins;if(count>=4)return;++count;
    Id def{},move{};
    if(finished&&found&&mem::Read(reinterpret_cast<Id>(output),def))mem::Read(def,move);
    journal.Note(!finished?"ordinary native search":found?"ordinary native move selected":"ordinary native search empty",inputScope,tracePress,move);
}
inline Id* __fastcall ClearCommand(Id* out,Id count,const Id* args,void* vm){
    const auto ownerWatch=clearWatch.load();
    if((ownerWatch||watching.load())&&count==2&&args){
        melee_trace::ErrorState preserve;Id values[2]{};
        if(mem::Read(reinterpret_cast<Id>(args),values)&&values[1]==Symbol("melee-attack")){
            std::lock_guard lock(inputLock);
            if(ownerWatch&&ownerWatch->scope==enemies::scopeVersion.load()&&GetTickCount64()<=ownerWatch->through&&
               std::find(ownerWatch->actors.begin(),ownerWatch->actors.end(),values[0])!=ownerWatch->actors.end())
                journal.Note("stock cleared rescue participant queue",ownerWatch->scope,ownerWatch->id,values[0]);
            if(inputScope==enemies::scopeVersion.load()&&GetTickCount64()<=traceUntil&&values[0]==traceHelper.id)
                journal.Note("stock cleared helper melee queue",inputScope,tracePress,values[0]);
        }
    }
    return stockClear(out,count,args,vm);
}
inline search_capture::Press TracePress(Id params){
    search_capture::Press p{};
    if(const auto* s=ThisSelection();s&&s->entered&&s->searchList==params+0x40){
        p={s->attempt.press,s->scope,s->attempt.grab.Stock(s->family).entry,enemies::channel.Raw().host?1ull:2ull,s->actors};
        p.ownerOffer=s->ownerOffer;
        for(unsigned i=0;i<3;++i)p.generations[i]=s->handles[i].generation;
    }else if(watching.load()){
        std::unique_lock guard(inputLock,std::try_to_lock);if(!guard)return p;
        mem::Handle helper{};
        if(edgeOffer&&tracePress.press&&GetTickCount64()<=traceUntil&&inputScope==enemies::scopeVersion.load()&&
           mem::Read(params+0x180,helper)&&SameActor(helper,traceHelper.handle)){
            p={tracePress.press,inputScope,0,enemies::channel.Raw().host?1ull:2ull,edgeOffer->cast.Ids(),edgeOffer->cast.Gens()};
        }
    }
    return p;
}
inline bool PrepareInput(Id base){
    if(!selecting.Prepare())return false;
    if(search_capture::rescue)search_capture::identify=&TracePress;
    for(auto pin:retail::grappleInputPins)if(!pin_match::Matches(base,pin))return false;
    const auto ptr=[&](Id offset){return reinterpret_cast<void*>(base+offset);};
    stockPoll=reinterpret_cast<Poll>(ptr(retail::meleePoll));stockButton=reinterpret_cast<ReadButton>(ptr(retail::meleeCommandRead));
    stockEnqueue=reinterpret_cast<Enqueue>(ptr(retail::meleeEnqueue));evaluate=reinterpret_cast<Evaluate>(ptr(0x1355de0));
    stockCandidateEnabled=reinterpret_cast<CandidateEnabled>(ptr(0xe84e50));
    observePhysicalCommit=&ObservedCommit;melee_trace::observeHelperSearch=&ObservedSearch;
    return MH_CreateCallHook(ptr(retail::meleePollCall),ptr(retail::meleePoll),reinterpret_cast<void*>(&PollInput))==MH_OK&&
        MH_CreateCallHook(ptr(retail::meleeComboCall),ptr(retail::meleeCommandRead),reinterpret_cast<void*>(&Combo))==MH_OK&&
        MH_CreateCallHook(ptr(retail::meleeQueueCall),ptr(retail::meleeEnqueue),reinterpret_cast<void*>(&Queue))==MH_OK&&
        MH_CreateCallHook(ptr(0xe3ff18),ptr(0x1355de0),reinterpret_cast<void*>(&EvaluateFit))==MH_OK&&
        MH_CreateCallHook(ptr(0xe3f7e5),ptr(0xe84e50),reinterpret_cast<void*>(&CandidateInSearch))==MH_OK&&
        MH_CreateHook(ptr(retail::meleeClearOne),reinterpret_cast<void*>(&ClearCommand),reinterpret_cast<void**>(&stockClear))==MH_OK&&
        MH_CreateHook(ptr(0xe68170),reinterpret_cast<void*>(&FitFailure),reinterpret_cast<void**>(&stockDebugFailure))==MH_OK;
}
}
