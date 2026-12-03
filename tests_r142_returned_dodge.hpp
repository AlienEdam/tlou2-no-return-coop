#pragma once
#include "tests_r108_dodge_targets.hpp"
#include "tests_r133_contact_frames.hpp"

namespace shipyard_returned_dodge_tests {
using namespace contextual_dodge_motion_tests;
namespace vr=standalone::victim_roots;
enum class Case { Released, TargetNextFrame, DefinitionNextFrame, Foreign, ForeignFormer, TwoParticipants, OtherConstructor, Expired, Reused, SuccessorWaiting };

inline void RunOne(bool ownerHost,Id moveName,Case mode){
    Fixture f;NativeLease route(f,!ownerHost);
    contact_frame_tests::SetInfected(f);
    Put(Address(f.physical.object)+0xc0,Id{701});
    r98_dodge_targets::StockAction stock{f,moveName};
    stock.Select();
    const auto action=Address(f.action);
    const auto scope=f.scope.load();
    constexpr Id peerEnemyId=enemyId+10000;
    const replay::Pair p{{route.link.run,route.link.encounter,1,8410816843716098218ULL,enemyId,0},
                         peerEnemyId,f.proof.player,f.proof.enemy,f.actor,Address(f.enemy)};
    replay::Mirror mirror{};replay::ReturnedDodge pending{};
    SignedMoves(route.link,scope,ownerHost,[&](const auto& exchange,const auto&){
        auto opening=Opening(0);opening.witnessedPair=true;opening.name=moveName;
        opening.hostId=ownerHost?peerEnemyId:enemyId;opening.guestId=ownerHost?enemyId:peerEnemyId;
        opening.spawner=p.enemy.spawner;opening.ordinal=p.enemy.occurrence;
        const auto signedRoot=exchange(opening);
        Put(action+0x1118,mem::Handle{});Put(action+0x1128,mem::Handle{});
        if(mode==Case::Released||mode==Case::TwoParticipants||mode==Case::OtherConstructor)Put(action+0x1128,f.enemyHandle);
        if(mode==Case::TwoParticipants)f.Rows(true,true);
        if(mode==Case::Foreign)Put(action+0x1118,f.physical.handle);
        if(mode==Case::ForeignFormer)Put(action+0x1128,f.physical.handle);
        if(mode==Case::DefinitionNextFrame){
            Put(action+0x1118,f.enemyHandle);Put(Address(f.resource)+0x58,18u);
        }
        unsigned starts{};
        const auto read=[&]{return stock.Read(p);};
        const auto ready=[]{return replay::Occupancy::Ready;};
        const auto drive=[&](Id now){
            replay::Replay request{route.link,scope,signedRoot,p};
            return mirror.PlayerMelee(scope,now,signedRoot,p,read,ready,[](const auto&){return false;},
                [&](const replay::Action& previous){
                    request.previous=previous;
                    replay::SubmitOrConfirmReturned(request,pending,mode==Case::SuccessorWaiting,now,[&]{
                        ++starts;
                        replay::ConfirmCommittedAction(request,f.proof.action,mode!=Case::OtherConstructor,now);
                    },read);
                    return vr::Submission{request.result,!request.decided};
                },[&]{return request.acceptedAt;});
        };
        constexpr Id returnedAt=1000;
        auto result=drive(returnedAt);
        const bool settles=mode==Case::TargetNextFrame||mode==Case::DefinitionNextFrame;
        if(settles||mode==Case::Expired||mode==Case::Reused){
            Require(result==replay::Result::Wait&&pending.action==f.proof.action&&!mirror.accepted.instance,
                    "uncertain native dodge keeps its exact allocation for a later frame");
            Put(action+0x1118,f.enemyHandle);Put(Address(f.resource)+0x58,17u);
            if(mode==Case::Reused){
                Put(action+0x94,actionGeneration+1);Put(Address(f.controller)+0x138,actionGeneration+1);
            }
            result=drive(returnedAt+(mode==Case::Expired?181:16));
        }
        Require(starts==1,"an unresolved or repeated dodge must enter stock once");
        if(mode!=Case::Released&&!settles){
            Require(result==replay::Result::Refused&&!mirror.accepted.instance,"unconfirmed dodge leaves playback with stock");
            return;
        }
        Require(result==replay::Result::Started&&mirror.accepted==f.proof.action&&mirror.startedAt==returnedAt,
                "observer retains the original successful action and start time");
        Require(drive(returnedAt+32)==replay::Result::Ignore&&starts==1,"a duplicate signed dodge cannot start a second animation");
        auto follow=signedRoot;
        follow.name=moveName==0x87afaa554ee77400ULL?0xd02b61ee2930108eULL:0x7531eb65375bdd2dULL;
        follow.phase={moveName,moveName,1};
        const auto next=exchange(follow);
        const bool flinch=melee::RecordedInfectedReaction(next.name);
        const replay::Action child{Address(f.childAction),follow.name,directionLineage,actionGeneration+1};
        replay::Action infectedAction{};
        const auto phase=mirror.PlayerMelee(scope,returnedAt+48,next,p,read,ready,[&](const auto& current){
            return replay::PlayerPairFromReadings(mirror,p,current,&next,701,{moveName,p.attacker.id,0,true},{0,0,0,true},read);
        },[&](const replay::Action& previous){
            Require(previous==f.proof.action,"signed successor receives that same dodge as its parent");
            if(flinch)infectedAction=child;
            return vr::Submission{child,false};
        },[&]{return returnedAt+48;},nullptr,[&]{return infectedAction;});
        if(flinch){
            Require(phase==replay::Result::VictimStarted&&mirror.lastVictimReaction==child&&mirror.flinchParent==f.proof.action&&
                    mirror.accepted==f.proof.action,"infected flinch keeps the displayed player's exact dodge as the parent of the next hit");
        }else{
            Require(phase==replay::Result::Advanced&&mirror.accepted==child,"the recorded neck slice follows the witnessed dodge");
        }
    });
    f.End();route.End();
}

inline void Run(){
    for(bool ownerHost:{false,true})
        for(Id root:{0x87afaa554ee77400ULL,0xafc9f555a52da7daULL})
            for(auto mode:{Case::Released,Case::TargetNextFrame,Case::DefinitionNextFrame,Case::Foreign,Case::ForeignFormer,
                           Case::TwoParticipants,Case::OtherConstructor,Case::Expired,Case::Reused,Case::SuccessorWaiting})
                RunOne(ownerHost,root,mode);
    std::puts("PASS r142 Shipyard returned dodge, delayed target, flinch and neck slice on both observer roles");
}
}
