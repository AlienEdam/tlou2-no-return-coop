#pragma once
#include "victim_roots.hpp"
#include "signed_stage_history.hpp"
#include <atomic>
#include <cmath>

namespace standalone::player_dodge {
namespace melee=r97_melee;
// r222 (GOAL 73): [NoReturnStandalone] BystanderSignedOrder=0 restores r207-r221 for an A/B test.
inline std::atomic<bool> bystanderSignedOrder{true};
inline std::atomic<std::uint64_t> bystanderOrderAdvances{},bystanderReceipts{};
using victim_roots::Action;
using victim_roots::Pair;
using melee::Id;
using melee::Move;

inline bool FirstKnifeSwing(Id name){
    return name==nr_runner::Sid("switchblade-light-attack-1")||name==nr_runner::Sid("switchblade-light-attack-1-far");
}

// Local instance and chain identity stay on the machine where stock created the action.
inline bool InChain(const Action& root,const Action& live){
    return root.Matches(live)||(root.instance&&live.instance&&root.lineage.Valid()&&live.lineage.Valid()&&
        root.lineage.id==live.lineage.id&&root.lineage.context==live.lineage.context&&root.lineage.step<=live.lineage.step);
}
inline bool ReusedAllocation(const Action& observed,const Action& live){
    return observed.instance&&observed.instance==live.instance&&observed.name==live.name&&
           observed.generation&&observed.generation!=live.generation;
}
inline bool SameContactAction(const Action& observed,const Action& live,bool exact){
    return !ReusedAllocation(observed,live)&&(exact?observed.Matches(live):InChain(observed,live));
}
inline bool Next(const Move& prior,Id name,Move& out){
    if(!prior.episode||prior.ended||prior.phase.index>=2)return false;
    auto m=prior;m.phase={melee::PlayerDodgeRoot,prior.name,prior.phase.index+1};m.name=name;
    if(!melee::ValidPlayerDodge(m))return false;
    out=m;return true;
}
inline bool NextPlayerMelee(const Move& prior,const Action& root,const Action& previous,const Action& chosen,
                            const victim_roots::Lineage& selected,Move& next,std::optional<melee::NativePair> performers={}){
    if(!prior.episode||prior.ended||!prior.witnessedPair||prior.phase.index==UINT32_MAX||!chosen.instance||
       !selected.Valid()||selected!=chosen.lineage||!InChain(root,chosen)||!root.lineage.Valid()||
       chosen.lineage.step<=root.lineage.step||previous.Matches(chosen))return false;
    auto phase=prior;phase.phase={melee::RootName(prior),prior.name,prior.phase.index+1};phase.name=chosen.name;phase.precedingSwing=0;phase.performers=performers;
    if(!melee::ValidPlayerMelee(phase))return false;
    next=phase;return true;
}
// An unplayable observer stage may yield only to its authenticated, immediate successor.
inline bool MayYieldToSuccessor(const Move& m,const Move& successor){
    return !m.ended&&!successor.ended&&m.serial&&successor.serial>m.serial&&
           melee::ValidPlayerMelee(m)&&melee::ValidPlayerMelee(successor)&&melee::SameVictimEpisode(m,successor)&&
           m.phase.index<UINT32_MAX&&successor.phase.index==m.phase.index+1&&successor.phase.previous==m.name;
}
inline bool MayTransition(const Action& last,const Action& current){
    return InChain(last,current)&&(last.Matches(current)||melee::DodgeDirection(current.name));
}
inline bool HasPlayed(Id localStart,Id now,std::uint32_t ownerMs){
    if(!localStart||now<localStart)return false;
    const auto elapsed=now-localStart;
    return elapsed>=200&&(elapsed>=ownerMs||ownerMs-elapsed<=30);
}
enum class Occupancy {Ready,OtherFight,Unknown,AwaitRelease};
inline Occupancy WhoIsFighting(Id physical,Id player,Id enemy,const melee_query::Reading& first,const melee_query::Reading& second){
    if(!physical||!player||!enemy||physical==player||physical==enemy||player==enemy)return Occupancy::Unknown;
    bool incomplete=false;
    for(const auto& r:{first,second}){
        if(!r.valid){incomplete=true;continue;}
        if(!r.move)continue;
        if((r.attacker&&r.attacker!=player&&r.attacker!=enemy)||(r.defender&&r.defender!=player&&r.defender!=enemy))
            return Occupancy::OtherFight;
        if(!r.attacker&&!r.defender)incomplete=true;
    }
    return incomplete?Occupancy::Unknown:Occupancy::Ready;
}
inline Occupancy PlayerFight(Id physical,Id partner,Id enemy,const melee_query::Reading& first,
                             const melee_query::Reading& second,const melee_query::Reading& local){
    const auto occupied=WhoIsFighting(physical,partner,enemy,first,second);
    if(occupied!=Occupancy::Ready)return occupied;
    if(!local.valid||(local.move&&!local.attacker&&!local.defender))return Occupancy::Unknown;
    if(melee_query::Pairs(local,physical,enemy)||melee_query::Pairs(local,physical,partner))return Occupancy::OtherFight;
    return Occupancy::Ready;
}
inline Occupancy FightStatus(const melee_query::FightReadings& r){
    return PlayerFight(r.physical,r.partner,r.infected,r.copy,r.enemy,r.local);
}
inline Occupancy ReentryFight(const melee_query::FightReadings& r){
    const auto result=FightStatus(r);
    if(result!=Occupancy::Ready||!r.local.move)return result;
    if(r.local.attacker==r.partner||r.local.attacker==r.infected||r.local.defender==r.partner||r.local.defender==r.infected)
        return Occupancy::OtherFight;
    return r.local.attacker&&r.local.defender?Occupancy::Ready:Occupancy::Unknown;
}
inline bool OwnsMeleeContact(const Pair& pair,native_join::native::Handle source,std::uintptr_t victim,Id applyingEnemy,
                            std::uintptr_t component,std::uintptr_t issuingComponent,unsigned attack,float amount){
    return source.slot&&source==pair.attacker.handle&&victim&&victim==pair.defenderBody&&pair.defender.id&&
        applyingEnemy!=pair.defender.id&&component&&component!=issuingComponent&&attack==1&&std::isfinite(amount)&&amount>0;
}
enum class Result {Ignore,Wait,Started,Advanced,AlreadyPlaying,Held,Ended,Natural,Newer,Refused,Occupied,FreshPhase,VictimReacting,VictimStarted,Superseded};
inline const char* Name(Result r){
    switch(r){
    case Result::Superseded:return "copy-phase-superseded-unplayed";
    case Result::Started:return "copy-started";
    case Result::Advanced:return "copy-transitioned";
    case Result::AlreadyPlaying:return "copy-already-playing";
    case Result::Held:return "copy-end-held";
    case Result::Ended:return "copy-ended";
    case Result::Natural:return "copy-ended-naturally";
    case Result::Newer:return "newer-action-preserved";
    case Result::Refused:return "native-refused";
    case Result::Occupied:return "other-fight-preserved";
    case Result::FreshPhase:return "copy-phase-started-as-root";
    case Result::VictimReacting:return "copy-victim-already-reacting";
    case Result::VictimStarted:return "copy-infected-flinch-started";
    default:return "";
    }
}
struct Mirror {
    Id scope{},episode{},startedAt{};
    Pair pair{};
    Move last{},terminal{};
    Action root{},accepted{},endRoot{},lastVictimReaction{};
    bool closed{},notedHold{},witnessedLocatorEnded{};
    Id signedEvasionAt{};
    Action independentlySeen{};
    Action previousFree{};
    Action flinchParent{};
    Id flinchSerial{};
    bool bindingInterrupted{};
    Id victimReactionSerial{};
    Id confirmedPairSerial{};
    Action confirmedPairEnemy{};
    Id lastSignedPlayback{};
    bool playerOnlyDodge{};
    const char* IgnoreReason(const Move& m,const Pair& actors)const{
        if(!episode||m.episode!=episode)return "unknown episode";
        if(terminal.ended||closed)return "closed mirror";
        if(actors!=pair)return "participant binding changed";
        return "out of order";
    }
    bool InterruptedSuccessor(Id version,const Move& m,const Pair& actors)const{
        return closed&&bindingInterrupted&&!terminal.ended&&version==scope&&episode==m.episode&&
            !m.ended&&m.serial>last.serial&&melee::ValidPlayerMelee(m)&&IsNextWitnessed(m)&&
            actors.enemy==pair.enemy&&actors.peer==pair.peer&&actors.attacker==pair.attacker&&actors.defender==pair.defender;
    }
    bool SkipInterrupted(Id version,const Move& m,const Pair& actors){
        if(!InterruptedSuccessor(version,m,actors))return false;
        last=m;
        return true;
    }
    bool Reopen(Id version,const Move& m,const Pair& actors,bool liveInReach,Occupancy fight){
        if(!liveInReach||fight!=Occupancy::Ready||!InterruptedSuccessor(version,m,actors))return false;
        Mirror fresh{version,episode};
        fresh.pair=actors;fresh.last=last;fresh.witnessedLocatorEnded=true;
        *this=fresh;
        return true;
    }
    template<class Read,class Attached,class Start,class Clock>
    Result FreeOpening(Id version,Id now,const Move& m,const Pair& actors,Read read,Attached attached,Start start,Clock at){
        if(!version||!now||!m.episode||m.ended||!melee::FreeSwing(m))return Result::Ignore;
        if(scope!=version)*this={version};
        if(m.episode<episode)return Result::Ignore;
        if(m.episode>episode){
            const auto earlier=melee::FreeSwing(last)?accepted:Action{};
            *this={version,m.episode};pair=actors;previousFree=earlier;
        }
        if(closed||terminal.ended||last.episode||pair!=actors)return Result::Ignore;
        const auto live=read();
        if(!live)return Result::Wait;
        if(live->instance){
            if(live->name!=m.name||*live==previousFree||!attached(*live)||read()!=live)return Result::Wait;
            root=accepted=endRoot=*live;last=m;startedAt=now;return Result::AlreadyPlaying;
        }
        const auto attempt=start();
        if(!attempt.action.instance||attempt.action.name!=m.name||!attached(attempt.action)){
            if(attempt.retryable)return Result::Wait;
            last=m;return Result::Refused;
        }
        root=accepted=endRoot=attempt.action;last=m;startedAt=at();return Result::Started;
    }
    bool IsNextWitnessed(const Move& m)const{
        return last.episode&&last.witnessedPair&&m.witnessedPair&&melee::SameVictimEpisode(last,m)&&
            last.phase.index!=UINT32_MAX&&m.phase.index==last.phase.index+1&&m.phase.previous==last.name;
    }
    bool AllowsFinisherIntro(const Move& m,const Action& action)const{
        if(closed||terminal.ended||m.ended||!m.serial||!IsNextWitnessed(m)||!action.generation||!action.lineage.Valid())return false;
        if(melee::RecordedInfectedReaction(m.name))return true;
        return flinchSerial&&last.serial==flinchSerial&&flinchParent==action&&
               lastVictimReaction.name==m.phase.previous&&melee::RecordedInfectedReaction(m.phase.previous);
    }
    // r222 (GOAL 73): a stage the host presented through bystander playback is still the
    // signed predecessor of the next one. Advance the received order only. The native
    // playback proof (accepted, lastSignedPlayback, startedAt) stays as it was. Without
    // this, r220 kept last=95 through W96-103 and refused P2's next recoil (W105) as out of order.
    bool PresentedElsewhere(Id version,const Move& m,const Pair& actors){
        if(!version||scope!=version||!m.episode||episode!=m.episode||closed||terminal.ended||m.ended||
           actors!=pair||!melee::ValidPlayerMelee(m)||!IsNextWitnessed(m))return false;
        last=m;return true;
    }
    // Keep the signed order even when a stage aged out while the local game was busy.
    // The native action and its start time still describe the last successful playback.
    bool ExpireWitnessedPhase(Id version,const Move& m,const Pair& actors){
        if(!version||scope!=version||!m.episode||episode!=m.episode||closed||terminal.ended||m.ended||
           actors!=pair||!melee::ValidPlayerMelee(m))return false;
        if(last.episode?!IsNextWitnessed(m):m.phase.index!=0)return false;
        last=m;
        witnessedLocatorEnded=true;signedEvasionAt=0;independentlySeen={};
        return true;
    }
    bool SoloEvasion(const Action& live,Id now)const{
        if(!signedEvasionAt||now<signedEvasionAt||now-signedEvasionAt>1500||!scope||!episode||
           last.episode!=episode||closed||terminal.ended||witnessedLocatorEnded||!live.instance||!live.generation)return false;
        if(last.witnessedPair){
            if(!melee::ValidPlayerMelee(last)||!melee::EnemyDirectedDodge(last.name)||live.name!=last.name)return false;
        }else if(!melee::ValidPlayerDodge(last)||last.phase.index>1||
                 !(live.name==last.name||(!last.phase.index&&melee::DodgeDirection(live.name))))return false;
        const auto& anchor=accepted.instance?accepted:independentlySeen;
        if(!anchor.instance)return !last.phase.index&&live.name==last.name&&now-signedEvasionAt<=180;
        if(anchor.instance==live.instance&&anchor.generation!=live.generation)return false;
        if(!anchor.lineage.Valid()||!live.lineage.Valid())
            return anchor.instance==live.instance&&anchor.generation==live.generation&&anchor.name==live.name;
        return (anchor.lineage==live.lineage&&anchor.instance==live.instance)||
               victim_roots::Follows(live.lineage,anchor.lineage);
    }
    bool OwnerEvasionActive(Id now)const{
        if(!signedEvasionAt||now<signedEvasionAt||now-signedEvasionAt>1500||!scope||!episode||last.episode!=episode||
           closed||terminal.ended||witnessedLocatorEnded)return false;
        if(last.witnessedPair)return melee::ValidPlayerMelee(last)&&melee::EnemyDirectedDodge(last.name);
        return melee::ValidPlayerDodge(last)&&last.phase.index<=1&&(last.name==melee::PlayerDodgeRoot||melee::DodgeDirection(last.name));
    }
    bool OwnsCopy(const Action& live)const{
        // A phase started independently on the partner can outlive the owner's original swing.
        if(closed)return last.witnessedPair&&terminal.ended&&SameContactAction(accepted,live,true);
        return InChain(root,live)&&!ReusedAllocation(accepted,live)&&(accepted==live||!ReusedAllocation(root,live));
    }
    bool MovesLocator(const Action& live)const{
        if(closed||terminal.ended||witnessedLocatorEnded||!scope||!episode||last.episode!=episode||!root.generation||!accepted.generation||
           !live.instance||!live.generation)return false;
        // An evasion selected in response to a real strike starts on its own named
        // player/enemy action. Its signed move and local instance must both agree.
        if(last.witnessedPair){
            if(witnessedLocatorEnded||!melee::EnemyDirectedDodge(last.name)||!melee::ValidPlayerMelee(last)||
               accepted!=live||live.name!=last.name)return false;
            if(!last.phase.index)return endRoot==live&&root==live;
            return endRoot.instance&&endRoot.generation&&endRoot.name==last.phase.root&&
                   melee::EnemyDirectedDodge(endRoot.name)&&melee::EnemyDirectedDodge(last.phase.previous)&&
                   endRoot.lineage.Valid()&&live.lineage.Valid()&&endRoot.lineage.step<live.lineage.step&&InChain(endRoot,live);
        }
        if(root.name!=melee::PlayerDodgeRoot||!melee::ValidPlayerDodge(last)||last.phase.index>1)return false;
        if(accepted.instance==live.instance){
            if(accepted.generation!=live.generation)return false;
            if(accepted.name==live.name)return accepted.lineage==live.lineage&&last.name==live.name;
        }
        // Retail can select the direction immediately after the signed opening,
        // before that branch arrives. Accept only its immediate native child.
        return !last.phase.index&&melee::DodgeDirection(live.name)&&victim_roots::Follows(live.lineage,root.lineage);
    }
    template<class Read,class Start,class Clock> Result StartOrAdvance(Id version,Id now,const Move& m,const Pair& actors,Read read,Start start,Clock acceptedAt,
                                                                      void(*releaseLocator)()=nullptr){
        if(!version||!now||!m.episode||m.ended||!melee::ValidPlayerDodge(m))return Result::Ignore;
        if(scope!=version)*this={version};
        if(m.episode<episode)return Result::Ignore;
        if(m.episode>episode){
            if(m.phase.index)return Result::Ignore;
            *this={version,m.episode};pair=actors;
        }
        if(closed||terminal.ended||pair!=actors)return Result::Ignore;
        if(!m.phase.index){
            if(accepted.instance)return Result::Ignore;
            const auto a=start(Action{});
            if(!a.instance||a.name!=m.name)return Result::Wait;
            accepted=root=a;last=m;startedAt=acceptedAt();signedEvasionAt=now;return Result::Started;
        }
        if(!accepted.instance||!melee::SameVictimEpisode(last,m)||m.phase.index!=last.phase.index+1||m.phase.previous!=last.name)return Result::Ignore;
        if(m.name==melee::DodgeBackCounter){
            witnessedLocatorEnded=true;signedEvasionAt=0;if(releaseLocator)releaseLocator();
        }
        const std::optional<Action> actual=read();
        if(!actual)return Result::Wait;
        if(!actual->instance)return Result::Wait;
        if(!MayTransition(accepted,*actual)){
            closed=true;return Result::Newer;
        }
        if(actual->name==m.name){
            accepted=*actual;last=m;return Result::AlreadyPlaying;
        }
        const auto result=start(*actual);
        if(!result.instance||result.name!=m.name||!victim_roots::Follows(result.lineage,actual->lineage))return Result::Wait;
        accepted=result;last=m;return Result::Advanced;
    }
    // Distinguish the receiver having no script/binding yet from a real refusal by its stock action selector.
    template<class Read,class Fight,class Paired,class Start,class Clock,class VictimRead=std::nullptr_t,class FlinchStage=std::nullptr_t,class StalledStage=std::nullptr_t>
    Result PlayerMelee(Id version,Id now,const Move& m,const Pair& actors,Read read,Fight fight,Paired paired,Start start,Clock at,
                       void(*releaseLocator)()=nullptr,VictimRead victimRead=nullptr,const char** waitingFor=nullptr,bool freshOpening=false,
                       FlinchStage flinchStage=nullptr,StalledStage stalledStage=nullptr,bool afterPartnerWait=false){
        const auto wait=[&](const char* reason){if(waitingFor)*waitingFor=reason;return Result::Wait;};
        if(!version||!now||!m.episode||m.ended||!melee::ValidPlayerMelee(m))return Result::Ignore;
        if(scope!=version)*this={version};
        if(m.episode<episode)return Result::Ignore;
        if(m.episode>episode){
            if(m.phase.index)return Result::Ignore;
            *this={version,m.episode};pair=actors;
        }
        if(closed||terminal.ended||actors!=pair)return Result::Ignore;
        if(last.episode){
            if(!IsNextWitnessed(m))return Result::Ignore;
            // A signed successor owns the next interval even while our native
            // constructor waits. It cannot extend the prior evasion's placement.
            if(!witnessedLocatorEnded&&last.witnessedPair&&melee::EnemyDirectedDodge(last.name)&&!melee::EnemyDirectedDodge(m.name)){
                witnessedLocatorEnded=true;
                if(releaseLocator)releaseLocator();
            }
        }else if(m.phase.index)return Result::Ignore;
        const auto occupied=fight();
        if(occupied==Occupancy::Unknown)return wait("participant activity unavailable");
        if(occupied==Occupancy::AwaitRelease)return wait("waiting for foreign native pair to release");
        if(occupied==Occupancy::OtherFight){signedEvasionAt=0;last=m;return Result::Occupied;}
        Action prior{};
        if constexpr(!std::is_same_v<StalledStage,std::nullptr_t>){
            if(afterPartnerWait){
                if(const auto result=stalledStage(start,true))return *result;
                return wait("waiting for guarded root after partner action");
            }
        }
        if(m.phase.index){
            if constexpr(!std::is_same_v<FlinchStage,std::nullptr_t>){
                if(const auto result=flinchStage(start))return *result;
            }
            if constexpr(!std::is_same_v<VictimRead,std::nullptr_t>){
                if(melee::RecordedInfectedReaction(m.name)){
                    const Action seen=victimRead();
                    if(seen.instance&&seen.generation&&seen.name==m.name){
                        if(seen==lastVictimReaction)return wait("previous hit reaction still playing");
                        if(seen.lineage.Valid()&&(InChain(root,seen)||InChain(accepted,seen))){
                            // The runner can already be flinching when the signed stage arrives.
                            // Keep the original participant-verified swing only while the displayed
                            // partner still has that exact allocation and the runner has its child.
                            if(accepted.instance&&accepted.generation&&accepted.name==m.phase.previous&&
                               (FirstKnifeSwing(accepted.name)||infected_melee_frame::KnifeWindup(accepted.name))&&
                               victim_roots::Follows(seen.lineage,accepted.lineage)){
                                const auto player=read();
                                if(player&&*player==accepted&&victimRead()==seen&&read()==player){
                                    flinchParent=accepted;flinchSerial=m.serial;
                                }
                            }
                            lastVictimReaction=seen;victimReactionSerial=m.serial;last=m;signedEvasionAt=0;independentlySeen={};
                            return Result::VictimReacting;
                        }
                    }
                }
            }
            const auto actual=read();
            if(!actual)return wait("partner action unreadable");
            if(actual->instance&&(!freshOpening||actual->name==m.name)){
                // Native reactions may branch from the opening even after a subsidiary phase was accepted.
                // A refused opening can also leave a different provisional finisher on this exact pair.
                if(!paired(*actual)){
                    if constexpr(!std::is_same_v<StalledStage,std::nullptr_t>)
                        if(const auto result=stalledStage(start,false))return *result;
                    return wait("current partner action has no confirmed target pair");
                }
                if(actual->name==m.name){
                    if(melee::RecordedInfectedReaction(m.name)){
                        if(*actual==lastVictimReaction)return wait("previous hit reaction still playing");
                        lastVictimReaction=*actual;victimReactionSerial=m.serial;
                    }
                    if(!accepted.instance)startedAt=now;
                    if(!InChain(root,*actual))root=*actual;
                    accepted=*actual;last=m;signedEvasionAt=melee::EnemyDirectedDodge(m.name)?now:0;return Result::AlreadyPlaying;
                }
                // A copy started by this receiver may still have no native sequence.
                // Only that exact accepted allocation may request a fresh stock start.
                if(!actual->lineage.Valid()&&(!actual->generation||accepted!=*actual))
                    return wait("current partner action has no confirmed sequence");
                prior=*actual;
            }else if(!actual->instance){
                if constexpr(!std::is_same_v<StalledStage,std::nullptr_t>)
                    if(const auto result=stalledStage(start,true))return *result;
            }
        }
        const victim_roots::Submission attempt=start(prior);
        if(!attempt.action.instance||attempt.action.name!=m.name||
           (prior.instance&&prior.lineage.Valid()&&!victim_roots::Follows(attempt.action.lineage,prior.lineage))){
            if(attempt.retryable)return wait("stock start has no decision yet");
            last=m;signedEvasionAt=melee::EnemyDirectedDodge(m.name)?now:0;return Result::Refused;
        }
        if constexpr(!std::is_same_v<VictimRead,std::nullptr_t>){
            // A defender-only flinch can start on the infected while the player continues the
            // preceding swing. The following paired impact branches from that player's action.
            if(m.phase.index&&melee::RecordedInfectedReaction(m.name)&&attempt.action.generation&&
               prior.instance&&prior.generation&&(prior==accepted||prior.lineage.Valid())&&!melee::RecordedInfectedReaction(prior.name)){
                const auto onInfected=victimRead();
                const auto onPlayer=read();
                if(onInfected==attempt.action&&onPlayer&&(*onPlayer==prior||*onPlayer==attempt.action)){
                    // Stock can release the player's target slots as it starts the infected's
                    // separate reaction. The exact player parent was verified before start.
                    flinchParent=prior;flinchSerial=m.serial;
                }
                if(onInfected==attempt.action&&onPlayer&&*onPlayer==prior){
                    // Stock may already have picked its own finisher intro. Remember it only
                    // as the parent of this flinch. It does not become our owned player move.
                    lastVictimReaction=onInfected;victimReactionSerial=m.serial;last=m;signedEvasionAt=0;independentlySeen={};
                    return Result::VictimStarted;
                }
            }
        }
        if(!accepted.instance){root=attempt.action;startedAt=at();}
        else if(!InChain(root,attempt.action)){root=attempt.action;}
        accepted=attempt.action;last=m;signedEvasionAt=melee::EnemyDirectedDodge(m.name)?now:0;
        if(melee::RecordedInfectedReaction(m.name)){lastVictimReaction=accepted;victimReactionSerial=m.serial;}
        if(!m.phase.index){endRoot=attempt.action;return Result::Started;}
        return prior.instance&&prior.lineage.Valid()?Result::Advanced:Result::FreshPhase;
    }
    bool End(Id version,const Move& m,const Pair& actors){
        if(!version||!m.ended||!m.episode||!melee::ValidPlayerAction(m))return false;
        if(scope!=version)*this={version};
        if(m.episode<episode)return false;
        if(m.episode>episode){*this={version,m.episode};closed=true;return false;}
        if(closed||terminal.ended||actors!=pair||
           last.witnessedPair!=m.witnessedPair||!melee::SameVictimEpisode(last,m)||m.phase!=last.phase||m.name!=last.name)return false;
        terminal=m;
        if(!accepted.instance)closed=true;
        return true;
    }
    template<class Read,class Cancel> Result Finish(Id now,Read read,Cancel cancel){
        if(closed||!terminal.ended||!accepted.instance)return Result::Ignore;
        const std::optional<Action> current=read();
        if(!current)return Result::Wait;
        if(!current->instance){closed=true;return Result::Natural;}
        if((melee::FreeSwing(last)&&*current!=accepted)||
           (last.witnessedPair&&(ReusedAllocation(accepted,*current)||(accepted!=*current&&ReusedAllocation(endRoot,*current))))){
            closed=true;return Result::Newer;
        }
        const bool belongs=last.witnessedPair
            ?(endRoot.Matches(*current)||(InChain(endRoot,*current)&&endRoot.lineage.step<current->lineage.step&&melee::PlayerMeleeName(current->name)))
            :accepted.Matches(*current);
        if(!belongs){closed=true;return Result::Newer;}
        if(!HasPlayed(startedAt,now,terminal.playedMs)){notedHold=true;return Result::Held;}
        if(!cancel(*current))return Result::Wait;
        closed=true;return Result::Ended;
    }
};
inline victim_roots::History journal,playerMeleeJournal{true};
inline victim_roots::History& HistoryFor(const Move& move){return (move.witnessedPair||melee::FreeSwing(move))?playerMeleeJournal:journal;}
}
