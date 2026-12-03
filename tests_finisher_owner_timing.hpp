#pragma once
#include "tests_infected_hit_sequence.hpp"

namespace finisher_owner_timing_tests {
namespace pd=standalone::player_dodge;
namespace ml=standalone::r97_melee;
using Attachment=pd::OwnerAttachment;
using Reading=standalone::melee_query::Reading;
using pd::Action;
using pd::Id;

struct PhysicalFinisher {
    bool host{},infected=true,sameBinding=true;
    pd::Owner seen{};
    nr_enemy::View roster{};
    std::optional<Action> onPlayer,onEnemy;
    Reading player{},enemy{};
    explicit PhysicalFinisher(bool hosting):host(hosting){
        constexpr Id localEnemy=8419395286976064213ULL,otherEnemy=92405;
        roster.key={5,1,7,standalone::runner_swing::Spawner,localEnemy,2};
        roster.peerId=otherEnemy;roster.paired=roster.alive=roster.peerKilled=true;
        seen.scope=7;seen.started=46403531;
        seen.pair.enemy=roster.key;seen.pair.peer=otherEnemy;seen.pair.attacker.id=22;seen.pair.defender.id=localEnemy;
        seen.root={400,nr_runner::Sid("switchblade-light-attack-1"),{4007,0,11},8};
        seen.last={500,nr_runner::Sid("switchblade-neck-slice-finisher-sync"),{4007,1,11},9};
        seen.move=ml::ActionOf(roster,r42_root_tests::Link(host,seen.started),seen.last.name,false,false);
        seen.move.episode=77;seen.move.witnessedPair=true;seen.move.phase={seen.root.name,seen.root.name,1};
        onPlayer=onEnemy=seen.last;
        player=enemy={seen.last.name,22,localEnemy,true};
    }
    Attachment Observe()const{
        return pd::ReadOwnerFinisher(seen,roster,host,[&]{return infected;},
            [&](bool npc){return npc?onEnemy:onPlayer;},
            [&](Id id){return id==seen.pair.attacker.id?player:enemy;},[&]{return sameBinding;});
    }
};

inline void Exchange(bool host){
    PhysicalFinisher f(host);
    ml::Messages tx(ml::Stream::PlayerDodges),rx(ml::Stream::PlayerDodges);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto mac){const auto expected=sign(bytes);return std::equal(mac.begin(),mac.end(),expected.begin());};
    const auto deliver=[&](Id now){
        const auto source=r42_root_tests::Link(host,now),peer=r42_root_tests::Link(!host,now);
        auto send=[&](auto bytes){return rx.Receive(bytes,peer,7,now,verify);};
        auto ack=[&](auto bytes){return tx.Receive(bytes,source,7,now,verify);};
        tx.Send(source,7,now,sign,send);rx.Send(peer,7,now,sign,ack);
        ml::Move m{};return rx.Take(7,now,m)?std::optional(m):std::nullopt;
    };
    const Id start=f.seen.started,phase=start+484,oldEnd=phase+156,localKill=oldEnd+16+688;
    auto opening=f.seen.move;opening.name=f.seen.root.name;opening.phase={};opening.episode=0;
    f.seen.move.episode=tx.Publish(7,start,opening);
    const auto first=deliver(start);
    Check(first&&first->name==opening.name,"physical opening reached the other seat");
    Check(tx.Publish(7,phase,f.seen.move)==f.seen.move.episode,"physical finisher published on its original episode");
    const auto second=deliver(phase);
    Check(second&&second->phase==f.seen.move.phase,"other seat received the exact finisher phase");
    pd::owner=f.seen;pd::observing=true;
    const auto poll=[&](Id tick){
        pd::FinishOwnerPoll(f.seen,r42_root_tests::Link(host,tick),7,tick,false,{},f.Observe(),tx);
        return deliver(tick);
    };
    Check(!poll(oldEnd)&&pd::owner.finisherHeld,"the peer death cannot publish END while the owner is physically paired");
    f.onPlayer=Action{};f.player={0,0,0,true};
    Check(!poll(oldEnd+16),"the exact finisher still attached on the victim protects the move");
    f.onEnemy.reset();f.enemy.valid=false;
    Check(!poll(oldEnd+47),"a transient unreadable sample cannot break a verified attachment");
    f.onEnemy=f.seen.last;f.enemy.valid=true;
    Check(!poll(oldEnd+100),"fresh proof after transient loss resumes the existing hold");
    f.onEnemy=Action{};f.enemy={0,0,0,true};
    const auto end=poll(localKill);
    Check(end&&end->ended&&end->playedMs==localKill-start&&end->episode==second->episode&&
          end->name==second->name&&end->hostId==second->hostId&&end->guestId==second->guestId,
          "the actual local release reaches the peer with one complete duration");
    Check(!poll(localKill+16)&&!pd::observing,"late ticks cannot send a second end");
}
inline void Run(){
    for(bool host:{false,true}){
        Exchange(host);
        PhysicalFinisher good(host);
        Check(good.Observe()==Attachment::Attached,"matching physical finisher on either role");
        auto wrong=good;wrong.enemy.attacker=77;
        Check(wrong.Observe()==Attachment::Released,"a third participant takes precedence");
        wrong=good;std::swap(wrong.player.attacker,wrong.player.defender);
        Check(wrong.Observe()==Attachment::Released,"a reversal or grab is a new fight");
        wrong=good;++wrong.onPlayer->generation;++wrong.onEnemy->generation;
        Check(wrong.Observe()==Attachment::Released,"reused action allocations cannot hold a finished move");
        wrong=good;wrong.sameBinding=false;
        Check(wrong.Observe()==Attachment::Released,"changed body or seat during observation");
        wrong=good;++wrong.roster.key.book;
        Check(wrong.Observe()==Attachment::Released,"old encounter binding");
        wrong=good;wrong.roster.peerKilled=false;
        Check(wrong.Observe()==Attachment::Released,"peer absent without positive death");
        wrong=good;wrong.roster.killed=true;
        Check(wrong.Observe()==Attachment::Released,"local death already confirmed");
        wrong=good;++wrong.seen.move.guestId;
        Check(wrong.Observe()==Attachment::Released,"the signed episode identifies a different enemy");
        wrong=good;wrong.infected=false;
        Check(wrong.Observe()==Attachment::Released,"another enemy class");
        wrong=good;wrong.seen.move.name=wrong.seen.last.name=wrong.seen.root.name;
        Check(wrong.Observe()==Attachment::Released,"ordinary knife hits retain their existing end behavior");
        ml::Messages stream(ml::Stream::PlayerDodges);
        auto opening=good.seen.move;opening.name=good.seen.root.name;opening.episode=0;opening.phase={};
        good.seen.move.episode=stream.Publish(7,good.seen.started,opening);
        Check(good.seen.move.episode&&stream.Publish(7,good.seen.started+484,good.seen.move)==good.seen.move.episode,
              "the expiry fixture exercises a real published finisher");
        pd::owner=good.seen;pd::observing=true;
        const auto tick=good.seen.started+700;
        const auto step=[&](Id now,Attachment state){
            pd::FinishOwnerPoll(good.seen,r42_root_tests::Link(host,now),7,now,false,{},state,stream);
        };
        step(tick,Attachment::Attached);step(tick+16,Attachment::Unreadable);
        step(tick+16+nr_enemy::LinkFreshMs-1,Attachment::Unreadable);
        Check(pd::owner.finisherHeld,"temporary loss has a bounded recovery window");
        step(tick+16+nr_enemy::LinkFreshMs,Attachment::Unreadable);
        Check(!pd::observing,"unreadable actors cannot keep an episode open indefinitely");
    }
    using namespace std::literals;
    Check(pd::FinisherLifeResult(false,false)=="alive before and after submit"sv&&
          pd::FinisherLifeResult(false,true)=="became dead during submit"sv&&
          pd::FinisherLifeResult(true,true)=="already dead before submit"sv&&
          pd::FinisherLifeResult(true,false)=="life readings disagree"sv&&
          pd::FinisherLifeResult({},false)=="life read incomplete"sv&&pd::FinisherLifeResult(false,{})=="life read incomplete"sv,
          "only two verified native life observations classify the receiver's stock submit");
    std::cout<<"PASS r110 physical finisher end after peer death on both seats\n";
}
}
