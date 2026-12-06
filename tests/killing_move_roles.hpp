#pragma once
#include "../src/tw_player_dodge_root.hpp"
#include "../src/melee.hpp"

namespace killing_move_role_tests {
namespace roots=standalone::tw_player_dodge_root;
namespace melee=standalone::r97_melee;
inline void Run(){
    struct AuthoredPair {const char* move;const char* player;const char* defender;};
    constexpr std::array pairs{
        AuthoredPair{"switchblade-charge-stab-sync","ellie-knife-kill-charge-stab--ellie","ellie-knife-kill-charge-stab--npc-f"},
        AuthoredPair{"switchblade-low-cover-chest-stab-sync","ellie-knife-low-cover-kill-chest-stab--ellie","ellie-knife-low-cover-kill-chest-stab--npc-f"}
    };
    for(const auto& pair:pairs){
        alignas(16) std::array<std::byte,0x140> bytes{};
        std::array<std::uint64_t,5> attacker{},defender{};
        attacker[4]=nr_runner::Sid(pair.player);defender[4]=nr_runner::Sid(pair.defender);
        const auto definition=reinterpret_cast<std::uintptr_t>(bytes.data());
        const auto store=[&](std::size_t offset,std::uintptr_t value){std::memcpy(bytes.data()+offset,&value,sizeof(value));};
        melee::Move move{};move.name=nr_runner::Sid(pair.move);move.witnessedPair=true;
        store(0,move.name);store(8,nr_runner::Sid("player-switchblade-finishers"));store(0x10,nr_runner::Sid("unsorted"));
        store(0x68,reinterpret_cast<std::uintptr_t>(attacker.data()));store(0x70,reinterpret_cast<std::uintptr_t>(defender.data()));
        Check(!roots::PlayerOnlyDefinition(definition)&&!melee::PlayerMeleeName(move.name)&&
              !standalone::guest_combat::TerminalMove(move.name)&&!melee::ValidPlayerMelee(move),
              "stock two-track actions cannot travel as player-only paired moves");
        store(0x70,0);
        Check(roots::PlayerOnlyDefinition(definition),"the same predicate recognizes the single-performer control");
    }
    std::puts("PASS r176 both archived killing moves have authored player and defender tracks");
}
}
