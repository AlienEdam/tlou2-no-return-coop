// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/partner_health.hpp"
#include "../src/partner_ownership.hpp"
#include "../src/coop_death_scene.hpp"
#include <stdexcept>
#include <iostream>

namespace partner_health_tests {
namespace health=standalone::partner_health;
namespace revive=standalone::coop_revive;
using health::Operation;
inline void Require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
inline void MissingTask(){
    namespace life=standalone::partner_ownership;
    using life::Action;
    struct Handle {std::uintptr_t slot{};unsigned generation{};bool operator==(const Handle&)const=default;};
    struct Place {unsigned node{},sub{},start{};bool operator==(const Place&)const=default;};
    const Handle owner{8,11},copy{16,27};
    const Place encounter{11,12,13};
    const auto step=[&](Place place,Handle local,bool leaving=false,bool hub=false,unsigned ticket=77){
        return life::Decide(true,leaving,hub,ticket,77,13,0,local,owner,true,place,encounter);
    };
    Require(step(encounter,owner)==Action::Publish&&step({},owner)==Action::Keep&&
            step({},{})==Action::Keep&&step(encounter,owner)==Action::Publish,"missing task retired live body");
    Require(step({},owner,true)==Action::Clear&&step({},owner,false,true)==Action::Clear&&
            step({},owner,false,false,78)==Action::Clear&&step({},{8,12})==Action::Clear,"transition kept old authority");
    const auto gone=[&](unsigned generation,unsigned flags,bool missing,bool moving){
        unsigned reads{};
        return life::Removed(copy,[&](std::uintptr_t address,auto& value){
            if(missing)return false;
            if(address==24)value=static_cast<std::remove_reference_t<decltype(value)>>(++reads==2&&moving?80:64);
            else if(address==64+0x94)value=static_cast<std::remove_reference_t<decltype(value)>>(generation);
            else if(address==64+0x0c)value=static_cast<std::remove_reference_t<decltype(value)>>(flags);
            else return false;
            return true;
        });
    };
    Require(!gone(27,0,false,false)&&!gone(27,1,true,false)&&!gone(28,0,false,true)&&
            gone(28,0,false,false)&&gone(27,1,false,false),"read miss, relocation or verified removal confused");
    std::cout<<"PASS r527 task miss and recovery retain ownership until verified retirement, replacement or travel\n";
}
inline void MovingPools(){
    using health::Id;
    constexpr Id a=0x10000,b=0x20000;
    // Resolve A successfully. Move its handle at the first pointer read,
    // preserving the secondary and optionally replacing the primary.
    for(bool unreadable:{false,true})for(bool replace:{false,true}){
        for(Id target:{10,20,21,30,40}){
            Id current=a,checked{};
            const health::Pools pools{replace?30u:20u,21,100,10};
            health::InspectPools(target,[&]{return current;},[&](Id at,Id& value){
                if(at<b){
                    current=b;
                    value=0;
                    return !unreadable;
                }
                value=at==b+0x610?pools.primary:pools.secondary;
                return true;
            },[&](Id body){checked=body;return true;});
            Require(current==b&&checked==(pools.Owns(target)?b:0),"missed relocated pool or checked detached target");
        }
    }
    for(Id target:{20,21}){
        unsigned faults=0,checks=0;
        health::InspectPools(target,[&]{return a;},[&](Id at,Id& value){
            value=at==a+0x610?20:21;
            return value!=target||faults++!=0;
        },[&](Id body){++checks;return body==a;});
        Require(faults==2&&checks==1,"single unreadable target skipped retry");
    }
    // The target can match while a seat read fails. Repeat the full
    // validation. A rejected check alone must never grant a hold.
    for(bool recover:{false,true}){
        unsigned checks=0;
        bool held=false;
        health::InspectPools(21,[&]{return a;},[&](Id at,Id& value){
            value=at==a+0x610?20:21;
            return true;
        },[&](Id){held=++checks==2&&recover;return held;});
        Require(checks==2&&held==recover,"failed seat check skipped or authorized the retry");
    }
    std::cout<<"PASS r527 in-call relocation retries cleared and unreadable pools, detached and foreign writes pass\n";
}
inline void Run(){
    MissingTask();
    MovingPools();
    for(bool host:{false,true}){
        health::Gate gate{{100,11,1000,{10,11,100,0}},{200,186711,2000,{20,21,100,0}},100,11,200,186711,true,false};
        const auto blocks=[&](health::Id pool,Operation op,float value){
            return gate.Protect(pool)&&health::Withhold(op,value);
        };
        for(const auto pool:{20u,21u}){
            Require(blocks(pool,Operation::Debit,2000)&&blocks(pool,Operation::Debit,1)&&
                blocks(pool,Operation::Set,0)&&blocks(pool,Operation::Set,-1),"local lethal route");
            Require(!blocks(pool,Operation::Reaction,2000)&&!blocks(pool,Operation::Set,40)&&
                !blocks(pool,Operation::Debit,-5),"reaction or positive restore suppressed");
        }
        // Replay the archived 2,000-point debit and its zero-setter path.
        const auto apply=[&](bool retained){
            int hp=100;
            if(!retained||!blocks(20,Operation::Debit,2000)){
                if(!retained||!blocks(20,Operation::Set,0))hp=0;
            }
            return hp;
        };
        Require(apply(false)==0&&apply(true)==100,"hit 92 escaped owner protection");
        gate.partner.body=4000;gate.partner.pools={30,31,100,10};
        Require(!gate.Protect(20)&&gate.Protect(30)&&gate.Protect(31),"relocated copy or stale component");
        for(auto pool:{0u,10u,11u,40u})Require(!gate.Protect(pool),"unrelated, physical or empty pool");
        ++gate.partner.generation;
        Require(!gate.Protect(30),"recycled handle");
        ++gate.partnerGeneration;
        gate.local.pools.secondary=31;
        Require(!gate.Protect(31),"shared physical pool");
        gate.encounter=false;
        Require(!gate.Protect(30),"outside encounter");
        gate.encounter=true;
        revive::View view{};
        auto& room=view.deathRoom;
        room.link={51,52,3,1,42,true,host,true};room.generation=9;room.bodies={99,100};
        view.terminal=true;
        const auto authorized=[&]{return health::OwnerTerminal(standalone::coop_death::From(view),room.link,room.bodies);};
        Require(!authorized(),"uncommitted local terminal");
        view.deathVerdict.episodes={91,92};
        view.deathVerdict.cause=host?revive::Cause::HostOut:revive::Cause::GuestOut;
        Require(!authorized(),"physical death authorized a partner death");
        view.deathVerdict.cause=host?revive::Cause::GuestOut:revive::Cause::HostOut;
        Require(authorized(),"signed partner terminal ignored");
        auto foreign=room.link;++foreign.joinBoot;
        Require(!health::OwnerTerminal(standalone::coop_death::From(view),foreign,room.bodies),"foreign signed room");
        for(unsigned i:{0u,1u}){
            auto replaced=room.bodies;++replaced[i];
            Require(!health::OwnerTerminal(standalone::coop_death::From(view),room.link,replaced),"replacement inherited verdict");
        }
        view.deathVerdict.cause=revive::Cause::BothDown;
        gate.signedTerminal=authorized();
        Require(!gate.Protect(30),"signed team terminal blocked");
        view.deathVerdict={};view.terminal=false;view.remoteDown=true;view.remoteEpisode=92;
        gate.signedTerminal=authorized();
        Require(gate.Protect(30)&&view.remoteDown,"down presentation licensed local death");
    }
    std::cout<<"PASS r527 both partner seats protect current pools across relocation, reactions and signed down or terminal states\n";
    health::Journal journal;
    journal.Update([](health::Evidence& e){
        const health::Pools before{30,31,100,12},after{30,31,0,0};
        const health::Write hit{92,30,20,before,after,2000,"debit","unverified encounter"};
        e.current={45958,11,186711,31751,false,false,42409400,31751};
        e.Lost(11,186711,1,hit);
        e.current.live=true;
        e.Lost(11,186710,2,hit);
        e.Lost(11,186711,42409453,hit);
        e.Lost(11,186711,42409454,hit);
        e.Placement(11,186711,++health::eventOrder,45959,31752,"AliveAtFrame refused");
        e.Placement(11,186711,++health::eventOrder,45960,31753,"placed");
        e.Visibility(false,false,3,100,"none",false);
        e.Visibility(true,true,4,100,"none",false);
        e.Visibility(true,false,42409455,1234,"stock HUD root visibility",false);
        e.Visibility(true,false,42409999,5678,"stock HUD cleanup",true);
    });
    const auto json=journal.Status();
    for(const auto word:{"\"hit\":92,","\"frame\":45958,","\"tick\":42409453,","\"generation\":186711,",
          "\"ownerSequence\":31751,","\"cachedMatch\":false","\"primary\":[100,0]","\"secondary\":[12,0]",
          "\"debit\":2000,","\"decision\":\"unverified encounter\"","\"nextFrame\":45959,","\"nextSequence\":31752,",
          "\"nextPlacement\":\"AliveAtFrame refused\"","\"caller\":1234,","\"seat\":\"guest\"","\"terminal\":false"})
        Require(json.find(word)!=std::string::npos,word);
    health::Evidence frame{};
    frame.Sample({1,12,9,5,true,true,1},1,{50,60,100,0},50);
    frame.Sample({2,12,9,6,true,true,2},2,{51,60,0,0},50);
    Require(!frame.zero.tick,"component replacement invented a death");
    frame.Sample({3,12,9,7,true,true,3},3,{51,60,40,0},51);
    frame.Sample({4,12,9,8,true,true,4},4,{51,60,0,0},51);
    frame.Visibility(true,false,5,98,"stock HUD cleanup",true);
    Require(frame.zero.tick==4&&frame.hidden.terminal&&frame.hidden.clock.host,"unseen writer or terminal HUD transition");
    health::Evidence order{};
    const health::Write loss{92,30,20,{30,31,100,12},{30,31,0,0},2000,"debit","unverified"};
    health::Evidence known{};
    known.Sample({45958,11,186711,31751,false,true,42409400},42409401,loss.before,30);
    known.Lost(11,186711,42409453,loss);
    known.Begin(45959,11,186711);
    known.Sample({45960,11,186711,31754,false,true,42409900},42409901,loss.after,30);
    Require(known.zero.write.hit==92&&known.zero.tick==42409453&&!known.rediscoveredAt,"hit 92 counted twice");
    known.Sample({45961,11,186711,31755,false,true,42409910},42409911,loss.before,30);
    known.Begin(45962,11,186711);
    known.Sample({45963,11,186711,31758,false,true,42410400},42410401,loss.after,30);
    Require(known.zero.tick==42409453&&known.rediscoveredAt==42410401&&known.priorFrame==45961,
            "known first zero hid a later unseen loss");
    std::cout<<"PASS r527 hit 92 survives a gap without hiding a later unknown loss after recovery\n";
    order.Sample({10,42,7,81,true,true,100},100,loss.before,30);
    order.Lost(42,7,451,loss);
    Require(!order.zero.tick,"long frame reused expired owner");
    order.Begin(11,42,7);
    order.Lost(42,7,452,loss);
    Require(!order.zero.tick&&!order.current.live&&!order.current.sequence&&order.current.lastSequence==81,"early return reused live sample");
    order.Sample({12,42,7,85,true,true,500},501,loss.after,30);
    Require(!order.zero.tick&&order.rediscoveredAt==501&&order.priorFrame==10&&order.rediscovered.sequence==85,
            "rediscovery attributed zero to resumed owner");
    health::Evidence stalled{};
    stalled.Sample({10,42,7,81,true,true,100},100,loss.before,30);
    stalled.Sample({11,42,7,82,true,true,500},501,loss.after,30);
    Require(!stalled.zero.tick&&stalled.rediscoveredAt==501,"long frame bridged owner expiry");
    order.Sample({13,42,7,86,true,true,502},502,loss.before,30);
    const auto beforeHit=++health::eventOrder;
    order.Lost(42,7,503,loss);
    order.Placement(42,7,beforeHit,12,85,"placed");
    order.Placement(43,7,++health::eventOrder,13,86,"placed");
    order.Placement(42,8,++health::eventOrder,13,86,"placed");
    Require(order.zero.tick==503&&!order.zero.exit,"late hit or foreign placement");
    order.Begin(13,43,8);
    Require(std::string_view(order.zero.exit)=="retired","immediate rebind failed to retire");
    Require(std::string_view(health::Outcome(true,true,true,false))=="final position mismatch"&&
            std::string_view(health::Outcome(false,false,true,true))=="life refused before publication","placement outcome");
    std::cout<<"PASS r527 owner expiry, late hit, foreign placement, retirement and final position mismatch\n";
    std::cout<<"PASS r527 first live-owner zero, both pools, next placement exit and first HUD hide retain their own clock and caller\n";
}
}
