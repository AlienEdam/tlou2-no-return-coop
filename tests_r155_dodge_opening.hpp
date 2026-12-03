#pragma once
#include "tests_r142_dodge_inputs.hpp"
#include "tests_r98_dodge_targets.hpp"

namespace shipyard_dodge_input_tests {
using namespace dodge_input_tests;
inline constexpr Id downward=0x0B08F0E35113A6CEULL,horizontal=0xAFC9F555A52DA7DAULL;

inline void CheckSelection(bool host){
    Fixture f;NativeLease native(f,!host);
    SetInfected(f);
    const auto player=Address(f.physical.object),enemy=Address(f.enemy),instance=Address(f.action),def=Address(f.definition);
    Put(player+0xc0,Id{701});
    const pd::Pair physical{{native.link.run,native.link.encounter,1,8410816843716098218ULL,enemyId,0},
        enemyId,{f.physical.handle,701},f.proof.enemy,player,enemy};
    f.SetAction(horizontal,rootLineage);
    Put(def+0x68,Address(f.playerRow));
    Put(instance+0x1108,f.physical.handle);Put(instance+0x1118,f.enemyHandle);Put(instance+0x1128,f.replica.handle);
    Require(pd::CommittedContact(physical,f.proof.action,def),"the saved previous defender is outside this dodge's sole actor track");
    Put(def+0x70,Address(f.enemyRow));
    Require(!pd::CommittedContact(physical,f.proof.action,def),"two authored performers retain the original contact check");
    Put(def+0x70,std::uintptr_t{});Put(def+0x120,Address(f.enemyRow));
    Require(!pd::CommittedContact(physical,f.proof.action,def),"expanded actor tracks cannot use the solo exemption");
    Put(def+0x120,std::uintptr_t{});
    f.SetAction(samples[0].name,rootLineage);
    Require(!pd::CommittedContact(physical,f.proof.action,def),"an infected knife impact cannot reuse the player's previous dodge target");
    f.SetAction(horizontal,rootLineage);
    Put(instance+0x1118,f.replica.handle);
    Require(!pd::CommittedContact(physical,f.proof.action,def),"a different current defender is never the signed pair");
    Put(instance+0x1118,f.enemyHandle);auto stale=f.proof.action;++stale.generation;
    Require(!pd::CommittedContact(physical,stale,def),"a recycled allocation cannot supply the original inputs");

    r98_dodge_targets::StockAction stock{f,horizontal};stock.Select();
    const pd::Pair pair{physical.enemy,enemyId,f.proof.player,f.proof.enemy,f.actor,enemy};
    melee::Move move{};move.name=horizontal;move.episode=move.serial=25;move.hostId=move.guestId=enemyId;
    move.spawner=pair.enemy.spawner;move.witnessedPair=true;
    Put(instance+0x1118,f.physical.handle);
    pd::Replay request{native.link,f.scope,move,pair};
    pd::ConfirmCommittedAction(request,f.proof.action,true,GetTickCount64());
    Require(request.decided&&!request.result.instance&&!request.returnedDodge.action.instance&&request.otherDodgeTarget==701,
            "the observer identifies the actual other live actor without claiming the wrong fight");
    vr::SwingPositions reading{};reading.otherDodgeTarget=request.otherDodgeTarget;
    vr::History journal(true);journal.Note(move,"native-refused",native.link,0,request.refusal,0,reading);
    Require(journal.Json().find("\"dodgeSelectedOtherLocalId\":701")!=std::string::npos,
            "the paired recorder gets the other local entity ID");
    Put(instance+0x1118,mem::Handle{});
    auto missing=pd::InspectDodgeTarget(f.proof.action,f.proof.player,f.actor,&f.proof.enemy);
    Require(!missing.otherLocalId,"an empty role has no identified other actor");
}

inline void Run(){
    for(bool host:{false,true}){
        for(Id name:{downward,horizontal}){
            Check(host,true,InputTarget::Signed,true,name,true);
            Check(host,true,InputTarget::Omitted,true,name,true);
            Check(host,true,InputTarget::Different,true,name,true);
            Check(host,false,InputTarget::Signed,true,name,true);
        }
        CheckSelection(host);
    }
    std::puts("PASS r155 Shipyard dodge inputs with a retained defender and identified foreign target on both roles");
}
}
