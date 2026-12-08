#pragma once
#include "victim_roots.hpp"
#include "lethal_stage_timing.hpp"
#include "lib/run-join/encounter-join/guest_death_notices.hpp"

namespace standalone::infected_finisher_order {
using r97_melee::Move;
using r97_melee::Id;
struct KnifeFinish { Id intro, final; };
constexpr KnifeFinish Recorded[] = {
    {nr_runner::Sid("switchblade-chest-finisher"), nr_runner::Sid("switchblade-chest-finisher-sync")},
    {nr_runner::Sid("switchblade-left-neck-slice-finisher"), nr_runner::Sid("switchblade-left-neck-slice-finisher-sync")}
};
inline Id ExpectedFinal(const Move& m) {
    if (!m.episode || !m.serial || !r97_melee::ValidPlayerMelee(m)) return 0;
    // The Jackson runner entered this paired finish directly, one update before death.
    if (m.name == r97_melee::BackHeadStabFinisher) return m.name;
    // The owner can first identify a stock paired finishing action at the lethal debit.
    if (!m.phase.index && guest_combat::TerminalMove(m.name)) return m.name;
    for (const auto& pair : Recorded) {
        if ((!m.ended && m.name == pair.intro) ||
            (m.phase.index && m.name == pair.final && m.phase.previous == pair.intro)) return pair.final;
    }
    return 0;
}
inline bool LiveReceiver(const Move& m, const nr_enemy::View& v, bool host) {
    return v.key && v.paired && v.alive && !v.killed && !v.friendly && v.peerId &&
           (v.peerAlive != v.peerKilled) && v.key.spawner == m.spawner && v.key.occurrence == m.ordinal &&
           v.key.id == (host ? m.hostId : m.guestId) && v.peerId == (host ? m.guestId : m.hostId);
}
// Both independent death writers consult the same reservation. Only a previously
// identified, living infected can be reserved. Original game damage stays authoritative.
class Order {
    mutable std::mutex lock_;
    Id scope_{}, lastSerial_{}, arrived_{}, final_{}, started_{};
    bool ended_{}, declined_{};
    Id playbackBegan_{}, lastOwnerSample_{};
    bool playbackClosed_{};
    void ContinuePlayback(Id at){
        if(!playbackBegan_||playbackClosed_)return;
        if(at<lastOwnerSample_||at-lastOwnerSample_>500||at-playbackBegan_>=4000)playbackClosed_=true;
        else lastOwnerSample_=at;
    }
    nr_enemy::Key key_{};
    guest_combat::Actor victim_{};
    Id peer_{};
    Move stage_{};
    struct LethalDebit {
        Id scope{},serial{},at{},peer{};
        nr_enemy::Key key{};
        guest_combat::Actor victim{};
    };
    std::array<LethalDebit,128> debits_{};
    Id latestDebitAt_{};
    bool SignedTarget(Id scope,const nr_enemy::Key& key,Id peer,const guest_combat::Actor& victim)const{
        return scope==scope_&&key==key_&&peer==peer_&&victim==victim_;
    }
    bool Open(Id scope, Id now) const {
        // The two recorded intro-to-final gaps were 468 and 469 ms. This also
        // leaves time for a lost update, within the three-second damage receipt.
        if (scope != scope_ || !arrived_ || now < arrived_ || now-arrived_ >= 750 || declined_) return false;
        return !started_ || !ended_ || now < started_ || now-started_ < 200;
    }
public:
    void Receive(Id scope, Id at, const Move& m, const nr_enemy::View& v, bool host, const guest_combat::Actor& victim,
                 r97_melee::StageOrder first={}) {
        const auto final = ExpectedFinal(m);
        if (!scope || !at || !final || !LiveReceiver(m,v,host) || !victim.id || victim.id != v.key.id ||
            !victim.handle.slot || !victim.handle.generation) return;
        std::lock_guard guard(lock_);
        if (scope < scope_ || (scope == scope_ && m.serial <= lastSerial_)) return;
        const bool same = scope == scope_ && key_ == v.key && peer_ == v.peerId && victim_ == victim &&
                          r97_melee::SameVictimEpisode(stage_,m) && final_ == final;
        if (m.ended) {
            if (same && stage_.name == final && stage_.phase == m.phase) { ended_ = playbackClosed_ = true; lastSerial_ = m.serial; }
            return;
        }
        const auto& entry=first.serial?first.phase:m.phase;
        if(first.serial){
            // A compacted entry represents consecutive authenticated samples on
            // one edge. The reservation may already have seen a waiting sample.
            if(!host||!m.performers||first.serial>=m.serial||entry.index>m.phase.index||
               entry.root!=m.phase.root||entry.previous!=m.phase.previous||
               (entry.index!=m.phase.index&&(!entry.index||entry.previous!=m.name)))return;
            if(same&&stage_.serial>=first.serial&&stage_.phase.index>=entry.index&&stage_.phase.index<=m.phase.index&&
               stage_.phase.root==entry.root&&stage_.phase.previous==entry.previous&&r97_melee::SameBoundAction(stage_,m)){
                if(!ended_){ContinuePlayback(at);stage_=m;lastSerial_=m.serial;}
                return;
            }
        }
        if (same && stage_.phase.index >= entry.index) return;
        if (same && (entry.index != stage_.phase.index+1 || entry.previous != stage_.name)) return;
        if (!same && scope == scope_ && m.episode <= stage_.episode) return;
        if(same&&m.name==final&&r97_melee::SameBoundAction(stage_,m))ContinuePlayback(at);
        else {playbackBegan_=lastOwnerSample_=0;playbackClosed_=false;}
        scope_ = scope; key_ = v.key; peer_ = v.peerId; victim_ = victim;
        final_ = final; stage_ = m; lastSerial_ = m.serial; arrived_ = at;
        started_ = 0; ended_ = declined_ = false;
    }
    // A lethal health event and the move use independent reliable streams. Give
    // the authenticated stage its original receive window when the health event wins.
    void ReserveDebit(Id scope,Id now,const nr_enemy::View& row,const guest_combat::Actor& victim,const hits::Event& hit,float hp){
        if(!scope||!now||!hit.serial||!hit.health.Valid()||hit.health.after!=0.f||hp<=0.f||hit.amount<hp||
           (hit.cause!=hits::Cause::MeasuredMelee&&hit.cause!=hits::Cause::SwitchbladeFinishHealth)||
           !row.paired||!row.alive||row.friendly||row.slot>=debits_.size()||
           !victim.handle.slot||!victim.handle.generation||victim.id!=row.key.id||
           hit.scope.run!=row.key.run||hit.scope.encounter!=row.key.encounter||
           hit.target.spawner!=row.key.spawner||hit.target.occurrence!=row.key.occurrence||
           hit.target.hostId!=row.key.id||hit.target.guestId!=row.peerId)return;
        std::lock_guard guard(lock_);
        auto& d=debits_[row.slot];
        if(d.scope==scope&&d.serial==hit.serial)return;
        d={scope,hit.serial,now,row.peerId,row.key,victim};latestDebitAt_=now;
    }
private:
    bool HoldsLocked(Id scope, Id now, const nr_enemy::Key& key, Id peer, const guest_combat::Actor& victim) const {
        const bool same=SignedTarget(scope,key,peer,victim);
        if(same&&Open(scope,now))return true;
        if(!latestDebitAt_||now<latestDebitAt_||now-latestDebitAt_>500)return false;
        for(const auto& d:debits_){
            if(d.scope==scope&&d.at&&now>=d.at&&now-d.at<=500&&d.key==key&&d.peer==peer&&d.victim==victim){
                // A matching signed start or refusal ends the reorder wait. An old
                // episode on the same target does not discard the new reservation.
                return !(same&&arrived_&&arrived_>=d.at);
            }
        }
        return false;
    }
public:
    bool Holds(Id scope, Id now, const nr_enemy::Key& key, Id peer, const guest_combat::Actor& victim) const {
        std::lock_guard guard(lock_);
        return HoldsLocked(scope,now,key,peer,victim);
    }
    std::optional<bool> PendingForNotice(Id scope,Id now,const nr_enemy::Key& key,unsigned slot,Id peer,std::uint32_t generation)const{
        if(!scope||!key||!peer||!generation||slot>=debits_.size())return {};
        std::lock_guard guard(lock_);
        if(scope==scope_&&key==key_&&peer==peer_&&victim_.handle.generation==generation)
            return HoldsLocked(scope,now,key,peer,victim_);
        const auto& debit=debits_[slot];
        return debit.scope==scope&&debit.key==key&&debit.peer==peer&&debit.victim.handle.generation==generation&&
               HoldsLocked(scope,now,key,peer,debit.victim);
    }
    // The owner's authenticated role allocation can continue past the local
    // controller's release. This fence applies only to the independent mirror debit.
    bool PlayingDeath(Id scope,Id now,const nr_enemy::Key& key,Id peer,const guest_combat::Actor& victim)const{
        std::lock_guard guard(lock_);
        return SignedTarget(scope,key,peer,victim)&&playbackBegan_&&!playbackClosed_&&
               now>=lastOwnerSample_&&now-lastOwnerSample_<=500&&now-playbackBegan_<4000;
    }
    bool HoldsMeasured(Id scope, Id now, const nr_enemy::View& row, const guest_combat::Actor& victim,
                       const hits::Event& hit, float currentHp) const {
        return (hit.cause == hits::Cause::MeasuredMelee || hit.cause == hits::Cause::SwitchbladeFinishHealth) &&
               hit.health.after == 0.f && currentHp > 0.f &&
               hit.amount >= currentHp && hit.scope.run == row.key.run && hit.scope.encounter == row.key.encounter &&
               hit.target.spawner == row.key.spawner && hit.target.occurrence == row.key.occurrence &&
               hit.target.hostId == row.key.id && hit.target.guestId == row.peerId &&
               Holds(scope,now,row.key,row.peerId,victim);
    }
    template<class Ready>
    bool AllowsHealthWrite(Id scope, Id now, const nr_enemy::View& row, const guest_combat::Actor& victim,
                           const hits::Event& hit, float hp, Ready localActionReady) const {
        if(HoldsMeasured(scope,now,row,victim,hit,hp))return false;
        // For a confirmed switchblade marker only the independent death order
        // needs the physical player's paired move to finish.
        return hit.cause==hits::Cause::SwitchbladeFinishHealth||!hits::Measured(hit.cause)||
               hit.amount<hp||localActionReady();
    }
    bool AwaitingSuccessor(Id scope, Id now, const Move& m, const nr_enemy::View& v, bool host, const guest_combat::Actor& victim) const {
        if (!v.peerKilled || v.peerAlive || m.ended || !r97_melee::ValidPlayerMelee(m) || !LiveReceiver(m,v,host)) return false;
        std::lock_guard guard(lock_);
        return Open(scope,now) && !started_ && m.name != final_ && m.phase.index <= stage_.phase.index &&
               key_ == v.key && victim_ == victim && peer_ == v.peerId && r97_melee::SameVictimEpisode(stage_,m);
    }
    bool AllowsFinal(Id scope, Id now, const Move& m, const nr_enemy::View& v, bool host, const guest_combat::Actor& victim) const {
        if (m.ended || !LiveReceiver(m,v,host)) return false;
        std::lock_guard guard(lock_);
        return Open(scope,now) && m == stage_ && m.name == final_ && key_ == v.key && victim_ == victim && peer_ == v.peerId;
    }
    void Decided(Id scope, Id now, const Move& m, bool played) {
        std::lock_guard guard(lock_);
        if (scope_ != scope || !now || m != stage_ || m.name != final_ || declined_ || started_) return;
        if (played){
            started_=now;
            if(!ended_&&!playbackBegan_&&!playbackClosed_&&m.performers&&now>=arrived_&&now-arrived_<=500){
                playbackBegan_=arrived_;
                lastOwnerSample_=arrived_;
            }
        }else declined_=playbackClosed_=true;
    }
};
inline Order observer;
inline encounter_join::GuestNoticeVisual NoticeVisual(r97_melee::Messages& incoming,const Order& order,
        Id scope,Id now,const nr_enemy::Key& key,unsigned slot,Id peer,std::uint32_t generation){
    const auto queued=incoming.QueuedHostFinisher(scope,now,key,peer,[](const Move& m){return ExpectedFinal(m)!=0;});
    return {order.PendingForNotice(scope,now,key,slot,peer,generation),queued};
}
}
