// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tw_player_paired.hpp"
#include "victim_roots.hpp"

namespace standalone::tw_player_dodge_root {
namespace mem=native_join::native;
namespace paired=tw_player_paired;
using Id=std::uint64_t;

inline constexpr tw_player_locator::Pin DefinitionPins[]{
    {"current melee action definition resource",0xede220,12,0xb91b56ddc6588f10ULL},
    {"cached resource and owner revision before refresh",0x1574bc0,63,0x227a896db5cf463cULL},
    {"capture defender and attacker handles on the selected action",0xeeefd5,107,0x7016acf8165bec2dULL},
    {"resolve missing animated participants from the action's own handles",0xee17b3,62,0x33a7df5b30f2d494ULL},
    {"create the animated attacker from its authored track",0xeef136,67,0xa718072eedf46264ULL},
    {"create the animated defender only with an authored defender track",0xeef352,51,0x062e0622edb4ab59ULL},
    {"select the action's participant track layout",0xe2f5e2,83,0xf4286483b6e73995ULL}
    ,{"save the released defender before clearing its current slot",0xed9135,0x27,0xa258123aeeb02c7bULL}
    ,{"replace the current defender without releasing it",0xee5039,0x12,0x250ce1c95d45dde0ULL}
};
inline bool MovesPlayer(Id name){
    return name==r97_melee::PlayerDodgeRoot||r97_melee::DodgeDirection(name)||r97_melee::EnemyDirectedDodge(name);
}
struct Proof {
    Id session{},scope{},episode{};
    const std::atomic<Id>* currentScope{};
    const std::atomic<bool>* encounterActive{};
    guest_combat::Actor player{},enemy{};
    std::uintptr_t actor{},defender{};
    victim_roots::Action action{};
    std::uint32_t generation{};
    bool soloOnly{},allowTargetRelease{},releasedTarget{};
    bool operator==(const Proof&)const=default;
};
// One serialized encounter producer. Animation and locator writers only try a read;
// contention hands this update to stock. An epoch never crosses action changes.
inline SRWLOCK proofLock=SRWLOCK_INIT;
inline Proof published{};
inline Id nextEpoch{},expires{};
inline bool selectedSingle{};
inline std::atomic<Id> activeEpoch{},worldEpoch{},worldFrameEpoch{};
inline void ClearNarrow(){activeEpoch.store(0,std::memory_order_release);}
inline void Clear(){worldFrameEpoch.store(0,std::memory_order_release);worldEpoch.store(0,std::memory_order_release);ClearNarrow();}
enum class Participants { Missing, PlayerRow, BothRows, ActionHandles, IndependentSolo, OwnerWorld };
inline std::uintptr_t CurrentDefinition(const Proof&);
inline Participants Binding(const paired::detail::Observation&,const Proof&,std::uintptr_t definition);
inline void Update(Proof proof,Id until){
    if(!until||!proof.session||!proof.scope||!proof.episode||!proof.currentScope||!proof.encounterActive||
       !proof.actor||!proof.defender||!proof.action.instance||!proof.generation||proof.generation!=proof.action.generation||
       !MovesPlayer(proof.action.name)||!TryAcquireSRWLockExclusive(&proofLock)){ClearNarrow();return;}
    bool single=false;
    if(r97_melee::EnemyDirectedDodge(proof.action.name)||proof.soloOnly){
        const auto live=paired::detail::Observe(mem::game,proof.actor);
        const auto def=CurrentDefinition(proof);
        auto binding=Binding(live,proof,def);
        // In retail the physical attacker and its one authored track can remain
        // in the same action after its selected target is detached. Re-admit
        // only on a subsequent encounter tick after we saw that EXACT pair.
        if(binding==Participants::Missing&&proof.allowTargetRelease&&r97_melee::EnemyDirectedDodge(proof.action.name)&&
           selectedSingle&&activeEpoch.load()&&GetTickCount64()<expires&&published.session==proof.session&&
           published.scope==proof.scope&&published.episode==proof.episode&&
           published.actor==proof.actor&&published.defender==proof.defender&&published.player==proof.player&&published.enemy==proof.enemy&&
           published.action==proof.action&&published.generation==proof.generation){
            proof.releasedTarget=true;binding=Binding(live,proof,def);
        }
        if(binding==Participants::Missing){ReleaseSRWLockExclusive(&proofLock);ClearNarrow();return;}
        single=binding==Participants::ActionHandles||binding==Participants::IndependentSolo;
    }
    if(!activeEpoch.load(std::memory_order_acquire)||published!=proof)++nextEpoch;
    published=proof;expires=until;selectedSingle=single;
    activeEpoch.store(nextEpoch,std::memory_order_release);
    ReleaseSRWLockExclusive(&proofLock);
}
inline std::uintptr_t CurrentDefinition(const victim_roots::Action& action){
    // The stock getter can refresh the resource and mark it used. Read only a
    // cache that retail would return directly, including the owner's revision.
    const auto at=action.instance+0xe90;
    std::uintptr_t definition{},owner{},key{};
    std::uint32_t revision{},liveRevision{};
    Id name{};
    victim_roots::Lineage lineage{};
    return mem::Read(at,definition)&&definition&&mem::Read(at+8,owner)&&owner&&
           mem::Read(at+0x10,key)&&key&&mem::Read(at+0x20,revision)&&
           mem::Read(owner+0x58,liveRevision)&&liveRevision==revision&&
           mem::Read(definition,name)&&name==action.name&&mem::Read(action.instance+0xd18,lineage)&&lineage==action.lineage?definition:0;
}
inline std::uintptr_t CurrentDefinition(const Proof& p){return CurrentDefinition(p.action);}
inline bool PlayerOnlyDefinition(std::uintptr_t def){
    std::array<std::uintptr_t,3> tracks{};
    std::uintptr_t expanded{};
    return def&&mem::Read(def+0x68,tracks)&&tracks[0]&&!tracks[1]&&!tracks[2]&&mem::Read(def+0x120,expanded)&&!expanded;
}
inline bool OneAnimatedPlayer(const Proof& p,std::uintptr_t def){
    mem::Handle attacker{},defender{},previous{};
    // The authored contextual dodge animates only participant zero. Retail
    // still saves both selected actors on the action before it builds its rows.
    return PlayerOnlyDefinition(def)&&
           mem::Read(p.action.instance+0x1108,attacker)&&attacker.slot==p.player.handle.slot&&attacker.generation==p.player.handle.generation&&
           mem::Read(p.action.instance+0x1118,defender)&&
           (p.releasedTarget?(!defender.slot&&!defender.generation&&mem::Read(p.action.instance+0x1128,previous)&&
                              previous.slot==p.enemy.handle.slot&&previous.generation==p.enemy.handle.generation):
            defender.slot==p.enemy.handle.slot&&defender.generation==p.enemy.handle.generation);
}
inline Participants Binding(const paired::detail::Observation& seen,const Proof& p,std::uintptr_t definition){
    if(seen.state==paired::State::Unverified||seen.action.live!=p.action.instance||seen.action.generation!=p.generation)return Participants::Missing;
    bool player=false,enemy=false;
    for(const auto& row:seen.rows){
        if(!row.address)continue;
        if(!row.process.live){if(row.process.slot||row.process.generation)return Participants::Missing;continue;}
        const auto same=[&](const guest_combat::Actor& a){
            return row.id==a.id&&row.process.slot==a.handle.slot&&row.process.generation==a.handle.generation;
        };
        if(row.process.live==p.actor&&same(p.player)&&!player)player=true;
        else if(row.process.live==p.defender&&same(p.enemy)&&!enemy)enemy=true;
        else return Participants::Missing;
    }
    if(!player)return Participants::Missing;
    if(enemy)return p.soloOnly||p.releasedTarget?Participants::Missing:Participants::BothRows;
    if(seen.state!=paired::State::Ordinary)return Participants::Missing;
    if(!r97_melee::EnemyDirectedDodge(p.action.name)&&!p.soloOnly)return Participants::PlayerRow;
    if(seen.rows[0].process.live!=p.actor||seen.rows[1].address||seen.rows[2].address||seen.rows[3].address)return Participants::Missing;
    if(!OneAnimatedPlayer(p,definition))return Participants::Missing;
    return p.soloOnly||p.releasedTarget?Participants::IndependentSolo:Participants::ActionHandles;
}
struct Episode {Id scope{},number{},move{};Participants participants{};bool operator==(const Episode&)const=default;};
inline Id Current(std::uintptr_t actor,Id now,Id session,Episode* episode=nullptr){
    const auto epoch=activeEpoch.load(std::memory_order_acquire);
    if(!epoch||!session||!TryAcquireSRWLockShared(&proofLock))return 0;
    const auto proof=published;
    const bool fresh=activeEpoch.load(std::memory_order_relaxed)==epoch&&now<expires&&proof.actor==actor&&proof.session==session;
    ReleaseSRWLockShared(&proofLock);
    if(!fresh||!proof.encounterActive->load()||proof.currentScope->load()!=proof.scope||
       proof.actor==proof.defender||proof.player.handle==proof.enemy.handle||mem::Seat(1)!=proof.player.handle||
       !proof.player.Matches(actor)||!proof.enemy.Matches(proof.defender))return 0;
    const auto local=mem::Player(0);
    if(!local||local==actor||local==proof.defender)return 0;
    const auto before=paired::detail::Observe(mem::game,actor);
    const auto definition=CurrentDefinition(proof);
    const auto binding=Binding(before,proof,definition);
    const bool current=binding!=Participants::Missing&&definition&&before==paired::detail::Observe(mem::game,actor)&&
           proof.enemy.Matches(proof.defender)&&proof.player.Matches(actor)&&mem::Seat(1)==proof.player.handle&&mem::Player(0)==local&&
           ((binding!=Participants::ActionHandles&&binding!=Participants::IndependentSolo)||OneAnimatedPlayer(proof,definition))&&
           definition==CurrentDefinition(proof)&&
           proof.encounterActive->load()&&proof.currentScope->load()==proof.scope&&
           activeEpoch.load(std::memory_order_acquire)==epoch;
    if(current&&episode)*episode={proof.scope,proof.episode,proof.action.name,binding};
    return current?epoch:0;
}
} // namespace standalone::tw_player_dodge_root
