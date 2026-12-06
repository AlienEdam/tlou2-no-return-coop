#pragma once
namespace r182_tests {
inline void Run(){
    namespace vr=standalone::victim_roots;
    vr::RunnerBindingJournal journal;vr::Move m{};m.serial=113;m.episode=111;m.phase.index=2;
    vr::Pair before{},after{};before.attacker={{0x2220,5,0},17};before.attackerBody=0x3000;after=before;
    vr::Action parent{0x44,47,{8,1,3},11};
    journal.Note(1,m,true,100,"contact-binding",before,after,parent);
    journal.Note(1,m,true,101,"contact-binding",before,after,parent);
    after.attackerBody+=16;journal.Note(1,m,true,102,"contact-binding",before,after,parent);
    after.attacker.handle.generation++;journal.Note(1,m,true,103,"contact-binding",before,after,parent);
    const auto result=journal.Json();
    Check(result.find("\"tick\":101")==std::string::npos&&result.find("\"tick\":102")!=std::string::npos&&
          result.find("\"body\":12304")!=std::string::npos&&result.find("\"generation\":6")!=std::string::npos&&
          result.find("\"context\":3")!=std::string::npos,"runner evidence distinguishes a body relocation from actor handle reuse");
    const auto hit=vr::ContactAtHit(1,100,after,nullptr,nullptr,&parent,nullptr,true,nullptr);
    Check(hit.beforeHitParent==parent&&hit.observedRunner==vr::RunnerOf(after)&&!hit.cachedRunner.body,"live pre-sign parent survives a missing bound owner");
    std::puts("PASS r182 runner strike actor, body and pre-sign parent retained at contact");
}
}
