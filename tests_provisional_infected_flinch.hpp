#pragma once
#include "tests_contextual_dodge_motion.hpp"

namespace provisional_flinch_tests {
using namespace contextual_dodge_motion_tests;
namespace pd=standalone::player_dodge;
namespace vr=standalone::victim_roots;
namespace guard=standalone::r20_off_guard;
using Reading=standalone::melee_query::Reading;
constexpr Id physicalPlayerId=702;

struct Scene {
    Id enemy;
    bool hostAttacks;
    const char *opening,*localIntro,*flinch,*impact;
};
constexpr Scene jackson{31386,true,"ellie-1h-blunt-sprinting-attack-1","1h-blunt-back-head-bonk-finisher",
    "infected-hr-back-right-shoulder-from-right-b","ellie-1h-blunt-sprinting-attack-1-hit-inf"};
constexpr Scene overlook{282866,false,"switchblade-sprinting-attack-1","switchblade-back-inf-head-stab-finisher",
    "infected-hr-hip-back-left-from-right-a","switchblade-sprinting-attack-1-hit-inf"};
enum class Case {Single,BothRoles,ChangedTarget,ChangedAllocation,OtherType,SecondTrack,
                 WrongPlayer,OtherFight,ChangeDuringRead,ChangeAfterFlinch,RetainedPredecessor,ReleasedPredecessor,WrongReleasedTarget};
struct Playback {
    unsigned flinchStarts{},impactStarts{},introReads{};
    pd::Result flinch{},impact{};
    bool playerIndependent{},sameParent{},duplicateIgnored{};
};

// Feed the two signed stages through the real receiver with the observer's
// independently selected intro. Only the actor queries and stock selections
// are supplied here. The handles, definition, scope and channel are real fixtures.
template<class CheckPair> Playback Replay(const Scene& encounter,Case test,CheckPair pairCheck){
    Fixture f;NativeLease session(f,!encounter.hostAttacks);
    const auto body=Address(f.enemy),introBody=Address(f.action),introDef=Address(f.definition);
    const auto table=f.image.base+guard::InfectedTable,slot=table+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
            "infected finisher prefix type fixture");
    Put(slot,f.image.base+guard::OffGuardRva);Put(body,table);Put(body+0xc0,encounter.enemy);
    const Id scope=f.scope.load(),remoteId=encounter.enemy+10000;
    const pd::Pair pair{{session.link.run,session.link.encounter,4,127,encounter.enemy,0},remoteId,
                        f.proof.player,{f.enemyHandle,encounter.enemy},f.actor,body};
    const Id rootName=nr_runner::Sid(encounter.opening),introName=nr_runner::Sid(encounter.localIntro);
    const Id flinchName=nr_runner::Sid(encounter.flinch),impactName=nr_runner::Sid(encounter.impact);
    f.SetAction(introName,{501,4,9});
    const auto intro=f.proof.action;
    Put(introDef+0x10,nr_runner::Sid(test==Case::OtherType?"melee-player-swing-free":"melee-player-finisher-with-intro"));
    Put(introDef+0x68,Id{1});Put(introDef+0x70,Id{test==Case::SecondTrack?2u:0u});
    Put(introBody+0x1108,pair.attacker.handle);
    Put(introBody+0x1118,test==Case::ChangedTarget?f.physical.handle:pair.defender.handle);
    if(test==Case::RetainedPredecessor||test==Case::ReleasedPredecessor||test==Case::WrongReleasedTarget){
        Put(introDef+0x10,nr_runner::Sid("melee-player-attack"));
        if(test!=Case::RetainedPredecessor){
            Put(introBody+0x1118,decltype(f.enemyHandle){});
            Put(introBody+0x1128,test==Case::WrongReleasedTarget?f.physical.handle:pair.defender.handle);
        }
    }
    if(test==Case::ChangedAllocation)Put(introBody+0x94,actionGeneration+1);

    pd::Mirror mirror;pd::Action player{},victim{};
    Playback out;
    SignedMoves(session.link,scope,encounter.hostAttacks,[&](const auto& exchange,const auto&){
        auto msg=Opening(0);msg.witnessedPair=true;msg.name=rootName;msg.ordinal=pair.enemy.occurrence;
        msg.hostId=session.link.host?encounter.enemy:remoteId;msg.guestId=session.link.host?remoteId:encounter.enemy;
        msg=exchange(msg);
        const auto perform=[&]{
            const bool flinching=msg.name==flinchName;
            const Reading first{player.name,test==Case::WrongPlayer?physicalPlayerId:pair.attacker.id,
                                test==Case::BothRoles?encounter.enemy:0,true};
            const Reading second{victim.name,0,victim.instance?encounter.enemy:0,true};
            const Reading local=test==Case::OtherFight&&msg.phase.index?Reading{rootName,physicalPlayerId,encounter.enemy,true}:Reading{0,0,0,true};
            const auto read=[&]{return std::optional(player);};
            return mirror.PlayerMelee(scope,GetTickCount64(),msg,pair,read,[&]{
                return pd::PlayerFight(physicalPlayerId,pair.attacker.id,pair.defender.id,first,second,local);
            },[&](const pd::Action& current){
                Id observed{};
                const bool matches=pairCheck(mirror,pair,current,&msg,physicalPlayerId,first,second,[&]{
                    if(test==Case::ChangeDuringRead)Put(introBody+0x1118,f.physical.handle);
                    return read();
                },&observed);
                if(matches&&observed==introName)++out.introReads;
                return matches;
            },[&](pd::Action previous){
                if(msg.name==rootName)return vr::Submission{{},false};
                if(previous!=intro)return vr::Submission{{},false};
                pd::Action selected{flinching?901u:902u,msg.name,{501,5,9},flinching?69u:71u};
                if(flinching){++out.flinchStarts;victim=selected;}
                else{++out.impactStarts;out.sameParent=player==intro;player=victim=selected;}
                return vr::Submission{selected,false};
            },GetTickCount64,nullptr,[&]{return victim.name==msg.name?victim:pd::Action{};});
        };
        Require(perform()==pd::Result::Refused,"observer's stock selector refused the recorded opening");
        player=intro;
        msg.phase={rootName,rootName,1};msg.name=flinchName;msg=exchange(msg);
        out.flinch=perform();out.playerIndependent=player==intro&&!mirror.accepted.instance&&!mirror.OwnsCopy(intro);
        if(out.flinch==pd::Result::Wait||out.flinch==pd::Result::Occupied)return;
        if(test==Case::ChangeAfterFlinch)Put(introBody+0x1118,f.physical.handle);
        const unsigned startCount=out.flinchStarts;
        const bool duplicateFlinch=perform()==pd::Result::Ignore&&out.flinchStarts==startCount;
        msg.phase={rootName,flinchName,2};msg.name=impactName;msg=exchange(msg);
        out.impact=perform();
        if(out.impactStarts)out.duplicateIgnored=duplicateFlinch&&perform()==pd::Result::Ignore&&out.impactStarts==1;
    });
    return out;
}
template<class CheckPair> void Run(CheckPair check){
    for(const Scene& encounter:{jackson,overlook}){
        for(const auto test:{Case::Single,Case::BothRoles}){
            const auto seen=Replay(encounter,test,check);
            Require(seen.flinch==pd::Result::VictimStarted&&seen.flinchStarts==1&&seen.impactStarts==1&&seen.playerIndependent&&
                    seen.sameParent&&seen.duplicateIgnored&&((test==Case::Single)==(seen.introReads>0)),
                    "the signed flinch and impact use the native intro once each without owning it");
        }
        for(const auto test:{Case::ChangedTarget,Case::ChangedAllocation,Case::OtherType,Case::SecondTrack,Case::WrongPlayer,
                             Case::OtherFight,Case::ChangeDuringRead}){
            const auto checked=Replay(encounter,test,check);
            Require(!checked.flinchStarts&&!checked.impactStarts&&!checked.introReads,"unproven finisher intro is left alone");
        }
        const auto changed=Replay(encounter,Case::ChangeAfterFlinch,check);
        Require(changed.flinchStarts==1&&changed.playerIndependent&&!changed.impactStarts,
                "the next hit rechecks the exact enemy retained in the player's action");
    }
    for(bool host:{true,false}){
        const Scene ordinary{14514635994184636453ULL,host,"switchblade-light-attack-1","switchblade-light-attack-1",
            "infected-hr-left-horizontal-d","switchblade-dodge-back-attack-1-hit-inf"};
        for(const auto mode:{Case::RetainedPredecessor,Case::ReleasedPredecessor}){
            const auto r=Replay(ordinary,mode,check);
            Require(r.playerIndependent&&r.flinchStarts==1&&r.sameParent&&r.impactStarts==1&&r.duplicateIgnored,
                    "a witnessed swing retains its target for the flinch and impact");
        }
        const auto wrong=Replay(ordinary,Case::WrongReleasedTarget,check);
        Require(!wrong.flinchStarts&&!wrong.impactStarts,"a released target from another player stays separate");
    }
    std::puts("PASS r119 signed swing into infected flinch and impact after target release on both observers");
    std::puts("PASS r116 provisional player finisher introductions into infected flinches on both observers");
}
}
