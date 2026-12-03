#pragma once
#include "tests_contextual_dodge_motion.hpp"
#include "tests_finisher_owner_timing.hpp"

namespace finisher_after_death_tests {
using namespace contextual_dodge_motion_tests;
namespace pd=standalone::player_dodge;
namespace vr=standalone::victim_roots;
namespace guard=standalone::r20_off_guard;
using Result=pd::Result;

inline constexpr Id club[]{
    nr_runner::Sid("ellie-2h-blunt-sprinting-attack-1"),nr_runner::Sid("infected-hr-hip-front-left-from-right-b"),
    nr_runner::Sid("ellie-2h-blunt-sprinting-attack-hit-1-inf"),nr_runner::Sid("ellie-2h-blunt-left-ko-finisher-1"),
    nr_runner::Sid("ellie-2h-blunt-left-ko-finisher-1-sync")};
inline constexpr Id pistol[]{nr_runner::Sid("meatshield-abby-pistol-whip-finisher")};

// Supply the stock selector and two independent clocks. Use the published
// action stream, observer phase ordering, actor handles and owner END path.
inline void Jackson(bool hostAttacks,bool naturallyOver){
    Fixture f;NativeLease session(f,!hostAttacks);
    const auto moves=naturallyOver?std::span<const Id>(pistol):std::span<const Id>(club);
    const Id hostId=naturallyOver?31408:31386,guestId=hostId+100000; // fixture's paired guest serial
    const Id scope=f.scope.load(),start=100000,copyStart=600000;
    const unsigned duration=naturallyOver?1047:2562;
    auto from=session.link,to=session.link;from.host=hostAttacks;to.host=!from.host;
    auto& copy=pd::mirror;copy={};
    finisher_owner_timing_tests::PhysicalFinisher physical(hostAttacks);
    auto& seen=physical.seen;auto& own=physical.roster;
    own.key={from.run,from.encounter,4,127,from.host?hostId:guestId,0};
    own.peerId=to.host?hostId:guestId;own.alive=own.peerAlive=true;own.killed=own.peerKilled=false;
    seen.pair.enemy=own.key;seen.pair.peer=own.peerId;seen.pair.defender.id=own.key.id;
    seen.scope=scope;seen.started=start;
    auto other=own;std::swap(other.key.id,other.peerId);
    const auto mob=Address(f.enemy),table=f.image.base+guard::InfectedTable,slot=table+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
            "commit the infected class slot");
    Put(slot,f.image.base+guard::OffGuardRva);Put(mob,table);Put(mob+0xc0,other.key.id);
    const pd::Pair pair{other.key,other.peerId,f.proof.player,{f.enemyHandle,other.key.id},f.actor,mob};
    melee::Messages tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto expected=sign(bytes);return std::equal(tag.begin(),tag.end(),expected.begin());};
    const auto deliver=[&](Id now)->std::optional<melee::Move>{
        from.at=to.at=now;
        const auto send=[&](auto packet){rx.Receive(packet,to,scope,now,verify);return rx.Receive(packet,to,scope,now,verify);};
        const auto acknowledge=[&](auto packet){return tx.Receive(packet,from,scope,now,verify);};
        tx.Send(from,scope,now,sign,send);rx.Send(to,scope,now,sign,acknowledge);
        melee::Move next{},extra{};
        if(!rx.Take(scope,now,next))return {};
        Require(!rx.Take(scope,now,extra),"duplicate packet produced another signed event");
        return next;
    };
    pd::Action live{};
    for(unsigned i=0;i<moves.size();++i){
        const Id tick=start+40*i;
        auto m=melee::ActionOf(own,from,moves[i],false,false);m.witnessedPair=true;
        if(i){m.episode=seen.move.episode;m.phase={moves.front(),moves[i-1],i};}
        m.episode=tx.Publish(scope,tick,m);Require(m.episode!=0,"owner published the recorded stage");
        const auto received=deliver(tick);Require(received&&received->name==m.name&&received->phase==m.phase,"other seat received the recorded stage");
        const auto accepted=copy.PlayerMelee(scope,copyStart+20*i,*received,pair,[&]{return std::optional(live);},
            []{return pd::Occupancy::Ready;},[&](const pd::Action& a){return a==live;},[&](const pd::Action&){
                const Lineage chain{501,i,9};
                if(i+1==moves.size()){
                    f.SetAction(m.name,chain);live=f.proof.action;
                    Put(live.instance+0x1108,pair.attacker.handle);Put(live.instance+0x1118,pair.defender.handle);
                }else live={900+i,m.name,chain,50+i};
                return vr::Submission{live,false};
            },[&]{return copyStart+20*i;});
        Require(accepted==(i?Result::Advanced:Result::Started),"observer accepted the original opening and its signed successors");
        seen.move=m;seen.last={1200+i,m.name,{750,i,2},20+i};
        if(!i)seen.root=seen.last;
    }
    physical.onPlayer=physical.onEnemy=seen.last;
    physical.player=physical.enemy={seen.last.name,seen.pair.attacker.id,own.key.id,true};
    pd::owner=seen;pd::observing=true;
    if(!naturallyOver){
        own.alive=false;own.killed=true;
        Require(physical.Observe()==pd::OwnerAttachment::Attached,"owner still has its native finisher after local death");
        pd::FinishOwnerPoll(seen,from,scope,start+300,false,{},physical.Observe(),tx,true);
        Require(!deliver(start+300)&&pd::owner.finisherHeld,"local death cannot send an early END");
        own.peerAlive=false;own.peerKilled=true;
        Require(physical.Observe()==pd::OwnerAttachment::Attached,"both confirmed deaths retain the exact physical move");
    }
    physical.onPlayer=physical.onEnemy=pd::Action{};physical.player=physical.enemy={0,0,0,true};
    pd::FinishOwnerPoll(seen,from,scope,start+duration,naturallyOver,pd::Action{},physical.Observe(),tx,own.killed);
    const auto end=deliver(start+duration);
    Require(end&&end->ended&&end->playedMs==duration&&end->name==moves.back()&&!pd::observing,"single END carries the physical duration");
    other.peerAlive=false;other.peerKilled=true;
    if(naturallyOver){other.alive=false;other.killed=true;}
    const auto refresh=[&]{return pd::RefreshDeadMelee(copy,scope,to,[&](const pd::Pair&){return other;});};
    pd::MaintainObserver(to,copyStart+499,[](const auto&){return false;},[&](const auto&){return std::optional(live);},
        [](const auto&){return pd::Occupancy::Ready;},[](const auto&,const auto&){return false;},[](const auto&,const auto&){return false;},refresh);
    Require(!copy.closed&&copy.accepted==live&&pd::AttachedInfectedFinisher(pair,live),"observer retains only its already accepted stock action");
    const auto receiveEnd=[&](const melee::Move& m,bool fresh=true){return pd::AcceptDeadMeleeEnd(copy,scope,m,other,to.host,fresh,refresh);};
    auto unrelated=*end;++unrelated.episode;auto wrongTarget=*end;++wrongTarget.hostId;
    auto wrongPhase=*end;++wrongPhase.phase.index;
    Require(!receiveEnd(unrelated)&&!receiveEnd(wrongTarget)&&!receiveEnd(wrongPhase)&&!receiveEnd(copy.last)&&!receiveEnd(*end,false),
            "new episodes, other victims, different stages, starts and stale ends cannot take this action");
    const auto previous=other;other.killed=other.alive=true;
    Require(!receiveEnd(*end),"inconsistent positive life readings cannot authorize END");other=previous;
    Require(receiveEnd(*end)&&!receiveEnd(*end),"signed finisher END is accepted exactly once after death");
    unsigned cancelled{};bool physicalBusy=true;
    const auto finish=[&](Id age){return pd::FinishDeadMelee(copy,copyStart+age,[&]{return std::optional(live);},[&](const pd::Action& exact){
        if(physicalBusy||!refresh()||!pd::AttachedInfectedFinisher(copy.pair,exact))return false;
        ++cancelled;return true;
    });};
    auto reused=copy;auto changed=live;++changed.generation;
    Require(pd::FinishDeadMelee(reused,copyStart+duration,[&]{return std::optional(changed);},
            [&](const auto&){++cancelled;return true;})==Result::Newer&&!cancelled,"new generation is preserved");
    if(naturallyOver){
        live={};Require(finish(500)==Result::Natural&&!cancelled,"already-finished pistol whip stays finished");
    }else{
        Require(finish(500)==Result::Held&&!cancelled,"500 ms old observer copy waits for the signed 2562 ms result");
        Require(finish(duration)==Result::Wait&&!cancelled,"the other physical player's simultaneous fight is protected");
        physicalBusy=false;
        auto relocated=f.enemy;f.enemySlot[1]=Address(relocated);
        Require(refresh()&&copy.pair.defenderBody==Address(relocated),"same identity is followed after the recorded relocation");
        Put(live.instance+0x1118,f.physical.handle);
        Require(finish(duration+15)==Result::Wait&&!cancelled,"changed native target prevents cancellation");
        Put(live.instance+0x1118,pair.defender.handle);
        Require(finish(duration+30)==Result::Ended&&cancelled==1,"the exact surviving finisher is released once");
        f.enemySlot[1]=mob;
    }
    Require(finish(duration+60)==Result::Ignore&&!receiveEnd(*end)&&!deliver(start+duration+60),"late delivery cannot replay the release");
}
inline void Run(){
    for(bool ownerHost:{false,true})for(bool alreadyEnded:{false,true})Jackson(ownerHost,alreadyEnded);
    std::cout<<"PASS r117 infected finisher ends after positive death on both seats\n";
}
}
