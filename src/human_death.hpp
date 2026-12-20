#pragma once
#include "lethal_contacts.hpp"
#include "melee_query.hpp"

namespace standalone::human_death {
namespace lc=lethal_contacts;
using Key=lc::Key;
using Attempt=encounter_join::DeathAttempt;
using Id=std::uint64_t;

// Only a completed guest dispatch may leave work for a later roster poll.
// The contact keeps its original stamp and remains issued even after a move.
inline bool Returned(unsigned index,const Key& key,std::uintptr_t body,bool returned,
                     const encounter_join::PeerDeathDamage& damage){
    if(!returned||!body||!key.victim||index>=lc::slots.size()||damage.before<=0||
       !(damage.amount>0)||!damage.after||*damage.after<=0)return false;
    std::lock_guard guard(lc::lock);
    auto& s=lc::slots[index];
    if(s.key!=key||!s.issued||s.pendingShot||s.ambiguous||s.returnedDeathEntered||s.humanBlowBody)return false;
    s.humanBlowBody=body;
    return true;
}

inline bool Clear(const melee_query::Reading& action,Id subject,Id enemy,Id local,Id partner){
    if(!action.valid||!enemy||!local||!partner||enemy==local||enemy==partner||local==partner)return false;
    if(!action.move)return !action.attacker&&!action.defender;
    if(!action.attacker||!action.defender||action.attacker==action.defender||
       (action.attacker!=subject&&action.defender!=subject))return false;
    return !melee_query::Pairs(action,local,enemy)&&!melee_query::Pairs(action,partner,enemy);
}

template<class Handle>
bool Unrelated(const std::array<Handle,4>& roles,Handle player,Handle enemy){
    bool present=false;
    for(const auto& role:roles){
        if(bool(role.slot)!=bool(role.generation))return false;
        if(!role.slot)continue;
        if(role.slot==enemy.slot)return false;
        if(role.slot==player.slot){
            if(role.generation!=player.generation)return false;
            present=true;
        }
    }
    return present;
}

inline bool Matches(const lc::Slot& s,const Key& key,std::uintptr_t body){
    return s.issued&&!s.ambiguous&&!s.pendingShot&&s.humanBlowBody&&body&&key.victim&&
        lc::SameDeathLife(s.key,key)&&
        ((s.humanBlowBody==body&&s.key==key)||
         encounter_join::MovedDeathBinding(s.humanBlowBody,s.key.victim.entry,s.key.victim.component,
                                            body,key.victim.entry,key.victim.component));
}

struct Request {bool issued{};Id failedAt{};};
template<class Game>
Request Submit(const Game& roster,Id id,Id now){
    // Only this call owns the fault flag. Never clear a fault on the roster.
    return Game{roster.context}.Die(id)?Request{true}:Request{false,now};
}

// An engaged player or an unavailable read keeps the same order pending.
// No melee cancellation and no attack dispatch are allowed on this path.
template<class Current,class Free,class Health,class Die>
std::optional<Attempt> Check(unsigned index,const Key& key,std::uintptr_t body,bool confirmed,
                             Id readAt,Current current,Free free,Health health,Die die){
    if(index>=lc::slots.size())return {};
    Attempt wait{};wait.recheckBeforeDamage=true;
    {
        std::lock_guard guard(lc::lock);
        const auto& s=lc::slots[index];
        if(!s.humanBlowBody||s.key.scope!=key.scope||s.key.target!=key.target||
           s.key.victim.book!=key.victim.book)return {};
        if(s.returnedDeathEntered)return Attempt{};
        if(!confirmed||!Matches(s,key,body))return wait;
        if(s.humanDeathFailedAt&&(readAt<s.humanDeathFailedAt||
           readAt-s.humanDeathFailedAt<encounter_join::EnemyDieRetryMs))return wait;
    }
    if(!current(false,key.victim.generation))return wait;
    const float hp=health();
    if(!std::isfinite(hp)||hp<=0||!free()||!current(true,key.victim.generation))return wait;
    if(!free()||!current(false,key.victim.generation))return wait;
    {
        std::lock_guard guard(lc::lock);
        auto& s=lc::slots[index];
        if(!Matches(s,key,body)||s.returnedDeathEntered)return wait;
        s.returnedDeathEntered=true;
    }
    // Keep the reservation during stock code. Only the first failed call can
    // reopen it, and the original damage stays issued throughout.
    const bool ready=health()==hp;
    const auto request=ready?die():Request{};
    if(!ready||request.failedAt){
        std::lock_guard guard(lc::lock);
        auto& s=lc::slots[index];
        if(!Matches(s,key,body)||(ready&&s.humanDeathFailedAt))return Attempt{};
        if(ready)s.humanDeathFailedAt=request.failedAt;
        s.returnedDeathEntered=false;
        return wait;
    }
    Attempt result{};
    result.issued=request.issued;
    return result;
}
}
