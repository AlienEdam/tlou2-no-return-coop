// SPDX-License-Identifier: GPL-3.0-only
// Enemy marking input and highlight timing, adapted from Twelve Weeks hawk_eyed.cpp.
#pragma once
#include "enemy_ping_timing.hpp"
#include "enemy_ping_cover.hpp"
#include <cstdint>
#include <optional>

namespace standalone::enemy_ping_hud {
using Id = std::uint64_t;
using enemy_ping::LifetimeMs;
using enemy_ping::Opacity;

struct Player {
    std::uintptr_t slot{};
    std::uint32_t generation{};
    bool operator==(const Player&) const = default;
};
struct CastTicket {
    Id frame{};
    std::uint32_t pool{}, number{};
    std::array<std::uint32_t,CoverProbes.size()> probes{};
    unsigned count{};
};
struct RayPool { unsigned current{}, first{}, count{}; };
inline bool OwnsNewTicket(RayPool before, RayPool after, Id number) {
    return before.current <= 1 && before.current == after.current && before.first == after.first &&
        before.count < 200 && after.count <= 200 && number <= UINT32_MAX && number >= before.first &&
        number-before.first >= before.count && number-after.first < after.count;
}
enum class Poll { Waiting, Finished };
enum class PhysicsPhase { Waiting, Previous, Expired };
inline PhysicsPhase Phase(CastTicket ticket, Id gameFrame, unsigned currentPool) {
    if (gameFrame < ticket.frame || gameFrame-ticket.frame > 2 || currentPool > 1)
        return PhysicsPhase::Expired;
    if (currentPool != ticket.pool) return PhysicsPhase::Previous;
    return gameFrame-ticket.frame < 2 ? PhysicsPhase::Waiting : PhysicsPhase::Expired;
}

// The first sample after joining, reconnecting or respawning establishes whether the
// button is already held. Only a new press may spend one collision query.
class Reticle {
    Id scope_{}, pressedAt_{};
    Player player_{};
    bool sampled_{}, held_{};
    std::optional<CastTicket> cast_;
public:
    void Reset() { *this = {}; }
    template<class Game>
    Id Tick(Game& game, Id scope, Player player, Id now, bool localInput=true) {
        if (!scope || !player.slot || !player.generation) {
            Reset();
            return 0;
        }
        if (scope_ != scope || player_ != player) {
            Reset();
            scope_ = scope;
            player_ = player;
        }
        bool down{};
        const bool readInput = localInput && game.ButtonDown(down);
        const bool pressed = readInput && sampled_ && down && !held_;
        sampled_ = readInput;
        held_ = down;
        Id hit{};
        if (cast_) {
            if (now < pressedAt_ || now-pressedAt_ > 1000 ||
                game.PollCast(*cast_, hit) == Poll::Finished) cast_.reset();
        }
        if (pressed && game.Aiming()) {
            CastTicket ticket{};
            if (game.StartCast(ticket)) {
                cast_ = ticket;
                pressedAt_ = now;
            }
        }
        return hit;
    }
};

}
