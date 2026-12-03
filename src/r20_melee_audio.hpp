#pragma once
#include "r15_audio_identity.hpp"
#include "r15_audio_wire.hpp"

namespace standalone::r20_melee_audio {
using Id=std::uint64_t;
using r15_audio::identity::Body;
using nr_contact_audio::Cue;

// Only these player attacks have an observed signed pairing and an identified unarmed family.
struct Cues {Id effort{},impact{},infectedImpact{};};
inline constexpr Cues PairedCues(Id move){
    using nr_contact_audio::Fist;
    switch(move){
    case Cue("fist-kick-face-kill-sync"):
        return {Cue("vox-eff-gen-fight-give-kick-lrg"),Cue("sfx-unarmed-hit-kick-head-skin"),Cue("sfx-unarmed-hit-kick-head-skin-inf")};
    case Cue("fist-grab-back-head-knee-kill-sync"):
        return {Cue("vox-eff-gen-fight-give-finisher"),Cue("sfx-unarmed-hit-knee-face-skin"),Cue("sfx-unarmed-hit-knee-face-skin-inf")};
    case Cue("fist-inf-face-grab-finisher-sync"):
    case Cue("fist-stun-throw-finisher-sync"):
        return {Cue("vox-eff-gen-fight-give-finisher"),Fist,Fist};
    case Cue("fist-inf-leg-kick-punch-sync"):
        return {Cue("vox-eff-gen-fight-give-combo-hvy-short"),Fist,Fist};
    case Cue("fist-inf-left-hammer-fist-sync"):
        return {Cue("vox-eff-gen-fight-give-hvy-short"),Fist,Fist};
    default:return {};
    }
}
struct PairedEffort {
    Id episode{},move{},began{},seen{};
    Body owner{},victim{};
    bool sent{};
    void Different(Id current){if(move!=current)seen=0;}
    void End(Id serial){if(serial==episode)seen=0;}
    bool Active(Id now)const{return seen&&now>=seen&&now-seen<350;}
    bool Observe(Id serial,Id action,Body player,Body enemy,Id now,bool alreadySent){
        if(!serial||!PairedCues(action).effort||!player||!enemy||player==enemy||!now||serial<episode)return false;
        if(serial==episode){
            if(seen&&now<seen)return false;
            if(!Active(now)||move!=action||owner!=player||victim!=enemy){seen=0;return false;}
            seen=now;return true;
        }
        episode=serial;move=action;began=seen=now;owner=player;victim=enemy;sent=alreadySent;return true;
    }
    Id Fallback(Id now)const{
        return Active(now)&&!sent&&now>=began&&now-began>=145?PairedCues(move).effort:0;
    }
};
enum class SoundState { Failed, Pending, Ready };
// A directly observed ready process proves completion on this call. Only a live, matching
// token can be revisited when the engine is still loading that sound.
constexpr SoundState Readiness(std::int64_t state,bool token){
    if(state==99)return SoundState::Ready;
    return state>=0&&token?SoundState::Pending:SoundState::Failed;
}
} // namespace standalone::r20_melee_audio
