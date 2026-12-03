#pragma once
#include "tests_r160_signed_dodge_target.hpp"
#include "tests_r159_generic_stage_inputs.hpp"
#include "src/run-join/start-boundary-probe/support.hpp"

namespace dodge_callback_tests {
using namespace signed_dodge_target_tests;
namespace callback=pd::dodge_callback;
using callback::Merge;

inline void ScopeOnObserver(bool ownerHost){
    Fixture f;NativeLease native(f,!ownerHost);SetInfected(f);
    const auto player=Address(f.physical.object),infected=Address(f.enemy);
    Put(player+0xc0,Id{701});
    SetPose(f.actor+0x100,policePose);SetPose(infected+0x100,policePose);
    const pd::Pair pair{{native.link.run,native.link.encounter,1,8410816843716098218ULL,enemyId,0},
                       enemyId+10000,f.proof.player,f.proof.enemy,f.actor,infected};
    nr_enemy::View target{};target.key=pair.enemy;target.peerId=pair.peer;
    target.alive=target.peerAlive=target.paired=true;
    vr::Action physicalAction{},signedAction{};
    const auto find=[&](Id id){return id==enemyId?target:nr_enemy::View{};};
    const auto read=[&](const auto& actor,std::uintptr_t body,vr::Action& action){
        action=body==player?physicalAction:signedAction;return actor.Matches(body);
    };
    Require(!pd::SignedDodgeTargetRefusal(pair,player,find,read),"observer and signed infected are bound");
    vr::OpeningAction descriptor{};
    callback::Opening scope{&descriptor,f.actor,infected};
    const auto foreign=infected+16;
    const auto decide=[&](auto* current,const void* input,std::uintptr_t attacker,std::uintptr_t chosen){
        return callback::Decide(current,input,attacker,infected,chosen);
    };
    Require(decide(&scope,&descriptor,f.actor,foreign)==Merge::Fallback,"different callback actor keeps signed fallback");
    Require(decide(&scope,&descriptor,f.actor,infected)==Merge::Agreed,"agreed callback remains stock");
    Require(decide(&scope,&descriptor,f.actor,0)==Merge::Null,"null callback remains stock");
    Require(decide(static_cast<callback::Opening*>(nullptr),&descriptor,f.actor,foreign)==Merge::Stock&&
            decide(&scope,&descriptor,player,foreign)==Merge::Stock&&
            decide(&scope,&scope,f.actor,foreign)==Merge::Stock,"inactive scope, physical attacker and foreign descriptor stay stock");
    physicalAction=signedAction=f.proof.action;
    Require(pd::SignedDodgeTargetRefusal(pair,player,find,read)!=nullptr,"signed target sharing the physical fight gets no scope");
    Require(callback::CallStock(&scope,[&]{
        Require(callback::active==&scope,"scope active inside stock");
        Require(callback::CallStock(nullptr,[]{Require(!callback::active,"nested unscoped stock");return std::uintptr_t{5};})==5&&
                callback::active==&scope,"nested stock restores its enclosing scope");
        return std::uintptr_t{9};
    })==9&&!callback::active,"scope clears after normal return");
    bool caught=false;
    try{
        callback::CallStock(&scope,[]()->std::uintptr_t{
            if(callback::active)throw std::runtime_error("fixture stock exception");
            return 0;
        });
    }catch(const std::runtime_error&){caught=true;}
    Require(caught&&!callback::active,"scope clears after exceptional return");
}

inline void StockHooks(){
    callback::typeCheck=[](std::uintptr_t value){return value;};
    callback::makeHandle=[](std::uintptr_t out,std::uintptr_t target){
        *reinterpret_cast<std::uintptr_t*>(out)=target;return out;
    };
    int descriptor{};
    callback::Opening scope{&descriptor,1,2,nullptr,[](const void*){return true;}};
    const auto retargets=callback::dodgeEventRetargetsInScope.load();
    callback::CallStock(&scope,[&]{
        Require(callback::NrSignedDodgeTypeCheck(3,&descriptor,1,2,4)==0,"foreign callback falls back");
        Require(callback::NrSignedDodgeTypeCheck(2,&descriptor,1,2,4)==2&&
                callback::NrSignedDodgeTypeCheck(0,&descriptor,1,2,4)==0,"agreeing and null callbacks retain stock output");
        Require(callback::NrSignedDodgeTypeCheck(3,&descriptor,1,2,6)==3,"a nested action remains stock");
        std::uintptr_t out{};
        const auto address=reinterpret_cast<std::uintptr_t>(&out);
        Require(callback::NrObserveDodgeEvent(address,3,4)==address&&out==3,"authored event conversion is untouched");
        Require(callback::NrObserveDodgeEvent(address,7,6)==address&&out==7,"nested event conversion is untouched");
        return std::uintptr_t{1};
    });
    Require(scope.eventRetargets==1&&callback::dodgeEventRetargetsInScope.load()==retargets+1,
            "only the observed event on the scoped action is counted");
    Require(callback::NrSignedDodgeTypeCheck(3,&descriptor,1,2,4)==3,"callback remains stock after scope");
    callback::typeCheck=nullptr;callback::makeHandle=nullptr;
}

inline void QueuedAge(){
    namespace fixture=runner_strike_frame_tests;
    const Id scope=1,now=10000,host=8100,guest=7100;
    pd::Pair pair{};pair.enemy={1,1,1,standalone::runner_swing::Spawner,guest,0};pair.peer=host;
    pair.attacker.id=guest;pair.defender.id=701;pair.attackerBody=0x1000;pair.defenderBody=0x2000;
    melee::Move opening{};
    opening.episode=opening.serial=1;opening.name=fixture::windup;opening.npcAttacks=true;
    opening.hostId=host;opening.guestId=guest;opening.spawner=pair.enemy.spawner;
    auto strike=opening;strike.serial=2;strike.name=fixture::strike;strike.phase={opening.name,opening.name,1};
    strike.contactFrames=fixture::inputs;
    const vr::Action playing{0x3000,opening.name,{1,0,1},1};
    vr::GuestEnemyChain chain;chain.Open(scope,pair,opening,playing);
    vr::HostRoot mirror;mirror.scope=scope;mirror.pair=pair;mirror.episode=opening.episode;
    mirror.action=playing;mirror.signedStage=opening;
    Require(chain.TrackHostPhase(scope,pair,strike,mirror,now),"host phase available for the age control");
    Require(chain.NaturalPhaseInputs(scope,pair,strike.name,now+499)==strike&&
            chain.NaturalPhaseInputs(scope,pair,strike.name,now+500)==strike&&
            !chain.NaturalPhaseInputs(scope,pair,strike.name,now+501),"host phase freshness unchanged");
    Require(chain.Receive(scope,pair,strike,playing,now)==vr::PhaseArrival::LetChain,"signed phase queued");
    Require(chain.NaturalPhaseInputs(scope,pair,strike.name,now+499)==strike&&
            chain.NaturalPhaseInputs(scope,pair,strike.name,now+500)==strike&&
            !chain.NaturalPhaseInputs(scope,pair,strike.name,now+501),"queued phase obeys local receipt freshness");
    Require(chain.Receive(scope,pair,strike,playing,now+501)==vr::PhaseArrival::Repeated&&
            !chain.NaturalPhaseInputs(scope,pair,strike.name,now+501),"duplicate cannot renew the queued phase");
}

inline void Retail(){
    wchar_t path[32768]{};
    const auto size=GetEnvironmentVariableW(L"NR_DEATH_TEST_RETAIL",path,static_cast<DWORD>(std::size(path)));
    Require(size&&size<std::size(path),"archived retail path is present");
    const auto hash=boundary_support::FileHash(path);
    const auto module=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    Require(module,"retail image mapped without executing it");
    const auto base=reinterpret_cast<std::uintptr_t>(module)&~std::uintptr_t{3};
    auto read=[base](auto rva,auto& bytes){return mem::Read(base+rva,bytes);};
    auto modified=[&](auto rva,auto& bytes){
        if(!read(rva,bytes))return false;
        if(rva==callback::MergeCall-3||rva==callback::EventCall)
            reinterpret_cast<unsigned char*>(&bytes)[0]^=0x01;
        return true;
    };
    const bool matched=callback::VerifySites(hash,read);
    const bool rejectBytes=!callback::VerifySites(hash,modified);
    const bool rejectHash=!callback::VerifySites("modified image",read);
    FreeLibrary(module);
    Require(matched&&rejectBytes&&rejectHash,"retail hash and call bytes are pinned and mismatches refuse");
}

inline void Run(){
    for(bool ownerHost:{false,true})ScopeOnObserver(ownerHost);
    StockHooks();
    QueuedAge();
    std::puts("PASS r164 signed dodge callback target, scoped retarget observation and queued input freshness");
}
}
