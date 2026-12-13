#pragma once
#include "guest_runner_position.hpp"
#include "death_presentation.hpp"

namespace infected_root_life_tests {
using namespace guest_runner_position_tests;

inline void Run(){
    namespace life=standalone::enemy_death;
    RunnerScene runner;
    const bool retail=r52_native::Initialize();
    const auto binding=runner.track.binding;
    const auto slot=runner.f.enemyHandle.slot;
    const auto sample=r52_native::Body(false,runner.scope,standalone::runner_swing::Spawner,binding.id,runner.track.peerId,0);
    std::uintptr_t table{},component{};
    Require(mem::Read(sample.actor,table)&&mem::Read(sample.actor+0x610,component)&&component,"stock NPC health component");
    ea::game=table-life::retail::Classes.front();
    Put(binding.actor,table);Put(binding.actor+0x610,component);
    const auto ground=BodyAt({-68.73f,.03f,140.74f});
    const auto host=BodyAt({-65.33f,.03f,140.74f});
    for(const auto spawner:{standalone::runner_swing::Spawner,standalone::stalker_swings::Spawner}){
        r52_native::Health(true);
        Actor::Write(runner.npc.body.data(),&ground);
        Require(en::SetOrdinaryRoot(spawner,binding,slot,host)&&en::RootMatches(runner.npc.Position(),host),"living enemy follows the host");
        r52_native::Health(false);
        Actor::Write(runner.npc.body.data(),&ground);
        Require(!en::SetOrdinaryRoot(spawner,binding,slot,host)&&en::RootMatches(runner.npc.Position(),ground),"local death keeps the native body position");
        Put(binding.actor+0x610,std::uintptr_t{});
        Require(!en::SetOrdinaryRoot(spawner,binding,slot,host)&&en::RootMatches(runner.npc.Position(),ground),"missing health waits for a stable body");
        Put(binding.actor+0x610,component);r52_native::Health(true);
        auto obsolete=binding;++obsolete.generation;
        Require(!en::SetOrdinaryRoot(spawner,obsolete,slot,host)&&en::RootMatches(runner.npc.Position(),ground),"previous generation cannot move the replacement");
    }
    r52_native::Close();
    std::printf("PASS r139 living runner and stalker placement, local death, unknown life and reused body (%s predicate)\n",
                retail?"retail":"fixture");
}
} // namespace infected_root_life_tests
