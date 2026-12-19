#pragma once
#include "bystander_pair.hpp"
#include "rescue_event.hpp"
#include "pair_alignment.hpp"
#include "lib/enemy/wire.hpp"
#include "lib/enemy/pose_wire.hpp"
#include <atomic>
#include <mutex>
#include <optional>
#include <string_view>

namespace standalone::grapple_rescue {
using bystander::Id;
using bystander::Pose;
using bystander::RescueDraws;
using bystander::Target;
constexpr Id Symbol(std::string_view text){
    Id value=14695981039346656037ULL;
    for(unsigned char c:text)value=(value^c)*1099511628211ULL;
    return value;
}
// r337's rescue helper plays the stock clip locally. This layer never places a body.
template<class ScriptAPI,class Current>
inline std::optional<float> NativePresentationLayer(const ScriptAPI& api,Id who,const bystander::RescueDraw& sample,
        Id now,Id& lastClip,Id& ourClip,Id& adjusted,Current current){
    if(!sample.clip)return {};
    const float seconds=api.Seconds(who,sample.clip);
    if(!seconds||!current())return {};
    auto phase=api.CurrentPhase(who,sample.clip);
    const bool entering=lastClip!=sample.clip;
    const bool drifting=ourClip==sample.clip&&now-adjusted>=160&&
                        (!phase||std::abs(*phase-sample.phase)*seconds>.15f);
    if(entering||drifting){
        if(drifting||!(phase&&*phase>0&&std::abs(*phase-sample.phase)*seconds<=.15f)){
            if(!api.PlayLayer(who,sample.clip,nullptr,sample.phase,.08f,current))return {};
            ourClip=sample.clip;adjusted=now;
        }
        lastClip=sample.clip;
        phase=api.CurrentPhase(who,sample.clip);
    }
    return phase;
}
enum class Variant : unsigned char { Open, Wall };
enum class Family : unsigned char { Knife, Blade, Fists };
struct VictimCheck {
    const char* gate{};
    Id expected{},selected{},performer{},target{};
    unsigned expectedGen{},performerGen{},targetGen{};
    bool helperSelected{};
};
struct Move {
    Id entry,sync,victim,intro;
    std::array<Id,3> clips;
};
inline constexpr std::array Moves{
    Move{Symbol("buddy-f-knife-struggle-save-open-inf"),Symbol("buddy-f-knife-struggle-save-open-inf-sync"),
        Symbol("buddy-f-knife-struggle-save-open-inf-player"),Symbol("dina-saves-ellie-open-struggle-inf-intro--dina"),
        {Symbol("dina-saves-ellie-open-struggle-inf--dina"),Symbol("dina-saves-ellie-open-struggle-inf--ellie"),
         Symbol("dina-saves-ellie-open-struggle-inf--inf-f")}},
    Move{Symbol("buddy-f-knife-struggle-save-wall-inf-wall"),Symbol("buddy-f-knife-struggle-save-wall-inf-wall-sync"),
        Symbol("buddy-f-knife-struggle-save-wall-inf-wall-player"),Symbol("dina-ellie-inf-wall-struggle-save-intro--dina"),
        {Symbol("dina-ellie-inf-wall-struggle-save--dina"),Symbol("dina-ellie-inf-wall-struggle-save--ellie"),
         Symbol("dina-ellie-inf-wall-struggle-save--inf-f")}},
    Move{Symbol("buddy-m-1hblade-struggle-save-open-inf"),Symbol("buddy-m-1hblade-struggle-save-open-inf-sync"),
        Symbol("buddy-m-1hblade-struggle-save-open-inf-bud"),Symbol("buddy-m-1hblade-saves-ellie-inf-open-struggle-intro--buddy-m"),
        {Symbol("buddy-m-1hblade-saves-ellie-inf-open-struggle--buddy-m"),Symbol("buddy-m-1hblade-saves-ellie-inf-open-struggle--ellie"),
         Symbol("buddy-m-1hblade-saves-ellie-inf-open-struggle--inf-f")}},
    Move{Symbol("buddy-m-1hblade-struggle-save-wall-inf"),Symbol("buddy-m-1hblade-struggle-save-wall-inf-sync"),
        Symbol("buddy-m-1hblade-struggle-save-wall-inf-bud"),Symbol("buddy-m-1hblade-saves-ellie-inf-wall-struggle-intro--buddy-m"),
        {Symbol("buddy-m-1hblade-saves-ellie-inf-wall-struggle--buddy-m"),Symbol("buddy-m-1hblade-saves-ellie-inf-wall-struggle--ellie"),
         Symbol("buddy-m-1hblade-saves-ellie-inf-wall-struggle--inf-f")}},
    Move{Symbol("buddy-m-fists-struggle-save-open-inf"),Symbol("buddy-m-fists-struggle-save-open-inf-sync"),
        Symbol("buddy-m-fists-struggle-save-open-inf-player"),Symbol("buddy-m-fist-saves-abby-inf-open-struggle-intro--buddy-m"),
        {Symbol("buddy-m-fist-saves-abby-inf-open-struggle--buddy-m"),Symbol("buddy-m-fist-saves-abby-inf-open-struggle--abby"),
         Symbol("buddy-m-fist-saves-abby-inf-open-struggle--inf-f")}},
    Move{Symbol("buddy-m-fists-struggle-save-wall-inf"),Symbol("buddy-m-fists-struggle-save-wall-inf-sync"),
        Symbol("buddy-m-fists-struggle-save-wall-inf-player"),Symbol("buddy-m-fist-saves-abby-inf-wall-struggle-intro--buddy-m"),
        {Symbol("buddy-m-fist-saves-abby-inf-wall-struggle--buddy-m"),Symbol("buddy-m-fist-saves-abby-inf-wall-struggle--abby"),
         Symbol("buddy-m-fist-saves-abby-inf-wall-struggle--inf-f")}}
};
constexpr unsigned MoveIndex(Variant variant,Family family){
    return 2*static_cast<unsigned>(family)+static_cast<unsigned>(variant);
}
struct Grab {
    Target target{};
    Id token{}; // Issued by the grabbed seat for these participants and this native hold.
    Variant variant{};
    bool victimHost{};
    bool operator==(const Grab&) const=default;
    explicit operator bool() const{return target&&token&&variant<=Variant::Wall;}
    const Move& Stock(Family family=Family::Knife) const{return Moves[MoveIndex(variant,family)];}
};
enum class Trial { Next, Refused, Started };
template<class Try> std::optional<Family> SelectStock(bool extended,Try attempt){
    for(auto family:{Family::Knife,Family::Blade,Family::Fists}){
        if(!extended&&family!=Family::Knife)break;
        const auto result=attempt(family);
        if(result==Trial::Started)return family;
        if(result==Trial::Refused)break;
    }
    return {};
}
template<class Available> Id MissingClip(const Move& move,Available available){
    if(!available(0,move.intro))return move.intro;
    for(unsigned i=0;i<move.clips.size();++i)if(!available(i,move.clips[i]))return move.clips[i];
    return 0;
}
constexpr unsigned FamilyBit(Family family){return 1u<<static_cast<unsigned>(family);}
inline constexpr unsigned AllFamilies=FamilyBit(Family::Knife)|FamilyBit(Family::Blade)|FamilyBit(Family::Fists);
template<class Available> unsigned ReadyFamilies(const Grab& grab,unsigned offered,Available available){
    unsigned ready{};
    for(auto family:{Family::Knife,Family::Blade,Family::Fists}){
        const auto bit=FamilyBit(family);
        if((offered&bit)&&!MissingClip(grab.Stock(family),available))ready|=bit;
    }
    return ready;
}
// These values travel only between peers which advertised rescue readiness.
enum class Refusal : std::uint8_t {
    None,OwnerClips,HelperClips,StockFit,StartFrame,Expired,Canceled,Changed,Ended,Legacy,
    Encounter,Infected,Hold,Occupied,SwingRoles,SwingPerformer,SwingPartner,Controller,
    Behind,Unmeasured,Distance,Contact,Held,QueueExpired,EdgeExpired,OfferEnded,QueueScope,
    QueueGrab,OfferExpired,Binding,Command,Reserved,StockFault,NoReadiness,HelperDown,Count
};
inline constexpr std::array RefusalNames{
    "", "grab owner cannot resolve rescue role clips", "helper cannot resolve offered rescue role clips",
    "stock rescue fit declined", "stock start frame unavailable", "melee press expired before stock commit",
    "request canceled", "grab token changed", "grab ended or unverified", "grab owner authorized ordinary melee",
    "rescue encounter changed", "infected binding changed", "victim hold changed", "helper melee action occupied",
    "helper swing roles unreadable", "helper swing performer changed", "helper swing has another participant",
    "helper melee controller unreadable", "infected outside helper facing", "helper or infected placement unavailable",
    "infected outside melee acquisition range", "helper outside stock rescue range", "button held before grab offer",
    "melee press expired before queue", "grab offer expired at press", "grab offer ended before queue",
    "encounter changed before queue", "grab changed before queue", "grab offer expired before queue",
    "rescue actor binding unavailable or changed", "original melee command unreadable",
    "another rescue owns the melee command", "stock rescue evaluation interrupted", "helper clip readiness not yet received", "helper dead or downed"
};
static_assert(RefusalNames.size()==static_cast<unsigned>(Refusal::Count));
inline const char* Name(Refusal reason){return RefusalNames[static_cast<unsigned>(reason)];}
inline constexpr const char* PoseRefusal="unreadable/changed helper pose";
inline constexpr const char* RangeRefusal="final range check failed";
inline Refusal ReasonCode(std::string_view reason){
    // Keep the established refusal codes for older peers.
    if(reason=="infected placement unavailable")return Refusal::Unmeasured;
    if(reason==PoseRefusal||reason==RangeRefusal)return Refusal::Contact;
    const auto found=std::find(RefusalNames.begin(),RefusalNames.end(),reason);
    return found==RefusalNames.end()?Refusal::StockFault:static_cast<Refusal>(found-RefusalNames.begin());
}
struct ClipDecision {
    unsigned families{};
    Refusal refusal{};
    bool operator==(const ClipDecision&) const=default;
};
template<class Available> ClipDecision HelperClips(const Grab& grab,unsigned offered,Available available){
    const auto ready=ReadyFamilies(grab,offered,available);
    return {ready,ready?Refusal::None:offered?Refusal::HelperClips:Refusal::OwnerClips};
}
template<class Try> std::optional<Family> SelectForPress(bool extended,const std::optional<ClipDecision>& request,Try attempt){
    return SelectStock(extended,[&](Family family){
        if(request&&!(request->families&FamilyBit(family)))return Trial::Next;
        return attempt(family);
    });
}
struct Attempt {
    Grab grab{};
    Id press{}; // Monotonic on the helper within this authenticated encounter.
    bool operator==(const Attempt&) const=default;
};
enum class Step : unsigned char {Offer=1,Request,Cancel,Ordinary,Started,Phase,Released,Passed,Approach};
inline unsigned Lane(Step s){
    if(s==Step::Offer)return 0;
    if(s==Step::Passed)return 4;
    if(s==Step::Request||s==Step::Cancel)return 1;
    return s==Step::Phase||s==Step::Released?3:2;
}
inline constexpr Id PressLife=350,OfferLife=180;
enum class Reach { Unmeasured, Behind, Distant, Approach, Contact };
inline Reach MeasureReach(const Pose& helper,const Pose& enemy,bool* admittedByApproach=nullptr){
    if(admittedByApproach)*admittedByApproach=false;
    if(!bystander::ValidPose(helper)||!bystander::ValidPose(enemy))return Reach::Unmeasured;
    const auto& a=helper.position;const auto& b=enemy.position;
    const float dx=b[0]-a[0],dy=b[1]-a[1],dz=b[2]-a[2];
    const float distance=std::hypot(dx,dz);
    const auto forward=player_math::Rotate(helper.rotation,{0,0,1,0});
    if(distance<=.001f)return Reach::Behind;
    const float length=std::hypot(distance,dy);
    if(dx*forward[0]+dz*forward[2]<=0.f){
        // Retail compares the defender's negative Z to defender -> attacker. It turns
        // the attacker's locator toward the defender for its second angle test.
        const auto axis=player_math::Rotate(enemy.rotation,{0,0,1,0});
        constexpr float cos55=.573576436f;
        if(length>=1.6f||dx*axis[0]+dy*axis[1]+dz*axis[2]<length*cos55)return Reach::Behind;
        if(admittedByApproach)*admittedByApproach=true;
    }
    if(length<1.6f)return Reach::Contact;
    // Twelve Weeks' walking lock-on distance and height bound the input reservation.
    if(distance<=2.6f&&std::abs(dy)<=1.2f)return Reach::Approach;
    return Reach::Distant;
}
// 1.6 m stock contact plus 1 m for 120 ms of relative motion at up to 8.33 m/s.
inline bool RescuePressNear(const Pose& helper,const Pose& other){
    if(!bystander::ValidPose(helper)||!bystander::ValidPose(other))return false;
    const auto& a=helper.position;
    const auto& b=other.position;
    return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2])<=2.6f;
}
inline constexpr float StockContactMetres=1.6f;
inline constexpr float StockApproachCosine=.573576436f;
inline float ApproachProjection(const Pose& helper,const Pose& enemy){
    const auto axis=player_math::Rotate(enemy.rotation,{0,0,1,0});
    float projection{};
    for(unsigned i=0;i<3;++i)projection+=(enemy.position[i]-helper.position[i])*axis[i];
    return projection;
}
inline Reach StockPressReach(const Pose& helper,const Pose& enemy){
    if(!bystander::ValidPose(helper)||!bystander::ValidPose(enemy))return Reach::Unmeasured;
    const auto& h=helper.position;
    const auto& e=enemy.position;
    const float dx=e[0]-h[0],dy=e[1]-h[1],dz=e[2]-h[2];
    const float length=std::hypot(dx,dy,dz);
    if(length>=StockContactMetres)return Reach::Distant;
    if(length<=.001f)return Reach::Behind;
    if(ApproachProjection(helper,enemy)<length*StockApproachCosine)return Reach::Behind;
    // Stock builds a look-at locator before checking the defender's facing.
    // TryStock places the reported pose and runs that predicate at commit.
    return Reach::Contact;
}
// The explicit stock search requires a fit. Its returned definition is the
// decision even when the predicate ran on a different worker fiber.
inline bool StockSelectedPredicate(bool found, bool requireFit, Id predicate,
                                   bool callerObserved, Id callerPassed) {
    return found && requireFit && predicate && (!callerObserved || callerPassed == predicate);
}
// The ordinary TW receiver has already placed this helper. A stock search
// may use its actual locator when it agrees with the signed contact pose.
inline bool ReplicaAtContact(const Pose& replica,const Pose& signedHelper,const Pose& enemy){
    return pair_alignment::SamePlayerPose(replica,signedHelper,.10f*.10f,.98f)&&
           StockPressReach(replica,enemy)==Reach::Contact;
}
inline Reach ApproachBand(const Pose& helper,const Pose& enemy){
    if(!bystander::ValidPose(helper)||!bystander::ValidPose(enemy))return Reach::Unmeasured;
    const auto& a=helper.position;const auto& b=enemy.position;
    if(std::hypot(a[0]-b[0],a[2]-b[2])>2.6f||std::abs(a[1]-b[1])>1.2f)return Reach::Distant;
    return StockPressReach(helper,enemy)==Reach::Contact?Reach::Contact:Reach::Approach;
}
inline bool InBand(Reach reach){return reach==Reach::Contact||reach==Reach::Approach;}
// start-melee-action takes a shared action reference. A saved player's
// object locator is the desired world pose, not that reference. Invert the
// authored first sample just as paired playback does, then check stock's
// world result before giving the reference to the single-performer action.
template<class Align>
std::optional<Pose> SavedPlayerReference(const Pose& local,Align align){
    Pose offset{},result{};
    if(!bystander::ValidPose(local)||!align(Pose{},offset)||!bystander::ValidPose(offset))return {};
    const auto reference=bystander::Solve(local,offset);
    if(!bystander::ValidPose(reference)||!align(reference,result)||!bystander::ValidPose(result)||
       !pair_alignment::SamePlayerPose(result,local,.01f*.01f,.9999f))return {};
    return reference;
}
inline std::optional<Pose> ContactPose(const Pose& enemy,const Pose& infectedOffset,const Pose& helperOffset){
    if(!bystander::ValidPose(enemy)||!bystander::ValidPose(infectedOffset)||!bystander::ValidPose(helperOffset))return {};
    const auto target=bystander::Compose(bystander::Solve(enemy,infectedOffset),helperOffset);
    return StockPressReach(target,enemy)==Reach::Contact?std::optional<Pose>{target}:std::nullopt;
}
// When a clip has no sampled contact locator, use the nearest angular side
// of the stock rear cone. Leave margin for the floor projection and stock fit.
inline Pose ConeContact(const Pose& helper,const Pose& enemy){
    const float dx=enemy.position[0]-helper.position[0],dz=enemy.position[2]-helper.position[2];
    const float forward=bystander::Yaw(enemy);
    const float bearing=std::hypot(dx,dz)>.001f?std::atan2(dx,dz):forward;
    constexpr float radians=std::numbers::pi_v<float>/180.f;
    const float angle=forward+std::clamp(std::remainder(bearing-forward,360.f*radians),-50.f*radians,50.f*radians);
    const float radius=std::clamp(std::hypot(dx,dz),.75f,1.5f);
    Pose out=enemy;
    out.position[0]-=std::sin(angle)*radius;
    out.position[2]-=std::cos(angle)*radius;
    out.rotation={0,std::sin(.5f*angle),0,std::cos(.5f*angle)};
    return out;
}
inline Pose ApproachPose(const Pose& from,const Pose& to,Id elapsed){
    float t=static_cast<float>((std::min<Id>)(elapsed,250))/250.f;
    t=t*t*(3.f-2.f*t);
    Pose result=to;
    for(unsigned i=0;i<3;++i)result.position[i]=std::lerp(from.position[i],to.position[i],t);
    result.rotation=player_math::BlendRotation(from.rotation,to.rotation,t);
    return result;
}
enum class MoveGate { Wait, Stop, Obstructed, Advance };
inline MoveGate MovementGate(bool stillBound,bool pending,bool clear){
    if(!stillBound)return MoveGate::Stop;
    if(pending)return MoveGate::Wait;
    return clear?MoveGate::Advance:MoveGate::Obstructed;
}
enum class Assist : unsigned char { Off, Admitted, Placed };
struct HostHold {
    Id episode{};
    std::uint32_t generation{};
    bool operator==(const HostHold&)const=default;
};
struct RescuePress {
    HostHold hold{};
    Id tick{};
    Pose helper{};
    Assist assist{};
    Pose grabber{}; // Owner measurement at the completed contact, for drift checks on the host.
    bool sprint{}; // Latched at admission. A joined edge cannot change the route.
};
// nextPress increases across rooms. A move carries its entry serial on its
// own stack, so even a nested or delayed return can retire only that tap.
struct SprintReservation {
    static constexpr Id canceled=Id{1}<<63;
    std::atomic<Id> state{},scope{},slot{};
    std::atomic<unsigned> generation{};
    void Clear(){state.store(0);}
    void Arm(Id room,Id press,Id helper,unsigned gen){
        Clear();
        scope=room;slot=helper;generation=gen;
        state=press;
    }
    bool Interrupt(Id press){
        return press&&state.compare_exchange_strong(press,press|canceled);
    }
    bool Interrupted(Id room,Id press)const{
        return state.load()==(press|canceled)&&scope.load()==room;
    }
};
inline SprintReservation sprintReservation;
inline bool InterruptedSprint(Id scope,const Attempt& id){
    return sprintReservation.Interrupted(scope,id.press);
}
struct HelperChoice {
    Attempt current{};
    Step state{Step::Released};
    Id since{};
    bool down{},deferred{},rescueOnly{},sprint{};
    void Button(bool pressed){if(!pressed)down=false;}
    bool Reserve(const Grab& grab,Id serial,Id now,bool consume=false,bool sprintTap=false){
        if(down||deferred||state==Step::Started||!grab||!serial)return false;
        sprint=sprintTap;
        rescueOnly=consume;down=true;deferred=true;current={grab,serial};since=now;state=Step::Request;return true;
    }
    Step Message(Id now) const{return now>=since&&now-since<=PressLife?Step::Request:Step::Cancel;}
    bool Reply(const Attempt& id,Step result){
        if(id!=current||!id.press)return false;
        if(result==Step::Ordinary&&state==Step::Request&&deferred){
            state=rescueOnly?Step::Released:result;
            if(rescueOnly)deferred=false;
            return true;
        }
        if((result==Step::Started||result==Step::Phase)&&state==Step::Request&&deferred){
            deferred=false;state=Step::Started;return true;
        }
        if(result==Step::Released&&(state==Step::Started||state==Step::Request)){
            deferred=false;state=result;return true; // END can arrive before START.
        }
        return false;
    }
    bool TakeOrdinary(){
        if(state!=Step::Ordinary||!deferred)return false;
        deferred=false;return true;
    }
};
struct OwnerChoice {
    Attempt last{};
    Id rejectedWhileBusy{};
    Step result{Step::Ordinary};
    template<class Start> Step Decide(const Attempt& id,const Grab& live,bool fresh,bool cancel,Start start,
                                      bool waitingForContact=false){
        if(!id.press||id.press<=last.press)return id==last?result:Step::Ordinary;
        if(id.press<=rejectedWhileBusy)return Step::Ordinary;
        if(result==Step::Started){rejectedWhileBusy=id.press;return Step::Ordinary;}
        if(!cancel&&fresh&&live&&id.grab==live&&waitingForContact)return Step::Request;
        last=id;result=Step::Ordinary;
        if(!cancel&&fresh&&live&&id.grab==live&&start())result=Step::Started;
        return result;
    }
    bool Release(){if(result!=Step::Started)return false;result=Step::Released;return true;}
};
struct Message {
    Attempt id{};
    Step step{};
    RescueDraws draws{};
    Id sequence{},received{};
    unsigned age{};
    bool placement{};
    Family family{Family::Knife};
    std::optional<ClipDecision> decision{};
    std::optional<bystander::Pose> reference{};
    std::optional<RescuePress> hostHold{};
    bool hostDecision{},ownerEvent{};
    Id sampleUs{}; // Host movement clock at the measured role, including on retransmission.
    bool CarriesPlacement() const{return placement||step==Step::Phase;}
    unsigned RoleMask() const{
        unsigned mask{};for(unsigned i=0;i<draws.size();++i)if(draws[i].clip)mask|=1u<<i;
        return mask;
    }
    bool Fresh(Id now,Id limit) const{
        return received&&now>=received&&age<=limit&&now-received<=limit-age;
    }
};
template<class Current,class Call>
bool IssueSavedPlayerAction(Id savedPlayer,Id grabber,Id move,Id localLocator,bool& issued,Current current,Call call){
    if(issued||!savedPlayer||!grabber||savedPlayer==grabber||!move||!localLocator||!current())return false;
    const std::array<Id,8> args{savedPlayer,grabber,move,localLocator,1,0,0,0};
    issued=true;call(args);return true;
}
template<class API,class Current>
std::optional<float> SignedCopyVictim(const API& api,Id savedPlayer,const bystander::RescueDraw& draw,
        Id now,Id& clip,Id& ours,Id& adjusted,Current current){
    if(!current())return {};
    if(auto existing=api.CurrentPhase(savedPlayer,draw.clip))return existing;
    return NativePresentationLayer(api,savedPlayer,draw,now,clip,ours,adjusted,current);
}
// Phase packets can carry independent roles. A missing placement invalidates
// only that role's sample; it cannot erase a measured saved-player track.
template<class ReadPose>
unsigned SampleWorlds(unsigned mask,RescueDraws& draws,ReadPose readPose){
    for(unsigned i=0;i<draws.size();++i){
        if(!readPose(i,draws[i].world)){
            draws[i]={};
            mask&=~(1u<<i);
        }
    }
    return mask;
}
inline const char* VictimSampleGate(const Message& msg,const Move& move,Id now){
    if(!msg.id.press||(msg.step!=Step::Phase&&msg.step!=Step::Released))return "no signed rescue phase";
    if(msg.step==Step::Released&&(!msg.placement||!msg.sampleUs))return "release lacks timed saved role";
    if(!move.clips[1]||msg.draws[1].clip!=move.clips[1])return "authority has no saved-player sample";
    if(!std::isfinite(msg.draws[1].phase)||msg.draws[1].phase<0||msg.draws[1].phase>1)return "invalid saved-player phase";
    if(!msg.Fresh(now,150))return "saved-player sample expired";
    return nullptr;
}
// A local helper's original admission can outlive one missing observer
// sample. Only the normal live-cast path can issue a grant or start a save.
inline bool AwaitGuestRebind(const Message& press,Id now){
    return press.hostDecision && press.id.grab && !press.id.grab.victimHost && press.id.press && press.step==Step::Request &&
        press.hostHold && press.hostHold->assist==Assist::Admitted && press.Fresh(now,PressLife);
}
struct ApproachGrant {
    Attempt id{};HostHold hold{};Id through{};
    // Placement republishes the request. Keep the admission clock, too.
    Id admittedThrough{},waitingSequence{};
    Id witnessWire{};
    bool guestEnded{};
    bool Matches(const Message& request,Id now)const{
        return request.id==id&&request.hostHold&&request.hostHold->hold==hold&&now<=through;
    }
    bool PlacedCurrent(const Message& request,Id now)const{
        return Matches(request,now)&&now<=admittedThrough&&request.sequence&&
            (!waitingSequence||waitingSequence==request.sequence)&&request.step==Step::Request&&
            request.hostDecision&&request.hostHold->assist==Assist::Placed&&request.decision&&
            request.decision->families&&request.decision->refusal==Refusal::None;
    }
    bool WaitForGuestObservation(const Message& request,const Grab& previous,Id now)const{
        // Keep the original grant through consecutive unreadable frames. A different
        // observed hold retires it. Movement and the stock search still require a live cast.
        return id.press&&!id.grab.victimHost&&(!previous||previous==id.grab)&&request.hostDecision&&
            (!request.decision||request.decision->refusal==Refusal::None)&&
            request.step==Step::Request&&Matches(request,now)&&
            ((!waitingSequence&&request.hostHold->assist==Assist::Admitted)||PlacedCurrent(request,now))&&
            request.Fresh(now,1400);
    }
};
// Missing evidence cannot start a move. Contradictory evidence ends the reservation.
inline bool SamePlacedWitness(const ApproachGrant& grant,const Message& offer,const bystander::Stage* stage,Id now){
    if(offer.id.grab!=grant.id.grab||offer.id.press||offer.hostDecision||offer.step!=Step::Offer||
       !offer.sequence||!offer.Fresh(now,OfferLife)||!offer.decision||!offer.decision->families||
       offer.decision->refusal!=Refusal::None)return false;
    return !stage||(stage->action==grant.hold.episode&&stage->target==grant.id.grab.target&&
        stage->victim==0&&stage->move&&stage->enemyMove&&stage->ticket.generation[0]&&stage->ticket.generation[1]&&
        ((Id(stage->ticket.generation[0])<<32)|stage->ticket.generation[1])==grant.id.grab.token);
}
template<class Floor>
inline Refusal RecheckContact(const Pose& helper,const Pose& enemy,Floor floor){
    if(ApproachBand(helper,enemy)!=Reach::Contact)return Refusal::Contact;
    if(!floor(helper))return Refusal::StockFit;
    return Refusal::None;
}
inline Reach GrantedContact(const RescuePress& press,const Pose& hostEnemy){
    const auto host=StockPressReach(press.helper,hostEnemy);
    if(press.assist!=Assist::Placed)return host;
    const auto local=StockPressReach(press.helper,press.grabber);
    if(local!=Reach::Contact||host==Reach::Contact)return local;
    // r401 allowed 1 m of relative motion between seats. When their stock
    // classifications disagree, require the same position envelope and a
    // heading within the original 55-degree cone on the verified hold.
    if(pair_alignment::SamePlayerPose(press.grabber,hostEnemy,1.f,.887010833f))return local;
    return host;
}
// The signed contact proves admission. Stock must search from the live
// locator and retain that same fit through the constructor.
struct ContactFit {
    std::optional<Pose> origin{};
    const char* Check(const RescuePress& press,bool copy,const std::optional<Pose>& current,const Pose& enemy){
        if(!current)return PoseRefusal;
        if(copy&&!pair_alignment::SamePlayerPose(*current,press.helper,.10f*.10f,.98f))return PoseRefusal;
        if(origin&&!pair_alignment::SamePlayerPose(*current,*origin,.0001f,.9999f))return PoseRefusal;
        if(ApproachBand(press.helper,press.grabber)!=Reach::Contact||
           ApproachBand(*current,enemy)!=Reach::Contact||
           (copy&&GrantedContact(press,enemy)!=Reach::Contact))return RangeRefusal;
        if(!origin)origin=current;
        return nullptr;
    }
};
inline Id HoldGenerations(unsigned victim,unsigned infected){
    return victim && infected ? (Id(victim)<<32)|infected : 0;
}
// A victim can attest its own hold. Only the host publishes a grant or start.
inline bool GuestHoldMatches(const Message& witness,const bystander::Stage& stage,Id now){
    const auto& grab=witness.id.grab;
    return witness.sequence && grab && witness.step==Step::Offer && !witness.hostDecision && !witness.id.press &&
           !grab.victimHost && witness.decision && witness.decision->families &&
           witness.Fresh(now,OfferLife) && stage.action && stage.ticket.playerWire &&
           stage.victim==0 && stage.target==grab.target && stage.move && stage.enemyMove &&
           grab.token && grab.token==HoldGenerations(stage.ticket.generation[0],stage.ticket.generation[1]);
}
inline unsigned StruggleKind(Variant variant){return variant==Variant::Open?218u:215u;}
inline std::array<Id,5> OfferIdentity(const Grab& grab){
    return {grab.token,grab.target.spawner,grab.target.host,grab.target.guest,grab.target.occurrence};
}
inline bool OwnerOfferMatches(const rescue_event::OwnerOffer& proof,const Message& witness,Id now){
    return witness.sequence>=proof.sequence&&witness.ownerEvent&&witness.Fresh(now,OfferLife)&&
        witness.step==Step::Offer&&!witness.id.grab.victimHost&&!witness.hostDecision&&
        OfferIdentity(witness.id.grab)==proof.identity&&StruggleKind(witness.id.grab.variant)==proof.kind;
}
inline bool Valid(const Message& m,bool senderHost){
    const auto& g=m.id.grab;
    if(!g||!m.sequence||m.step<Step::Offer||m.step>Step::Approach||m.family>Family::Fists||
       (m.family!=Family::Knife&&m.step<Step::Started)||
       (m.step==Step::Offer)!=(m.id.press==0)||(m.hostDecision?(senderHost!=(m.step==Step::Request||m.step==Step::Cancel?!g.victimHost:true)):
        g.victimHost!=((Lane(m.step)==1||m.step==Step::Passed)?!senderHost:senderHost)))return false;
    if(m.ownerEvent&&(senderHost||g.victimHost||m.hostDecision||m.step!=Step::Offer||!m.decision||!m.decision->families))return false;
    if(m.step==Step::Approach&&(!m.hostDecision||!senderHost||m.decision||m.hostHold||
       m.placement||m.reference||m.family!=Family::Knife))return false;
    if(m.hostHold){
        const auto& h=*m.hostHold;
        if(h.sprint&&(m.step!=Step::Request||h.assist==Assist::Off))return false;
        if(h.assist>Assist::Placed||(m.step==Step::Offer&&h.assist==Assist::Placed))return false;
        if(!m.hostDecision||!h.hold.episode||!h.hold.generation||m.CarriesPlacement()||
           !m.decision||(m.step!=Step::Offer&&m.step!=Step::Request))return false;
        if(h.assist==Assist::Placed&&!bystander::ValidPose(h.grabber))return false;
        if(m.step==Step::Request&&(!h.tick||!bystander::ValidPose(h.helper)))return false;
    }
    if(m.reference&&((m.step!=Step::Phase&&m.step!=Step::Released)||(m.RoleMask()&6)!=6||!bystander::ValidPose(*m.reference)))return false;
    if(m.hostDecision&&((m.step==Step::Offer||m.step==Step::Request)!=m.hostHold.has_value()||m.step==Step::Passed))return false;
    if(m.step==Step::Passed&&!m.decision)return false;
    if(m.decision){
        const auto& d=*m.decision;
        if(d.families>AllFamilies||d.refusal>=Refusal::Count||m.CarriesPlacement()||m.family!=Family::Knife)return false;
        switch(m.step){
            case Step::Offer: if(d.refusal!=Refusal::None)return false;break;
            case Step::Request:
                if(d.families?d.refusal!=Refusal::None:(d.refusal!=Refusal::OwnerClips&&d.refusal!=Refusal::HelperClips))return false;
                break;
            case Step::Cancel: if(d.families||d.refusal!=Refusal::Expired)return false;break;
            case Step::Ordinary: case Step::Passed: if(d.families||d.refusal==Refusal::None)return false;break;
            default:return false;
        }
    }
    if(!m.CarriesPlacement())return true;
    if(m.step!=Step::Phase&&m.step!=Step::Started&&m.step!=Step::Released)return false;
    bool observed=false;
    for(unsigned i=0;i<m.draws.size();++i){
        const auto& d=m.draws[i];
        if(!bystander::ValidPose(d.world))return false;
        if(!d.clip){if(d.phase!=-1.f)return false;continue;}
        if((d.clip!=g.Stock(m.family).clips[i]&&(i!=bystander::Helper||d.clip!=g.Stock(m.family).intro))||
           !(d.phase>=0.f&&d.phase<=1.f))return false;
        observed=true;
    }
    return observed||m.step!=Step::Phase;
}
}
