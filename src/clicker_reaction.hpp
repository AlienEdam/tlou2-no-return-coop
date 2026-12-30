#pragma once
#include "combat_observation.hpp"
#include "wound_decisions.hpp"
#include <memory>
#include "hit_types.hpp"
#include "enemy_wound_fiber.hpp"
#include "infected_archetype.hpp"
#include "clicker_stun_layer.hpp"
#include "knee_reaction.hpp"
#include "thrown_stun_owner.hpp"
#include "gunshot_draw.hpp"
#include <array>
#include <atomic>
#include <mutex>
#include <optional>
#include <sstream>
#include <type_traits>
#include <utility>

namespace standalone::clicker_reaction {
using Id=std::uint64_t;
inline constexpr Id WitnessLifeMs=500;
inline bool Bullet(hits::Cause cause){return cause==hits::Cause::Bullet||cause==hits::Cause::MeasuredBullet;}
inline bool Eligible(Id spawner,bool survivingBullet){return survivingBullet||infected_archetype::Clicker(spawner);}
struct Sample {
    Id body{},controller{},descriptor{},symbol{},onset{};
    unsigned candidates{},index{UINT32_MAX};
    bool committed{},hasImpact{};std::array<float,3> impactLocal{};Id fiber{},selectedQpc{};bool diagnosticOnly{},suppressed{};
    wd::Choices choices{};
};
inline enemy_wound_fiber::Slot<Sample> observing;
// The outer damage dispatch owns projectile provenance across stock NPC response adapters.
inline enemy_wound_fiber::Slot<Sample> thrownContact;
struct Key {
    hits::Scope scope{};hits::Target target{};Id serial{};bool hostOrigin{};
    bool operator==(const Key&)const=default;
};
struct Witness {
    Id symbol{},onset{},firstTick{},firstFrame{},endTick{};
    unsigned generation{},index{UINT32_MAX},candidates{},zone{UINT32_MAX};
    float firstPhase{-1};
    unsigned nativeStun{};bool hasImpact{};std::array<float,3> impactLocal{};
    bool fromLayer{},firearmWitness{},thrownImpact{};
    explicit operator bool()const{
        return symbol&&onset&&generation&&(fromLayer
            ? DirectionalStun(symbol)&&index==UINT32_MAX&&!candidates&&firstTick&&firstFrame
            : index<candidates);
    }
    NativeWindow window{};unsigned sendAgeMs{};bool knee{};NativeWindow deferred{};bool leg{},legFallback{};
    // The sender counts successful emissions for this hit, across all stages.
    unsigned copyNumber{};bool withdrawn{},hasSendAge{};
    bool StopsStun()const{return endTick||withdrawn;}
    unsigned Stage()const{return endTick?3:firstTick?2:1;}
    bool Timed()const{return hasSendAge||knee||leg||legFallback||thrownImpact;}
};
enum class Presentation : unsigned {Waiting,Stock,Witness,Ended,Yielded,Unavailable};
enum class Control { Unchecked, Free, Solo, PhysicalPair, SignedStage, Unreadable, TargetChanged, Superseded };
struct ControlRead { Control kind{}; Id move{}; };
inline const char* ControlName(Control c){
    switch(c){
    case Control::Free:return "ordinary";
    case Control::Solo:return "single infected performer";
    case Control::PhysicalPair:return "occupied action";
    case Control::SignedStage:return "signed stage owns victim";
    case Control::Unreadable:return "unverified controller";
    case Control::TargetChanged:return "victim binding changed";
    case Control::Superseded:return "newer wound";
    default:return "unchecked";
    }
}
inline bool LegJoint(Id joint){
    using encounter_start::Sid;
    constexpr std::array legs{Sid("l_upper_leg"),Sid("r_upper_leg"),Sid("l_knee"),Sid("r_knee"),
                              Sid("l_ankle"),Sid("r_ankle"),Sid("l_ball"),Sid("r_ball")};
    return joint&&std::find(legs.begin(),legs.end(),joint)!=legs.end();
}
struct Follow {
    Id controller{},lastAttempt{};
    std::int64_t expected{};
    unsigned attempts{},flags{};
    const char* stopped{};
    bool active{};
};
struct Playback {
    Presentation state{};Id began{},firstTick{},firstFrame{},exit{},beganFrame{},exitFrame{};float phase{-1};
    struct StunReceipt {
        const char* result{"not reserved"};
        Id tick{};
        NativeWindow requested{};
        Id firstActive{},lastActive{},firstClearAfterActive{},lastClear{};
        void Observe(Id at,bool active){
            if(active){if(!firstActive)firstActive=at;lastActive=at;}
            else{lastClear=at;if(firstActive&&!firstClearAfterActive)firstClearAfterActive=at;}
        }
    } stunReceipt{};
    Id nativeController{};std::int64_t nativeDeadline{};unsigned nativeFlags{};
    ControlRead firstControl{},lastControl{};
    unsigned unreadableWaits{};bool nativeRequested{},startedOnSolo{},sawClear{},offeredNative{};float submittedPhase{-1};
    knee_reaction::Observation knee{};
    bool retryTimer{},firstPending{};
    Follow follow{};
    bool WatchDraw()const{
        return (state==Presentation::Witness||state==Presentation::Stock)&&(!knee.begun||firstTick);
    }
};
struct Row {
    Key key{};Sample sample{};Witness local{},peer{};
    Id slot{},body{},at{},sent{};unsigned sends{};bool host{},poll{},superseded{},settled{};Id peerAt{};Playback playback{};
    StunSearch search{};
    bool settledBullet{},priorSameClip{},hostStockProjectile{},shooterBullet{},presentingKnee{},kneeWithdrawn{},kneeReplaced{};
    Id peerEndAt{},ownerThrough{};double peerTransit{};
    Id copyEpoch{};
    unsigned latestCopy{},latestAge{},priorCopy{},priorAge{};
    gunshot_draw::Evidence draw{};
    unsigned impactGeneration{};
    bool followReplaced{};
    hits::Stamp appliedTo{};
    wd::Ticket decision{},deadlineDecision{};
    // Re-staging the same key can replace decision while its old timer is still owed cleanup.
    wd::Ticket DeadlineTicket()const{return playback.nativeDeadline?deadlineDecision:decision;}
    bool AwaitingStun(const Playback& p)const{
        return p.state==Presentation::Waiting||p.retryTimer||p.firstPending||(!p.stunReceipt.firstActive&&peer.deferred.Valid()&&
            (p.state==Presentation::Witness||p.state==Presentation::Stock));
    }
    bool CanRetryDeferred(const Playback& p)const{
        return !p.nativeRequested&&!p.stunReceipt.firstActive&&!superseded&&!peer.endTick&&
           ((p.state==Presentation::Ended&&p.began)||p.state==Presentation::Unavailable||
            (p.state==Presentation::Yielded&&
            (p.lastControl.kind==Control::PhysicalPair||p.lastControl.kind==Control::SignedStage)));
    }
    void RetryDeferred(){
        auto& p=playback;
        if(CanRetryDeferred(p)){
            if(p.began)p.retryTimer=true; // Recheck control once without reopening the layer.
            else p={};
        }
    }
    // A returning offer can authorize an already received evaluation. Use
    // only the stored budget here. A replay cannot replace owner evidence.
    bool ReleaseDeferred(const Witness& w,Id now){
        if(!peer.deferred.Valid()||peer.window.Valid()||w.endTick||w.withdrawn||
           w.nativeStun!=2||!w.window.Valid()||w.window.flags!=peer.deferred.flags||
           w.index!=peer.index||w.candidates!=peer.candidates||!peerAt||now<peerAt||
           (ownerThrough&&now>=ownerThrough)||superseded||
           playback.nativeRequested||playback.stunReceipt.firstActive)return false;
        const auto remaining=peer.deferred.Aged(now-peerAt);
        if(!remaining.Valid())return false;
        peer.window=remaining;
        peerAt=now; // One admission window for the first usable signed delivery.
        RetryDeferred();
        return true;
    }
    // Local delivery order starts over on reconnect. The shooter numbers
    // the same hit continuously, so keep its prior evidence as a floor for
    // changes to permission and duration, never for releasing a waiting call.
    bool NewOwnerEvidence(const Witness& w,Id epoch){
        if(copyEpoch!=epoch){
            priorCopy=(std::max)(priorCopy,latestCopy);
            priorAge=(std::max)(priorAge,latestAge);
            latestCopy=latestAge=0;
            copyEpoch=epoch;
        }
        if(w.copyNumber){
            if(w.copyNumber<=latestCopy)return false;
            latestCopy=w.copyNumber;
            return latestCopy>priorCopy;
        }
        if(latestCopy||priorCopy)return false;
        if(!w.hasSendAge)return !(latestAge||priorAge)||peer.deferred.Valid();
        const auto order=w.sendAgeMs+1;
        if(order<=latestAge)return false;
        latestAge=order;
        return latestAge>priorAge;
    }
    // Only the authenticated hit and evaluation identify a stop. It wins
    // before any grant, including across changes of connection or format.
    // A withdrawal leaves the ordinary wound visible. END can still close it.
    bool Receive(const Witness& w,Id now,double transit,Id epoch,bool replaced){
        if(peer.endTick||(kneeWithdrawn&&!w.endTick))return false;
        if(w.StopsStun()){
            // Record the sequence for this connection. Its rank cannot veto a stop.
            NewOwnerEvidence(w,epoch);
            if(!peer.firstTick){peer=w;peerAt=now;peerTransit=transit;}
            peer.window=peer.deferred={};
            if(w.endTick){peer.endTick=w.endTick;peerEndAt=now;}
            else kneeWithdrawn=true;
            return true;
        }
        if(!w.firstTick){
            if(!peer||w.copyNumber>peer.copyNumber)peer=w;
            return false;
        }
        // A duplicate can authorize the waiting ordinary timer once. Only
        // newer owner evidence can tighten the limit, never switch playback.
        const bool released=!replaced&&ReleaseDeferred(w,now);
        if(!NewOwnerEvidence(w,epoch))return released;
        if(released)peer.window.milliseconds=(std::min)(peer.window.milliseconds,w.window.milliseconds);
        bool changed=released;
        if(now&&w.nativeStun==2&&(w.window.Valid()||w.deferred.Valid())&&
           (w.Timed()||w.deferred.Valid()||peer.deferred.Valid()||w.copyNumber)){
            const auto age=std::isfinite(transit)&&transit>=0&&transit<NativeWindow::limit
                ?Id(std::ceil(transit)):Id(NativeWindow::limit);
            const auto window=w.deferred.Valid()?w.deferred:w.window;
            const auto through=now+window.Aged(age).milliseconds;
            if(!ownerThrough||through<ownerThrough){ownerThrough=through;changed=true;}
        }
        if(peer.firstTick)return changed;
        peer=w;peerAt=now;peerTransit=transit;
        return true;
    }
    bool SignedImpact()const{return impactGeneration&&peer.thrownImpact&&peer.generation==impactGeneration;}
    bool InspectSolo()const{return SignedImpact()||(settledBullet&&DirectionalStun(peer.symbol));}
    NativeWindow LimitOwner(NativeWindow w,Id now)const{
        if(!ownerThrough)return w;
        if(now>=ownerThrough)return {};
        w.milliseconds=static_cast<unsigned>((std::min)(Id(w.milliseconds),ownerThrough-now));
        return w;
    }
    // Rebuild the bound from evidence on each decision. Only the ledger owns
    // the minimum across signed packets. A retry never replaces the receipt.
    Id AllowedEnd(const Playback& p)const{
        if(!peerAt||!std::isfinite(peerTransit)||peerTransit<0||peerTransit>=NativeWindow::limit)return 0;
        const auto initial=peer.window.Aged(Id(std::ceil(peerTransit)));
        if(!initial.Valid())return 0;
        auto end=peerAt+initial.milliseconds;
        if(ownerThrough)end=(std::min)(end,ownerThrough);
        const auto& receipt=p.stunReceipt;
        if(receipt.tick&&receipt.requested.Valid())end=(std::min)(end,receipt.tick+receipt.requested.milliseconds);
        return end;
    }
    bool NativeWound()const{return (settledBullet&&!peer.thrownImpact)||(settled&&SignedImpact());}
    bool Receiver()const{return host!=key.hostOrigin;}
    bool OwnerStun()const{
        return Receiver()&&settled&&NativeWound()&&peer&&peer.firstFrame&&peer.firstTick>=peer.onset&&
            peer.firstPhase>0&&peer.firstPhase<1&&!peer.fromLayer&&peer.nativeStun==2&&
            (SignedImpact()||(settledBullet&&knee_reaction::enabled&&(peer.knee||peer.leg)));
    }
    bool KeepHostProjectileLayer()const{
        const bool presenting=playback.state==Presentation::Stock||playback.state==Presentation::Witness;
        const bool signedStun=SignedImpact()&&peer.nativeStun==2&&(peer.window.Valid()||presenting||playback.nativeRequested);
        return hostStockProjectile&&!signedStun;
    }
    // The host often answers a guest's leg or knee shot with another flinch. Ask for the stun
    // before our own layer starts: the stock game refuses it afterwards. In the recordings up
    // to r840 layer first was refused 7 of 7 times, stun first accepted 38 of 39.
    // The same clip may still stun by itself, HostReactionNeedsStun waits for that.
    bool StunBeforeLayer()const{
        return peer.leg||(settledBullet&&peer.knee&&knee_reaction::enabled&&local.symbol!=peer.symbol);
    }
    // A reconstructed projectile can select the right clip without entering stock stun.
    bool HostReactionNeedsStun()const{
        return hostStockProjectile&&settledBullet&&local.firstFrame&&local.symbol&&
               local.symbol==peer.symbol&&local.nativeStun==1&&!local.endTick;
    }
};
inline NativeWindow RemainingStun(const Row& r,Id now,float oneWay){
    if(!r.Receiver()||!r.NativeWound()||r.superseded||r.peer.nativeStun!=2||r.peer.endTick||r.kneeWithdrawn||
       !r.peerAt||now<r.peerAt||now-r.peerAt>StunSearch::windowMs||!std::isfinite(oneWay)||
       oneWay<0||oneWay>=NativeWindow::limit)return {};
    return r.LimitOwner(r.peer.window.Aged(now-r.peerAt).Aged(static_cast<Id>(std::ceil(oneWay))),now);
}
inline NativeWindow OrdinaryStun(const Row& r,const Playback& lease,Id now,float oneWay){
    if(lease.follow.active||lease.follow.stopped||r.kneeWithdrawn||(r.OwnerStun()&&r.followReplaced))return {};
    if((r.peer.knee&&r.host&&r.local.nativeStun==2)||(r.KeepHostProjectileLayer()&&!r.StunBeforeLayer()&&!r.HostReactionNeedsStun())||lease.nativeRequested||!r.AwaitingStun(lease)||r.priorSameClip||!r.peer.firstFrame||
       now<r.at||r.superseded||r.peer.endTick)return {};
    return now-r.at<=WitnessLifeMs?RemainingStun(r,now,oneWay):NativeWindow{};
}
template<class ReadControl,class Request>
void ApplyNativeStun(const Row& r,Playback& lease,Id now,float oneWay,ReadControl readControl,Request request){
    const auto remaining=OrdinaryStun(r,lease,now,oneWay);
    // Only another contended check can renew this one-pass deferral.
    lease.firstPending=false;
    if(!remaining.Valid())return;
    const auto owner=readControl().kind;
    if(owner==Control::Free||(owner==Control::Solo&&r.InspectSolo()))request(remaining);
}
struct HostWoundTarget {
    hits::Target target{};
    Id body{},slot{},serial{};
    unsigned generation{};
};
class Ledger {
    std::array<Row,128> rows_{};unsigned next_{};
    // One grant per wound row, independent of physical throws. Only the
    // ledger writes these slots, under mutex_, including on ring reuse.
    static_assert(std::tuple_size_v<decltype(rows_)> <= encounter_join::MaxEnemies);
    thrown_stun::GuestFrames* knees_;
    void Cancel(const Row& r){
        if(knees_)knees_->Clear(static_cast<unsigned>(&r-rows_.data()));
    }
    // The wound history wraps independently. Never replenish a living actor's
    // allowance on a new hit, by switching throwers or by moving the body.
    struct Allowance {
        hits::Target target{};
        Id slot{},last{};
        unsigned generation{},attempts{};
    };
    hits::Scope allowanceScope_{};
    std::array<Allowance,encounter_join::MaxEnemies> allowances_{};
    // Health can settle without a wound, or before the older wound has a
    // body. Keep both owners' serials for the encounter outside the row ring.
    struct Applied {
        hits::Target target{};
        hits::Stamp life{};
        std::array<Id,2> serial{};
        bool Matches(const Key& k,const hits::Stamp& stamp)const{
            return target==k.target&&life.book==stamp.book&&life.entry==stamp.entry&&life.generation==stamp.generation;
        }
    };
    hits::Scope appliedScope_{};
    std::array<Applied,encounter_join::MaxEnemies> applied_{};
    bool Replaced(const Row& r)const{
        if(!r.Receiver()||!r.appliedTo||r.key.scope!=appliedScope_)return false;
        for(const auto& hit:applied_){
            if(!hit.life)return false;
            if(hit.Matches(r.key,r.appliedTo))return hit.serial[r.key.hostOrigin]>r.key.serial;
        }
        return true; // No space to prove the order for another life.
    }
    void RememberApplied(const Key& k,const hits::Stamp& life){
        if(appliedScope_!=k.scope){appliedScope_=k.scope;applied_={};}
        for(auto& hit:applied_){
            if(!hit.life)hit={k.target,life};
            if(!hit.Matches(k,life))continue;
            auto& latest=hit.serial[k.hostOrigin];
            latest=(std::max)(latest,k.serial);
            break;
        }
    }
    mutable std::mutex mutex_;
    std::atomic<bool> polling_{},presenting_{};
    std::array<std::atomic<bool>,2> sending_{};
    Row& Find(const Key& k){
        for(auto& r:rows_)if(r.key==k)return r;
        auto& r=rows_[next_++%rows_.size()];Cancel(r);r={};r.key=k;return r;
    }
public:
    explicit Ledger(thrown_stun::GuestFrames* knees=nullptr):knees_(knees){}
    void Wound(Key k,bool host,Id slot,unsigned generation,Id body,Sample s,unsigned zone,Id now,bool survivingBullet=false,bool firearmWitness=false,bool thrownImpact=false,wd::Input input={},hits::Stamp impactLife={}){
        if(firearmWitness&&!survivingBullet)return;
        if(!k.scope||!k.target||!k.serial||!slot||!generation||!body)return;
        std::array<wd::Ticket,128> displaced;
        wd::Ticket member{};
        unsigned replaced{};wd::Ticket ticket{};bool superseded{};
        {
        std::lock_guard lock(mutex_);auto& r=Find(k);
        if(r.body&&(!s.committed||r.local))return;
        const bool sameHit=r.body&&r.decision&&r.slot==slot&&r.local.generation==generation&&r.host==host;
        if(sameHit)member=r.decision;
        const auto sameTarget=[&](const Row& other){
            return other.local.generation==generation&&other.key.scope==k.scope&&other.key.target==k.target&&other.key!=k;
        };
        // A retransmitted older wound must not displace a newer local action,
        // even when the other player has an independent serial on this victim.
        for(const auto& other:rows_)if(other.body==body&&sameTarget(other)&&other.key.hostOrigin==k.hostOrigin&&other.key.serial>k.serial)r.superseded=true;
        bool overlap=false;
        if(!r.superseded)for(auto& other:rows_)if(sameTarget(other)){
            if(other.slot==slot&&(k.hostOrigin!=other.key.hostOrigin||k.serial>other.key.serial))
                other.followReplaced=true;
            // Copy one correlation number from this ledger and life. The
            // recorder publishes the contact only after releasing the lock.
            if(!member&&!other.superseded&&other.slot==slot&&other.host==host)member=other.decision;
            // A moved actor can still match the animation worker by handle.
            // Retire only its local grant. Keep the wire's body rule intact.
            if(other.body!=body){
                if(other.slot==slot&&other.shooterBullet&&!other.host&&(k.hostOrigin||k.serial>other.key.serial)){
                    Cancel(other);other.kneeReplaced=true;
                    if(other.decision)displaced[replaced++]=other.decision;
                }
                continue;
            }
            Cancel(other);
            if(other.decision&&other.slot==slot)displaced[replaced++]=other.decision;
            overlap|=other.at>now||now-other.at<=StunSearch::windowMs;
            other.poll=false;other.superseded=true;
            if(!other.Receiver()&&(other.local.knee||other.kneeWithdrawn||
               ((other.local.leg||other.local.thrownImpact)&&other.local.firstTick&&other.local.window.Valid()))&&!other.local.endTick){
                other.local.endTick=(std::max)(now,other.local.firstTick);
                other.sent=other.sends=0;sending_[other.key.hostOrigin]=true;
            }
            if(other.search.Searching())other.search.state=StunSearch::State::Conflict;
        }
        r.host=host;r.slot=slot;r.body=body;r.at=now;r.sample=s;r.local.generation=generation;r.local.zone=zone;r.local.firearmWitness=firearmWitness;r.local.thrownImpact=thrownImpact;
        r.shooterBullet=!r.Receiver()&&survivingBullet;
        if(r.shooterBullet&&!r.local.firstTick)r.local.leg=LegJoint(input.joint);
        if(r.Receiver()&&thrownImpact&&!r.appliedTo&&impactLife.entry==slot&&impactLife.generation==generation)
            r.appliedTo=impactLife;
        if(Replaced(r))r.followReplaced=true;
        if(r.Receiver())presenting_=true;
        r.local.hasImpact=s.hasImpact;r.local.impactLocal=s.impactLocal;
        r.local.index=s.index;r.local.candidates=s.candidates;r.local.onset=s.onset;
        if(!r.superseded&&s.committed&&s.body==body&&s.symbol){
            r.search={};r.local.symbol=s.symbol;r.poll=true;polling_=true;
            if(!r.Receiver()){
                // Keep the selected additive while the shooter's standing layers resolve.
                if(!firearmWitness&&survivingBullet&&!overlap&&AdditiveRecoil(s.symbol))r.search.state=StunSearch::State::Searching;
                sending_[k.hostOrigin]=true;
            }
        }
        else if(!firearmWitness&&!r.superseded&&survivingBullet&&!r.Receiver()&&s.body==body){
            r.search.state=overlap?StunSearch::State::Conflict:StunSearch::State::Searching;
            if(!overlap){r.poll=true;polling_=true;}
        }
        // Allocate only a correlation number under the ledger lock. The
        // immutable snapshot and all observations are published after release.
        // A first committed result can arrive late for the same hit. Record
        // it separately without displacing the ticket that owns the timer.
        if(r.decision&&!sameHit)displaced[replaced++]=r.decision;
        r.decision=ticket=(survivingBullet||thrownImpact)?wd::Reserve(member):0;
        superseded=r.superseded;
        }
        wd::Commit(ticket,k,host,slot,generation,body,s,zone,now,thrownImpact,superseded,input);
        for(unsigned i=0;i<replaced;++i){
            wd::Close(displaced[i]);
            wd::Note(displaced[i],wd::Replacement,"new wound serial hostOrigin generation body clip ticket",now,
                {k.serial,k.hostOrigin,generation,obs::Tag(body),s.symbol,ticket});
        }
    }
    void Peer(Key k,Witness w,Id now=0,double transit=0,Id epoch=0){
        if(!k.scope||!k.target||!k.serial||!w)return;
        std::lock_guard lock(mutex_);auto& r=Find(k);
        // The firearm classification of a marked shot is inferred from a
        // room registry that can be empty during reconnect. A stop proves
        // the original selector and timing without relying on that cache.
        if(r.peer&&(r.peer.symbol!=w.symbol||r.peer.fromLayer!=w.fromLayer||r.peer.thrownImpact!=w.thrownImpact||
           r.peer.generation!=w.generation||r.peer.onset!=w.onset||r.peer.index!=w.index||r.peer.candidates!=w.candidates||
           (!w.StopsStun()&&r.peer.firearmWitness!=w.firearmWitness)))return;
        if(r.peer.firstTick&&(w.firstTick!=r.peer.firstTick||w.firstFrame!=r.peer.firstFrame||w.firstPhase!=r.peer.firstPhase))return;
        // A signed later selection can precede its settlement. It can retire
        // an older follow, never start a request without its own applied life.
        if(!r.peer)for(auto& other:rows_)if(other.peer&&other.key.scope==k.scope&&other.key.target==k.target&&
            other.key.hostOrigin==k.hostOrigin&&other.peer.generation==w.generation){
            if(other.key.serial<k.serial)other.followReplaced=true;
            if(other.key.serial>k.serial)r.followReplaced=true;
        }
        if(!r.peer)r.host=!k.hostOrigin;
        if(r.Receive(w,now,transit,epoch,r.peer.deferred.Valid()&&Replaced(r)))presenting_=true;
    }
    // A successful later contact need not select another wound. The signed
    // hit and settlement binding still retire the previous owner's timer.
    void AppliedHit(const Key& newer,const hits::Stamp& life){
        if(!life||!newer.scope||!newer.target||!newer.serial)return;
        std::lock_guard lock(mutex_);
        RememberApplied(newer,life);
        for(auto& r:rows_)if(r.Receiver()&&r.key.scope==newer.scope&&r.key.target==newer.target&&
            r.key.hostOrigin==newer.hostOrigin&&r.key.serial<newer.serial&&r.slot==life.entry&&
            r.local.generation==life.generation&&r.appliedTo.book==life.book){
            r.followReplaced=true;
        }
    }
    void Settled(Key k,bool survivingBullet=false,unsigned impactGeneration=0,bool stockProjectile=false,hits::Stamp appliedTo={}){
        std::lock_guard lock(mutex_);auto& r=Find(k);r.host=!k.hostOrigin;r.settled=true;
        if(!r.appliedTo&&survivingBullet)r.appliedTo=appliedTo;
        // Thrown contacts carry their stamp at binding, outside health settlement.
        if(impactGeneration&&r.appliedTo)RememberApplied(k,r.appliedTo);
        if(Replaced(r))r.followReplaced=true;
        r.hostStockProjectile|=r.host&&stockProjectile;
        r.settledBullet|=survivingBullet;r.impactGeneration=impactGeneration;presenting_=true;
    }
    bool CanStart(const Key& k,Id symbol,unsigned generation)const{
        std::lock_guard lock(mutex_);for(const auto& r:rows_)if(r.key==k)return r.Receiver()&&r.settled&&!r.superseded&&
            ((!r.impactGeneration&&!r.peer.thrownImpact)||r.SignedImpact())&&(!r.peer.firearmWitness||r.settledBullet)&&r.local.generation==generation&&r.peer.symbol==symbol&&r.peer.firstTick&&!r.peer.endTick&&r.playback.state==Presentation::Waiting;
        return false;
    }
    // Script code runs without the ledger lock. Check the live row again
    // inside the stock request's final refresh, after all native queries.
    enum class Permit { Yes, Busy, Changed, End, Replaced, Expired, Limit, Cooldown };
    enum class Decision { Observe, First, Retry };
    Permit FollowCurrent(const Row& copy,const Playback& p,Id now,Id& through,Decision step=Decision::Observe){
        through=copy.AllowedEnd(p);
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock)return Permit::Busy;
        for(auto& r:rows_)if(r.key==copy.key){
            if(r.superseded||r.followReplaced||Replaced(r))return Permit::Replaced;
            if(r.peer.endTick||r.kneeWithdrawn)return Permit::End;
            if(!r.OwnerStun()||r.priorSameClip||!r.appliedTo||r.appliedTo!=copy.appliedTo||
               r.appliedTo.entry!=r.slot||r.appliedTo.generation!=r.local.generation||
               r.body!=copy.body||r.slot!=copy.slot||r.host!=copy.host||r.local.generation!=copy.local.generation||
               r.peer.generation!=copy.peer.generation||r.peer.symbol!=copy.peer.symbol||
               r.peer.firstTick!=copy.peer.firstTick||r.peer.onset!=copy.peer.onset||r.peerAt!=copy.peerAt||
               r.peer.window.flags!=copy.peer.window.flags||r.peer.window.milliseconds!=copy.peer.window.milliseconds||
               r.playback.follow.stopped)return Permit::Changed;
            through=r.AllowedEnd(p);
            if(now<r.peerAt||now>=through)return Permit::Expired;
            if(step==Decision::Observe)return Permit::Yes;
            if(step==Decision::First){
                if(now-r.peerAt>StunSearch::windowMs||now<r.at||now-r.at>WitnessLifeMs)return Permit::Expired;
                if(r.playback.nativeRequested||!r.AwaitingStun(r.playback))return Permit::Changed;
                r.playback.nativeRequested=true;
                return Permit::Yes;
            }
            if(allowanceScope_!=r.key.scope){allowanceScope_=r.key.scope;allowances_={};}
            for(auto& a:allowances_){
                if(!a.slot)a={r.key.target,r.slot,0,r.local.generation,0};
                if(a.target!=r.key.target||a.slot!=r.slot||a.generation!=r.local.generation)continue;
                if(a.attempts>=wd::MaxReentries)return Permit::Limit;
                if(a.last&&(now<a.last||now-a.last<StunSearch::windowMs))return Permit::Cooldown;
                ++a.attempts;a.last=now;
                return Permit::Yes;
            }
            return Permit::Limit;
        }
        return Permit::Changed;
    }
    enum class KneeStep { Check, Layer, Stun };
    bool KneeCurrent(const Row& copy,KneeStep step=KneeStep::Check,bool* busy=nullptr,NativeWindow* request=nullptr,Id now=0){
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){if(busy)*busy=true;return false;}
        for(auto& r:rows_)if(r.key==copy.key&&r.body==copy.body&&r.slot==copy.slot&&r.Receiver()&&
            r.appliedTo&&r.appliedTo==copy.appliedTo&&r.appliedTo.entry==r.slot&&r.appliedTo.generation==r.local.generation&&
            r.local.generation==copy.local.generation&&r.peer.generation==copy.peer.generation&&
            r.settled&&r.settledBullet&&r.peer.knee&&!r.superseded&&!r.peer.endTick&&r.peer.symbol==copy.peer.symbol&&
            r.peer.firstTick==copy.peer.firstTick&&r.playback.state<Presentation::Ended){
            if((r.kneeWithdrawn||r.followReplaced||r.playback.follow.stopped)&&step!=KneeStep::Check)return false;
            if(step==KneeStep::Layer)return !std::exchange(r.playback.knee.submitted,true);
            if(step==KneeStep::Stun){
                if(!request||!now||Replaced(r))return false;
                *request=r.LimitOwner(*request,now);
                return request->Valid()&&!(r.host&&r.local.nativeStun==2)&&!std::exchange(r.playback.nativeRequested,true);
            }
            return true;
        }
        return false;
    }
    // Reserve before entering retail code. Script callbacks may reenter presentation.
    bool ReserveNative(const Row& copy){
        std::lock_guard lock(mutex_);
        for(auto& r:rows_)if(r.key==copy.key&&r.body==copy.body&&r.slot==copy.slot&&
            r.local.generation==copy.local.generation&&r.peer.symbol==copy.peer.symbol&&r.Receiver()&&
            r.NativeWound()&&!r.superseded&&!r.peer.endTick&&r.peer.firstTick==copy.peer.firstTick&&
            !r.kneeWithdrawn&&!(r.OwnerStun()&&(r.followReplaced||r.playback.follow.stopped))&&
            // A later selection can move to another body. Only a confirmed
            // newer hit on this life displaces the ordinary timer here.
            !(r.peer.deferred.Valid()&&Replaced(r))&&
            !r.playback.nativeRequested&&r.AwaitingStun(r.playback)){
            r.playback.nativeRequested=true;return true;
        }
        return false;
    }
    std::optional<Row> LastShot(const hits::Scope& room,Id now,bool host)const{
        std::unique_lock lock(mutex_,std::try_to_lock);if(!lock)return {};
        const Row* latest{};bool tied=false;
        for(const auto& r:rows_){
            if(r.key.scope!=room||r.host!=host||r.superseded||!r.body||!r.at||now<r.at||
               !(r.Receiver()?r.settledBullet:r.local.firearmWitness))continue;
            if(!latest||r.at>latest->at){latest=&r;tied=false;}
            else if(r.at==latest->at)tied=true;
        }
        return latest&&!tied?std::optional<Row>(*latest):std::nullopt;
    }
    std::optional<unsigned> HostPressTargets(const hits::Scope& room,Id now,std::array<HostWoundTarget,128>& targets)const{
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock)return {};
        unsigned count{};
        for(const auto& r:rows_){
            if(r.key.scope!=room||!r.host||!r.Receiver()||!r.settled||!r.body||!r.slot||!r.local.generation||
               !r.NativeWound()||r.superseded||r.peer.nativeStun!=2||!r.peer.firstTick||r.peer.endTick||
               !r.peer.window.Valid()||!r.peerAt||now<r.peerAt||now-r.peerAt>=r.peer.window.milliseconds||
               r.playback.state>=Presentation::Ended)continue;
            targets[count++]={r.key.target,r.body,r.slot,r.key.serial,r.local.generation};
        }
        return count;
    }
    void Draw(const Key& key,Id body,unsigned generation,Id clip,const gunshot_draw::Sample& sample){
        std::unique_lock lock(mutex_,std::try_to_lock);if(!lock)return;
        for(auto& r:rows_)if(r.key==key&&r.body==body&&r.local.generation==generation&&r.peer.symbol==clip&&
            r.Receiver()&&r.settledBullet&&!r.superseded&&r.playback.state<Presentation::Ended){
            r.draw.Draw(sample);return;
        }
    }
    bool AwaitingDraw(const Key& key,Id body,unsigned generation,Id clip,Id now,bool requirePeerMiss)const{
        std::unique_lock lock(mutex_,std::try_to_lock);if(!lock)return false;
        for(const auto& r:rows_)if(r.key==key)
            return r.Receiver()&&r.settledBullet&&!r.superseded&&r.body==body&&r.local.generation==generation&&
                r.peer.symbol==clip&&r.peer.firstTick&&now>=r.peerAt&&now-r.peerAt<StunSearch::windowMs&&
                (r.playback.state==Presentation::Witness||r.playback.state==Presentation::Stock)&&!r.draw.contribution.frame&&
                (!requirePeerMiss||r.draw.peerMissFrame);
        return false;
    }
    template<class Update> void Present(const hits::Scope& scope,Id now,Update update){
        if(!presenting_.load())return;
        std::array<unsigned,128> slots{};unsigned count{};
        {std::lock_guard lock(mutex_);for(unsigned i=0;i<rows_.size();++i){
             auto& r=rows_[i];if(!r.Receiver()||!r.settled||(!r.settledBullet&&r.peer.firearmWitness)||((r.impactGeneration||r.peer.thrownImpact)&&!r.SignedImpact())||!r.body||!r.peer.firstTick||r.key.scope!=scope||
                 (r.playback.state>=Presentation::Ended&&!r.playback.nativeDeadline&&!r.playback.retryTimer&&
                  !r.playback.firstPending&&!r.playback.follow.active))continue;
             if(r.playback.state==Presentation::Waiting&&r.peer.deferred.Valid()&&!r.peer.window.Valid()&&
                now-r.peerAt>StunSearch::windowMs)continue; // A signed retry still has its own admission window.
             if(!r.playback.follow.active&&r.playback.state==Presentation::Waiting&&(!r.peerAt||now<r.peerAt||
                (now-r.peerAt>WitnessLifeMs&&(!r.peer.knee||r.playback.knee.ordinary)))){
                 r.playback.state=Presentation::Unavailable;r.playback.exit=now;continue;
             }
             // A positive phase of the preceding bullet is not the onset of this one.
             if(r.NativeWound()&&r.playback.state==Presentation::Waiting&&!r.priorSameClip)
                 for(const auto& p:rows_)if(p.superseded&&p.body==r.body&&p.slot==r.slot&&p.local.generation==r.local.generation&&
                     p.key.scope==r.key.scope&&p.key.target==r.key.target&&p.peer.symbol==r.peer.symbol&&p.playback.began&&p.playback.began<=r.at&&
                     (p.playback.state!=Presentation::Waiting&&(!p.playback.exit||p.playback.exit>=r.at||r.at-p.playback.exit<=StunSearch::windowMs))){
                     r.priorSameClip=true;break;
                 }
             slots[count++]=i;
         }presenting_=count!=0;}
        for(unsigned n=0;n<count;++n){
            Row copy;const auto pos=slots[n];
            {
                std::lock_guard lock(mutex_);auto& row=rows_[pos];
                if(row.key.scope!=scope||row.presentingKnee)continue;
                // A guarded VM call can service the same row again before its
                // deadline has been stored. Only the outer call owns that receipt.
                row.presentingKnee=row.peer.knee||row.OwnerStun()||row.playback.follow.active;
                copy=row;
            }
            wd::Probe probe{copy.decision,now};
            auto playback=[&]{
                if constexpr(requires{update(copy,probe);})return update(copy,probe);
                else return update(copy);
            }();
            bool committed{};
            {
            std::lock_guard lock(mutex_);if(rows_[pos].key==copy.key){
                committed=copy.decision&&copy.decision==rows_[pos].decision;
                rows_[pos].presentingKnee=false;
                playback.nativeRequested|=rows_[pos].playback.nativeRequested;
                playback.knee.submitted|=rows_[pos].playback.knee.submitted;
                playback.retryTimer=false;
                auto& row=rows_[pos];
                if(playback.nativeDeadline&&!copy.playback.nativeDeadline)row.deadlineDecision=copy.decision;
                row.playback=playback;
                if(copy.peer.deferred.Valid()&&!copy.peer.window.Valid()&&row.peer.window.Valid())row.RetryDeferred();}
            }
            if(committed){
                // A deferred offer can yield before its first reservation. Leave the ticket
                // eligible without opening a new call window until the signed retry.
                const bool deferred=copy.peer.deferred.Valid()&&!copy.peer.window.Valid()&&copy.CanRetryDeferred(playback);
                if(!deferred&&!copy.superseded&&!copy.peer.endTick&&(copy.peer.knee||copy.peer.nativeStun==2)){
                    const auto ctl=playback.nativeController?playback.nativeController:
                        playback.knee.controller?playback.knee.controller:copy.sample.controller;
                    const auto body=probe.reservation.body?probe.reservation.body:copy.body;
                    wd::Arm(copy.decision,body,ctl,now,copy.peer.window.milliseconds,false,probe.reservation);
                }
                probe.Publish();
                if(copy.superseded||copy.peer.endTick||(playback.exit&&!playback.nativeDeadline&&!playback.follow.active&&
                   !playback.firstPending&&!deferred))wd::Close(copy.decision);
                wd::Note(copy.decision,wd::Peer,"generation clip firstTick endTick stun knee flags ms",now,
                    {copy.peer.generation,copy.peer.symbol,copy.peer.firstTick,copy.peer.endTick,copy.peer.nativeStun,
                     copy.peer.knee,copy.peer.window.flags,copy.peer.window.milliseconds});
                if(playback.exit||playback.knee.ordinary||playback.state>=Presentation::Ended)
                    wd::Note(copy.decision,wd::Exit,playback.knee.result,now,
                        {playback.state,playback.lastControl.kind,playback.lastControl.move,copy.peer.endTick,copy.superseded,
                         playback.knee.submitted,playback.knee.confirmed,playback.exit});
            }
        }
    }
    template<class Emit> void Pending(const hits::Scope& scope,Id now,Emit emit,bool hostOrigin=false){
        if(!sending_[hostOrigin].load())return;
        std::lock_guard lock(mutex_);bool more=false;
        for(auto& r:rows_)if(r.key.hostOrigin==hostOrigin&&!r.Receiver()&&(!r.superseded||r.local.endTick)&&r.key.scope==scope&&r.local&&r.sends<8){
            if(r.search.Searching()){more=true;continue;}
            if(!r.sent||(now>=r.sent&&now-r.sent>=85)){
                // One counter across selection, evaluation, withdrawal and
                // end. A full batch leaves this number for the next flush.
                auto copy=r.local;
                copy.copyNumber=r.local.copyNumber+1;
                if(emit(r.key,copy)){r.local.copyNumber=copy.copyNumber;r.sent=now;++r.sends;}
            }
            more|=r.sends<8;
        }
        sending_[hostOrigin]=more;
    }
    template<class Read,class Recover=std::nullptr_t,class Guest=std::nullptr_t>
    void Evaluate(const hits::Scope& scope,Id now,Id frame,Read read,Recover recover=nullptr,const Guest& guest=nullptr){
        // Script natives can reenter the damage path. Never call them under the ledger lock.
        if(!polling_.load())return;
        std::array<unsigned,128> active{};unsigned count{};
        {std::lock_guard lock(mutex_);for(unsigned i=0;i<rows_.size();++i){
            auto& r=rows_[i];if(!r.poll)continue;
            if(r.key.scope!=scope||now<r.at||now-r.at>(r.local.firstTick?30000u:3000u)){Cancel(r);r.poll=false;continue;}
            active[count++]=i;
        }polling_=count!=0;}
        for(unsigned pos=0;pos<count;++pos){
            const auto i=active[pos];Row copy;
            {std::lock_guard lock(mutex_);copy=rows_[i];if(!copy.poll||copy.key.scope!=scope||now<copy.local.onset)continue;}
            if(copy.search.Searching()){
                if(now<copy.at||now-copy.at>StunSearch::windowMs)copy.search.state=StunSearch::State::Expired;
                else if constexpr(!std::is_same_v<Recover,std::nullptr_t>)recover(copy,copy.search,now,frame);
                std::lock_guard lock(mutex_);auto& r=rows_[i];
                if(r.key!=copy.key||r.body!=copy.body||r.local.generation!=copy.local.generation||
                   r.superseded||!r.poll||r.local.symbol!=copy.local.symbol||!r.search.Searching())continue;
                r.search=copy.search;
                if(r.search.state==StunSearch::State::Confirmed){
                    Cancel(r);
                    // Only the shooter can reach this branch. The receiver needs the
                    // phase at confirmation so it can advance from that actual frame.
                    r.local.fromLayer=true;r.local.leg=false;r.local.symbol=r.search.symbol;r.local.onset=r.search.firstTick;
                    r.local.candidates=0;r.local.index=UINT32_MAX;
                    r.local.firstTick=now;r.local.firstFrame=frame;r.local.firstPhase=r.search.confirmedPhase;r.local.nativeStun=r.search.nativeStun;r.local.window=r.search.window;
                    r.local.endTick=0;r.sends=0;r.sent=0;sending_[r.key.hostOrigin]=true;
                    continue;
                }
                if(!r.local.symbol){if(!r.search.Searching())r.poll=false;continue;}
                // Preserve the additive's evaluated onset and exit during the bounded search.
                if(!r.search.Searching())sending_[r.key.hostOrigin]=true;
            }
            bool ended{},knee{};unsigned stun{};NativeWindow window{};
            wd::Probe probe{copy.decision,now};
            const auto phase=[&]{
                if constexpr(requires{read(copy,ended,stun,window,knee,probe);})return read(copy,ended,stun,window,knee,probe);
                else if constexpr(requires{read(copy,ended,stun,window,knee);})return read(copy,ended,stun,window,knee);
                else if constexpr(requires{read(copy,ended,stun,window);})return read(copy,ended,stun,window);
                else if constexpr(requires{read(copy,ended,stun);})return read(copy,ended,stun);
                else return read(copy,ended);
            }();
            Id grant{};bool current{},withdrawn{},poll{},replaced{},guestChecked{},superseded{};
            NativeWindow grantedWindow{};
            {
            std::lock_guard lock(mutex_);auto& r=rows_[i];if(!r.poll||r.key!=copy.key||r.sample.descriptor!=copy.sample.descriptor)continue;
            const bool woundEnded=ended||(phase&&(*phase==0.f||*phase>=1.f));
            if(r.local.knee&&!knee&&!woundEnded){
                r.local.knee=false;r.local.withdrawn=true;r.kneeWithdrawn=true;r.sent=r.sends=0;sending_[r.key.hostOrigin]=true;
            }
            if(phase&&*phase>0&&*phase<=1&&!r.local.firstTick){
                r.local.knee=knee&&stun==2&&window.Valid()&&*phase<1&&frame&&!r.Receiver()&&!r.local.thrownImpact;
                if(r.local.knee||stun!=2||!window.Valid())r.local.leg=false;
                r.local.firstPhase=*phase;r.local.nativeStun=stun;r.local.window=window;r.local.firstFrame=frame;r.local.firstTick=now;r.sent=0;r.sends=0;if(!r.Receiver())sending_[r.key.hostOrigin]=true;
            }
            if(!r.local.endTick&&r.local.firstTick&&woundEnded){
                r.local.endTick=now;r.poll=r.search.Searching();r.sent=0;r.sends=0;if(!r.Receiver())sending_[r.key.hostOrigin]=true;
            }else if(ended||r.local.endTick)r.poll=r.search.Searching();
            // The native read can reenter Wound. Publish only the surviving row,
            // under the lock, using already sampled data and atomic stores only.
            if(knees_&&!r.host&&r.shooterBullet){
                Id room{};
                if constexpr(!std::is_same_v<Guest,std::nullptr_t>)
                    if(r.poll&&!r.superseded&&!r.kneeReplaced&&!r.local.endTick&&r.body==copy.body&&
                       r.slot==copy.slot&&r.local.generation==copy.local.generation)room=guest(r);
                if(room)knees_->Observe(i,{room,r.body,r.key.target.guestId,r.local.generation,r.slot},frame);
                else Cancel(r);
                grant=room;
                guestChecked=true;superseded=r.superseded;grantedWindow=r.local.window;
            }
            current=copy.decision&&r.decision==copy.decision;
            withdrawn=r.kneeWithdrawn;poll=r.poll;replaced=r.kneeReplaced;
            }
            if(!current)continue;
            if(guestChecked&&obs::enabled.load(std::memory_order_relaxed)){
                if(grant){
                    auto& w=obs::watched[copy.key.target.guestId%obs::watched.size()];
                    w.key.store(obs::Tag(grant)^obs::Tag(copy.key.target.guestId)^obs::Tag(copy.local.generation));
                    w.frame.store(frame);
                }
                obs::Note(obs::Knee,"guest grant","serial guest generation slotTag bodyTag frame phaseBits ended stun knee withdrawn replaced superseded poll room controllerTag descriptorTag flags ms",
                    {copy.key.serial,copy.key.target.guestId,copy.local.generation,obs::Tag(copy.slot),obs::Tag(copy.body),frame,
                     phase.value_or(-1.f),ended,stun,knee,withdrawn,replaced,superseded,poll,grant,
                     obs::Tag(copy.sample.controller),obs::Tag(copy.sample.descriptor),grantedWindow.flags,grantedWindow.milliseconds});
            }
            if(!copy.local.firstTick&&phase&&*phase>0&&*phase<=1&&(knee||stun==2))
                wd::Arm(copy.decision,copy.body,copy.sample.controller,now,window.milliseconds);
            probe.Publish();
            if(!copy.Receiver()&&(ended||withdrawn||replaced||!poll))wd::Close(copy.decision);
            if(phase&&*phase>0&&*phase<=1)
                wd::Note(copy.decision,wd::Evaluation,"frame phaseBits stun knee flags ms ended",now,
                    {frame,*phase,stun,knee,window.flags,window.milliseconds,ended});
            else wd::Note(copy.decision,wd::Miss,ended?"descriptor ended":phase?"phase outside (0,1]":"phase unavailable",now,
                {frame,phase.value_or(-1.f),poll});
            if(grant){
                wd::Guest(copy.decision,grant,frame,now);
                wd::Note(copy.decision,wd::Grant,"room frame",now,{grant,frame});
            }else if(copy.local.knee||withdrawn||replaced)
                wd::Note(copy.decision,wd::Withdraw,"frame ended withdrawn replaced poll",now,{frame,ended,withdrawn,replaced,poll});
        }
    }
    template<class Visitor=std::nullptr_t> std::string Json(Visitor visit=nullptr)const{
        struct Snapshot {
            decltype(rows_) rows;
        };
        auto snapshot=std::make_unique<Snapshot>();
        {
            std::lock_guard lock(mutex_);
            snapshot->rows=rows_;
        }
        if constexpr(!std::is_same_v<Visitor,std::nullptr_t>)visit(std::as_const(snapshot->rows));
        std::ostringstream out;out<<'[';bool comma=false;
        for(const auto& r:snapshot->rows)if(r.key.serial){
            if(comma)out<<',';comma=true;
            out<<"{\"hostBoot\":"<<r.key.scope.hostBoot<<",\"guestBoot\":"<<r.key.scope.guestBoot<<",\"run\":"<<r.key.scope.run
               <<",\"encounter\":"<<r.key.scope.encounter<<",\"spawner\":"<<r.key.target.spawner<<",\"occurrence\":"<<r.key.target.occurrence
               <<",\"hostId\":"<<r.key.target.hostId<<",\"guestId\":"<<r.key.target.guestId<<",\"serial\":"<<r.key.serial
               <<",\"hostSeat\":"<<r.host<<",\"hostOrigin\":"<<r.key.hostOrigin<<",\"localWoundBound\":"<<bool(r.body)<<",\"superseded\":"<<r.superseded;
            const auto add=[&](const char* name,const Witness& w){
                out<<",\""<<name<<"\":{\"candidateSymbol\":"<<w.symbol<<",\"candidateIndex\":"<<w.index<<",\"candidates\":"<<w.candidates
                   <<",\"otherEnemyFirearm\":"<<w.firearmWitness<<",\"generation\":"<<w.generation<<",\"impactZone\":"<<w.zone<<",\"onsetTick\":"<<w.onset
                   <<",\"firstEvaluatedTick\":"<<w.firstTick<<",\"firstEvaluatedFrame\":"<<w.firstFrame
                   <<",\"hasImpact\":"<<w.hasImpact<<",\"impactVictimLocal\":["<<w.impactLocal[0]<<','<<w.impactLocal[1]<<','<<w.impactLocal[2]<<']'
                   <<",\"nativeStun\":"<<w.nativeStun<<",\"firstPhase\":"<<w.firstPhase<<",\"exitTick\":"<<w.endTick<<'}';};
            add("local",r.local);add("witness",r.peer);
            out<<",\"woundLayerSearch\":\""<<r.search.Reason()<<"\",\"woundLayerFirstFrame\":"<<r.search.firstFrame
               <<",\"woundLayerFirstPhase\":"<<r.search.firstPhase<<",\"localFromLayer\":"<<r.local.fromLayer
               <<",\"witnessFromLayer\":"<<r.peer.fromLayer;
            if(r.Receiver()&&r.NativeWound()){
                out<<",\"witnessReceivedTick\":"<<r.peerAt<<",\"thrownImpact\":"<<r.SignedImpact()<<",\"ownerExitReceivedTick\":"<<r.peerEndAt
                   <<",\"layerBeganTick\":"<<r.playback.began<<",\"layerBeganFrame\":"<<r.playback.beganFrame
                   <<",\"layerExitFrame\":"<<r.playback.exitFrame<<",\"submittedPhase\":"<<r.playback.submittedPhase
                   <<",\"offeredNativeAfterPeerDraw\":"<<r.playback.offeredNative
                   <<",\"nativeStunResult\":\""<<r.playback.stunReceipt.result<<"\",\"nativeRequestTick\":"<<r.playback.stunReceipt.tick
                   <<",\"nativeRequestFlags\":"<<r.playback.stunReceipt.requested.flags<<",\"nativeRequestMs\":"<<r.playback.stunReceipt.requested.milliseconds
                   <<",\"nativeFirstActiveTick\":"<<r.playback.stunReceipt.firstActive<<",\"nativeLastActiveTick\":"<<r.playback.stunReceipt.lastActive
                   <<",\"nativeFirstClearAfterActiveTick\":"<<r.playback.stunReceipt.firstClearAfterActive<<",\"nativeLastClearTick\":"<<r.playback.stunReceipt.lastClear
                   <<",\"nativeStunRequested\":"<<r.playback.nativeRequested<<",\"hostStockProjectile\":"<<r.hostStockProjectile<<",\"ownerStunFlags\":"<<r.peer.window.flags<<",\"ownerStunRemainingMs\":"<<r.peer.window.milliseconds
                   <<",\"observerDraw\":";
                r.draw.Json(out);
            }
            if(r.local.knee||r.peer.knee){
                const auto& k=r.playback.knee;
                out<<",\"ownerKneeVerified\":true,\"kneeReplay\":\""<<(r.Receiver()?k.result:"shooter")<<"\",\"kneeLocalStun\":"<<k.sample.general
                   <<",\"kneeLocalState\":"<<k.sample.knee<<",\"kneeCheckedTick\":"<<k.checked<<",\"kneeConfirmedTick\":"<<k.confirmed
                   <<",\"kneeThroughTick\":"<<k.through;
            }
            out<<",\"presentationState\":"<<static_cast<unsigned>(r.playback.state)<<",\"observerFirstFrame\":"<<r.playback.firstFrame
               <<",\"observerFirstTick\":"<<r.playback.firstTick<<",\"observerExitTick\":"<<r.playback.exit<<",\"observerPhase\":"<<r.playback.phase;
            out<<",\"firstWoundControl\":\""<<ControlName(r.playback.firstControl.kind)<<"\",\"firstWoundMove\":"<<r.playback.firstControl.move
               <<",\"lastWoundControl\":\""<<ControlName(r.playback.lastControl.kind)<<"\",\"lastWoundMove\":"<<r.playback.lastControl.move
               <<",\"woundControlWaits\":"<<r.playback.unreadableWaits<<",\"startedOnSolo\":"<<r.playback.startedOnSolo;
            out<<",\"sameEvaluatedNativeTrack\":"<<bool(r.body&&r.peer.firstTick&&r.local.firstTick&&r.local.symbol==r.peer.symbol)<<'}';
        }
        out<<']';return out.str();
    }
};
inline Ledger ledger{&thrown_stun::guest.knees};
}
