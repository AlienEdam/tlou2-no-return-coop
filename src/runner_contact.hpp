#pragma once
#include "victim_roots.hpp"

namespace standalone::victim_roots {
struct RunnerContact {
    Id scope{},at{};
    Pair pair{};
    Action parent{},reaction{},follow{};
    bool ambiguous{};
    Action replacement{};
    Id reactionAt{},followAt{};

    bool SameParent(const Action& strike)const{
        if(!parent.instance||!strike.instance)return false;
        if(parent==strike||(replacement.instance&&replacement==strike))return true;
        // A native strike can continue on a second allocation before either sibling
        // commits. A reused address or an unverified sequence cannot join two hits.
        return !replacement.instance&&parent.instance!=strike.instance&&
               parent.generation&&strike.generation&&parent.name==strike.name&&
               runner_swing::FollowThroughFor(parent.name)&&parent.lineage.Valid()&&parent.lineage==strike.lineage;
    }
    bool Matches(Id version,const Pair& actors,const Action& strike)const{
        return version&&scope==version&&!ambiguous&&pair==actors&&SameParent(strike);
    }
    bool Complete()const{
        return !ambiguous&&reaction.instance&&follow.instance&&
               runner_swing::SupportedContact(parent.name,follow.name,reaction.name);
    }
    bool Observe(Id version,const Pair& actors,const Action& strike,const Lineage& selected,
                 const Action& committed,Id now,const char** reason=nullptr){
        const auto missing=[&](const char* why){if(reason)*reason=why;return false;};
        const auto part=runner_swing::Part(committed.name);
        if(!version||!now||!infected_archetype::Runner(actors.enemy.spawner)||!actors.peer||
           !strike.instance||!committed.instance||part==runner_swing::ContactPart::Other||
           !Follows(selected,strike.lineage)||committed.lineage!=selected)return missing("selected contact child or strike lineage did not match");
        const auto expectedFollow=runner_swing::FollowThroughFor(strike.name);
        if(!expectedFollow||(part==runner_swing::ContactPart::FollowThrough&&committed.name!=expectedFollow))
            return missing("selected follow-through did not belong to strike");
        if(scope!=version||pair!=actors||!SameParent(strike)||now<at||now-at>125)
            *this={version,now,actors,strike};
        else if(parent!=strike)
            replacement=strike;
        auto& child=part==runner_swing::ContactPart::Reaction?reaction:follow;
        if(child.instance){
            if(child!=committed)ambiguous=true;
            return missing(ambiguous?"conflicting native contact child":"duplicate native contact child");
        }
        child=committed;
        (part==runner_swing::ContactPart::Reaction?reactionAt:followAt)=now;
        if(Complete())return true;
        return missing(!reaction.instance?"victim reaction missing":!follow.instance?"runner follow-through missing":
                       ambiguous?"conflicting native contact child":"unsupported contact action pair");
    }
    const char* AdvanceRefusal(Id version,const Pair& actors,const Move& prior,const Action& strike,Move& next)const{
        if(!version||scope!=version||pair!=actors)return "contact witness has no matching bound participants";
        if(parent!=strike&&!SameStrikeStep(prior,strike,parent))return "contact parent differs from bound strike";
        if(!Complete())return !reaction.instance?"victim reaction missing":!follow.instance?"runner follow-through missing":
                              ambiguous?"conflicting native contact child":"unsupported contact action pair";
        if(!prior.episode||prior.ended||!prior.phase.index)return "no active signed strike phase";
        if(!r97_melee::ValidVictimPhase(prior)||!r97_melee::TimedRunnerSwing(prior)||prior.name!=parent.name||
           prior.phase.index==UINT32_MAX||prior.spawner!=actors.enemy.spawner||prior.ordinal!=actors.enemy.occurrence||
           !((prior.hostId==actors.enemy.id&&prior.guestId==actors.peer)||(prior.guestId==actors.enemy.id&&prior.hostId==actors.peer)))
            return "signed strike identity or phase did not match contact";
        next=prior;next.phase={r97_melee::RootName(prior),prior.name,prior.phase.index+1};
        next.name=follow.name;next.runnerReaction=reaction.name;
        next.contactFrames.reset();
        return r97_melee::ValidVictimPhase(next)?nullptr:"signed runner contact phase was invalid";
    }
    bool Advance(Id version,const Pair& actors,const Move& prior,const Action& strike,Move& next)const{
        return !AdvanceRefusal(version,actors,prior,strike,next);
    }
    bool Confirms(Id version,const Pair& actors,const Move& contact,const Action& strike,Id now)const{
        return Matches(version,actors,strike)&&Complete()&&now>=at&&now-at<=800&&
               r97_melee::ValidVictimPhase(contact)&&!contact.ended&&contact.phase.previous==parent.name&&
               contact.name==follow.name&&contact.runnerReaction==reaction.name;
    }
};

inline const char* ContactParentRefusal(const HostRoot& mirror,Id version,const Pair& pair,const Move& contact){
    const auto& prior=mirror.signedStage;
    if(!version||mirror.scope!=version)return "accepted strike belongs to another encounter scope";
    if(mirror.pair.enemy!=pair.enemy||mirror.pair.peer!=pair.peer)return "accepted strike has a different mapped runner";
    if(mirror.pair.attacker!=pair.attacker||mirror.pair.attackerBody!=pair.attackerBody)return "accepted strike runner binding changed";
    if(mirror.pair.defender!=pair.defender||mirror.pair.defenderBody!=pair.defenderBody)return "accepted strike victim binding changed";
    if(mirror.episode!=contact.episode)return "accepted strike belongs to another episode";
    if(mirror.closed||mirror.pendingEnd.episode)return "accepted strike is closed or has a pending end";
    if(contact.ended||!contact.runnerReaction||!r97_melee::ValidVictimPhase(contact))return "signed message is not a valid runner contact";
    if(prior.ended||!r97_melee::SameVictimEpisode(prior,contact))return "stored signed parent belongs to another episode or has ended";
    if(prior.name!=contact.phase.previous||mirror.stage!=prior.phase.index)return "stored strike name or stage differs from signed predecessor";
    if(!mirror.action.instance||mirror.action.name!=prior.name)return "accepted native strike allocation or move is missing";
    if(prior.serial>=contact.serial||prior.phase.index==UINT32_MAX||contact.phase.index!=prior.phase.index+1)
        return "signed contact does not immediately follow the accepted strike";
    return nullptr;
}
inline bool SameContactParent(const HostRoot& mirror,Id version,const Pair& pair,const Move& contact){
    return ContactParentRefusal(mirror,version,pair,contact)==nullptr;
}

inline void CommitRunnerContact(HostRoot& mirror,const Move& contact,const Action& accepted){
    mirror.verifiedStage=SoloEdge::Read(contact);
    mirror.action=accepted;mirror.signedStage=contact;mirror.stage=mirror.attemptStage=contact.phase.index;
    mirror.stagePrevious=contact.phase.previous;mirror.attemptSerial=contact.serial;mirror.retryable=false;
}
struct ContactStart {Action accepted{};bool entered{},idle{};const char* waiting{};};
inline bool CanStartRunnerContact(const Action& current,const Action& strike,bool host,bool directStarted){
    return !current.instance||((host||directStarted)&&current==strike);
}
struct ContactPlayback {
    Id scope{};Pair pair{};Move move{};Action strike{},reaction{},follow{};
    bool busy{},reactionAttempted{},followAttempted{},reactionCopied{},followCopied{},idleFollow{};
    const char* reactionWait{};
    const char* followWait{};
    bool Owns(Id version,const Pair& actors,const Move& contact)const{
        return scope==version&&pair==actors&&r97_melee::SameSignedMove(move,contact);
    }
    // A native leaf can arrive before its source record. Only an authenticated pair of
    // sibling names on the exact accepted strike can advance the ordinary attack.
    template<class Start>
    bool Step(Id version,const Pair& actors,const Move& contact,HostRoot& mirror,
              const RunnerContact& observed,Id now,Start start,const char** waiting=nullptr){
        const auto wait=[&](const char* why){if(waiting)*waiting=why;return false;};
        if(busy||!SameContactParent(mirror,version,actors,contact))return wait("accepted strike or active contact changed");
        if(scope==version&&pair==actors&&r97_melee::SameVictimEpisode(move,contact)&&
           move.phase.index==contact.phase.index&&!r97_melee::SameSignedMove(move,contact))return wait("a different signed contact already owns this phase");
        if(!Owns(version,actors,contact))*this={version,actors,contact,mirror.action};
        if(strike!=mirror.action){
            if((strike!=observed.parent&&mirror.action!=observed.parent)||
               !observed.Matches(version,actors,strike)||!observed.Confirms(version,actors,contact,mirror.action,now))return wait("replacement strike lacks exact native contact evidence");
            strike=mirror.action;
        }
        if(observed.Matches(version,actors,strike)&&now>=observed.at&&now-observed.at<=800){
            if(!reaction.instance&&observed.reaction.instance&&observed.reaction.name==contact.runnerReaction)
                reaction=observed.reaction;
            if(!follow.instance&&observed.follow.instance&&observed.follow.name==contact.name)
                follow=observed.follow;
        }
        const char* waitingFor=nullptr;
        const auto play=[&](Id name,Action& leaf,bool& attempted,bool& copied,const char*& leafWait){
            if(leaf.instance)return;
            if(attempted){waitingFor=leafWait?leafWait:"stock attempt awaits matching native readback";return;}
            busy=true;
            const ContactStart result=start(name,strike,reaction);
            waitingFor=result.waiting;
            busy=false;
            if(!Owns(version,actors,contact)||!SameContactParent(mirror,version,actors,contact))return;
            attempted=result.entered;
            if(attempted)leafWait=result.waiting;
            if(result.accepted.instance&&result.accepted.name==name&&(result.idle||Follows(result.accepted.lineage,strike.lineage))){
                leaf=result.accepted;copied=true;
                if(name==contact.name)idleFollow=result.idle;
            }
        };
        const bool hadReaction=reaction.instance!=0;
        play(contact.runnerReaction,reaction,reactionAttempted,reactionCopied,reactionWait);
        if(!reaction.instance||!SameContactParent(mirror,version,actors,contact))
            return wait(waitingFor?waitingFor:"victim reaction or accepted strike could not be confirmed");
        // Give the game its own update after starting a flinch. The runner can finish
        // the strike, or select its follow-through naturally, before the next callback.
        if(!hadReaction&&!follow.instance)return wait("victim reaction confirmed, waiting one update for runner follow-through");
        play(contact.name,follow,followAttempted,followCopied,followWait);
        if(!follow.instance||!SameContactParent(mirror,version,actors,contact))
            return wait(waitingFor?waitingFor:"runner follow-through or accepted strike could not be confirmed");
        CommitRunnerContact(mirror,contact,follow);
        if(idleFollow)mirror.originalSwingEnded=true;
        return true;
    }
};
struct CopiedContact {
    Id scope{};Pair pair{};Action parent{},reaction{},follow{};
    bool OwnsDamage(Id version,const Pair& actors,const Action& npc,const Action& partner)const{
        if(!scope||scope!=version||pair!=actors)return false;
        return (follow.instance&&npc==follow)||(reaction.instance&&partner==reaction&&
            (npc==parent||npc==reaction||(follow.instance&&npc==follow)));
    }
};
struct ContactQueue {
    struct Item {Move move;Id seen;bool firstContact;const char* waiting{};bool observedWait{};};
    struct Lane {std::deque<Item> items;bool busy{};Move lastReceivedContact{};};
    struct IgnoreTrace {void operator()(const Move&,const char*,const char*)const{}};
    std::array<Lane,Slots> lanes{};
    Id scope{};std::size_t occupied{};
    bool Current(unsigned slot,Id version,const Move& contact,Id now)const{
        if(scope!=version||slot>=lanes.size()||lanes[slot].items.empty())return false;
        const auto& head=lanes[slot].items.front();
        return head.move.serial==contact.serial&&r97_melee::SameSignedMove(head.move,contact)&&
               now>=head.seen&&now-head.seen<=800;
    }
    void Select(Id version){
        if(scope==version)return;
        for(auto& lane:lanes){lane.items.clear();lane.lastReceivedContact={};}
        occupied=0;scope=version;
    }
    template<class Normal,class Trace=IgnoreTrace>
    void Receive(unsigned slot,const Move& move,Id seen,Normal normal,Trace trace={}){
        auto& lane=lanes[slot];
        auto& items=lane.items;
        if(!items.empty()&&!r97_melee::SameVictimEpisode(items.front().move,move)){
            if(move.serial<=items.front().move.serial)return;
            for(const auto& item:items)
                if(item.firstContact)trace(item.move,"runner-contact-superseded",item.waiting);
            items.clear();--occupied;
        }
        if(items.empty()&&(!move.runnerReaction||move.ended)){normal(move,seen);return;}
        if(!items.empty()&&items.back().move.ended==move.ended&&r97_melee::SameSignedMove(items.back().move,move))return;
        if(items.size()>=32)return;
        if(items.empty())++occupied;
        const bool firstContact=move.runnerReaction&&!move.ended&&!r97_melee::SameSignedMove(lane.lastReceivedContact,move);
        items.push_back({move,seen,firstContact});
        if(firstContact){
            lane.lastReceivedContact=move;
            trace(move,"runner-contact-received",nullptr);
        }
    }
    template<class Try,class Normal,class Expire,class Trace=IgnoreTrace>
    void Drain(Id version,Id now,Try attempt,Normal normal,Expire expired,Trace trace={}){
        if(!occupied||scope!=version)return;
        for(unsigned slot=0;slot<lanes.size()&&occupied;++slot){
            auto& lane=lanes[slot];
            if(lane.busy||lane.items.empty())continue;
            lane.busy=true;
            while(scope==version&&!lane.items.empty()){
                const auto item=lane.items.front();const auto& move=item.move;
                if(move.runnerReaction&&!move.ended){
                    if(now<item.seen||now-item.seen>800)expired(move,item.waiting);
                    else{
                        const char* waiting=nullptr;
                        if(!attempt(slot,move,waiting)){
                            if(scope==version&&!lane.items.empty()&&lane.items.front().move.serial==move.serial){
                                auto& head=lane.items.front();
                                head.waiting=waiting;
                                if(head.firstContact&&waiting&&!head.observedWait){
                                    head.observedWait=true;
                                    trace(move,"runner-contact-first-wait",waiting);
                                }
                            }
                            break;
                        }
                    }
                }else normal(move,item.seen);
                if(scope!=version||lane.items.empty()||lane.items.front().move.serial!=move.serial)break;
                lane.items.pop_front();if(lane.items.empty())--occupied;
            }
            lane.busy=false;
        }
    }
};
}
