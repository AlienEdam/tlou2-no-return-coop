#pragma once
#include "victim_roots.hpp"
#include <vector>

namespace standalone::victim_roots {
inline bool SharesNativeAction(const Action& a,const Action& b){
    return a.instance&&b.instance&&(a.instance==b.instance||(a.lineage.Valid()&&b.lineage.Valid()&&
        a.lineage.id==b.lineage.id&&a.lineage.context==b.lineage.context));
}
inline bool SeparatePhysicalAction(const Action& physical,const Action& npc,const Action& partner){
    if(!physical.instance)return true;
    if(!npc.instance||!physical.lineage.Valid()||!npc.lineage.Valid()||
       (partner.instance&&!partner.lineage.Valid()))return false;
    return !SharesNativeAction(physical,npc)&&!SharesNativeAction(physical,partner);
}
enum class PhaseArrival {Outside,Repeated,LetChain,AlreadyPlaying,Different};
inline bool PartnerAttackingRunner(const Action& action,const melee_query::Reading& enemy,const melee_query::Reading& physical,
                                  Id runner,Id partner,Id local){
    if(!runner||!partner||!local||runner==partner||runner==local||partner==local||
       !action.instance||!action.name||(!action.generation&&!action.lineage.Valid())||
       !enemy.valid||enemy.move!=action.name||enemy.attacker!=partner||enemy.defender!=runner||!physical.valid)return false;
    return !physical.move||(physical.attacker&&physical.attacker!=partner&&physical.attacker!=runner&&
                           physical.defender!=partner&&physical.defender!=runner);
}
struct GuestEnemyChain {
    Id scope{};
    Pair pair{};
    std::vector<Move> remote;
    std::vector<Action> local;
    std::size_t agreed{};
    Move hostPhase{};
    Id hostPhaseSeen{};
    std::uint32_t idleAttempt{};
    Action partnerAttackAtStrike{};
    Move skippedContact{};
    static constexpr std::size_t Window=32;
    // Only successor entries read these clocks. Index zero is the replay's base stage.
    std::array<Id,Window> remoteSeen{};
    static bool FreshInput(Id seen,Id now){return seen&&now>=seen&&now-seen<=500;}
    void Close(){scope=0;pair={};remote.clear();local.clear();agreed=0;hostPhase={};hostPhaseSeen=0;idleAttempt=0;
                 partnerAttackAtStrike={};skippedContact={};}
    static bool MappedRunnerOpening(const Pair& actors,const Move& opening){
        return opening.episode&&opening.serial>=opening.episode&&!opening.ended&&!opening.phase.index&&
            r97_melee::TimedRunnerSwing(opening)&&r97_melee::ValidVictimPhase(opening)&&
            actors.enemy.spawner==opening.spawner&&actors.enemy.occurrence==opening.ordinal&&
            actors.peer&&actors.peer==opening.hostId&&actors.enemy.id&&actors.enemy.id==opening.guestId&&
            actors.attacker.id==opening.guestId&&actors.defender.id&&actors.defender.id!=actors.attacker.id&&
            actors.attackerBody&&actors.defenderBody&&actors.attackerBody!=actors.defenderBody;
    }
    void Open(Id version,const Pair& actors,const Move& move,Action action){
        Close();
        if(!version||!move.npcAttacks||move.partnerTarget||!move.episode||move.ended||move.phase.index||
           !r97_melee::OrdinaryNpcAttack(move.name)||!action.instance||action.name!=move.name)return;
        // The engine can fill in the sequence after accepting a windup. Keep the
        // actual allocation only when its generation and the host's opening are known.
        if(!action.lineage.Valid()&&(!action.generation||!MappedRunnerOpening(actors,move)))return;
        scope=version;pair=actors;remote.push_back(move);local.push_back(action);hostPhase=move;
    }
    // Called only after the receiver verified the same runner, victim, named windup and scope twice.
    bool FollowOpening(Id version,const Pair& actors,const Move& opening,const Action& prior,const Action& live){
        if(!version||!opening.episode||opening.ended||opening.phase.index||!opening.npcAttacks||opening.partnerTarget||
           opening.witnessedPair||!RunnerStrikeFor(opening.name)||opening.name!=prior.name||live.name!=opening.name||
           !prior.instance||!live.instance||!live.lineage.Valid()||actors.enemy.spawner!=opening.spawner||
           actors.enemy.occurrence!=opening.ordinal||actors.enemy.id!=opening.guestId||actors.peer!=opening.hostId)return false;
        if(!scope){
            if(prior.lineage.Valid())return false;
            Open(version,actors,opening,live);
            return scope==version;
        }
        if(!Same(version,actors)||agreed||local.size()!=1||remote.empty()||
           !r97_melee::SameSignedMove(remote.front(),opening)||local.front()!=prior)return false;
        local.front()=live;
        return true;
    }
    bool Same(Id version,const Pair& actors){
        return scope&&scope==version&&SameParticipants(pair,actors);
    }
    bool TracksStalker(Id version,const Pair& actors){
        if(!Same(version,actors)||remote.empty())return false;
        const auto& opening=remote.front();
        return !opening.ended&&!opening.phase.index&&opening.episode&&opening.serial>=opening.episode&&
               r97_melee::StalkerStage(opening)&&actors.enemy.spawner==opening.spawner&&actors.enemy.occurrence==opening.ordinal&&
               actors.enemy.id==opening.guestId&&actors.peer==opening.hostId&&actors.attacker.id==actors.enemy.id&&
               actors.defender.id&&actors.defender.id!=actors.attacker.id&&actors.attackerBody&&actors.defenderBody&&
               actors.attackerBody!=actors.defenderBody;
    }
    // Track what the host actually sent even when the guest is still playing an earlier phase.
    // An attack can change native action instances independently on the two PCs.
    bool TrackHostPhase(Id version,const Pair& actors,const Move& move,const HostRoot& mirror,Id seen=0){
        // An accepted windup can finish before its native lineage first becomes readable.
        // Retain its signed source only when that same host actually supplies the first successor.
        const auto& opening=mirror.signedStage;
        if(!scope&&version&&mirror.scope==version&&mirror.pair==actors&&mirror.episode==move.episode&&
           !mirror.closed&&!mirror.pendingEnd.episode&&!mirror.stage&&mirror.action.instance&&
           !mirror.action.lineage.Valid()&&opening.episode&&!opening.phase.index&&!opening.ended&&
           RunnerStrikeFor(opening.name)&&opening.name==mirror.action.name&&move.phase.index==1&&!move.ended&&
           move.phase.previous==opening.name&&move.serial>opening.serial&&r97_melee::ValidVictimPhase(move)&&
           r97_melee::SameVictimEpisode(opening,move)){
            scope=version;pair=actors;remote.assign(1,opening);local.assign(1,mirror.action);hostPhase=opening;
        }
        if(!Same(version,actors)||!hostPhase.episode||move.ended||!move.npcAttacks||move.partnerTarget||
           move.witnessedPair||!r97_melee::ValidVictimPhase(move)||!r97_melee::SameVictimEpisode(hostPhase,move)||
           hostPhase.phase.index==UINT32_MAX||move.phase.index!=hostPhase.phase.index+1||
           move.phase.previous!=hostPhase.name||move.serial<=hostPhase.serial)return false;
        hostPhase=move;hostPhaseSeen=seen;return true;
    }
    bool WatchingOpening(Id version,const Pair& actors,const HostRoot& mirror)const{
        return version&&scope==version&&mirror.scope==version&&pair==actors&&mirror.pair==actors&&
               !mirror.closed&&!mirror.pendingEnd.episode&&!mirror.stage&&!agreed&&local.size()==1&&!remote.empty()&&
               MappedRunnerOpening(actors,remote.front())&&mirror.episode==remote.front().episode&&
               r97_melee::SameSignedMove(mirror.signedStage,remote.front())&&FirstRunnerStrike(hostPhase)&&
               r97_melee::SameVictimEpisode(remote.front(),hostPhase);
    }
    bool RememberPartnerAttack(Id version,const Pair& actors,const HostRoot& mirror,const Move& first,const Action& live){
        if(!WatchingOpening(version,actors,mirror)||!live.instance||!live.name||(!live.generation&&!live.lineage.Valid())||
           live.name==first.name||live.name==first.phase.previous||partnerAttackAtStrike.instance||first!=hostPhase)return false;
        partnerAttackAtStrike=live;return true;
    }
    bool AlreadySkipped(Id version,const Pair& actors,const Move& contact)const{
        return version&&scope==version&&actors==pair&&skippedContact.episode&&
               !contact.ended&&r97_melee::SameSignedMove(skippedContact,contact);
    }
    bool PassedFirstStrike(Id version,const Pair& actors,const Move& first)const{
        return version&&scope==version&&actors==pair&&skippedContact.episode&&!first.ended&&
               FirstRunnerStrike(first)&&r97_melee::SameVictimEpisode(skippedContact,first)&&
               first.name==skippedContact.phase.previous;
    }
    bool CanLeaveContact(Id version,const Pair& actors,const HostRoot& mirror,const Move& contact)const{
        return partnerAttackAtStrike.instance&&WatchingOpening(version,actors,mirror)&&contact.runnerReaction&&!contact.ended&&
               contact.phase.index==2&&contact.phase.previous==hostPhase.name&&contact.serial>hostPhase.serial&&
               r97_melee::ValidVictimPhase(contact)&&r97_melee::SameVictimEpisode(hostPhase,contact);
    }
    bool LeaveContactToPartner(Id version,const Pair& actors,const HostRoot& mirror,const Move& contact,const Action& live,Id seen){
        if(!CanLeaveContact(version,actors,mirror,contact)||live!=partnerAttackAtStrike||
           !TrackHostPhase(version,actors,contact,mirror,seen))return false;
        // This is the host's next signed phase. The guest is still playing the partner's own hit.
        skippedContact=contact;
        return true;
    }
    // The host's strike can arrive during a local allocation change. The native
    // action may become readable a frame later even when Receive could not queue it.
    const Move* PendingFirstStrike(Id version,const HostRoot& mirror,Id now,const Move* end=nullptr)const{
        if(!scope||scope!=version||mirror.scope!=version||mirror.closed||mirror.pendingEnd.episode||mirror.stage||skippedContact.episode||
           !mirror.episode||pair!=mirror.pair||agreed||local.size()!=1||remote.empty()||
           remote.front().phase.index||remote.front().episode!=mirror.episode)return nullptr;
        const auto& candidate=remote.size()>=2?remote[1]:hostPhase;
        if(remote.size()==1&&(!FirstRunnerStrike(candidate)||!hostPhaseSeen||now<hostPhaseSeen||now-hostPhaseSeen>500))return nullptr;
        if(candidate.ended||candidate.phase.index!=1||!RunnerWindupToStrike(local.front().name,candidate.name)||
           !r97_melee::SameVictimEpisode(remote.front(),candidate)||
           candidate.serial<=remote.front().serial||candidate.phase.previous!=local.front().name||
           candidate.hostId!=pair.peer||candidate.guestId!=pair.enemy.id)return nullptr;
        if(end&&(!end->ended||end->serial<=candidate.serial||!r97_melee::SameSignedMove(candidate,*end)))return nullptr;
        return &candidate;
    }
    std::optional<Move> NaturalStrikeInputs(Id version,const Pair& actors,Id name,Id now)const{
        // A saved host phase may precede the native continuation. Once the
        // local strike has begun, its original construction is over.
        if(!version||scope!=version||pair!=actors||agreed||local.size()!=1||remote.empty()||
           skippedContact.episode||!MappedRunnerOpening(actors,remote.front())||!hostPhaseSeen||
           now<hostPhaseSeen||now-hostPhaseSeen>500||hostPhase.name!=name||
           !r97_melee::RunnerFirstStrike(hostPhase)||!r97_melee::ValidRunnerInputFrames(hostPhase)||
           !r97_melee::SameVictimEpisode(remote.front(),hostPhase)||hostPhase.serial<=remote.front().serial||
           hostPhase.phase.previous!=local.front().name)return {};
        return hostPhase;
    }
    // R159: the owner sends both selection inputs with every stage. Use them only for the
    // exact next stage this guest's own native continuation constructs on the same pair,
    // after the same local predecessor. A stage already playing is never restarted.
    std::optional<Move> NaturalPhaseInputs(Id version,const Pair& actors,Id name,Id now)const{
        if(!version||scope!=version||pair!=actors||remote.empty()||local.empty()||local.size()>=Window||
           skippedContact.episode)return {};
        const auto& opening=remote.front();
        const auto stage=local.size();
        if(opening.phase.index>UINT32_MAX-stage)return {};
        const auto index=static_cast<std::uint32_t>(opening.phase.index+stage);
        const Move* candidate=stage<remote.size()?&remote[stage]:nullptr;
        if(candidate){
            if(!FreshInput(remoteSeen[stage],now))return {};
        }else if(hostPhase.episode&&hostPhase.phase.index==index){
            if(!FreshInput(hostPhaseSeen,now))return {};
            candidate=&hostPhase;
        }
        if(!candidate||candidate->ended||candidate->name!=name||candidate->phase.index!=index||
           candidate->phase.previous!=local.back().name||candidate->serial<=opening.serial||
           !r97_melee::SameVictimEpisode(opening,*candidate)||!r97_melee::UsableNpcInputFrames(*candidate))return {};
        return *candidate;
    }
    bool IdleCandidate(Id version,const Pair& actors,const Move& move,const HostRoot& mirror)const{
        if(!scope||scope!=version||pair!=actors||remote.empty()||local.empty()||!move.episode||!move.phase.index||
           move.ended||move.partnerTarget||move.witnessedPair||!move.npcAttacks||!r97_melee::SameSignedMove(hostPhase,move)||
           move.serial<hostPhase.serial||!r97_melee::TimedRunnerSwing(move)||!r97_melee::OrdinaryNpcAttack(move.name)||
           actors.enemy.spawner!=move.spawner||actors.enemy.occurrence!=move.ordinal||
           actors.enemy.id!=move.guestId||actors.peer!=move.hostId||mirror.scope!=version||mirror.episode!=move.episode||
           mirror.pair!=actors||!mirror.action.instance||mirror.requestedName!=move.phase.root||mirror.closed||
           mirror.pendingEnd.episode||move.phase.index<=mirror.stage)return false;
        // The guest may already have played this stage, including an unconfirmed branch.
        return move.phase.index>=std::uint64_t(remote.front().phase.index)+local.size();
    }
    bool ReserveIdle(Id version,const Pair& actors,const Move& move,const HostRoot& mirror){
        if(idleAttempt>=move.phase.index||!IdleCandidate(version,actors,move,mirror))return false;
        idleAttempt=move.phase.index;return true;
    }
    bool AcceptedIdle(Id version,const Pair& actors,const Move& move,HostRoot& mirror,const Action& action){
        if(!action.instance||action.name!=move.name||idleAttempt!=move.phase.index||
           !IdleCandidate(version,actors,move,mirror))return false;
        remote.assign(1,move);local.assign(1,action);agreed=0;
        UpdateMirror(version,mirror);mirror.originalSwingEnded=true;
        return true;
    }
    bool Permits(Id version,const Pair& actors,Id name,const Action& current,const Lineage& selected){
        if(!Same(version,actors)||local.empty()||local.size()>=Window||
           !Follows(selected,current.lineage))return false;
        // The observer's stock stalker can choose a different tell from the physical player's stalker.
        // Follow the locally committed tell into its own swing on this same pair.
        if(stalker_swings::ComboTell(name)||stalker_swings::ComboTell(current.name)){
            if(!TracksStalker(version,actors)||!stalker_swings::Matches(remote.front().name,
               static_cast<unsigned>(local.size()),current.name,name))return false;
        }else if(!r97_melee::OrdinaryNpcAttack(name))return false;
        if(skippedContact.episode&&!remote.front().phase.index&&name==skippedContact.phase.previous)return false;
        const auto& prior=local.back();
        if(prior.lineage.Valid()&&prior.Matches(current)){
            return !prior.generation||prior.generation==current.generation||
                local.size()!=1||!MappedRunnerOpening(actors,remote.front());
        }
        const auto& expected=remote.size()>=2?remote[1]:hostPhase;
        if(local.size()!=1||agreed||!MappedRunnerOpening(actors,remote.front())||!current.instance||
           current.name!=prior.name||RunnerStrikeFor(prior.name)!=name||
           (expected.phase.index&&(expected.phase.index!=1||expected.name!=name)))return false;
        // A different allocation can stand in only for the exact native sequence step.
        if(prior.instance!=current.instance)return prior.lineage.Valid()&&prior.lineage==current.lineage;
        return !prior.lineage.Valid()&&prior.generation&&prior.generation==current.generation;
    }
    bool ObserveContact(Id version,const Pair& actors,const Action& parent,const Action& contact,
                        Id localReaction=0,Move* recorded=nullptr){
        if(!Same(version,actors)||local.empty()||local.size()>=Window||local.back()!=parent||
           !contact.instance||!Follows(contact.lineage,parent.lineage))return false;
        if(recorded&&localReaction&&remote.front().phase.index<=UINT32_MAX-local.size()){
            Move event=remote.front();event.name=contact.name;event.runnerReaction=localReaction;
            event.contactFrames.reset();
            event.phase={r97_melee::RootName(remote.front()),parent.name,static_cast<std::uint32_t>(remote.front().phase.index+local.size())};
            if(r97_melee::ValidVictimPhase(event))*recorded=event;
        }
        local.push_back(contact);return true;
    }
    // A signed contact identifies the host's selection. While this same guest runner is
    // playing its attack on the partner, its own collision selects the displayed flinch.
    bool LeaveContactToRunner(Id version,const Pair& actors,const HostRoot& mirror,const Move& contact,
                              const Action& current,Id seen){
        if(!version||scope!=version||pair!=actors||!actors.peer||remote.empty()||local.empty()||
           !infected_archetype::Runner(actors.enemy.spawner)||actors.enemy.id!=contact.guestId||actors.peer!=contact.hostId||
           !contact.runnerReaction||contact.ended||!r97_melee::ValidVictimPhase(contact)||
           mirror.scope!=version||mirror.pair!=actors||mirror.closed||mirror.pendingEnd.episode||
           mirror.episode!=contact.episode||!r97_melee::SameVictimEpisode(remote.front(),contact)||
           contact.phase.index<=remote.front().phase.index||AlreadySkipped(version,actors,contact))return false;
        const auto index=contact.phase.index-remote.front().phase.index;
        if(index<remote.size())return r97_melee::SameSignedMove(remote[index],contact);
        const auto& previous=hostPhase;
        if(index>=Window||previous.ended||previous.phase.index==UINT32_MAX||previous.phase.index+1!=contact.phase.index||
           previous.name!=contact.phase.previous||!r97_melee::SameVictimEpisode(previous,contact)||
           !previous.serial||contact.serial<=previous.serial)return false;
        const bool missingFirst=remote.size()==1&&index==2&&FirstRunnerStrike(previous)&&!remote.front().phase.index;
        if(!missingFirst&&(index!=remote.size()||!r97_melee::SameSignedMove(remote.back(),previous)))return false;
        const bool witnessed=index<local.size()&&local[index-1].name==previous.name&&local[index].name==contact.name&&
                             Follows(local[index].lineage,local[index-1].lineage);
        if(!witnessed){
            if(!current.instance||local.size()>index||local.back()!=current)return false;
            const bool onStrike=local.size()==index&&current.name==previous.name;
            const bool onOpening=index==2&&local.size()==1&&MappedRunnerOpening(actors,remote.front())&&
                                 current.name==contact.phase.root&&RunnerStrikeFor(current.name)==previous.name;
            if(!onStrike&&!onOpening)return false;
        }
        if(missingFirst){remoteSeen[1]=hostPhaseSeen;remote.push_back(previous);}
        remoteSeen[index]=seen;remote.push_back(contact);hostPhase=contact;hostPhaseSeen=seen;
        return true;
    }
    void ConfirmContact(Id version,const Pair& actors,const Move& move,const Action& action){
        if(!Same(version,actors)||remote.empty()||!r97_melee::SameVictimEpisode(hostPhase,move))return;
        // Keep locally observed successors so a later signed combo can agree with them.
        const auto found=std::find(local.begin(),local.end(),action);
        if(found!=local.end())local.erase(local.begin(),found);
        else local.assign(1,action);
        remote.assign(1,move);agreed=0;hostPhase=move;idleAttempt=0;
    }
    bool Observe(Id version,Id episode,const Pair& actors,const Action& previous,const Lineage& selected,Action action,
                 Move* firstLocalStrike=nullptr,Move* localStalkerPhase=nullptr){
        if(!Same(version,actors)||remote.front().episode!=episode||!action.instance||selected!=action.lineage||
           !Permits(version,actors,action.name,previous,selected))return false;
        if(local.size()==1&&MappedRunnerOpening(actors,remote.front())&&RunnerStrikeFor(previous.name)==action.name){
            local.front()=previous;
            if(firstLocalStrike){
                *firstLocalStrike=remote.front();
                firstLocalStrike->contactFrames.reset();
                firstLocalStrike->phase={previous.name,previous.name,1};
                firstLocalStrike->name=action.name;
            }
        }
        if(localStalkerPhase&&TracksStalker(version,actors)){
            auto measured=remote.front();
            measured.phase={measured.name,previous.name,static_cast<std::uint32_t>(local.size())};
            measured.name=action.name;
            if(r97_melee::StalkerStage(measured))*localStalkerPhase=measured;
        }
        local.push_back(action);return true;
    }
    PhaseArrival Receive(Id version,const Pair& actors,const Move& m,const std::optional<Action>& running,Id seen=0){
        if(!Same(version,actors)||m.ended||!m.phase.index||!r97_melee::ValidVictimPhase(m)||!m.npcAttacks||
           m.partnerTarget||m.witnessedPair||!r97_melee::SameVictimEpisode(remote.front(),m))return PhaseArrival::Outside;
        if(m.phase.index<=remote.front().phase.index)return PhaseArrival::Repeated;
        const auto stage=m.phase.index-remote.front().phase.index;
        if(stage<remote.size())return PhaseArrival::Repeated;
        if(stage!=remote.size()||stage>=Window||m.phase.previous!=remote.back().name||
           (!r97_melee::OrdinaryNpcAttack(m.name)&&!(TracksStalker(version,actors)&&r97_melee::StalkerStage(m))))return PhaseArrival::Outside;
        if(stage>=local.size()&&(!running||!local.back().Matches(*running)))return PhaseArrival::Outside;
        remote.push_back(m);remoteSeen[stage]=seen;
        if(stage>=local.size())return PhaseArrival::LetChain;
        return local[stage].name==m.name?PhaseArrival::AlreadyPlaying:PhaseArrival::Different;
    }
    template<class Matched> void Confirm(Matched matched){
        while(agreed+1<local.size()&&agreed+1<remote.size()&&local[agreed+1].name==remote[agreed+1].name){
            ++agreed;matched(remote[agreed],local[agreed]);
        }
    }
    template<class Matched>
    bool AgreeWithPlayingSwing(Id version,const Pair& actors,const Move& move,const Action& prior,const Action& running,Matched matched){
        if(!version||version!=scope||actors!=pair||agreed||local.size()!=1||remote.empty()||remote.front().phase.index||
           !move.npcAttacks||move.partnerTarget||move.witnessedPair||move.ended||move.phase.index!=1||
           !r97_melee::ValidVictimPhase(move)||!r97_melee::SameVictimEpisode(remote.front(),move)||
           move.phase.previous!=prior.name||move.phase.root!=remote.front().name||move.name!=running.name||
           !local.front().Matches(prior)||!NextRunnerStrike(prior,running))return false;
        if(remote.size()>=2&&!r97_melee::SameSignedMove(remote[1],move))return false;
        if(remote.size()==1){
            remoteSeen[1]=r97_melee::SameSignedMove(hostPhase,move)?hostPhaseSeen:0;
            remote.push_back(move);
        }
        local.push_back(running);
        Confirm(matched);
        return true;
    }
    void UpdateMirror(Id version,HostRoot& mirror){
        if(!scope||scope!=version||mirror.scope!=version||mirror.episode!=remote.front().episode||mirror.closed||
           !SameParticipants(mirror.pair,pair)||remote[agreed].phase.index<=mirror.stage)return;
        mirror.verifiedStage=SoloEdge::Read(remote[agreed]);
        mirror.action=local[agreed];mirror.stage=remote[agreed].phase.index;
        mirror.stagePrevious=remote[agreed].phase.previous;mirror.attemptStage=mirror.stage;
        mirror.attemptSerial=remote[agreed].serial;mirror.retryable=false;
        if(r97_melee::TimedRunnerSwing(remote[agreed]))mirror.signedStage=remote[agreed];
    }
    Action TakeEnd(Id version,const Pair& actors,const Move& end,const HostRoot& mirror){
        if(!end.ended||!end.npcAttacks||end.partnerTarget||end.witnessedPair||!r97_melee::ValidVictimPhase(end)||
           !Same(version,actors)||!r97_melee::SameVictimEpisode(remote.front(),end)||
           mirror.scope!=version||mirror.episode!=end.episode||mirror.closed||end.phase.index<mirror.stage)return {};
        if(end.phase.index==mirror.stage&&(end.name!=mirror.action.name||end.phase.previous!=mirror.stagePrevious))return {};
        // Every entry in local came from a successful native continuation on these two actors.
        // A signed END can arrive while this PC is ahead of the last phase both sides confirmed.
        Action later{};
        if(mirror.stage==remote[agreed].phase.index&&agreed+1<local.size()&&local[agreed].Matches(mirror.action))later=local.back();
        Close();
        return later;
    }
};
}
