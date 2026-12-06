#pragma once
#include "../src/player_dodge_native.hpp"

// The pre-r185 fixtures inject the native occupancy result independently of the script
// readings. These adapters keep that test interface and delegate physical roles and
// windup detection to the same action relationships as the ordinary observer.
namespace standalone::player_dodge {
inline Occupancy WitnessedFight(const melee_query::FightReadings& r,bool eligible,bool& checked,bool reentry=false){
    const auto initial=reentry?ReentryFight(r):FightStatus(r);
    if(!eligible)return initial;
    const auto decision=signed_stage::Decide(r,{true,false,false,true,true});
    if(decision.branch==signed_stage::Branch::Preserve)return Occupancy::OtherFight;
    if(initial!=Occupancy::OtherFight)return initial;
    if(!r.local.valid||!r.copy.valid||!r.enemy.valid)return initial;
    checked=true;return Occupancy::AwaitRelease;
}
template<class Native>
inline Occupancy VerifiedStageFight(const melee_query::FightReadings& r,bool eligible,bool& checked,bool reentry,Native native){
    const auto script=WitnessedFight(r,eligible,checked,reentry);
    if(!eligible||!checked||script==Occupancy::OtherFight)return script;
    const auto live=native();
    return live==Occupancy::OtherFight||script==Occupancy::Ready?live:script;
}
template<class Native>
inline Occupancy SignedStageFight(const melee_query::FightReadings& r,bool eligible,bool& checked,bool& windup,bool reentry,Native native){
    if(eligible&&r.enemy.valid&&r.enemy.move&&r.enemy.attacker==r.infected&&!r.enemy.defender)windup=checked=true;
    const auto result=VerifiedStageFight(r,eligible,checked,reentry,native);
    if(result!=Occupancy::OtherFight&&windup&&r.enemy.move&&r.enemy.attacker==r.infected)return Occupancy::AwaitRelease;
    return result;
}
// Adapt the historical fixtures' injected observations to the same submit/readback
// state machine used by the plugin. The only persistent fixture value is its returned root.
template<class Start,class Readback,class Clock>
inline Result FixturePlayback(Mirror& play,Replay& r,FlinchRoot& root,const char*& why,StageBranch branch,
                             Action existing,Start start,Readback readback,Clock clock){
    Waiting stage{};stage.link=r.link;stage.move=r.move;stage.arrival=r.receivedAt;
    stage.submitted=root;stage.submittedAs=branch;
    const auto sample=[&](const Action& expected){
        StageSample s{};
        if(expected.instance){
            if(readback(expected)){s.playing=expected;s.decision={StageBranch::A,"verified fixture controller"};}
        }else{
            s.playing=existing;s.decision={branch,"fixture start proof"};
        }
        return s;
    };
    const auto result=PlaySignedStage(play,stage,r,sample,start,clock,[](const StageSample&){});
    root=stage.submitted;why=stage.reason;return result;
}
template<class Classify,class Start,class Readback,class Clock>
inline std::optional<Result> PlayFlinchStage(Mirror& play,Replay& r,FlinchRoot& pending,const char*& reason,
                                            Classify classify,Start start,Readback readback,Clock clock){
    if(!SignedFlinch(play,r.move,r.pair,r.scope))return std::nullopt;
    Action current{};
    auto match=FlinchStage::StartRoot;
    if(!pending.returned.instance){
        match=classify(current);
        if(match==FlinchStage::Unconfirmed)return std::nullopt;
        if(match==FlinchStage::StartRoot)r.rootPredecessor=current;
    }
    return FixturePlayback(play,r,pending,reason,match==FlinchStage::Playing?StageBranch::A:StageBranch::B,
                           current,start,readback,clock);
}
inline const char* StalledRoles(const Mirror& play,const Pair& p,const melee_query::FightReadings& q,
                               const Action& player,const Action& enemy){
    if(q.partner!=p.attacker.id||q.infected!=p.defender.id||q.copy.move!=player.name||q.enemy.move!=enemy.name)
        return "script and native actions disagree";
    const signed_stage::Proof proof{true,false,false,!player.instance||EpisodePartner(play,p,q.copy,player),
                                                     !enemy.instance||StageReaction(p,q.enemy,enemy)};
    const auto decision=signed_stage::Decide(q,proof);
    return signed_stage::Start(decision.branch)?nullptr:decision.reason;
}
template<class Guard,class Start,class Readback,class Clock>
inline std::optional<Result> PlayStalledStage(Mirror& play,Replay& r,FlinchRoot& pending,const char*& reason,
                                              vr::StageChecks& checks,Guard guard,Start start,Readback readback,Clock clock){
    if(!pending.returned.instance&&(checks.c=guard()))return std::nullopt;
    r.stalledRoot=true;
    const auto result=FixturePlayback(play,r,pending,reason,StageBranch::C,{},start,readback,clock);
    if(result==Result::Wait||result==Result::Refused)checks.c=reason;
    return result;
}
inline bool SignedContactOnPartner(const vr::CopiedContact& work,Id scope,const Pair& p,const Action& player){
    const vr::Pair opposite{p.enemy,p.peer,p.defender,p.attacker,p.defenderBody,p.attackerBody};
    return scope&&work.scope==scope&&work.pair==opposite&&player.instance&&player.generation&&
           (player==work.reaction||player==work.follow);
}
inline bool SolePartnerAttacker(const Pair& p,const melee_query::Reading& copy,const Action& live,
                                const std::array<mem::Handle,4>& roles){
    return live.instance&&live.generation&&copy.valid&&copy.move==live.name&&copy.attacker==p.attacker.id&&
           !copy.defender&&vr::SameHandle(roles[0],p.attacker.handle)&&
           std::all_of(roles.begin()+1,roles.end(),vr::NoActor);
}
}
