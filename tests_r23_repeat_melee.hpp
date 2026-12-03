#pragma once
#include "tests_r22_repeat_melee.hpp"
#include <thread>

namespace r23_repeat_fixture {
namespace stun=standalone::r22_stun;
namespace guard=standalone::r20_off_guard;
namespace melee=standalone::r97_melee;
using guard::Id;
constexpr Id Second=nr_runner::Sid("fist-light-attack-2-hit-inf");
static_assert(Second==0xac3bffc096e68b04ULL);

template<class Ask> void SecondHit(guard::Candidate c,Ask ask,unsigned slot){
    c.spawner=19;c.ordinal=2;c.hostEnemy=400;
    const auto publish=[&](Id move,Id source,Id finishing,bool engaged){
        c.sampled=GetTickCount64();c.expires=c.sampled+400;c.move=move;
        c.flags=guard::Signed|(engaged?guard::Exposed:0u)|guard::NativeAction({move,source,c.npc.id,true},finishing,c.npc.id,c.player.id);
        guard::candidates.Publish(slot,c);
    };
    const auto query=[&](std::uint8_t expected){ask(c.player.body,37,expected);};
    melee::visual.Reset();
    melee::VisualPhase phase{c.scope,1,Second,c.spawner,c.hostEnemy,c.npc.id,c.player.id,c.npc.body,c.player.body,
                             c.npc.generation,c.player.generation,static_cast<std::uint16_t>(c.ordinal),false};
    for(unsigned episode=1;episode<=2;++episode){
        phase.episode=episode;
        Check(melee::visual.Observe(phase,GetTickCount64()),"another real second-hit episode begins on the same guest runner");
        publish(Second,c.player.id,0,true);query(0);ask(c.player.body,0,0);
        auto evidence=c;guard::CheckDisplay(evidence,GetTickCount64());
        Check((evidence.flags&guard::OrdinaryContact)&&(evidence.flags&guard::OrdinaryVisual)&&!(evidence.flags&guard::Occupied),
              "the recorded nonlethal second hit keeps its reciprocal animation and exposed-runner off-guard veto");
        melee::visual.End(c.scope,episode);
    }
    publish(Second,c.player.id,0,false);query(37);
    publish(Second,c.player.id,1,true);query(37);
    publish(Second,c.partner.id,0,true);query(37);
    for(auto actual:{nr_runner::Sid("fist-inf-right-hammer-fist-stomp-sync"),nr_runner::Sid("operation-ground-and-pound-finisher-sync"),
                     nr_runner::Sid("fist-stun-throw-finisher-sync")}){
        publish(actual,c.player.id,0,true);query(37);
    }
    melee::visual.Reset();
}

inline void SharedSamples(){
    stun::Samples samples;const stun::Binding bound{14,29,1001,2001,0x51200,0x62000,33,42,7};
    samples.Bind(bound);const auto general=stun::Predicate::Stunned,knee=stun::Predicate::Knee;
    const auto ask=[&](stun::Predicate p,Id t,bool yes){return samples.Reserve(p,bound.scope,bound.token,bound.runner,yes,t);};
    auto together=[&](stun::Predicate p,Id at,bool result){
        std::array<std::thread,12> workers;std::atomic<unsigned> ready{},admitted{};
        std::atomic<bool> go{};
        for(auto& worker:workers)worker=std::thread([&]{
            ready.fetch_add(1);while(!go.load(std::memory_order_acquire))std::this_thread::yield();
            if(ask(p,at,result))admitted.fetch_add(1);
        });
        while(ready.load()!=workers.size())std::this_thread::yield();
        go.store(true,std::memory_order_release);for(auto& worker:workers)worker.join();
        return admitted.load();
    };
    Check(together(general,300,false)==1&&together(general,301,false)==0&&together(knee,301,false)==1,
          "workers share one sample per runner and getter");
    Check(together(general,301,true)==1&&together(general,302,false)==1&&together(general,426,false)==0&&together(general,427,false)==1,
          "both observed Boolean edges are immediate and equal returns wait 125 ms across workers");
    const auto missed=ask(general,428,true);Check(missed&&!missed.afterGap,"a new Boolean is admitted before validation");
    samples.Miss(missed);Check(!ask(general,428,true),"a missed publication does not spin on the same clock tick");
    const auto recovered=ask(general,429,true);
    Check(recovered&&recovered.afterGap&&!ask(general,430,true),"the next observed return retries and carries a genuine evidence gap");
    samples.Miss(recovered);const auto edge=ask(general,429,false);
    Check(edge&&edge.afterGap,"a real change is preserved at the same tick even after a failed write");
    samples.Forget(bound.slot+1);Check(samples.Current(edge),"unrelated roster slots cannot retire the runner");
    auto changed=bound;++changed.playerGeneration;samples.Bind(changed);
    Check(!samples.Current(edge)&&bool(ask(general,430,false)),"a new player incarnation gets an independent same-value first result");
    samples.Miss(edge);Check(!ask(general,431,false),"a late failed observation cannot reopen the new binding's sampling gap");
    changed.token++;samples.Bind(changed);
    Check(!ask(general,431,true)&&bool(samples.Reserve(general,changed.scope,changed.token,changed.runner,false,431)),
          "a retired practice token cannot produce a record in a new room");
    samples.Forget(bound.slot);Check(!samples.Reserve(general,changed.scope,changed.token,changed.runner,false,560),"room exit ends both getter streams");
    const auto nearWrap=(Id(1)<<30)-4; samples.Bind(bound);
    Check(bool(ask(general,nearWrap,false))&&!ask(general,nearWrap+124,false)&&bool(ask(general,nearWrap+125,false)),
          "an open runner binding keeps its cadence across a millisecond clock wrap");
}
inline void Run(){
    r20_off_guard_fixture::NativeDecision([](auto c,auto ask,const auto&,unsigned slot,const auto&){SecondHit(c,ask,slot);});
    SharedSamples();
}
}
inline void R23RepeatMeleeUnits(){r23_repeat_fixture::Run();}
