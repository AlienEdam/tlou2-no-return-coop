#pragma once
#include <cstdint>
#include <optional>
#include "native_death_delay.hpp"

namespace encounter_join {
struct DeathAction {
    std::uintptr_t body{}, partnerBody{}, instance{};
    std::uint64_t move{};
    std::uint32_t generation{}, partnerGeneration{}, actionGeneration{};
    bool operator==(const DeathAction&) const = default;
};
template<class Read,class Confirm,class Abort>
bool ReleaseKilledGrab(Read read,Confirm killed,Abort abort){
    const auto grab=read();
    return grab.instance&&grab.actionGeneration&&killed(grab)&&read()==grab&&abort(grab);
}
enum class MeleeAtDeath {Unavailable, Free, LocalPair, ReplicaPair, NativeAction, HoldingGuest};
inline bool NeedsRelease(MeleeAtDeath state){return state==MeleeAtDeath::ReplicaPair || state==MeleeAtDeath::NativeAction;}
struct DeathReading {
    MeleeAtDeath state{};
    DeathAction action{};
    bool operator==(const DeathReading&) const = default;
};
inline DeathReading NativeDeathReading(std::uintptr_t body,std::uint32_t generation,const NativeMeleeAction& action){
    return {action.instance?MeleeAtDeath::NativeAction:MeleeAtDeath::Free,
            {body,0,action.instance,action.move,generation,0,action.generation}};
}
// The waiting reservation covers the gap between signed finisher stages. Once
// native playback starts, also track the exact allocation independently.
template<class Observe, class Reserved>
DeathReading ClassifyNativeDeath(std::uintptr_t body,std::uint32_t generation,
        const std::optional<NativeDeathObservation>& observed,Observe observe,Reserved reserved){
    if(!observed)return {};
    const auto delay=observe(*observed);
    if(!delay)return {};
    if(delay->signedWait&&observed->signedPlayback&&!observed->rescueStruggle)return {MeleeAtDeath::LocalPair};
    if(delay->victimReleased)return NativeDeathReading(body,generation,{});
    if(delay->wait||delay->signedWait||(!delay->expired&&reserved()))return {MeleeAtDeath::LocalPair};
    return NativeDeathReading(body,generation,observed->victim);
}
struct PeerDeathDamage {
    float amount{};
    int before{-1};
    std::optional<int> after;
    bool CanConfirmDeath()const{
        // A legacy script-only request still relies on the subsequent native death check.
        return amount==0.f||(after&&*after<=0);
    }
};
struct DeathAttempt {
    bool held{}, issued{};
    DeathAction released{};
    PeerDeathDamage damage{};
    bool recheckBeforeDamage{};
};

// The roster has already received a positive peer death for this exact spawn.
// Re-read the two seats and the enemy action after reserving the native call.
// A new action or recycled actor must never inherit the previous cancellation.
template<class Read, class Cancel, class Die, class Current>
DeathAttempt SettlePeerDeath(const DeathAction& previous, Read read, Cancel cancel, Die die, Current current) {
    DeathAttempt result;
    const auto before=read();
    const auto canProceed=[&](const DeathReading& r) {
        result.held=r.state==MeleeAtDeath::LocalPair;
        return r.state==MeleeAtDeath::Free || r.state==MeleeAtDeath::HoldingGuest || NeedsRelease(r.state);
    };
    if(!canProceed(before)||!current(false))return result;
    const auto checked=read();
    if(!canProceed(checked)||checked!=before||!current(true))return result;
    if(NeedsRelease(checked.state) && checked.action!=previous){
        if(!cancel(checked.action))return result;
        result.released=checked.action;
    }
    const auto after=read();
    if(!canProceed(after)||after.action.body!=checked.action.body||after.action.generation!=checked.action.generation||
       ((NeedsRelease(after.state)||after.state==MeleeAtDeath::HoldingGuest)&&after!=checked)||
       (after.state==MeleeAtDeath::Free&&after.action.instance&&after.action!=checked.action)||!current(false)){
        result.recheckBeforeDamage=true;
        return result;
    }
    result.issued=die();
    return result;
}
}
