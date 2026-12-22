#pragma once
#include "signed_predecessor.hpp"

namespace dodge_admission_tests {
namespace pd=standalone::player_dodge;
namespace ml=standalone::r97_melee;
namespace rule=standalone::signed_stage;
namespace log=standalone::history_log;
using pd::Id;
using pd::Result;
using rule::Branch;
using Reach=standalone::infected_melee_frame::ReachSample;

inline pd::Move Dodge(unsigned phase,Id direction=ml::DodgeBack){
    r195_tests::Observer o;
    auto root=o.Opening(40,ml::PlayerDodgeRoot);root.witnessedPair=false;
    if(!phase)return root;
    auto branch=r195_tests::Next(root,direction);
    return phase==1?branch:r195_tests::Next(branch,ml::DodgeBackCounter);
}
inline void Bounds(){
    const auto nan=std::numeric_limits<float>::quiet_NaN();
    for(const auto direction:{ml::DodgeBack,ml::DodgeBackRight,ml::DodgeLeft,ml::DodgeForwardLeft,ml::DodgeForwardRight,ml::DodgeRight})
    for(unsigned phase=0;phase<3;++phase){
        auto m=Dodge(phase,direction);
        for(float x:{-1.f,0.f,3.f,3.0001f,4.f,5.f,5.0001f,100.f,nan})
        for(float y:{-1.f,0.f,1.5f,1.5001f,nan})
            Check(pd::SoloDodgeReach(m,{x,y})==(phase<2&&x>3&&x<=5&&y>=0&&y<=1.5f),"presentation envelope");
        const auto refuse=[](const pd::Move& v){Check(!pd::SoloDodgeReach(v,{4,0}),"only a plain signed evasion can pass");};
        auto bad=m;bad.witnessedPair=true;refuse(bad);
        bad=m;bad.ended=true;refuse(bad);
        bad=m;bad.npcAttacks=true;refuse(bad);
        bad=m;bad.guestId=0;refuse(bad);
        bad=m;bad.serial=0;refuse(bad);
        bad=m;bad.phase.previous=1234;refuse(bad);
        bad=m;bad.performers.emplace();refuse(bad);
        bad=m;bad.contactFrames.emplace();refuse(bad);
        bad=m;bad.partnerRelative.emplace();refuse(bad);
        bad=m;bad.startFrame.emplace();refuse(bad);
        bad=m;bad.inputBasis.emplace();refuse(bad);
        bad=m;bad.name=nr_runner::Sid("switchblade-light-attack-1");refuse(bad);
    }
    // The six first verified play samples. The last episode left the
    // placement envelope. That does not license a new start there.
    for(const auto& row:std::array<Reach,6>{{{3.299618f,.200429f},{3.269002f,.189227f},
        {3.387265f,.057060f},{3.348561f,.053216f},{3.973318f,.029730f},{3.941659f,.029937f}}})
        Check(pd::SoloDodgeReach(Dodge(0),row)&&pd::SoloDodgeReach(Dodge(1),row),"measured evasion admission");
}
enum class Event { Far, High, Enemy, Partner, Physical, Unknown, Ready, Pending, Unrelated, Reject, Count };
enum class Fate { Waiting, Started, Protected, Failed };
// The oracle uses an event alphabet, no production moves, clocks, proof
// helpers or admission decisions. Once submitted, poll that allocation only.
struct Model {
    unsigned calls{};
    Fate Step(Event event,unsigned age){
        if(age>500)return Fate::Failed;
        switch(event){
        case Event::Physical:return Fate::Protected;
        case Event::Reject:if(!calls){++calls;return Fate::Failed;}return Fate::Waiting;
        case Event::Ready:case Event::Unrelated: calls=1;return Fate::Started;
        case Event::Pending:calls=1;return Fate::Waiting;
        default:return Fate::Waiting;
        }
    }
};
struct Trial {
    r195_tests::Observer o;
    pd::Waiting head{};
    unsigned calls{};
    bool host{};
    Trial(unsigned phase,bool seat):host(seat){
        head.arrival=100;head.move=Dodge(phase);
        if(phase)o.received={o.scope,Dodge(0),o.pair,85};
    }
    Fate Step(Event e,unsigned age){
        const Id now=100+age;
        pd::Replay r{};
        Check(o.Admit(head,r),"signed order must survive waits");
        r.link.host=host;
        const pd::Action action{111,head.move.name,{},19};
        const auto sample=[&](const pd::Action& returned){
            pd::StageSample s{};
            s.reach={e==Event::Far?5.1f:3.7f,e==Event::High?2.f:0.f};
            if(!pd::SoloDodgeReach(head.move,s.reach)){
                s.decision={Branch::Wait,"waiting for bound contact reach"};return s;
            }
            s.soloReach=s.reachPassed=true;
            const rule::Reading idle{0,0,0,true};
            auto& q=s.reads;q={10,20,30,idle,idle,idle};
            rule::Proof proof{true};
            s.rolesVerified=true;
            // Exercise the general partner-fight transition, including
            // occupations it would normally allow the selector to replace.
            if(e==Event::Enemy){s.enemy={23,77,{},8};q.enemy={77,30,20,true};proof.partnerFight=true;}
            if(e==Event::Partner){s.player={24,78,{},9};q.copy={78,20,30,true};proof.partnerFight=true;}
            if(e==Event::Physical)q.local={81,10,30,true};
            if(e==Event::Unrelated)q.local={82,10,40,true};
            if(e==Event::Unknown){s.rolesVerified=false;q.local={};}
            if(returned.instance&&(e==Event::Ready||e==Event::Unrelated)){
                s.playing=s.player=action;q.copy={action.name,20,30,true};proof.playing=proof.partnerFight=true;
            }
            s.decision=rule::Decide(q,proof);
            pd::GuardSoloDodge(s,r,o.played,returned);
            return s;
        };
        const auto result=pd::PlaySignedStage(o.played,head,r,sample,[&](pd::Action){
            Check(r.soloReach&&++calls==1,"one guarded solo submission");
            r.acceptedAt=now;r.scriptCalled=true;r.startEvidence.constructorCalled=true;
            if(e==Event::Reject)return pd::vr::Submission{{},false};
            r.startEvidence.constructorReturned=true;
            return pd::vr::Submission{action,false};
        },[&]{return now;},[](const auto&){Check(false,"range exception cannot end prior fight");});
        if(result==Result::Wait)return Fate::Waiting;
        if(result==Result::Occupied)return Fate::Protected;
        if(result==Result::Refused)return Fate::Failed;
        Check(o.played.accepted==action&&o.played.last.serial==head.move.serial,"confirmed exact action");
        return Fate::Started;
    }
};
inline void Schedules(){
    constexpr unsigned n=static_cast<unsigned>(Event::Count);
    unsigned schedules{},steps{};
    for(unsigned phase:{0u,1u})for(bool host:{false,true})
    for(unsigned boundary:{499u,500u,501u})
    for(unsigned code=0;code<n*n*n*n;++code){
        Trial run(phase,host);Model model;
        unsigned order=code;
        ++schedules;
        for(unsigned at:{0u,16u,boundary,501u}){
            const auto event=static_cast<Event>(order%n);order/=n;
            const auto expected=model.Step(event,at);
            const auto actual=run.Step(event,at);++steps;
            Check(actual==expected&&run.calls==model.calls,"dodge schedule differs from oracle");
            if(actual!=Fate::Waiting)break;
        }
    }
    std::cout<<"PASS dodge schedules "<<schedules<<" paths, "<<steps<<" services\n";
}
inline void Records(){
    const bool archive=log::archive.exchange(true);
    const bool enabled=log::enabled.exchange(true);
    Trial trial(1,false);
    Check(trial.Step(Event::Enemy,0)==Fate::Waiting&&trial.Step(Event::Unknown,12)==Fate::Waiting&&
          !trial.head.trace.admission.released,"unknown is not a release");
    Check(trial.Step(Event::Pending,42)==Fate::Waiting&&trial.Step(Event::Ready,500)==Fate::Started,"release and confirm");
    const auto& a=trial.head.trace.admission;
    Check(a.firstWait==100&&a.predecessor==40&&a.blocker.actor==30&&a.blocker.action.move==77&&a.released==142&&
          a.script==142&&a.constructor==142&&a.returned==142&&a.firstSolo==100,"first blocker and release survive readback");
    rule::History h;h.Put(trial.head.link,trial.head.move,100,600,trial.head.trace,"started","confirmed");
    const auto json=h.Json();
    Check(json.find("\"firstReason\":\"dodge target still active\"")!=json.npos&&
          json.find("\"releaseTick\":142")!=json.npos&&json.find("\"predecessorWire\":40")!=json.npos,"status keeps first hold");
    unsigned first{},last{};
    log::lanes[log::Action].Drain([&](const log::Event& row){
        if(row.size==24&&row.data[5]==41){
            if(std::string_view(row.name)=="stage first wait"&&row.data[16]==100&&!row.data[17])++first;
            if(std::string_view(row.name)=="stage outcome"&&row.data[17]==142&&row.data[22]==142)++last;
        }
        return true;
    });
    log::archive=archive;log::enabled=enabled;
    Check(first==1&&last==1,"bounded combat records bracket the wait");
    Trial other(0,true);
    Check(other.Step(Event::Far,0)==Fate::Waiting&&other.Step(Event::Enemy,250)==Fate::Waiting&&
          other.head.trace.admission.released==350,"measured reach cleared before later blocker");
    pd::Waiting wait{};wait.move=Dodge(0);wait.arrival=100;
    pd::RecordStage(wait,{Branch::C,"clear"},105,"waited","copy best melee weapon unavailable");
    pd::RecordStage(wait,{Branch::Expired,"expired"},601,"expired");
    Check(!wait.trace.admission.released&&std::string_view(wait.trace.admission.blocker.reason)=="copy best melee weapon unavailable",
          "a retryable submission is a wait even on a clear controller");
}
inline void Run(){
    Bounds();Records();
    const bool before=log::archive.exchange(false);
    Schedules();log::archive=before;
    std::puts("PASS r757 signed solo dodge admission, contact cap, independent occupancy and first wait evidence");
}
}

