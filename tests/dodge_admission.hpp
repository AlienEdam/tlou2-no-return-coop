// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "infected_start_frame.hpp"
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
        for(unsigned at:{0u,16u,250u,boundary}){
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
    ml::Published attack{};attack.move.npcAttacks=true;attack.move.episode=91;
    attack.actors.host=true;attack.actors.scope=72;attack.actors.playerGeneration=19;
    ml::RecordAttackWindow(attack,170,false);ml::RecordAttackWindow(attack,205,true);
    attack.move.partnerTarget=true;ml::RecordAttackWindow(attack,210,false);
    attack.move.partnerTarget=false;attack.actors.host=false;ml::RecordAttackWindow(attack,215,false);
    unsigned first{},last{},windows{};
    log::lanes[log::Action].Drain([&](const log::Event& row){
        if(std::string_view(row.name)=="local attack window"&&row.data[2]==91){
            Check(row.size==12&&row.data[0]==72&&row.data[9]==19&&
                  (row.data[11]?row.data[1]==205:row.data[1]==170),"attack edge keeps host victim and observation time");
            ++windows;
        }
        if(row.size==24&&row.data[5]==41){
            if(std::string_view(row.name)=="stage first wait"&&row.data[16]==100&&!row.data[17])++first;
            if(std::string_view(row.name)=="stage outcome"&&row.data[17]==142&&row.data[22]==142)++last;
        }
        return true;
    });
    log::archive=archive;log::enabled=enabled;
    Check(first==1&&last==1&&windows==2,"bounded combat records bracket the wait");
    Trial other(0,true);
    Check(other.Step(Event::Far,0)==Fate::Waiting&&other.Step(Event::Enemy,250)==Fate::Waiting&&
          other.head.trace.admission.released==350,"measured reach cleared before later blocker");
    pd::Waiting wait{};wait.move=Dodge(0);wait.arrival=100;
    pd::RecordStage(wait,{Branch::C,"clear"},105,"waited","copy best melee weapon unavailable");
    pd::RecordStage(wait,{Branch::Expired,"expired"},601,"expired");
    Check(!wait.trace.admission.released&&std::string_view(wait.trace.admission.blocker.reason)=="copy best melee weapon unavailable",
          "a retryable submission is a wait even on a clear controller");
}
inline void BoundBodies(){
    namespace fixtures=infected_start_frame_tests;
    namespace ctx=contextual_dodge_motion_tests;
    ctx::Fixture f;
    const auto target=ctx::Address(f.enemy);
    pd::Replay r{};r.unified=true;r.pair.attackerBody=f.actor;r.pair.defenderBody=target;
    fixtures::Locator(f.actor+0x100,{0,0,0},0);
    const auto sample=[&](float distance,float rise,const pd::Move& m){
        fixtures::Locator(target+0x100,{distance,rise,0},0);
        r.move=m;pd::StageSample s{};
        const auto accepted=pd::MeasureStageReach(r,s,nullptr);
        return std::pair{accepted,s.soloReach};
    };
    for(const auto& row:std::array<Reach,6>{{{3.299618f,.200429f},{3.269002f,.189227f},
        {3.387265f,.057060f},{3.348561f,.053216f},{3.973318f,.029730f},{3.941659f,.029937f}}}){
        for(unsigned phase:{0u,1u})Check(sample(row.horizontal,row.rise,Dodge(phase))==std::pair{true,true},"saved geometry reached controllers");
        Check(!sample(row.horizontal,row.rise,Dodge(2)).first,"the counter still requires actual contact");
        Check(!sample(row.horizontal,row.rise,r195_tests::Observer{}.Opening(70)).first,"ordinary melee still capped");
    }
    Check(sample(3,1.5f,Dodge(2))==std::pair{true,false},"contact boundary inclusive");
    Check(!sample(3.0001f,0,Dodge(2)).first&&!sample(5.0001f,0,Dodge(1)).first,"outside both envelopes");
    r.humanTarget=true;
    Check(!sample(4,0,Dodge(0)).first,"human selection cannot use the infected exception");
    r.humanTarget=false;
    r.pair.defenderBody=ctx::Address(f.physical.object);
    Check(!sample(4,0,Dodge(0)).first,"the physical player cannot supply the target");
    ctx::Put(ctx::Address(f.definition)+0x68,ctx::Address(f.playerRow));
    Check(standalone::tw_player_dodge_root::PlayerOnlyDefinition(ctx::Address(f.definition)),"solo definition admitted");
    ctx::Put(ctx::Address(f.definition)+0x70,ctx::Address(f.enemyRow));
    Check(!standalone::tw_player_dodge_root::PlayerOnlyDefinition(ctx::Address(f.definition)),"defender track cannot use the exception");
}
inline void Predecessors(){
    unsigned cases{};
    for(unsigned bits=0;bits<16384;++bits){
        pd::Replay r{};r.scope=5;r.move=Dodge(1);r.pair=r195_tests::Observer{}.pair;
        pd::Mirror play{};play.scope=5;play.pair=r.pair;play.episode=r.move.episode;
        play.last=Dodge(0);play.lastSignedPlayback=play.last.serial;
        play.accepted={10,ml::PlayerDodgeRoot,{},22};
        pd::StageSample s{};s.player=s.parent=play.accepted;s.rolesVerified=true;
        s.decision={Branch::B,"prior"};
        constexpr rule::Reading idle{0,0,0,true};
        s.reads={10,20,30,{ml::PlayerDodgeRoot,20,30,true},idle,idle};
        if(bits&1)++play.scope;
        if(bits&2)++play.episode;
        if(bits&4)++play.pair.attackerBody;
        if(bits&8)++play.pair.defenderBody;
        if(bits&16)++play.accepted.generation;
        if(bits&32)play.closed=true;
        if(bits&64)play.terminal.ended=true;
        if(bits&128)++play.lastSignedPlayback;
        if(bits&256)s.reads.local={71,10,30,true};
        if(bits&512)s.reads.copy.defender=40;
        if(bits&1024)++play.last.guestId;
        if(bits&2048)++play.last.episode;
        if(bits&4096)play.last.ended=true;
        if(bits&8192)play.last.witnessedPair=true;
        pd::GuardSoloDodge(s,r,play,{});
        Check((s.decision.branch==Branch::B)==(bits==0),"only the verified bound signed root can continue");
        ++cases;
    }
    std::cout<<"PASS "<<cases<<" dodge predecessor combinations\n";
}

namespace en=standalone::enemies;
namespace ctx=contextual_dodge_motion_tests;
using Navigation=standalone::runner_guest_position::Action;
enum class Enemy { Idle, Moving, Attacking, Engaged };
enum class Return { Live, Delayed, WrongGeneration };
struct Distance {float gap,rise;};
constexpr Distance reviewOpening{3.387265f,.057060f};
constexpr Distance nearTarget{2.996046f,0};

// Predict the result solely from the scenario. A moving target crosses the
// contact boundary during delayed readback. A real melee hold expires on its
// own clock, even when the player keeps dodging.
struct MovementModel {
    bool issued{},played{},claims{};
    MovementModel(Enemy state,Distance start,Distance finish,unsigned age,bool delayed){
        issued=age<=500&&start.gap<=5&&start.rise<=1.5f&&
            (start.gap<=3||state!=Enemy::Attacking);
        played=issued&&(!delayed||age<500)&&finish.gap<=5&&finish.rise<=1.5f;
        claims=played&&start.gap<=3&&finish.gap<=3;
    }
};
inline Navigation independent{};
struct MovementTrial {
    ctx::Fixture& f;
    nr_enemy::Link link{};
    r195_tests::Observer o;
    pd::Waiting h{};
    Enemy state;
    unsigned calls{};
    MovementTrial(ctx::Fixture& fixture,bool host,Enemy initial,Id move):f(fixture),state(initial){
        link.host=host;
        o.pair.attackerBody=f.actor;o.pair.defenderBody=ctx::Address(f.enemy);
        o.pair.enemy.id=o.pair.defender.id=o.pair.peer=8419389789417923158ULL;
        o.pair.enemy.spawner=8410816843716098218ULL;o.pair.enemy.occurrence=7;
        auto root=o.Opening(100,ml::PlayerDodgeRoot);root.witnessedPair=false;
        h.arrival=1000;h.move=root;
        if(move!=root.name){o.received={o.scope,root,o.pair,985};h.move=r195_tests::Next(root,move);}
        pd::mirror={};pd::SetLease(link,1000,false);
        independent=state==Enemy::Attacking?Navigation::Swing:Navigation::Chase;
    }
    void Observe(Id now,pd::Action live){
        pd::MaintainObserver(link,now,[&](const auto& p){return p==o.pair;},
            [&](const auto&){return std::optional{live};},[](const auto&){return pd::Occupancy::Ready;},
            [](const auto&,const auto&){return false;},[](const auto&,const auto&){return false;});
        Check(standalone::r97_players::dodgeBody.load()==(live.instance?f.actor:0)&&
              standalone::r97_players::dodgeUntil.load()==(live.instance?now+180:0),"partner grant follows the current action");
    }
    void Verify(Id now,bool dodge,bool other)const{
        const auto id=o.pair.enemy.id;
        if(ml::Owns(o.scope,id,now)!=(dodge||other)){
            std::cerr<<"host="<<link.host<<" state="<<unsigned(state)<<" move="<<h.move.name
                     <<" tick="<<now<<" expected dodge="<<dodge<<" other="<<other
                     <<" dodge until="<<ml::dodgeEnemyUntil.load()<<" other until="<<ml::owned[1].until.load()<<'\n';
            Check(false,"scoped enemy ownership differs from model");
        }
        Check(!ml::Owns(o.scope+1,id,now)&&!ml::Owns(o.scope,id+1,now),"unrelated enemy or scope claimed");
        Check((ml::dodgeEnemy.load()==id&&ml::dodgeEnemyScope.load()==o.scope&&ml::dodgeEnemyUntil.load()>=now)==dodge,
              "a separate claim cannot hide a dodge lease");
        if(link.host)return;
        en::RootHistory history{};en::Track track{};const char* reason=nullptr;
        standalone::enemy_animation::Map map{};map.actor=o.pair.defenderBody;map.id=id;map.scope=o.scope;
        const auto expected=dodge||other?Navigation::Engaged:state==Enemy::Attacking?Navigation::Swing:Navigation::Chase;
        Check(en::NavigationActionState(history,track,map,now,reason)==expected,"guest movement changed owner");
    }
    Result Step(Id now,Distance row,Return response,bool adopt=false){
        pd::Replay r{};r.link=link;r.scope=o.scope;r.pair=o.pair;r.move=h.move;r.receivedAt=h.arrival;r.unified=true;
        Check(pd::PrepareSignedStage(pd::mirror,h,r,o.received),"bound signed stage");
        infected_start_frame_tests::Locator(o.pair.defenderBody+0x100,{row.gap,row.rise,0},0);
        f.SetAction(r.move.name,{11,r.move.phase.index,81});
        const auto action=f.proof.action;
        const auto sample=[&](pd::Action expected){
            pd::StageSample s{};
            if(!pd::MeasureStageReach(r,s,nullptr))return s;
            s.reachPassed=s.rolesVerified=true;
            constexpr rule::Reading idle{0,0,0,true};
            auto& q=s.reads;q={10,o.pair.attacker.id,o.pair.enemy.id,idle,idle,idle};
            rule::Proof proof{true};
            if(state==Enemy::Attacking){
                s.enemy={23,77,{},8};q.enemy={77,q.infected,q.partner,true};proof.partnerFight=true;
            }
            if((adopt||expected.instance)&&response!=Return::Delayed){
                s.player=action;
                if(response==Return::WrongGeneration)++s.player.generation;
                s.playing=s.player;q.copy={action.name,q.partner,q.infected,true};proof.playing=proof.partnerFight=true;
            }
            s.decision=rule::Decide(q,proof);
            if(s.soloReach)pd::GuardSoloDodge(s,r,pd::mirror,expected);
            return s;
        };
        return pd::PlaySignedStage(pd::mirror,h,r,sample,[&](pd::Action){
            ++calls;r.acceptedAt=now;return pd::vr::Submission{action,false};
        },[&]{return now;},[](const auto&){Check(false,"dodge cannot end another fight");});
    }
};
inline void EnemyMovement(){
    ctx::Fixture f;
    infected_start_frame_tests::Locator(f.actor+0x100,{0,0,0},0);
    const auto saved=en::readNavigationAction.exchange(+[](std::uintptr_t,Id,std::uint32_t,Id){return independent;});
    const auto oldMirror=pd::mirror;
    auto& slot=ml::owned[1];
    const auto scope=slot.scope.load(),enemy=slot.enemy.load(),until=slot.until.load();
    const auto body=slot.grabBody.load();const auto generation=slot.grabGeneration.load();
    unsigned paths{},solo{},review{};
    for(bool host:{false,true})
    for(auto state:{Enemy::Idle,Enemy::Moving,Enemy::Attacking,Enemy::Engaged})
    for(auto move:{ml::PlayerDodgeRoot,ml::DodgeBack,ml::DodgeBackRight,ml::DodgeLeft,ml::DodgeForwardLeft,ml::DodgeForwardRight,ml::DodgeRight})
    for(auto row:{nearTarget,Distance{3,1.5f},Distance{3.0001f,0},Distance{3.299618f,.200429f},Distance{3.269002f,.189227f},
                  reviewOpening,Distance{3.348561f,.053216f},Distance{3.973318f,.029730f},Distance{3.941659f,.029937f},
                  Distance{5,1.5f},Distance{5.0001f,0},Distance{4,1.5001f}})
    for(auto response:{Return::Live,Return::Delayed,Return::WrongGeneration})
    for(unsigned age:{0u,16u,499u,500u,501u}){
        MovementTrial t(f,host,state,move);
        const bool other=state==Enemy::Engaged,delayed=response!=Return::Live;
        const auto finish=state==Enemy::Moving&&delayed?(row.gap>3?nearTarget:reviewOpening):row;
        const MovementModel model(state,row,finish,age,delayed);
        Id now=1000+age;
        ml::Hold(1,t.o.scope,t.o.pair.enemy.id,other?now+50:0);
        t.Verify(now,false,other);
        auto result=t.Step(now,row,response);
        if(delayed&&model.issued){
            Check(result==Result::Wait&&!pd::mirror.accepted.instance,"wait for exact allocation");
            t.Observe(now,{});t.Verify(now,false,other);
            result=t.Step(++now,finish,Return::Live);
        }
        const bool played=result==Result::Started||result==Result::FreshPhase;
        Check(played==model.played&&t.calls==unsigned(model.issued)&&
              (played?pd::mirror.accepted==f.proof.action:!pd::mirror.accepted.instance),"independent start model");
        const auto live=played?f.proof.action:pd::Action{};
        t.Observe(now,live);t.Verify(now,model.claims,other);
        t.Verify(now+180,model.claims,false);t.Verify(now+181,false,false);
        t.Observe(now+16,live);t.Verify(now+16,model.claims,other);t.Verify(now+181,model.claims,false);
        t.Observe(now+32,{});t.Verify(now+32,false,other);t.Verify(now+51,false,false);
        ++paths;
        if(played&&!model.claims)++solo;
        if(!host&&state==Enemy::Idle&&move==ml::PlayerDodgeRoot&&response==Return::Live&&!age&&
           (row.gap==3.0001f||row.gap==reviewOpening.gap)){
            Check(played&&!model.claims,"review openings must play while chase continues");++review;
        }
    }
    Check(review==2,"both review rows ran");
    for(bool host:{false,true})for(bool adopt:{false,true})for(bool close:{false,true}){
        // Each chain starts at tick 1000, before the previous hold's deadline.
        ml::Hold(1,0,0,0);
        MovementTrial t(f,host,Enemy::Idle,ml::PlayerDodgeRoot);
        Check(t.Step(1000,reviewOpening,Return::Live)==Result::Started,"solo opening");
        t.Observe(1000,f.proof.action);t.Verify(1000,false,false);
        t.h={};t.h.arrival=1016;t.h.move=r195_tests::Next(pd::mirror.last,ml::DodgeBack);
        f.SetAction(ml::DodgeBack,{11,1,81});
        t.Observe(1015,f.proof.action);t.Verify(1015,false,false);
        const auto branch=t.Step(1016,close?nearTarget:reviewOpening,Return::Live,adopt);
        Check(branch==(adopt?Result::AlreadyPlaying:Result::FreshPhase),"native or submitted direction");
        ml::Hold(1,t.o.scope,t.o.pair.enemy.id,1050);
        t.Observe(1016,f.proof.action);t.Verify(1016,false,true);
        t.Observe(1051,f.proof.action);t.Verify(1051,false,false);
        t.h={};t.h.arrival=1060;t.h.move=r195_tests::Next(pd::mirror.last,ml::DodgeBackCounter);
        Check(t.Step(1060,reviewOpening,Return::Live)==Result::Wait,"counter waits for contact");
        t.Observe(1060,pd::mirror.accepted);t.Verify(1060,false,false);
        Check(t.Step(1070,nearTarget,Return::Live)==Result::FreshPhase,"counter confirmed at contact");
        t.Observe(1070,f.proof.action);t.Verify(1070,true,false);
        t.Observe(1080,{});t.Verify(1080,false,false);
    }
    ml::Hold(1,scope,enemy,until,body,generation);
    pd::mirror=oldMirror;en::readNavigationAction=saved;
    std::cout<<"PASS dodge movement "<<paths<<" cases, "<<solo<<" solo confirmations, "<<review<<" review rows, 8 direction and counter chains\n";
}

inline void Run(){
    Bounds();BoundBodies();Predecessors();Records();
    const bool before=log::archive.exchange(false);
    Schedules();EnemyMovement();log::archive=before;
    std::puts("PASS r757 signed solo dodge admission, contact cap, independent occupancy and first wait evidence");
}
}
