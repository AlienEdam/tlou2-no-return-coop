#pragma once
#include "tests_r144_runner_opening_frames.hpp"

namespace runner_strike_frame_tests {
using namespace contact_frame_tests;
constexpr Id windup=0x09fb8fc5557ba51bULL, strike=0xb95b3c9ad7f94698ULL;
constexpr Id follow=0x1f3a601e8cd977e7ULL, reaction=0xae8998c235d2da8bULL;
// Positions of the two bodies at P2's first Shipyard strike. The selection
// frames below are independent fixture inputs. The r144 game never saved them.
constexpr nr_enemy::Pose runner{{403.764099f,1.742445f,238.204407f},{0,0,0,1}};
constexpr nr_enemy::Pose player{{402.732147f,1.741292f,239.233505f},{0,0,0,1}};
constexpr Frames inputs{{{403.81f,1.75f,238.24f},{0,.6f,0,.8f}},
                        {{403.53f,1.79f,238.48f},{0,-.8f,0,.6f}}};
inline void Exercise(bool ownerHost,bool modern){
    Fixture f;NativeLease lease(f,!ownerHost);SetInfected(f);
    auto observer=lease.link,owner=observer;owner.host=ownerHost;
    const Id scope=f.scope,now=owner.at,local=ownerHost?7100:8100,other=ownerHost?8100:7100;
    const auto physical=Address(f.physical.object),enemy=Address(f.enemy),partner=f.actor,action=Address(f.action);
    nr_enemy::View view{};view.key={owner.run,owner.encounter,1,standalone::runner_swing::Spawner,local,0};
    view.peerId=other;view.paired=view.peerAlive=view.alive=true;
    Put(physical+0xc0,Id{701});Put(enemy+0xc0,local);
    SetPose(physical+0x100,player);SetPose(enemy+0x100,runner);
    const vr::Pair source{view.key,other,{f.enemyHandle,local},{f.physical.handle,701},enemy,physical};
    melee::Messages tx(true),rx(true);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto digest=sign(bytes);return std::equal(tag.begin(),tag.end(),digest.begin(),digest.end());};
    const auto receiveOwner=[&](auto bytes){return tx.Receive(bytes,owner,scope,now,verify);};
    rx.Send(observer,scope,now,sign,receiveOwner,true,false,false,false,false,false,false,true,modern);
    Require(tx.SupportsRunnerOpeningFrames(scope)&&tx.SupportsRunnerStrikeFrames(scope)==modern,"independent negotiation for strike inputs");
    const auto transfer=[&](const melee::Move& move,Id when,size_t size){
        Require(tx.Publish(scope,when,move)!=0,"physical stage queued");
        std::vector<std::uint8_t> packet;
        const auto save=[&](auto bytes){packet.assign(bytes.begin(),bytes.end());return true;};
        tx.Send(owner,scope,when,sign,save);
        Require(packet.size()==size,"expected signed phase size");
        auto corrupt=packet;corrupt.back()^=1;rx.Receive(corrupt,observer,scope,when,verify);
        auto foreign=observer;++foreign.encounter;rx.Receive(packet,foreign,scope,when,verify);
        melee::Move got{},duplicate{};Require(!rx.Take(scope,when,got),"rejected foreign or corrupt stage");
        rx.Receive(packet,observer,scope,when,verify);rx.Receive(packet,observer,scope,when,verify);
        Require(rx.Take(scope,when,got)&&!rx.Take(scope,when,duplicate),"one authenticated stage survived duplicated delivery");
        const auto acknowledge=[&](auto bytes){return tx.Receive(bytes,owner,scope,when,verify);};
        rx.Send(observer,scope,when,sign,acknowledge);
        return got;
    };
    auto opening=melee::ActionOf(view,owner,windup,true,false);
    opening.contactFrames=Frames{runner,player};
    opening=transfer(opening,now,180);
    f.SetAction(strike,directionLineage);
    vr::OpeningAction selection{};selection.definition=Address(f.definition);
    selection.actors[0]=f.enemyHandle;selection.actors[1]=f.physical.handle;SetFrames(selection,inputs);
    const auto captured=vr::ReadStrikeSelection(source,&selection);Require(captured==inputs,"two original ordered input poses survived capture");
    auto wrong=selection;wrong.actors[1]=f.replica.handle;Require(!vr::ReadStrikeSelection(source,&wrong),"wrong victim");
    wrong=selection;wrong.actors[2]=f.replica.handle;Require(!vr::ReadStrikeSelection(source,&wrong),"extra actor");
    wrong=selection;Put(Address(wrong)+0x60,3.f);Require(!vr::ReadStrikeSelection(source,&wrong),"relative selection");
    SetFrames(selection,{}); // The original constructor reused its input.
    const vr::Action root{action-16,windup,rootLineage,1},hit{action,strike,directionLineage,2};
    melee::Move first{};
    Require(vr::AdvanceOwner(opening,root,directionLineage,hit,first)&&!first.contactFrames&&melee::RunnerFirstStrike(first),"accepted strike discards old windup values");
    first.contactFrames=captured;
    auto bad=first;bad.ended=true;Require(!tx.Publish(scope,now,bad),"cannot attach strike frames to END");
    bad=first;bad.phase.previous=strike;Require(!tx.Publish(scope,now,bad),"unrelated preceding move");
    bad=first;bad.contactFrames->secondary.rotation={};Require(!tx.Publish(scope,now,bad),"invalid orientation");
    const auto received=transfer(first,now+1,modern?200:144);
    Require(received.name==strike&&received.episode==opening.episode&&received.phase==first.phase&&
            received.contactFrames==(modern?captured:std::nullopt),"legacy/current receive the identical named phase for their mapped runner");
    vr::RunnerContact contact;contact.scope=scope;contact.pair=source;contact.parent=hit;
    vr::Lineage child=directionLineage;++child.step;
    contact.follow={action+16,follow,child,3};contact.reaction={action+32,reaction,child,4};
    melee::Move landed{};
    Require(contact.Advance(scope,source,first,hit,landed)&&landed.runnerReaction==reaction&&!landed.contactFrames,
            "the later follow-through and victim reaction do not inherit strike pose inputs");

    view.key.id=other;Put(enemy+0xc0,other);
    const vr::Pair copy{view.key,local,{f.enemyHandle,other},f.proof.player,enemy,partner};
    auto copyEnemy=runner;copyEnemy.position={403.425720f,1.738768f,238.539001f};
    auto copyPlayer=player;copyPlayer.position={402.731720f,1.740498f,239.234177f};
    SetPose(enemy+0x100,copyEnemy);SetPose(partner+0x100,copyPlayer);
    for(bool idle:{false,true}){
        selection={};selection.definition=Address(f.definition);selection.actors[0]=f.enemyHandle;selection.actors[1]=f.replica.handle;
        SetFrames(selection,{copyEnemy,copyPlayer});Put(Address(selection)+0x3c0,vr::Lineage{});
        const auto untouched=selection;
        vr::Replay request{observer,scope,received,copy};request.preparedOpening=&selection;request.previous=root;
        vr::IdleRunnerSwing idleReading{};if(idle)request.idleSwing=&idleReading;
        unsigned calls{};
        const auto start=[&](void* args){
            auto expected=selection;if(modern)SetFrames(expected,inputs);
            if(!idle)Put(Address(expected)+0x3c0,directionLineage);
            Require(!std::memcmp(args,&expected,sizeof(expected)),"stock received both signed poses and its own local actors and lineage");
            ++calls;return action;
        };
        const auto chosen=[&](void* args){
            if(request.idleSwing)return start(args);
            return vr::CommitPhase(reinterpret_cast<std::uintptr_t>(args),root,[&]{return std::optional{root};},[&]{return start(args);});
        };
        Require(!vr::SubmitSelected(request,&selection,[]{return false;},chosen),"lost participants cannot start");
        Require(vr::SubmitSelected(request,&selection,[]{return true;},chosen)==action&&request.usedRunnerFrames==modern&&
                !vr::SubmitSelected(request,&selection,[]{return true;},chosen)&&calls==1&&
                !std::memcmp(&untouched,&selection,sizeof(selection)),"one native construction; local template restored");
    }
    if(ownerHost&&modern){
        vr::GuestEnemyChain chain;chain.Open(scope,copy,opening,root);
        vr::HostRoot mirror;mirror.scope=scope;mirror.pair=copy;mirror.episode=opening.episode;
        mirror.action=root;mirror.signedStage=opening;
        Require(!chain.NaturalStrikeInputs(scope,copy,strike,now)&&chain.TrackHostPhase(scope,copy,received,mirror,now),"natural selection waits only for an actual signed input");
        Require(chain.Permits(scope,copy,strike,root,directionLineage)&&chain.NaturalStrikeInputs(scope,copy,strike,now)==received&&
                !chain.NaturalStrikeInputs(scope,copy,strike,now+501),"exact timely strike known before stock starts");
        bool used=false;
        Require(vr::StartWithRunnerFrames(received,copy,&selection,used,[&](void* args){
            const auto actual=vr::ReadStrikeSelection(copy,args);Require(actual==inputs,"natural guest continuation used both frames");
            return action;
        })==action&&used,"one natural start");
        Require(chain.Observe(scope,opening.episode,copy,root,directionLineage,hit)&&!chain.NaturalStrikeInputs(scope,copy,strike,now),
                "the action already in progress cannot be restarted or repositioned");
        selection.actors[2]=f.physical.handle;used=false;
        Require(vr::StartWithRunnerFrames(received,copy,&selection,used,[&](void* args){Require(args==&selection,"extra actor keeps local selection");return action;})==action&&!used,
                "unsupported selection preserves its native input");
    }
    auto next=owner;++next.encounter;tx.Send(next,scope+1,now+2,sign,receiveOwner);
    Require(!tx.SupportsRunnerStrikeFrames(scope+1),"encounter resets strike negotiation");
}
inline void Run(){
    for(bool ownerHost:{false,true})for(bool modern:{false,true})Exercise(ownerHost,modern);
    std::puts("PASS r157 signed runner first-strike inputs through idle, chained and natural starts on both observer roles");
}
}
