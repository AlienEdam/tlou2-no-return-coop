#pragma once
#include "dodge_opening.hpp"

namespace signed_dodge_target_tests {
using namespace dodge_input_tests;

inline void CheckReplacement(bool ownerHost,bool human=false){
    Fixture f;NativeLease native(f,!ownerHost);
    SetInfected(f);
    const auto physical=Address(f.physical.object),enemy=Address(f.enemy),action=Address(f.action);
    Put(physical+0xc0,Id{701});
    alignas(16) std::array<std::byte,0x210> foreignBody{};
    std::array<std::uintptr_t,2> foreignSlot{0,Address(foreignBody)};
    const mem::Handle foreign{Address(foreignSlot),32,0x778899};
    constexpr Id foreignId=80001;
    Put(Address(foreignBody),f.image.base+guard::InfectedTable);
    Put(Address(foreignBody)+0x80,foreign.slot);
    Put(Address(foreignBody)+0x94,foreign.generation);
    Put(Address(foreignBody)+0xc0,foreignId);
    SetPose(f.actor+0x100,dodgePose);SetPose(enemy+0x100,dodgePose);
    r98_dodge_targets::StockAction stock{f,shipyard_dodge_input_tests::horizontal};stock.Select();
    constexpr Id peer=enemyId+10000;
    const pd::Pair pair{{native.link.run,native.link.encounter,1,8410816843716098218ULL,enemyId,0},
                       peer,f.proof.player,f.proof.enemy,f.actor,enemy};
    nr_enemy::View signedView{},foreignView{};
    signedView.key=pair.enemy;signedView.peerId=pair.peer;
    signedView.alive=signedView.peerAlive=signedView.paired=true;
    foreignView.key=pair.enemy;foreignView.key.id=foreignId;foreignView.alive=true;
    if(human){
        Put(enemy,standalone::enemy_animation::game+0x2b9c020);
        Put(Address(foreignBody),standalone::enemy_animation::game+0x2badd30);
        foreignView.paired=foreignView.peerAlive=true;foreignView.peerId=foreignId+1;
        human_melee_replication_tests::NegotiateHumanPair(f.scope.load(),native.link.at);
    }
    const auto lookup=[&](Id id){return id==enemyId?signedView:id==foreignId?foreignView:nr_enemy::View{};};
    vr::Action physicalMove{},foreignMove{};
    const auto read=[&](const auto& actor,std::uintptr_t body,vr::Action& out){
        if(!actor.Matches(body))return false;
        out=body==physical?physicalMove:body==Address(foreignBody)?foreignMove:vr::Action{};
        return true;
    };
    SignedMoves(native.link,f.scope.load(),ownerHost,[&](const auto& exchange,const auto&){
        auto opening=Opening(0);opening.name=stock.name;opening.witnessedPair=true;
        opening.hostId=ownerHost?peer:enemyId;opening.guestId=ownerHost?enemyId:peer;
        opening.spawner=pair.enemy.spawner;opening.ordinal=pair.enemy.occurrence;
        const auto move=exchange(opening);
        Require(!move.contactFrames,"the previous wire format supplies the signed target without new data");
        vr::OpeningAction input{},copy{};
        input.definition=Address(f.definition);input.actors[0]=f.replica.handle;input.actors[1]=foreign;
        Put(Address(input)+0x3c0,Lineage{});
        const std::array offsets{0xf0,0x108,0x118,0x330};
        for(auto offset:offsets)Put(Address(input)+offset,foreign);
        const auto complete=[&](pd::Replay& request){
            request.selectedOpening=&input;
            return pd::CompleteDodgeTarget(request,&input,vr::ReadDescriptor(&input,true),copy,lookup,read);
        };
        pd::Replay request{native.link,f.scope,move,pair};
        const auto before=input;
        Require(complete(request)&&request.replacedDodgeTarget&&!request.dodgeReplacementRefusal,
                "idle foreign infected can be replaced by the signed infected");
        unsigned stockStarts{};
        const auto result=pd::StartContact(request,&input,[]{return true;},[&](void* chosen){
            ++stockStarts;
            Require(chosen==&copy,"stock receives the private corrected descriptor");
            const auto corrected=vr::ReadDescriptor(chosen,true);
            Require(corrected.b==enemy&&vr::SameHandle(corrected.defender,f.enemyHandle),"stock receives the signed defender");
            for(auto offset:offsets){
                mem::Handle cached{};
                Require(mem::Read(Address(copy)+offset,cached)&&vr::SameHandle(cached,f.enemyHandle)&&cached.reserved==foreign.reserved,
                        "cached foreign roles follow the signed defender while keeping padding");
            }
            Put(action+0x1118,corrected.defender);
            return action;
        },&copy);
        pd::ConfirmCommittedAction(request,vr::AcceptedAction(result,move.name),true,GetTickCount64());
        Require(stockStarts==1&&request.result==f.proof.action&&std::memcmp(&before,&input,sizeof(input))==0,
                "the original descriptor is untouched and the returned signed action confirms");
        const auto declined=[&](const pd::Pair& tested,const char* reason){
            pd::Replay trial{native.link,f.scope,move,tested};
            Require(!complete(trial)&&!trial.replacedDodgeTarget&&trial.dodgeReplacementRefusal&&
                    std::strcmp(trial.dodgeReplacementRefusal,reason)==0,"unsafe selection is declined with a specific reason");
        };
        physicalMove=foreignMove=f.proof.action;
        declined(pair,"selected infected has a shared or unconfirmed local action");
        physicalMove=foreignMove={};
        signedView.alive=false;
        declined(pair,"signed dodge target is not a mapped live infected");
        signedView.alive=true;signedView.paired=false;
        declined(pair,"signed dodge target is not a mapped live infected");
        signedView.paired=true;
        auto stale=pair;++stale.defender.handle.generation;
        declined(stale,"signed dodge target binding changed");
        auto distant=dodgePose;distant.position[0]+=40.f;SetPose(enemy+0x100,distant);
        declined(pair,"signed dodge target is out of reach");
        SetPose(enemy+0x100,dodgePose);
        Put(Address(input)+offsets.back(),f.physical.handle);
        declined(pair,"dodge descriptor has a third cached actor");
        input.actors[1]={};
        for(auto offset:offsets)Put(Address(input)+offset,mem::Handle{});
        pd::Replay omitted{native.link,f.scope,move,pair};
        Require(complete(omitted)&&!omitted.replacedDodgeTarget&&vr::ReadDescriptor(&copy,true).b==enemy,
                "empty selection retains the previous completion path");
    });
}

inline void Human(){
    for(const auto move:{2879419979122955082ULL,795155690897518413ULL,1835224113708826200ULL,795150193339377358ULL})
        dodge_input_tests::Check(false,true,InputTarget::Signed,true,move,false,true);
    CheckReplacement(false,true);
    std::puts("PASS r458 human dodge owner inputs, signed target replacement and physical fight protection");
}
inline void Run(){
    for(bool ownerHost:{false,true})CheckReplacement(ownerHost);
    std::puts("PASS r160 signed infected dodge target and local fight protection on both observer roles");
}
}
