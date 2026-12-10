#pragma once
#include "../src/finisher_draw_guard.hpp"
#include "../src/paired_corpse_trace.hpp"
namespace finisher_presentation_tests {
namespace fd=standalone::finisher_draw;
namespace corpse=standalone::paired_corpse;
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
    auto full=std::make_unique<corpse::Journal>();
    for(unsigned i=0;i<66;++i){
        auto life=k;life.rig+=i;life.episode+=i;full->Arm(life,120);
        full->Death(life.scope,life.body,life.rig,life.generation,1,121);
    }
    ::Check(full->Json().find("\"capacityRefusals\":2")!=std::string::npos,"full live death watch counts both refusals");
    std::puts("PASS r362 infected contact, confirmed drawn mismatch and first paired corpse writer survive repeats and recycled lives");
}
}
