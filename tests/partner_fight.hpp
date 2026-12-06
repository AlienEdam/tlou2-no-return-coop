#pragma once
namespace partner_fight_tests {
inline void Run(){
    using namespace standalone::signed_stage;
    FightReadings r{10,20,30};
    r.local={0,0,0,true};r.copy={88,0,20,true};r.enemy={99,30,20,true};
    Proof proof{};proof.partnerFight=true;
    Check(Decide(r,proof).branch==Branch::Wait,"unverified generation cannot transition");
    proof.stable=true;
    Check(Decide(r,proof).branch==Branch::B,"stable partner fight takes over");
    r.enemy.defender=r.physical;
    Check(Decide(r,proof).branch==Branch::Preserve,"physical target protected");
    std::cout<<"PASS r186 stable partner fight takeover and physical target preservation\n";
}
}
