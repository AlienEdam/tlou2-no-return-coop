#pragma once
#include "guest_combat.hpp"
#include "melee_query.hpp"
#include "paired_melee.hpp"

namespace standalone::paired_melee {
inline void ConfirmGuest(Local& local,const guest_combat::Fight& fight,std::uintptr_t player,Clock now){
    r97_melee::VisualPhase phase{};
    const auto& window=fight.offensive?r97_melee::visual:r97_melee::defense;
    local.observed=fight.local.Matches(player)&&fight.victim.Matches(local.actor)&&window.Read(false,local.version,now,phase)&&
        GuestPairMatches(local,phase,player,fight.local.id,fight.local.handle.generation);
    if(local.observed)local.episode=phase.episode;
}
// Called after the guest's existing read-only action observation. Script
// queries never run on the network worker or the animation callback.
inline void ObserveScript(void* context,Clock now,bool held){
    static Clock last{};static std::uint64_t lastVersion{};static bool watching{};
    const auto link=enemies::CurrentLink();const auto version=enemies::scopeVersion.load();
    if(held||!context||!enemies::worldActive.load()||!native_join::shared.actorAllowed||!link.Fresh(now)){
        if(watching)channel.Observe({});watching=false;last=0;return;
    }
    if(last&&version==lastVersion&&now>=last&&now-last<Interval)return;
    last=now;lastVersion=version;watching=true;
    Local local;local.scope=From(link);local.version=version;local.host=link.host;
    if(!link.host){
        const auto fight=guest_combat::LocalMeleeView(now);
        if(fight.move&&fight.scope==local.scope&&fight.key.run==link.run&&fight.key.encounter==link.encounter&&fight.at&&now>=fight.at&&now-fight.at<=ObservationLife){
            local.actor=native_join::native::Resolve(fight.victim.handle);local.generation=fight.victim.handle.generation;
            local.pair={fight.key.spawner,fight.victim.id,fight.hostId,fight.move,fight.key.occurrence,!fight.offensive};local.at=fight.at;
            local.observed=local.actor&&local.generation&&fight.key.id==fight.victim.id&&bool(local.pair);
            if(local.observed){
                const auto player=native_join::native::Player(0);
                if(runner_trace::Runner(fight.victim.id))
                    runner_trace::Push(runner_trace::Kind::Melee,0,fight.move,fight.offensive?fight.local.id:fight.victim.id,
                                       fight.offensive?fight.victim.id:fight.local.id);
                if(enemy_animation::nativeCommands.load(std::memory_order_relaxed))ConfirmGuest(local,fight,player,now);
            }
        }
    }else if(channel.NeedHostProbe(version,now)||runner_trace::Hot()){
        const auto seat=native_join::native::Seat(0);const auto player=native_join::native::Resolve(seat);
        const auto identity=guest_combat::Identify(player);
        if(identity.id&&identity.handle==seat&&player!=native_join::native::Player(1)){
            enemies::Game game{context,false};const auto read=melee_query::Read(game,identity.id);
            local.observed=read.valid&&(!read.move||(read.attacker&&read.defender&&(read.attacker==identity.id||read.defender==identity.id)))&&
                native_join::native::Seat(0)==seat&&identity.Matches(player);
            if(read.move&&(runner_trace::Runner(read.attacker)||runner_trace::Runner(read.defender)))
                runner_trace::Push(runner_trace::Kind::Melee,1,read.move,read.attacker,read.defender);
            local.hostContactA=read.attacker;local.hostContactB=read.defender;local.at=now;
        }
    }
    channel.Observe(local);
}
}
