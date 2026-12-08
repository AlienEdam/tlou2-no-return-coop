#pragma once
#include "contextual_dodge_motion.hpp"
#include "../src/infected_finisher_order.hpp"

namespace infected_finisher_order_tests {
using namespace contextual_dodge_motion_tests;
namespace order=standalone::infected_finisher_order;
namespace pd=standalone::player_dodge;
namespace hits=standalone::hits;

struct ObserveHealth {
    order::Order& order;
    Id scope, now{};
    const nr_enemy::View& row;
    standalone::guest_combat::Actor body;
    unsigned writes{};
    hits::Observation stock{hits::Health::Alive,{1,7,71,72},0,10.f};
    hits::Observation Inspect(const hits::Event&,const hits::Progress&){return stock;}
    bool Confirm(const hits::Event&,const hits::Observation&){return stock.state==hits::Health::Killed;}
    bool Issue(const hits::Event& e,const hits::Observation&,unsigned amount){
        if(order.HoldsMeasured(scope,now,row,body,e,stock.health))return false;
        stock.health-=amount;stock.state=hits::Health::Killed;++stock.ownDebits;++writes;return true;
    }
};
// Send the same signed measured 10-to-zero wound twice through the production hit receiver.
inline void GuestReceipt(order::Order& fence,Id key,const nr_enemy::View& row,standalone::guest_combat::Actor body,
                         const standalone::r97_melee::Move& final,Id at,bool hitFirst){
    hits::Channel sender,receiver;encounter_join::Digest secret{};secret[0]=61;
    sender.Pair(secret);receiver.Pair(secret);
    const hits::Scope scope{31,32,row.key.run,row.key.encounter};
    const hits::Target target{row.key.spawner,row.key.occurrence,row.peerId,row.key.id};
    sender.Link(scope,false,at-1);receiver.Link(scope,true,at-1);
    Require(sender.QueueMeasured(scope,target,hits::Cause::MeasuredMelee,{10.f,0.f},at-1)!=0,"guest queues the lethal measurement");
    ObserveHealth game{fence,key,at-1,row,body};hits::HostResolver resolver;
    const auto drain=[&](Id time){
        game.now=time;receiver.Link(scope,true,time);receiver.Drain(time,[&](const hits::Event& e,hits::Progress& p){
            return resolver.Step(e,p,game);
        });
    };
    std::vector<std::uint8_t> packet;
    sender.Flush(at-1,[&](hits::Bytes b){packet.assign(b.begin(),b.end());});
    Require(!packet.empty(),"authenticated hit packet");
    if(!hitFirst)fence.Receive(key,at,final,row,true,body);
    const Id receiveAt=hitFirst?at-1:at;
    Require(receiver.Receive(packet,receiveAt),"host receives measured damage");
    drain(receiveAt);
    Require(!game.writes&&!receiver.applied,"receipt waits for the exact knife finish");
    if(hitFirst)fence.Receive(key,at,final,row,true,body);
    auto other=hits::Event{scope,1,target,10.f,hits::Cause::MeasuredBullet};
    other.health={10.f,0.f};
    Require(!fence.HoldsMeasured(key,at,row,body,other,10.f),"bullet damage is independent");
    other.cause=hits::Cause::MeasuredMelee;other.health={20.f,10.f};
    Require(!fence.HoldsMeasured(key,at,row,body,other,10.f),"nonlethal measurement is independent");
    other.cause=hits::Cause::SwitchbladeFinishHealth;other.amount=hits::SwitchbladeFinishAmount;other.health={10.f,0.f};
    Require(!fence.AllowsHealthWrite(key,at,row,body,other,34.f,[]{return true;}),
            "the raw marker still protects a pending introduction on this exact runner");
    fence.Decided(key,at+1,final,true);
    auto end=final;end.ended=true;end.playedMs=125;++end.serial;
    fence.Receive(key,at+125,end,row,true,body);
    Require(receiver.Receive(packet,at+125),"outstanding retransmission accepted");drain(at+125);
    Require(!game.writes,"active paired playback retains the live target");
    drain(at+210);
    Require(receiver.applied==1&&game.writes==1&&game.stock.health==0.f,"actual resolver acknowledges one native health write");
    sender.Link(scope,false,at+211);
    receiver.Flush(at+211,[&](hits::Bytes b){Require(sender.Receive(b,at+211),"guest receives the health receipt");});
    Require(sender.acknowledged==1&&receiver.Receive(packet,at+212),"duplicate after receipt");
    drain(at+212);Require(game.writes==1,"duplicate cannot debit the infected again");
}
inline void Play(const order::KnifeFinish& names,bool receiverHost,bool hitFirst) {
    Fixture f;
    NativeLease route(f,receiverHost);
    const auto key=f.scope.load();
    const bool chest=names.final==order::Recorded[0].final;
    const Id spawn=chest?8410816843716098218ULL:5454861603677196160ULL;
    const Id target=chest?8419393087952807791ULL:14514635994184636453ULL;
    nr_enemy::View row{};
    row.key={route.link.run,route.link.encounter,1,spawn,target,0};
    row.peerId=target+1;row.paired=row.alive=row.peerAlive=true;
    standalone::guest_combat::Actor body{f.enemyHandle,target};
    SignedMoves(route.link,key,!receiverHost,[&](const auto& exchange,const auto&){
        auto m=Opening(0);m.witnessedPair=true;m.spawner=spawn;m.ordinal=row.key.occurrence;
        m.hostId=receiverHost?target:row.peerId;m.guestId=receiverHost?row.peerId:target;
        m.name=nr_runner::Sid("switchblade-light-attack-1");m=exchange(m);
        const auto root=m.name;
        const auto next=[&](Id n){m.phase={root,m.name,m.phase.index+1};m.name=n;m=exchange(m);};
        next(names.intro);
        order::Order fence;fence.Receive(key,1000,m,row,receiverHost,body);
        auto intro=m;
        const Id finalAt=chest?1468:1469;
        unsigned healthWrites=0;bool issued=false;
        const auto damage=[&](Id now){
            if(!issued&&!fence.Holds(key,now,row.key,row.peerId,body)){issued=true;++healthWrites;}
        };
        if(hitFirst)damage(finalAt-1);
        next(names.final);const auto final=m;
        Require(pd::MayYieldToSuccessor(intro,final),"signed immediate finisher can take the queue");
        auto other=final;other.guestId++;
        Require(!pd::MayYieldToSuccessor(intro,other),"no skipping into a different enemy");
        other=final;other.phase.index++;Require(!pd::MayYieldToSuccessor(intro,other),"no missing intermediate stage");
        row.peerAlive=false;row.peerKilled=true;
        Require(fence.AwaitingSuccessor(key,finalAt-1,intro,row,receiverHost,body),"peer death before the final retains its exact signed cursor");
        auto wrongEpisode=intro;wrongEpisode.episode++;
        Require(!fence.AwaitingSuccessor(key,finalAt-1,wrongEpisode,row,receiverHost,body),"another episode cannot retain the cursor");
        fence.Receive(key,finalAt,final,row,receiverHost,body);
        Require(fence.AwaitingSuccessor(key,finalAt,intro,row,receiverHost,body),"a queued immediate successor can pass the old phase");
        if(!hitFirst)damage(finalAt);
        if(receiverHost){
            order::Order exchangeOrder;exchangeOrder.Receive(key,1000,intro,row,true,body);
            GuestReceipt(exchangeOrder,key,row,body,final,finalAt,hitFirst);
        }
        Require(!issued&&fence.AllowsFinal(key,finalAt,final,row,receiverHost,body),"already reported peer death still admits the live infected");
        auto retired=row;retired.alive=false;retired.killed=true;
        Require(!fence.AllowsFinal(key,finalAt,final,retired,receiverHost,body),"never submit on a dead observer body");
        auto recycled=body;recycled.handle.generation++;
        auto newer=row.key;newer.book++;
        Require(!fence.Holds(key+1,finalAt,row.key,row.peerId,body)&&!fence.Holds(key,finalAt,newer,row.peerId,body)&&
                !fence.Holds(key,finalAt,row.key,row.peerId+1,body)&&!fence.Holds(key,finalAt,row.key,row.peerId,recycled),
                "separate encounter, roster generation, peer ID and actor generation are independent");
        m.ended=true;m.playedMs=125;m=exchange(m);
        if(hitFirst)fence.Receive(key,finalAt+125,m,row,receiverHost,body);
        fence.Decided(key,finalAt+10,final,true);
        Require(!fence.AwaitingSuccessor(key,finalAt+11,intro,row,receiverHost,body),"after acceptance the normal finisher end owns playback");
        if(!hitFirst)fence.Receive(key,finalAt+125,m,row,receiverHost,body);
        damage(finalAt+125);Require(!issued,"replica gets local playback time");
        fence.Receive(key,finalAt+190,final,row,receiverHost,body);
        fence.Decided(key,finalAt+190,final,true);
        damage(finalAt+210);damage(finalAt+220);Require(healthWrites==1,"terminal health proceeds once after a retransmission");
        order::Order retry;retry.Receive(key,finalAt,final,row,receiverHost,body);
        Require(retry.Holds(key,finalAt+749,row.key,row.peerId,body)&&!retry.Holds(key,finalAt+750,row.key,row.peerId,body),
                "missing result and end have a bounded wait");
        retry.Decided(key,finalAt+1,final,false);
        Require(!retry.Holds(key,finalAt+2,row.key,row.peerId,body),"stock refusal releases the death");
    });
}
inline void Run(){
    for(const auto& pair:order::Recorded)for(bool host:{true,false})for(bool first:{true,false})Play(pair,host,first);
    for(bool host:{false,true}){
        namespace m=standalone::r97_melee;
        m::Move stage{};stage.name=m::BackHeadStabFinisher;stage.episode=stage.serial=1;
        stage.spawner=200;stage.hostId=201;stage.guestId=202;stage.witnessedPair=true;
        stage.performers=m::NativePair{{stage.name,61,17,0},{stage.name,62,19,1}};
        nr_enemy::View row{};row.key={1,2,3,200,host?201ull:202ull,0};row.peerId=host?202:201;
        row.paired=row.alive=row.peerKilled=true;
        const standalone::guest_combat::Actor actor{{0x1000,8},row.key.id};
        order::Order fence;
        const auto playing=[&](Id now){return fence.PlayingDeath(5,now,row.key,row.peerId,actor);};
        fence.Receive(5,1000,stage,row,host,actor);
        Require(!playing(1000),"an offer alone cannot keep the victim alive");
        fence.Decided(5,1001,stage,true);
        for(unsigned n=1;n<=9;++n){
            stage.phase={stage.name,stage.name,n};++stage.serial;
            const Id at=1000+400*n;
            fence.Receive(5,at,stage,row,host,actor);
            Require(playing(at),"fresh ordered owner samples retain the identified finisher");
        }
        Require(!fence.PlayingDeath(5,4610,row.key,row.peerId,{{0x1000,9},row.key.id}),"a recycled victim is independent");
        Require(!playing(5000),"continuations cannot move the four-second ceiling");
        stage.ended=true;++stage.serial;
        fence.Receive(5,4620,stage,row,host,actor);
        Require(!playing(4620),"a matching owner END hands back immediately");
    }
    std::puts("PASS r316 owner finisher continues through mirror death on both seats with a fixed handover deadline");
    std::puts("PASS r119 recorded chest and neck finishers before terminal damage in both delivery orders on both observers");
}
}
