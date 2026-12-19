#pragma once
#include "guest_dodge.hpp"
#include <atomic>

namespace standalone::r28_grab {
using Id=std::uint64_t;
inline constexpr Id GrabType=0x0d6f7368c3a75726ULL;
enum class Phase {None,Tell,Lunge,Connected,Escape,Terminal};
Phase Classify(Id name);
inline bool Holds(Phase phase){return phase==Phase::Connected||phase==Phase::Terminal;}
inline bool VictimOwned(Phase phase){return Holds(phase)||phase==Phase::Escape;}
struct Action {std::uintptr_t address{};Id name{};bool operator==(const Action&)const=default;};
struct Bodies {std::uintptr_t attacker{},defender{};};
template<class Bound,class ReadAction,class ReadBodies>
Phase ResolveNative(std::uintptr_t enemy,std::uintptr_t player,Bound bound,ReadAction readAction,ReadBodies readBodies){
    if(!enemy||!player||enemy==player||!bound())return Phase::None;
    const auto action=readAction();
    const auto phase=Classify(action.name);
    if(!action.address||!VictimOwned(phase))return Phase::None;
    const auto sides=readBodies();
    return sides.attacker==enemy&&sides.defender==player&&readAction()==action&&bound()?phase:Phase::None;
}

// Read the stock melee action and actual physical participants at the native contact.
Phase NativePhase(std::uintptr_t game,std::uintptr_t enemyActor,std::uint32_t enemyGeneration,
                  std::uintptr_t playerActor,std::uint32_t playerGeneration,unsigned seat);
// r218 (GOAL 60): role, not move. True when this seated player's current native action
// names the infected as attacker and the player as defender: the infected holds the player.
bool EnemyHoldsPlayer(std::uintptr_t game,std::uintptr_t enemyActor,std::uint32_t enemyGeneration,
                         std::uintptr_t playerActor,std::uint32_t playerGeneration,unsigned seat);
inline std::atomic<std::uint64_t> roleRescues{};
inline bool OwnsNativeDamage(std::uintptr_t game,std::uintptr_t enemyActor,std::uint32_t enemyGeneration,
                             std::uintptr_t playerActor,std::uint32_t playerGeneration){
    return Holds(NativePhase(game,enemyActor,enemyGeneration,playerActor,playerGeneration,0));
}
struct Actors {
    Id enemy{},player{};
    std::uintptr_t enemyBody{},playerBody{};
    std::uint32_t enemyGeneration{},playerGeneration{};
    bool operator==(const Actors&)const=default;
};
enum class Decision {Continue,NativePair,OwnerRequired,Evaded,Escaped};
struct Attempt {
    Actors actors{};
    Id episode{},name{};
    Phase phase{};
    Decision outcome{};
    bool ended{};
};
inline bool SamePair(const melee_query::Reading& action,const Actors& actors){
    return action.valid&&action.move&&action.attacker==actors.enemy&&action.defender==actors.player;
}
inline Phase LocalPair(const Actors& actors,const melee_query::Reading& player,const melee_query::Reading& npc){
    if(!SamePair(player,actors)||!SamePair(npc,actors)||player.move!=npc.move)return Phase::None;
    const auto phase=Classify(player.move);
    return VictimOwned(phase)?phase:Phase::None;
}
// Each signed stage has its own episode. A lunge, its enter and its hold share
// the victim's verdict; a later opening from the same sender starts a new attempt.
inline Decision Admit(Attempt& attempt,const Actors& actors,Id episode,Id name,
                      const melee_query::Reading& player,const melee_query::Reading& npc,bool aimsAtPlayer){
    const auto phase=Classify(name);
    if(attempt.actors!=actors)attempt={actors};
    if(episode<attempt.episode)return Decision::OwnerRequired;
    if(episode>attempt.episode){
        const bool newOpening=phase==Phase::Tell&&attempt.phase!=Phase::Tell;
        const bool newLunge=phase==Phase::Lunge&&attempt.phase!=Phase::Tell&&
            (attempt.phase!=Phase::Lunge||(attempt.ended&&name==attempt.name));
        if(newOpening||newLunge||phase==Phase::None)attempt.outcome=Decision::Continue;
        attempt.episode=episode;attempt.name=name;attempt.phase=phase;attempt.ended=false;
    }
    const auto local=LocalPair(actors,player,npc);
    // A native catch owns P2 even if an earlier dodge happened during the approach.
    // Conversely a solo NPC reporting a connected stage cannot put P2 in a struggle.
    if(local!=Phase::None){
        if(local==Phase::Escape){attempt.outcome=Decision::Escaped;return Decision::Escaped;}
        return player.move==name?Decision::NativePair:Decision::OwnerRequired;
    }
    if(phase==Phase::None)return Decision::Continue;
    if(attempt.outcome==Decision::Escaped||attempt.outcome==Decision::Evaded)return attempt.outcome;
    if((phase==Phase::Lunge||phase==Phase::Connected)&&aimsAtPlayer&&
       guest_dodge::SoloDodge(player,actors.player)){
        const auto localNpc=Classify(npc.move);
        if(localNpc==Phase::Tell||localNpc==Phase::Lunge){
            attempt.outcome=Decision::Evaded;return Decision::Evaded;
        }
    }
    return VictimOwned(phase)?Decision::OwnerRequired:Decision::Continue;
}
}
