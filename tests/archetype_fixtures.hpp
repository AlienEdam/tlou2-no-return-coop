#pragma once
#include "../src/infected_archetype.hpp"
// Recorded recipe identifiers used only by the historical offline fixtures.
namespace standalone::runner_swing {inline constexpr std::uint64_t Spawner=0x74b9395b6091f8aaULL;}
namespace standalone::stalker_swings {inline constexpr std::uint64_t Spawner=0x4bb38fba3a18cf80ULL;}
namespace standalone::infected_navigation {inline constexpr std::uint64_t ClickerSpawner=0x77ffa853a54d9ac7ULL;}
namespace standalone::enemy_segments {
inline constexpr auto RunnerSpawner=runner_swing::Spawner,StalkerSpawner=stalker_swings::Spawner;
}
inline void ArchivedArchetypes(){
    using namespace standalone;
    static std::uint64_t epoch=0x40000000;
    const auto scope=++epoch;
    infected_archetype::registry.Begin(scope);
    infected_archetype::registry.Observe(scope,runner_swing::Spawner,encounter_start::Sid("infected-runner"));
    infected_archetype::registry.Observe(scope,stalker_swings::Spawner,encounter_start::Sid("infected-stalker"));
    infected_archetype::registry.Observe(scope,infected_navigation::ClickerSpawner,encounter_start::Sid("infected-clicker"));
}
