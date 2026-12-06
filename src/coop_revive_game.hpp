#pragma once
#include "coop_revive_health.hpp"
#include "coop_revive_outcome_native.hpp"
#include "coop_revive_target.hpp"
#include "coop_revive_play.hpp"

namespace standalone::coop_revive_game {
inline bool available{};

// Invoked on the serialized retail VM frame. Network packets never carry a
// local actor handle, and only this PC can restore or kill its physical player.
inline void Script(void* vm,std::uint64_t now,bool held){
    if(!available||!vm){coop_revive_target::Clear();return;}
    auto prior=coop_revive::channel.Inspect(now);
    if(prior.terminal||coop_death::channel.Active()!=coop_death::Mode::Idle){
        coop_revive_target::Clear();
        if(prior.terminal&&coop_death::channel.Active()==coop_death::Mode::Idle)
            coop_revive_play::Present(vm,{}, {},now);
        if(prior.terminal&&!coop_death::From(prior).Valid())coop_revive_health::ReleaseTerminal(now,vm);
        coop_death_native::Tick(vm,prior,now);
        if(prior.terminal||coop_death::channel.Active()!=coop_death::Mode::Idle)return;
    }
    // The debit/kill hooks catch a lethal hit synchronously. A standing pair
    // only needs its capability refreshed; down, rescue and get-up use each frame.
    static std::uint64_t nextPairSample{},lastActive{};
    const bool busy=prior.localDown||prior.remoteDown||prior.helping||prior.terminal;
    if(busy)lastActive=now;
    if(!busy&&(!lastActive||now-lastActive>1800)&&!held){
        if(now<nextPairSample)return;
        nextPairSample=now+80;
    }
    const bool current=enemies::worldActive||prior.localDown||prior.terminal;
    if(!current||held||actors::departing||native_join::native::Paused()||
       native_join::native::CurrentScene()!=native_join::Scene::Encounter){
        coop_revive::channel.SetCapable(false);
        coop_revive_target::Clear();
        if(!prior.localDown&&!prior.terminal)coop_revive_health::Reset();
        coop_revive_play::Present(vm,{}, {},now);
        return;
    }
    const auto place=actors::CurrentPlace(native_join::Scene::Encounter);
    const bool pair=coop_revive_health::Bind(now);
    const auto saved=coop_revive_health::Snapshot();
    const bool retained=(prior.localDown||prior.terminal)&&prior.binding&&prior.binding==saved.binding&&
        place.node&&place.node==saved.place.node&&place.sub&&place.sub==saved.place.sub&&
        coop_revive_health::Current(saved,saved.physical,true);
    const auto run=place.start?place.start:retained?saved.place.start:0u;
    if(!place.node||!place.sub||!run){
        coop_revive_target::Clear();
        coop_revive::channel.SetCapable(false);
        coop_revive_play::Present(vm,{}, {},now);
        return;
    }
    const auto seats=coop_revive_play::Sample(vm,run,now,prior.remoteDown||prior.helping);
    coop_revive::channel.SetCapable(pair);
    const auto facing=seats.interactHeld&&prior.remoteDown&&!prior.helping&&!prior.awaitingReply&&!prior.releaseToRetry?
        coop_revive_play::HelperFacing(vm,seats):std::uint16_t{};
    auto state=coop_revive::channel.Tick(now,seats.metres,seats.interactHeld,facing?facing:revive_tracks::UnknownHelper);
    if(state.restorePending&&coop_revive_health::RestoreOwner(now))state=coop_revive::channel.Inspect(now);
    coop_revive_target::Publish(saved,state,now);
    coop_revive_play::Present(vm,seats,state,now);
    if(state.terminal){
        coop_revive_play::Present(vm,{}, {},now);
        if(!coop_death::From(state).Valid())coop_revive_health::ReleaseTerminal(now,vm);
        coop_death_native::Tick(vm,state,now);
    }
}

inline std::string Status(std::uint64_t now){
    const auto s=coop_revive::channel.Inspect(now);
    std::ostringstream o;o<<std::boolalpha<<"{\"available\":"<<available<<",\"paired\":"<<s.negotiated
        <<",\"armed\":"<<s.armed<<",\"localDown\":"<<s.localDown<<",\"partnerDown\":"<<s.remoteDown
        <<",\"localEpisode\":"<<s.localEpisode<<",\"partnerEpisode\":"<<s.remoteEpisode
        <<",\"lastLocalRescue\":"<<s.localRescuedEpisode<<",\"lastPartnerRescue\":"<<s.remoteRescuedEpisode
        <<",\"holdMs\":"<<s.progressMs<<",\"bleedRemainingMs\":"<<s.bleedRemainingMs
        <<",\"terminal\":"<<s.terminal<<",\"health\":"<<coop_revive_health::Status()
        <<",\"deathPresentation\":"<<coop_death_native::Status()<<",\"revivePresentation\":"<<coop_revive_play::performers::Status()
        <<",\"reviveAttempts\":"<<coop_revive::channel.AttemptsJson()<<",\"reviveInteract\":"<<coop_revive_interact::Stats()
        <<",\"enemyTargeting\":"<<coop_revive_target::Json()<<",\"outcomes\":"<<coop_revive_outcome::Json()<<'}';return o.str();
}
}
