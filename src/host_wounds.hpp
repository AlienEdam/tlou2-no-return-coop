#pragma once
#include "hit_wire.hpp"

namespace standalone::host_wounds {
inline hits::Channel channel{hits::Origin::Host};

enum class State {Unavailable,Stale,Alive,Dead,Retired};
struct Reading {
    State state{};
    hits::Stamp victim{};
    float hp{};
    bool hostDeath{},localDeath{};
    const char* retirementReason{};
    std::uintptr_t body{};
};
struct Debit {
    Reading confirmed{};
    float before{};
};

// The roster and this stream can arrive in either order. On a surviving enemy
// the host's post-hit HP is a ceiling. A local or newer hit may already be below it.
template<class Game> hits::Result Settle(const hits::Event& hit,hits::Progress& p,Game& game,Debit* debit=nullptr){
    using R=hits::Result;
    using W=hits::WoundState;
    if(!hits::Valid(hit)||!hit.hostContact)return R::Refused;
    auto state=game.Read(hit,p.victim,p.wound.rosterOnly);
    if(state.state==State::Stale)return R::Refused;
    if(state.state==State::Unavailable)return R::Retry;
    if(p.victim&&state.victim&&state.victim!=p.victim)return R::Refused;
    if(state.state==State::Retired){
        // Only the two roster deaths can finish a receipt after its binding changes.
        // The replacement body must never receive the original damage.
        if(!p.wound.rosterOnly)p.wound.retirementReason=state.retirementReason;
        p.wound.rosterOnly=true;
        if(!state.hostDeath||!state.localDeath)return R::Retry;
        p.wound.after=0;
        p.wound.state=W::DeathObserved;
        return R::Applied;
    }
    if(state.state==State::Dead){
        if(hit.health.after==0&&!state.hostDeath)return R::Retry;
        if(!p.wound.observed)p.wound.before=0;
        p.wound.observed=true;p.wound.after=0;p.wound.state=W::DeathObserved;
        return R::Applied;
    }
    if(!state.victim||!std::isfinite(state.hp)||state.hp<0)return R::Retry;
    p.victim=state.victim;
    if(!p.wound.observed){p.wound.before=state.hp;p.wound.observed=true;}
    p.wound.after=state.hp;
    if(hit.health.after==0){
        // The regular roster owns death and waits for the local paired move.
        if(!state.hostDeath)return R::Retry;
        p.wound.state=W::DeathReported;
        return R::Applied;
    }
    if(state.hp>hit.health.after){
        if(p.issued)return R::Retry;
        if(!game.Lower(hit,state))return R::Retry;
        p.issued=true;
        const auto before=state.hp;
        state=game.Read(hit,p.victim);
        if(state.state==State::Stale||(state.victim&&state.victim!=p.victim))return R::Refused;
        if(state.state==State::Dead){p.wound.after=0;p.wound.state=W::DeathObserved;return R::Applied;}
        if(state.state!=State::Alive||!state.victim||!std::isfinite(state.hp)||state.hp<0)return R::Retry;
        p.wound.after=state.hp;
        if(debit)*debit={state,before};
        if(state.hp>hit.health.after)return R::Retry;
    }
    p.wound.state=p.issued?W::Changed:W::AlreadyIncluded;
    return R::Applied;
}
} // namespace standalone::host_wounds
