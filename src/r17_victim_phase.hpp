#pragma once
#include "r97_commands.hpp"
#include "r97_melee.hpp"
namespace standalone::r97_commands {
inline Phase Visual(bool host,std::uint64_t scope,std::uint64_t now){
    r97_melee::VisualPhase move{};
    if(!r97_melee::ActiveVisualPhase(host,scope,now,move))return {};
    return {{move.scope,move.spawner,move.ordinal,move.episode},move.name,move.hostId,move.guestId,
            move.enemyActor,move.enemyGeneration,move.host,{move.playerId,move.playerActor,move.playerGeneration}};
}
}
