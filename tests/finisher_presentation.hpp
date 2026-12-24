#pragma once
#include "../src/finisher_draw_guard.hpp"
#include "../src/paired_corpse_trace.hpp"
namespace finisher_presentation_tests {
namespace fd=standalone::finisher_draw;
namespace corpse=standalone::paired_corpse;
template<class Death> inline void Handback(bool host,bool matched,unsigned drawGap,unsigned elapsed,standalone::player_dodge::Move m,Death settle){
    using namespace r199_tests;
    namespace context=contextual_dodge_motion_tests;
    context::Fixture f;context::NativeLease session(f,host);
    pd::Mirror mirror{};pd::Waiting wait{};pd::Replay r{session.link,f.scope.load(),m};
    r.pair={{},context::enemyId,f.proof.player,f.proof.enemy,f.actor,context::Address(f.enemy)};
    wait.move=m;wait.arrival=1000;r.unified=true;r.receivedAt=1000;
    const auto saved=fd::published.load();const auto oldReturned=fd::returned;const auto oldStage=pd::returnedFinisherStage;
    fd::published.store({});fd::returned={};pd::returnedFinisherStage={};
    unsigned starts{},ends{},releases{},reads{};bool waiting=true;
    const pd::Action exact{context::Address(f.action),m.name,{},context::actionGeneration};
    const auto service=[&]{
        return pd::PlaySignedStage(mirror,wait,r,[&](const pd::Action& submitted){
            ++reads;pd::StageSample s{};s.rolesVerified=true;
            s.decision={waiting?Branch::Wait:submitted.instance?Branch::A:Branch::B,"fixture controller"};
            if(submitted.instance)s.playing=exact;
            return s;
        },[&](const auto&){++starts;return standalone::victim_roots::Submission{exact,false};},
        []{return 1010ull;},[](const auto&){},[](auto&,const auto&){});
    };
    ::Check(service()==pd::Result::Wait&&!starts,"waiting stage has no native constructor");
    waiting=false;service();
    const auto key=pd::DrawKey(r.scope,m,r.pair);
    ::Check(starts==1&&mirror.accepted==exact&&fd::published.load().key==key,"accepted native stage arms the draw route");
    standalone::placement_clock::Match sample{};sample.owner.rotation={0,0,0,1};sample.copy.rotation={0,1,0,0};
    sample.sourceUs=100000;sample.localMs=1000;
    auto draw=[&](auto body,unsigned frame,unsigned now){pd::ObserveFinisherDraw(body,frame,now,[&](const auto&,auto){return std::optional{sample};});};
    draw(f.actor,10,1000);draw(f.actor,11,1001);
    ::Check(!fd::Confirmed(key,1001),"two draws need independent owner samples");
    auto moved=std::make_unique<decltype(f.replica.object)>(f.replica.object);
    const auto newBody=context::Address(*moved);f.replica.slot[1]=newBody;
    sample.sourceUs+=elapsed*1000;sample.localMs+=elapsed;
    draw(f.actor,10+drawGap,1000+elapsed);draw(newBody,10,1000+elapsed);
    ::Check(!fd::Confirmed(key,1000+elapsed),"stale address and repeated render frame are excluded");
    draw(newBody,10+drawGap,1000+elapsed);
    bool protect=true;auto current=exact;
    const auto handback=[&]{return pd::HandbackFinisher(mirror,r.scope,1000+elapsed,host,
        [&](const auto& p){return p.attackerBody==newBody&&p.defender==f.proof.enemy;},
        [&](const auto&){return !protect;},[&](const auto&){return current;},[](const auto&,const auto&){return true;},
        [&](const auto& p,const auto& a){::Check(p.attackerBody==newBody&&a==exact,"end exact relocated native allocation");++ends;return true;},
        [&]{++releases;});};
    ::Check(!handback()&&!ends,"protected physical fight owns its action");
    protect=false;++current.generation;
    ::Check(!handback()&&!ends,"replacement native allocation stays active");current=exact;
    namespace hr=standalone::enemies::host_root;
    namespace hm=standalone::host_motion;
    auto state=std::make_unique<hr::State>();
    const auto priorMode=standalone::enemies::matchedTiming.exchange(matched);
    const auto frame=10+drawGap;
    const auto time=1000000ull+elapsed*1000;
    hm::Source target{};target.sequence=1;target.received=time;target.captured=1000000;
    target.pose.position={1,0,0};target.pose.rotation={0,0,0,1};
    ::Check(state->stream.Push(target),"received the ordinary host sample before the confirmed handback");
    state->timed.clock.Packet(target);
    const auto owner=[&]{return mirror.closed?hm::Owner::Ordinary:hm::Owner::Signed;};
    ::Check(!hr::Select(*state,frame,owner(),true,time,time).Ready(),"signed finisher holds the ordinary writer");
    auto visible=target.pose;visible.position[0]+=(drawGap==4?1.0f:.1f);
    state->timed.handback.Draw(frame,time,visible);
    ::Check(handback()&&!handback()&&releases==1&&ends==1,"exact native action and lease end once");
    const auto nextDraw=hr::Select(*state,frame+1,owner(),true,time+16000,time+16000);
    ::Check(nextDraw.Ready()&&nextDraw.pose==(matched?visible:target.pose),
            "first ordinary draw follows the selected timing after the confirmed release");
    if(matched)::Check(drawGap==4?state->timed.handback.large==1&&state->timed.handback.glide:state->timed.handback.started==1,
                       "matched release selects the long return or the drawn-pose blend");
    standalone::enemies::matchedTiming=priorMode;
    f.replica.slot[1]=f.actor;r.pair.attackerBody=f.actor;
    auto next=m;++next.serial;next.phase={m.phase.index?m.phase.root:m.name,m.name,m.phase.index+1};
    r.move=next;wait={};wait.move=next;wait.arrival=1000;
    pd::ReceivedStage received{r.scope,m,mirror.pair,1000};
    ::Check(pd::PrepareSignedStage(mirror,wait,r,received),"signed order survives another body move after handback");
    const auto before=reads;
    ::Check(service()==pd::Result::Refused&&starts==1&&reads==before,"later stage stays on owner stream before native read or start");
    // Another signed opening on this same victim can already be waiting for contact.
    pd::Waiting queued{};pd::Replay pending=r;pending.move.episode=pending.move.serial=next.serial+10;
    pending.move.phase={};queued.arrival=1000;queued.move=pending.move;pd::Mirror waitingMirror{};
    bool dead=false;
    const auto pendingService=[&]{
        return pd::PlaySignedStage(waitingMirror,queued,pending,[&](const auto&){
            pd::StageSample s{};s.decision={dead?Branch::Preserve:Branch::Wait,dead?"dead victim":"waiting for contact"};return s;
        },[&](const auto&){++starts;return standalone::victim_roots::Submission{};},
        []{return 1040ull;},[](const auto&){},[](auto&,const auto&){});
    };
    ::Check(pendingService()==pd::Result::Wait,"unverified opening waits before stock death");
    dead=settle();
    ::Check(dead&&pendingService()==pd::Result::Refused&&starts==1,"death while waiting retires without another constructor");
    auto end=next;++end.serial;end.ended=true;
    auto recycled=r.pair;++recycled.defender.handle.generation;
    ::Check(!pd::EndSignedInfected(mirror,r.scope,end,recycled,[]{return false;})&&
        pd::DrawKey(r.scope,end,recycled)!=fd::returned,"old handback and late END cannot match a recycled victim");
    ::Check(pd::EndSignedInfected(mirror,r.scope,end,r.pair,[]{return false;})&&
        !pd::EndSignedInfected(mirror,r.scope,end,r.pair,[]{return false;})&&mirror.terminal.ended,"late signed END processed once");
    fd::published.store(saved);fd::returned=oldReturned;pd::returnedFinisherStage=oldStage;
}
inline void Run(){
    using namespace r199_tests;
    // Five same-side measurements retained by r361. Reach and authority are
    // injected independently so each observation exercises the native start decision.
    struct Start {unsigned episode;float distance,angle;bool allowed;};
    for(const auto& x:std::array<Start,5>{{{101,.061102f,2.757352f,true},{125,.140747f,9.054053f,true},
        {119,.29334f,17.589123f,false},{344,.586906f,28.692213f,false},{584,.685117f,26.545996f,false}}}){
        pd::Replay r{};r.link.host=true;r.move=r197_tests::Stage(false);r.move.episode=x.episode;
        r.receivedAt=100;r.opensPlacement=true;body::Correction correction;r.placement=&correction;
        pd::StageSample sample{};sample.rolesVerified=true;sample.decision={Branch::B,"controlled clear pair"};
        const auto decision=pd::PreviewStage(r,pd::Mirror{},sample,101,[&]{
            body::Plan plan;plan.kind=body::Placement::InPlace;plan.before=At(1);plan.infected=At(0);
            plan.target=At(1+x.distance,x.angle);return plan;},[](auto&,auto&,const auto*){return true;});
        ::Check((decision.decision.branch==Branch::B)==x.allowed,"archived in-place decision");
    }
    for(const auto& values:std::array<std::array<float,3>,5>{{{.076f,17.367f,0},{.284f,32.578f,0},
            {.186f,22.617f,0},{.266f,26.653f,.509f},{.280f,16.f,0}}}){
        body::Correction measured{};measured.ownerSourceUs=700;measured.comparisonTickMs=50;
        measured.targetOwnerMetres=.295f;measured.targetOwnerDegrees=values[2];
        ::Check(body::ContactMatches(At(1),At(0),At(1+values[0],values[1]),&measured),"matched owner confirms same-side modest turn");
        measured.targetOwnerDegrees=7;
        ::Check(!body::ContactMatches(At(1),At(0),At(1+values[0],values[1]),&measured),"unconfirmed target heading waits");
        measured.targetOwnerDegrees=0;
        ::Check(!body::ContactMatches(At(-.1f),At(0),At(.1f,25),&measured)&&
                !body::ContactMatches(At(1),At(0),At(1,170),&measured),"owner evidence cannot authorize opposite side or reversed copy");
    }
    for(float angle:{169.9f,162.6f,14.9f}){
        fd::Evidence guard{};
        standalone::placement_clock::Match match{};
        match.owner={{0,0,0},{0,0,0,1}};match.copy=match.owner;
        match.copy.rotation=At(0,angle).rotation;
        match.sourceUs=1000;match.localMs=10;guard.Observe(10,match);
        guard.Observe(11,match);::Check(!guard.confirmed,"one owner sample never confirms a handback");
        match.sourceUs+=16000;match.localMs+=16;guard.Observe(11,match);
        ::Check(guard.confirmed==(angle>100.f),"only a second fresh disagreement relinquishes the copy");
        match.localMs+=90;match.sourceUs+=90000;guard.Observe(16,match);
        ::Check(!guard.confirmed,"a late independent comparison cannot confirm an old one");
    }
    auto ledger=std::make_unique<corpse::Journal>();
    const corpse::Body k{1,119,77,100,200,300,5,true};ledger->Arm(k,100);
    const corpse::Pose good{{10,0,10},{0,0,0,1}},displaced{{8,0,8},{0,0,0,1}};
    ledger->Draw(1,100,200,5,11,101,true,good);
    corpse::Write w{};w.frame=12;w.begin=2;w.end=3;w.caller=123;w.site="world pose";w.before=good;w.after=displaced;
    w.inputRead=w.physicsRead=true;w.motion=3;w.lanes=3;w.input[0]=8;
    ledger->Writer(k,w);w.site="later matrix";w.end=4;ledger->Writer(k,w);
    ledger->Draw(1,100,200,6,12,103,false,displaced);
    ::Check(ledger->Json().find("world pose")==std::string::npos,"a recycled victim cannot publish the old writer");
    ledger->Draw(1,100,200,5,12,104,true,displaced);ledger->Draw(1,100,200,5,13,105,false,displaced);
    const auto json=ledger->Json();
    ::Check(json.find("world pose")!=std::string::npos&&json.find("later matrix")==std::string::npos&&
        json.find("\"physicsMotion\":3")!=std::string::npos,"death retains the first observed writer across the live-to-dead draw");
    auto fresh=k;fresh.episode++;fresh.generation++;
    ledger->Arm(fresh,106);ledger->Death(1,100,200,6,14,107);
    const auto next=ledger->Json();
    ::Check(next.find("\"episode\":120")!=std::string::npos&&next.find("\"deadFrame\":14")!=std::string::npos,
            "the next life records a verified invisible death independently");
    for(unsigned i=0;i<220;++i){
        auto life=k;life.episode=1000+i;life.generation+=10+i;life.rig+=i+1;life.body+=i+1;
        const auto tick=10000+5000ull*i;
        ledger->Arm(life,tick);ledger->Death(life.scope,life.body,life.rig,life.generation,i+21,tick+1);
    }
    const auto retained=ledger->Json();
    ::Check(retained.find("world pose")!=std::string::npos&&retained.find("\"capacityRefusals\":0")!=std::string::npos,
            "220 completed deaths preserve the measured jump and first writer");
    for(bool rebind:{false,true}){
        auto living=std::make_unique<corpse::Journal>();
        for(unsigned i=0;i<64;++i){
            auto life=k;life.episode+=i;life.rig+=i;
            living->Arm(life,100);
            living->Draw(life.scope,life.body,life.rig,life.generation,1,101,true,good);
            living->Draw(life.scope,life.body,life.rig,life.generation,2,102,true,displaced);
        }
        auto later=k;later.episode=900;later.rig+=rebind?0:64;
        const unsigned tick=rebind?103:5000;
        if(!rebind){
            living->Arm(later,103);
            ::Check(living->Json().find("\"capacityRefusals\":1")!=std::string::npos,"protect all 64 active living watches");
        }
        living->Arm(later,tick);
        living->Draw(later.scope,later.body,later.rig,later.generation,8,tick+1,true,good);
        living->Draw(later.scope,later.body,later.rig,later.generation,9,tick+2,false,displaced);
        const auto savedDeath=living->Json();
        ::Check(savedDeath.find("\"episode\":900")!=std::string::npos&&savedDeath.find("\"deadFrame\":9,\"jumpFrame\":9")!=std::string::npos,
                "64 living jumps cannot suppress a death after expiry or rig reassignment");
    }
    std::puts("PASS r366 active corpse watches remain reserved, living jumps release on expiry or rearm, dead jump survives 220 actions");
    auto full=std::make_unique<corpse::Journal>();
    for(unsigned i=0;i<66;++i){
        auto life=k;life.rig+=i;life.episode+=i;full->Arm(life,120);
        full->Death(life.scope,life.body,life.rig,life.generation,1,121);
    }
    ::Check(full->Json().find("\"capacityRefusals\":2")!=std::string::npos,"full live death watch counts both refusals");
    std::puts("PASS r362 infected contact, confirmed drawn mismatch and first paired corpse writer survive repeats and recycled lives");
}
}
