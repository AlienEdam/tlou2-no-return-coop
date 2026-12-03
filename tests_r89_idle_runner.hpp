#pragma once
#include "tests_r88_runner_duration.hpp"
#include "src/victim_roots_native.hpp"

namespace r89_idle_runner {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
using vr::Id;
using r88_swing_tests::Endpoint;
using r88_swing_tests::Deliver;
constexpr Id Horizontal=0x5ddbc369556b8ed2ULL,Hit=0xdfa2ba6576015fd1ULL;
constexpr Id UpEnter=0x0c02fe819695ce5cULL,UpHit=0x8bb7f6044577ad54ULL;
constexpr Id LeftEnter=0x1bd2bef566933d9dULL,LeftHit=0xd6c1766b77db7d59ULL;

struct Fight {
    Endpoint host{true,1,100000},guest{false,2,8000};
    vr::GuestEnemyChain chain{};
    vr::HostRoot mirror{};
    vr::Pair pair{};
    ml::Move sent{};
    vr::Action live{};
    unsigned cancellations{};
    Fight(Id hostId,Id guestId,Id name,bool lineage=true){
        pair.enemy={6,4,2,standalone::runner_swing::Spawner,guestId,0};pair.peer=hostId;
        pair.attacker.id=guestId;pair.defender.id=47;pair.attackerBody=31;pair.defenderBody=59;
        sent=hostMove(name);
        sent=Deliver(host,guest,sent,false);
        live={11,name,lineage?vr::Lineage{41,0,5}:vr::Lineage{}};
        mirror.Apply(guest.scope,sent,pair,[&]{return vr::Submission{live,false,guest.now};},
            [&]{return std::optional{live};},[&](auto){++cancellations;return vr::EndResult::Ended;},{},guest.now);
        chain.Open(guest.scope,pair,sent,live);
    }
    ml::Move hostMove(Id name)const{
        ml::Move m{};m.name=name;m.npcAttacks=true;m.spawner=pair.enemy.spawner;
        m.hostId=pair.peer;m.guestId=pair.attacker.id;return m;
    }
    ml::Move Next(Id name,unsigned ms){
        host.now+=ms;guest.now+=ms;
        auto next=sent;next.name=name;next.phase={ml::RootName(sent),sent.name,sent.phase.index+1};
        sent=Deliver(host,guest,next,false);chain.TrackHostPhase(guest.scope,pair,sent,mirror);
        return sent;
    }
    void Fresh(const ml::Move& m){
        live={};
        auto before=mirror.stage;
        Check(chain.IdleCandidate(guest.scope,pair,m,mirror)&&chain.ReserveIdle(guest.scope,pair,m,mirror),
              "a host-confirmed ordinary phase can start after this runner's original action ended");
        Check(!chain.ReserveIdle(guest.scope,pair,m,mirror),"one stock attempt per signed phase");
        live={3000+m.phase.index,m.name,{180+m.phase.index,0,7}};
        Check(chain.AcceptedIdle(guest.scope,pair,m,mirror,live)&&mirror.action==live&&mirror.stage==m.phase.index&&
              before<mirror.stage,"adopt the new local action under the existing wire episode");
        Check(!chain.ReserveIdle(guest.scope,pair,m,mirror)&&!chain.AcceptedIdle(guest.scope,pair,m,mirror,live),
              "duplicate delivery cannot replay the phase");
    }
    void Natural(Id name,unsigned ms,bool nativeFirst){
        const auto prior=live;
        auto next=prior;++next.instance;next.name=name;++next.lineage.step;
        if(nativeFirst)Check(chain.Observe(guest.scope,sent.episode,pair,prior,next.lineage,next),"natural signed branch before delivery");
        const auto move=Next(name,ms);
        const auto received=chain.Receive(guest.scope,pair,move,nativeFirst?next:prior);
        Check(received==(nativeFirst?vr::PhaseArrival::AlreadyPlaying:vr::PhaseArrival::LetChain),"correct host phase order");
        if(!nativeFirst)Check(chain.Observe(guest.scope,move.episode,pair,prior,next.lineage,next),"natural continuation after delivery");
        unsigned confirmations{};
        chain.Confirm([&](const auto& accepted,const auto& actual){Check(actual==next&&accepted.name==name,"exact running phase");++confirmations;});
        chain.UpdateMirror(guest.scope,mirror);live=next;
        Check(confirmations==1&&mirror.stage==move.phase.index&&!chain.IdleCandidate(guest.scope,pair,move,mirror),
              "keep an already drawn continuation without a new native start");
    }
    void End(bool finished){
        auto end=sent;end.ended=true;
        end=Deliver(host,guest,end,false);
        const auto later=chain.TakeEnd(guest.scope,pair,end,mirror);
        if(finished)live={};
        const auto result=mirror.Apply(guest.scope,end,pair,[]{return vr::Submission{};},
            [&]{return std::optional{live};},[&](auto){++cancellations;return vr::EndResult::Ended;},later,guest.now);
        Check(result==(finished?vr::EndResult::AlreadyEnded:vr::EndResult::NewerKept)&&!cancellations&&mirror.closed,
              "the original end respects a fresh local native action");
    }
};
inline void Units(){
    for(bool lineage:{false,true}){
        Fight subway(406582,497496,Horizontal,lineage);
        const auto first=subway.Next(Hit,469);
        auto wrong=first;++wrong.episode;
        Check(!subway.chain.IdleCandidate(subway.guest.scope,subway.pair,wrong,subway.mirror),"episode checked");
        wrong=first;++wrong.guestId;
        Check(!subway.chain.IdleCandidate(subway.guest.scope,subway.pair,wrong,subway.mirror),"runner identity checked");
        wrong=first;wrong.name=ml::StandingStruggle;
        Check(!subway.chain.IdleCandidate(subway.guest.scope,subway.pair,wrong,subway.mirror),"standing grabs stay on their existing path");
        wrong=first;wrong.ended=true;
        Check(!subway.chain.IdleCandidate(subway.guest.scope,subway.pair,wrong,subway.mirror),"terminal cannot restart an animation");
        wrong=first;wrong.phase.previous=UpEnter;
        Check(!subway.chain.IdleCandidate(subway.guest.scope,subway.pair,wrong,subway.mirror),"predecessor checked");
        auto otherPair=subway.pair;++otherPair.defenderBody;
        Check(!subway.chain.IdleCandidate(subway.guest.scope,otherPair,first,subway.mirror)&&
              !subway.chain.IdleCandidate(44,subway.pair,first,subway.mirror),"body and encounter checked");
        auto pending=subway.mirror;pending.pendingEnd=first;pending.pendingEnd.ended=true;
        Check(!subway.chain.IdleCandidate(subway.guest.scope,subway.pair,first,pending),"pending end wins");
        auto gap=first;gap.phase={Horizontal,UpEnter,3};gap.name=UpHit;++gap.serial;
        subway.chain.TrackHostPhase(subway.guest.scope,subway.pair,gap,subway.mirror);
        Check(!subway.chain.IdleCandidate(subway.guest.scope,subway.pair,gap,subway.mirror),"missing host predecessor stays missing");
        Check(!vr::TryIdleGuestSwing(nullptr,subway.host.Link(),subway.guest.scope,0,subway.pair,first,vr::Action{})&&
              !vr::TryIdleGuestSwing(nullptr,subway.guest.Link(),subway.guest.scope,0,subway.pair,first,subway.live)&&
              !vr::TryIdleGuestSwing(nullptr,subway.guest.Link(),subway.guest.scope,0,subway.pair,first,std::nullopt),
              "host, running copy and unreadable copy retain their normal paths");
        subway.Fresh(first);
        const auto queued=subway.Next(UpEnter,484);
        Check(subway.chain.Receive(subway.guest.scope,subway.pair,queued,subway.live)==vr::PhaseArrival::LetChain,"leave a playing copy to chain");
        subway.Fresh(subway.Next(UpHit,719));
        subway.Natural(LeftEnter,438,true);
        subway.Natural(LeftHit,937,false);
        subway.End(false);
    }
    Fight brewery(53849,33599,0x47e83685417cb440ULL);
    brewery.Natural(0x69544574eecbac3fULL,485,false);
    brewery.Fresh(brewery.Next(0xc8cd2d2d01a7fa86ULL,594));
    brewery.End(true);
    using R=standalone::melee_query::Reading;
    const R idle{0,0,0,true},ownDodge{75,37,0,true},otherFight{82,37,83,true};
    const R onPlayer{73,55,37,true},onReplica{73,55,47,true},wrongPartner{83,79,47,true};
    Check(vr::CanResumeAgainstPartner(idle,ownDodge,idle,55,37,47)&&
          vr::CanResumeAgainstPartner(idle,otherFight,onReplica,55,37,47),"allow unrelated P2 movement and P1's own reaction");
    Check(!vr::CanResumeAgainstPartner(idle,onPlayer,idle,55,37,47)&&
          !vr::CanResumeAgainstPartner(onPlayer,idle,idle,55,37,47)&&
          !vr::CanResumeAgainstPartner(idle,idle,wrongPartner,55,37,47)&&
          !vr::CanResumeAgainstPartner(idle,{},idle,55,37,47),"require readable roles and protect local fights");
    std::cout<<"PASS r89 Subway and Brewery idle guest runner recovery, exact signed strikes and combo, protected P2 and newer end\n";
}
}
