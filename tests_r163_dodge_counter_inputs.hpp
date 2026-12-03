#pragma once
#include "tests_r142_dodge_inputs.hpp"

namespace dodge_counter_input_tests {
using namespace dodge_input_tests;

inline void CheckCounter(bool host,bool modern,bool exact,bool witnessed){
    Fixture f;NativeLease native(f,!host);
    struct Restore {pd::Owner value=pd::owner;bool observing=pd::observing;
        ~Restore(){pd::owner=value;pd::observing=observing;}} restore;
    SetInfected(f);
    auto observer=native.link,sender=observer;sender.host=host;
    const Id scope=f.scope,now=sender.at,peer=enemyId+10000;
    const auto physical=Address(f.physical.object),enemy=Address(f.enemy),action=Address(f.action);
    Put(physical+0xc0,Id{701});
    nr_enemy::View view{};view.key={sender.run,sender.encounter,1,8410816843716098218ULL,enemyId,0};
    view.peerId=peer;view.alive=view.peerAlive=view.paired=true;
    const pd::Pair owned{view.key,peer,{f.physical.handle,701},f.proof.enemy,physical,enemy};
    auto back=Opening(0);back.spawner=view.key.spawner;back.ordinal=view.key.occurrence;
    back.hostId=host?enemyId:peer;back.guestId=host?peer:enemyId;back.name=melee::DodgeBack;
    const Id rootName=witnessed?policeDodge:melee::PlayerDodgeRoot;
    back.witnessedPair=witnessed;back.phase={rootName,rootName,1};
    melee::Messages tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto expected=sign(bytes);return tag.size()==expected.size()&&std::equal(tag.begin(),tag.end(),expected.begin());};
    const auto offer=[&](auto bytes){return tx.Receive(bytes,sender,scope,now,verify);};
    if(modern)rx.Send<melee::PlayerCatalogue::IncludeDodgeCounterFrames>(observer,scope,now,sign,offer,true);
    else rx.Send<melee::PlayerCatalogue::IncludeBackHeadStab>(observer,scope,now,sign,offer,true);
    Require(tx.SupportsDodgeCounterFrames(scope)==modern&&tx.SupportsBackHeadStab(scope)&&
            !tx.SupportsDodgeCounterFrames(scope+1),"counter geometry needs the new scoped player capability");

    auto opening=back;opening.name=rootName;opening.phase={};
    back.episode=tx.Publish(scope,now,opening);
    Require(back.episode&&tx.Publish(scope,now,back)==back.episode,"publish the opening and back-dodge stage");
    const auto seed=[&](auto bytes){return rx.Receive(bytes,observer,scope,now,verify);};
    for(Id expected:{rootName,melee::DodgeBack}){
        tx.Send(sender,scope,now,sign,seed);
        melee::Move parent{};
        Require(rx.Take(scope,now,parent)&&parent.name==expected&&parent.episode==back.episode,
                "the observer accepted both signed predecessor stages");
        rx.Send(observer,scope,now,sign,offer);
    }
    pd::owner={scope,now,back,owned,
        {Address(f.actionSlot),rootName,rootLineage,actionGeneration},
        {Address(f.childAction),melee::DodgeBack,directionLineage,actionGeneration+1}};
    auto branch=directionLineage;++branch.step;

    Frames frames{policePose,policePose};frames.secondary.position[2]+=.25f;
    frames.secondary.rotation={0.f,.7071068f,0.f,.7071068f};
    SetPose(physical+0x100,frames.primary);SetPose(enemy+0x100,frames.secondary);
    SetPose(f.actor+0x100,frames.primary);
    f.SetAction(melee::DodgeBackCounter,branch);
    vr::OpeningAction input{};
    input.definition=Address(f.definition);input.actors[0]=f.physical.handle;input.actors[1]=f.enemyHandle;
    Put(Address(input)+0x3c0,branch);SetFrames(input,frames);
    const auto value=pd::CommitOwner(&input,vr::ReadDescriptor(&input,true),sender,scope,[&]{
        Put(action+0x1108,f.physical.handle);Put(action+0x1118,exact?f.enemyHandle:f.replica.handle);
        SetFrames(input,{});
        return action;
    },[&]{return now;},[&](Id id){return id==enemyId?view:nr_enemy::View{};},
        [&](const auto& actors,Id){return actors==owned;},tx);
    Require(value==action&&pd::owner.move.name==melee::DodgeBackCounter,"the native callback publishes the signed phase");
    std::size_t size{};
    const auto deliver=[&](auto bytes){size=bytes.size();return rx.Receive(bytes,observer,scope,now,verify);};
    tx.Send(sender,scope,now,sign,deliver);
    melee::Move got{};
    const bool geometry=modern&&exact;
    Require(rx.Take(scope,now,got)&&got.name==melee::DodgeBackCounter&&got.phase.index==2&&
            got.phase.previous==melee::DodgeBack&&got.witnessedPair==witnessed&&
            got.hostId==back.hostId&&got.guestId==back.guestId&&size==(geometry?200u:144u)&&
            got.contactFrames==(geometry?std::optional{frames}:std::nullopt),
            "the counter and target survive either wire form and only proved inputs are included");

    vr::OpeningAction selected{};
    selected.definition=input.definition;selected.actors[0]=f.replica.handle;selected.actors[1]=f.enemyHandle;
    SetFrames(selected,{frames.primary,frames.primary});
    const auto before=selected;
    pd::Replay request{observer,scope,got,{view.key,peer,f.proof.player,f.proof.enemy,f.actor,enemy}};
    request.selectedOpening=&selected;
    unsigned starts{};
    const auto result=pd::StartContact(request,&selected,[]{return true;},[&](void* args){
        ++starts;
        const auto copied=standalone::infected_melee_frame::ReadContactInputs(reinterpret_cast<std::uintptr_t>(args));
        Require(copied==(geometry?std::optional{frames}:std::optional{Frames{frames.primary,frames.primary}}),
                "the observer constructor gets this stage's original two input frames");
        Require((args!=&selected)==geometry,"legacy or unproved input uses stock's own descriptor");
        return action;
    });
    Require(result==action&&starts==1&&request.usedContactFrames==geometry&&
            std::memcmp(&before,&selected,sizeof(selected))==0,"only the local constructor copy receives geometry");
    if(!witnessed){
        auto invalid=got;invalid.contactFrames=frames;invalid.phase.previous=melee::DodgeLeft;
        Require(!melee::ValidContactFrames(invalid),"only a back-dodge successor can attach frames without a witnessed melee phase");
    }
}

inline void Run(){
    for(bool host:{false,true})for(bool witnessed:{false,true}){
        CheckCounter(host,true,true,witnessed);
        CheckCounter(host,false,true,witnessed);
        CheckCounter(host,true,false,witnessed);
    }
    std::puts("PASS r163 signed dodge back-counter inputs, both observers and legacy peers");
}
}
