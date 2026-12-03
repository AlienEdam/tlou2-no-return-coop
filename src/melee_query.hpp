#pragma once
#include "run-join/native-encounter-start/pins.hpp"
#include "run-join/native-encounter-join/peer_death_melee.hpp"

namespace standalone::melee_query {
using encounter_start_pin::Target;
inline constexpr Target ActionName{"get-current-melee-action-name",0xe7c350,40,0xecec5d9eb0d8d3c8ULL};
inline constexpr Target Attacker{"get-current-melee-action-attacker",0xe7c4a0,40,0x2fde138fb14035a1ULL};
inline constexpr Target Defender{"get-current-melee-action-defender",0xe7c550,40,0xffa66980b8ebda3cULL};
struct Reading {std::uint64_t move{},attacker{},defender{};bool valid{};};
struct FightReadings {
    std::uint64_t physical{},partner{},infected{};
    Reading copy{},enemy{},local{};
};
inline bool Pairs(const Reading& r,std::uint64_t player,std::uint64_t enemy){
    return r.valid&&r.move&&player&&enemy&&player!=enemy&&
           ((r.attacker==player&&r.defender==enemy)||(r.attacker==enemy&&r.defender==player));
}
inline encounter_join::MeleeAtDeath DeathRelation(const Reading& npc,const Reading& player,
    std::uint64_t enemy,std::uint64_t local,std::uint64_t replica){
    using R=encounter_join::MeleeAtDeath;
    if(!enemy||!local||enemy==local||!npc.valid)return R::Unavailable;
    if(npc.move&&(npc.attacker==local||npc.defender==local))return R::LocalPair;
    if(!player.valid)return R::Unavailable;
    if(Pairs(player,local,enemy))return R::LocalPair;
    return Pairs(npc,replica,enemy)?R::ReplicaPair:R::Free;
}
// These native queries run only on the current retail script callback.
template<class Game> Reading Read(Game& game,std::uint64_t subject){
    if(!subject)return {};
    const auto move=game.Call(ActionName,1,&subject);
    if(game.Faulted())return {};
    if(!move)return {0,0,0,true};
    const auto attacker=game.Call(Attacker,1,&subject);
    const auto defender=game.Call(Defender,1,&subject);
    return game.Faulted()?Reading{}:Reading{move,attacker,defender,true};
}
}
