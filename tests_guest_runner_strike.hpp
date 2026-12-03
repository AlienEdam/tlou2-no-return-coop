#pragma once
#include "tests_r89_idle_runner.hpp"

namespace guest_runner_strike_tests {
namespace vr=standalone::victim_roots;
using vr::Action;
using vr::Id;
using vr::Move;

inline void Replay(Id hostEnemy,Id guestEnemy,Id windup,Id strike,bool hostFirst,bool relocated){
    r89_idle_runner::Fight fight{hostEnemy,guestEnemy,windup};
    auto& chain=fight.chain;
    const auto& actors=fight.pair;
    const auto scope=fight.guest.scope;
    const auto opening=fight.sent;
    Action previous{122,windup,{191,3,8},17};
    Action atStart=previous;
    if(relocated)++previous.instance;
    else atStart.lineage={};
    fight.mirror.action=atStart;
    chain.Open(scope,actors,opening,atStart);
    const Action accepted{210,strike,{191,4,8},28};
    Check(chain.Permits(scope,actors,strike,previous,accepted.lineage),"select the recorded runner's natural first strike");
    auto different=previous;
    if(relocated)++different.lineage.id;
    else ++different.instance;
    Check(!chain.Permits(scope,actors,strike,different,accepted.lineage),"a different sequence or unverified allocation is unrelated");
    different=previous;++different.generation;
    if(!relocated)Check(!chain.Permits(scope,actors,strike,different,accepted.lineage),"reused windup address");
    auto target=actors;++target.defender.id;
    auto other=actors;++other.enemy.occurrence;
    Check(!chain.Permits(scope,target,strike,previous,accepted.lineage)&&!chain.Permits(scope,other,strike,previous,accepted.lineage)&&
          !chain.Permits(scope+1,actors,strike,previous,accepted.lineage),"target, runner and session are checked");
    auto otherAction=accepted;++otherAction.lineage.step;
    Check(!chain.Permits(scope,actors,strike,previous,otherAction.lineage),"skipped action step");
    Check(!chain.Permits(scope,actors,windup,previous,accepted.lineage),"a second windup cannot substitute for the strike");
    Check(!vr::SeparatePhysicalAction(previous,previous,{}),"the local player's attached action takes precedence");
    Move witness{},signedStrike{};
    Check(!chain.Observe(scope,opening.episode+1,actors,previous,accepted.lineage,accepted,&witness)&&
          !chain.Observe(scope,opening.episode,actors,previous,accepted.lineage,{},&witness)&&
          !chain.Observe(scope,opening.episode,actors,previous,accepted.lineage,otherAction,&witness)&&
          !witness.episode&&chain.local.size()==1,"a stale or refused native selection supplies no observation");
    if(hostFirst){
        signedStrike=fight.Next(strike,250);
        const auto first=chain.Receive(scope,actors,signedStrike,atStart);
        Check(first==vr::PhaseArrival::LetChain,"windup still playing when the host sends its strike");
    }
    Check(chain.Observe(scope,opening.episode,actors,previous,accepted.lineage,accepted,&witness)&&
          witness.episode==opening.episode&&witness.hostId==hostEnemy&&witness.guestId==guestEnemy&&
          vr::FirstRunnerStrike(witness)&&witness.name==strike&&chain.local.front()==previous,
          "journal only the game's accepted continuation against the host's original target");
    if(!hostFirst){
        signedStrike=fight.Next(strike,250);
        Check(chain.Receive(scope,actors,signedStrike,accepted)==vr::PhaseArrival::AlreadyPlaying,
              "the signed phase acknowledges the locally playing strike");
    }
    unsigned confirmations{};
    auto confirm=[&](const Move& event,const Action& action){
        Check(event==signedStrike&&action==accepted,"the independent signed phase confirms the same action");
        ++confirmations;
    };
    chain.Confirm(confirm);
    Check(chain.Receive(scope,actors,signedStrike,accepted)==vr::PhaseArrival::Repeated,"duplicate signed phase");
    chain.Confirm(confirm);
    Check(!chain.Observe(scope,opening.episode,actors,previous,accepted.lineage,accepted)&&confirmations==1,
          "one natural strike and one confirmation");
    chain.UpdateMirror(scope,fight.mirror);
    Check(fight.mirror.stage==1&&fight.mirror.action==accepted&&!fight.cancellations,"preserve the running local animation");
}

inline void Units(){
    const auto& family=vr::RunnerSwings.front();
    r89_idle_runner::Fight fight{58917,54767,family.running};
    Action unknown{55,family.running,{},9};
    auto open=[&](Move move,Action action){
        vr::GuestEnemyChain chain;chain.Open(fight.guest.scope,fight.pair,move,action);return chain;
    };
    auto unbound=fight.sent;++unbound.guestId;
    Check(!open(unbound,unknown).scope,"wrong signed guest enemy");
    unbound=fight.sent;unbound.serial=0;
    Check(!open(unbound,unknown).scope,"opening without a source serial");
    unbound=fight.sent;unbound.witnessedPair=true;
    Check(!open(unbound,unknown).scope,"a player-owned paired move cannot open a provisional runner chain");
    auto missing=unknown;missing.generation=0;
    Check(!open(fight.sent,missing).scope,"an unknown allocation generation needs the script's later participant check");
    auto chain=open(fight.sent,unknown);
    auto divergent=fight.Next(vr::RunnerSwings.back().strike,50);
    Check(chain.TrackHostPhase(fight.guest.scope,fight.pair,divergent,fight.mirror),"retain host branching evidence");
    auto current=unknown;current.lineage={4,5,6};
    Check(!chain.Permits(fight.guest.scope,fight.pair,family.strike,current,{4,6,6}),"a signed conflicting branch wins");
    chain.Close();
    Check(!chain.Permits(fight.guest.scope,fight.pair,family.strike,current,{4,6,6}),"closed attack");
    for(const auto& f:vr::RunnerSwings)for(Id root:{f.idle,f.running})
        for(bool hostFirst:{false,true})for(bool relocated:{false,true})
            Replay(58917,54767,root,f.strike,hostFirst,relocated);
    std::cout<<"PASS r97 guest native first runner strike in either receipt order, including deferred lineage and replaced actions\n";
}
}
