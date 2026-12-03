#pragma once
#include "tests_r157_runner_strike_frames.hpp"

// R159: once both PCs advertise it, every published enemy stage carries the two inputs of the
// owner's own stock selection (Vestige's base message does this for each action start), not only
// a runner's opening and first strike. Bodies and inputs reuse the r157 Shipyard fixture; the
// clicker opening and the second chained swing are modeled stages, not recorded ones.
namespace generic_stage_input_tests {
using namespace runner_strike_frame_tests;
inline void Exercise(bool ownerHost,bool modern){
    Fixture f;NativeLease lease(f,!ownerHost);SetInfected(f);
    auto observer=lease.link,owner=observer;owner.host=ownerHost;
    const Id scope=f.scope,now=owner.at,local=ownerHost?7100:8100,other=ownerHost?8100:7100;
    const auto physical=Address(f.physical.object),enemy=Address(f.enemy),partner=f.actor,action=Address(f.action);
    nr_enemy::View view{};view.key={owner.run,owner.encounter,1,standalone::runner_swing::Spawner,local,0};
    view.peerId=other;view.paired=view.peerAlive=view.alive=true;
    Put(physical+0xc0,Id{701});Put(enemy+0xc0,local);
    SetPose(physical+0x100,player);SetPose(enemy+0x100,runner);
    melee::Messages tx(true),rx(true);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto digest=sign(bytes);return std::equal(tag.begin(),tag.end(),digest.begin(),digest.end());};
    const auto receiveOwner=[&](auto bytes){return tx.Receive(bytes,owner,scope,now,verify);};
    // The receiver advertises every earlier capability. Only the r159 one varies.
    rx.Send(observer,scope,now,sign,receiveOwner,true,true,true,true,false,true,true,true,true,modern);
    Require(tx.SupportsRunnerStrikeFrames(scope)&&tx.SupportsRunnerContacts(scope)&&tx.SupportsGenericInputFrames(scope)==modern,
            "generic stage inputs are negotiated separately from the r157 runner subset");
    Require(!rx.SupportsGenericInputFrames(scope),"each direction is negotiated by its own receiver");
    const auto transfer=[&](const melee::Move& move,Id when,size_t size){
        Require(tx.Publish(scope,when,move)!=0,"owner stage queued");
        std::vector<std::uint8_t> packet;
        const auto save=[&](auto bytes){packet.assign(bytes.begin(),bytes.end());return true;};
        tx.Send(owner,scope,when,sign,save);
        Require(packet.size()==size,"expected signed stage size");
        auto corrupt=packet;corrupt.back()^=1;rx.Receive(corrupt,observer,scope,when,verify);
        melee::Move got{},duplicate{};Require(!rx.Take(scope,when,got),"corrupt stage rejected");
        rx.Receive(packet,observer,scope,when,verify);rx.Receive(packet,observer,scope,when,verify);
        Require(rx.Take(scope,when,got)&&!rx.Take(scope,when,duplicate),"one authenticated stage survived duplicated delivery");
        const auto acknowledge=[&](auto bytes){return tx.Receive(bytes,owner,scope,when,verify);};
        rx.Send(observer,scope,when,sign,acknowledge);
        return got;
    };

    // 1. An opening outside the runner subset: the clicker frenzy announcement.
    auto frenzy=melee::ActionOf(view,owner,melee::FrenzyAnnounce,true,false);
    frenzy.contactFrames=inputs;
    Require(melee::UsableNpcInputFrames(frenzy)&&!melee::ValidRunnerInputFrames(frenzy),"modeled opening is outside the r157 subset");
    if(!modern){
        Require(!tx.Publish(scope,now,frenzy),"a legacy peer is never sent inputs outside the runner subset");
        frenzy.contactFrames.reset();
    }
    const auto gotFrenzy=transfer(frenzy,now,modern?180:124);
    Require(gotFrenzy.name==melee::FrenzyAnnounce&&!gotFrenzy.phase.index&&
            gotFrenzy.contactFrames==(modern?std::optional{inputs}:std::nullopt),"opening and both inputs arrive intact");
    if(modern){
        auto bad=gotFrenzy;bad.ended=true;Require(!tx.Publish(scope,now,bad),"an END never carries inputs");
        bad=gotFrenzy;bad.contactFrames->primary.rotation={};Require(!tx.Publish(scope,now,bad),"invalid orientation");
        bad=gotFrenzy;bad.witnessedPair=true;Require(!melee::UsableNpcInputFrames(bad),"player actions keep their own channel");
    }

    // 2. A runner chain: opening, first strike, the signed contact with its reaction, and a later swing.
    auto opening=transfer(melee::ActionOf(view,owner,windup,true,false),now+1,124);
    melee::Move first=opening;first.name=strike;first.phase={windup,windup,1};first.contactFrames=inputs;
    Require(melee::RunnerFirstStrike(first),"fixture first strike");
    const auto gotFirst=transfer(first,now+2,200);
    Require(gotFirst.contactFrames==inputs,"r157 first strike unchanged for both peers");
    melee::Move landed=gotFirst;landed.name=follow;landed.runnerReaction=reaction;landed.phase={windup,strike,2};landed.contactFrames=inputs;
    Require(melee::ValidVictimPhase(landed)&&melee::UsableNpcInputFrames(landed),"signed contact phase");
    if(!modern){
        Require(!tx.Publish(scope,now+3,landed),"legacy contact phase cannot carry inputs");
        landed.contactFrames.reset();
    }
    const auto gotLanded=transfer(landed,now+3,modern?208:152);
    Require(gotLanded.runnerReaction==reaction&&gotLanded.phase==landed.phase&&
            gotLanded.contactFrames==(modern?std::optional{inputs}:std::nullopt),"208-byte contact phase keeps its reaction and inputs");
    melee::Move second=gotFirst;second.name=windup;second.phase={windup,strike,2};second.contactFrames=inputs;
    Require(melee::ValidVictimPhase(second)&&!melee::ValidRunnerInputFrames(second),"modeled chained swing is outside the r157 subset");
    if(!modern)second.contactFrames.reset();
    const auto gotSecond=transfer(second,now+4,modern?200:144);
    Require(gotSecond.contactFrames==(modern?std::optional{inputs}:std::nullopt),"chained stage carries its own inputs");

    // 3. The observer places both inputs on its own prepared copy of the opening.
    view.key.id=other;Put(enemy+0xc0,other);
    const vr::Pair copy{view.key,local,{f.enemyHandle,other},f.proof.player,enemy,partner};
    auto copyEnemy=runner;copyEnemy.position={403.425720f,1.738768f,238.539001f};
    auto copyPlayer=player;copyPlayer.position={402.731720f,1.740498f,239.234177f};
    SetPose(enemy+0x100,copyEnemy);SetPose(partner+0x100,copyPlayer);
    f.SetAction(melee::FrenzyAnnounce,rootLineage);
    vr::OpeningAction selection{};selection.definition=Address(f.definition);
    selection.actors[0]=f.enemyHandle;selection.actors[1]=f.replica.handle;SetFrames(selection,{copyEnemy,copyPlayer});
    const auto untouched=selection;
    {
        vr::Replay request{observer,scope,gotFrenzy,copy};request.preparedOpening=&selection;
        const auto placed=vr::genericInputsPlaced.load();
        const auto start=[&](void* args){
            auto expected=selection;if(modern)SetFrames(expected,inputs);
            Require(!std::memcmp(args,&expected,sizeof(expected)),"stock received both owner inputs with its own local actors");
            return action;
        };
        Require(vr::SubmitSelected(request,&selection,[]{return true;},start)==action&&request.usedRunnerFrames==modern&&
                !vr::SubmitSelected(request,&selection,[]{return true;},start)&&!std::memcmp(&untouched,&selection,sizeof(selection)),
                "one native construction; local template restored");
        Require(vr::genericInputsPlaced.load()==placed+(modern?1u:0u),"placement outside the runner subset is counted");
    }
    if(!ownerHost||!modern){
        auto next=owner;++next.encounter;tx.Send(next,scope+1,now+5,sign,receiveOwner);
        Require(!tx.SupportsGenericInputFrames(scope+1),"encounter resets generic negotiation");
        return;
    }

    // 4. The guest's own natural continuation uses the signed inputs of the exact next stage only.
    f.SetAction(strike,directionLineage);
    const vr::Action root{action-16,windup,rootLineage,1},hit{action,strike,directionLineage,2};
    vr::GuestEnemyChain chain;chain.Open(scope,copy,opening,root);
    vr::HostRoot mirror;mirror.scope=scope;mirror.pair=copy;mirror.episode=opening.episode;mirror.action=root;mirror.signedStage=opening;
    Require(chain.TrackHostPhase(scope,copy,gotFirst,mirror,now)&&chain.Permits(scope,copy,strike,root,directionLineage),"first strike tracked");
    Require(!chain.NaturalPhaseInputs(scope,copy,windup,now),"a later stage waits for the strike to start here");
    Require(chain.Observe(scope,opening.episode,copy,root,directionLineage,hit),"local strike observed");
    Require(!chain.NaturalPhaseInputs(scope,copy,windup,now),"no signed next stage yet");
    Require(chain.TrackHostPhase(scope,copy,gotSecond,mirror,now+4),"owner's chained swing tracked");
    Require(chain.NaturalPhaseInputs(scope,copy,windup,now+4)==gotSecond,"exact timely next stage supplies its inputs");
    Require(!chain.NaturalPhaseInputs(scope,copy,strike,now+4),"a different local selection keeps its own inputs");
    Require(!chain.NaturalPhaseInputs(scope,copy,windup,now+505),"stale signed stage is ignored");
    f.SetAction(windup,rootLineage);
    vr::OpeningAction chained{};chained.definition=Address(f.definition);
    chained.actors[0]=f.enemyHandle;chained.actors[1]=f.replica.handle;SetFrames(chained,{copyEnemy,copyPlayer});
    bool used=false;
    Require(vr::StartWithRunnerFrames(gotSecond,copy,&chained,used,[&](void* args){
        Require(vr::ReadStrikeSelection(copy,args)==inputs,"natural guest continuation used both owner inputs");
        return action;
    })==action&&used,"one natural chained start");
    const auto unplaced=vr::genericInputsUnplaced.load();
    chained.actors[2]=f.physical.handle;used=false;
    Require(vr::StartWithRunnerFrames(gotSecond,copy,&chained,used,[&](void* args){Require(args==&chained,"extra actor keeps local selection");return action;})==action&&
            !used&&vr::genericInputsUnplaced.load()==unplaced+1,"unsupported selection preserves its native input and is counted");
}
inline void Run(){
    for(bool ownerHost:{false,true})for(bool modern:{false,true})Exercise(ownerHost,modern);
    std::puts("PASS r159 owner inputs for every enemy stage: negotiation, wire, prepared openings and natural continuations on both roles");
}
}
