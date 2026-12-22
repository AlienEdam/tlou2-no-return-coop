#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include "lib/method6/enemy/third_person_shots.hpp"
#include "lib/method6/enemy/weapon_bank_routes.hpp"
#include "local_observation_time.hpp"
#include "melee_audio.hpp"

namespace standalone::player_shot_sound {
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
using State=r20_melee_audio::SoundState;
using Point=std::array<float,3>;

inline bool Named(Id cue){return cue&&(nr_feedback::Discharge(cue)||nr_feedback::WeaponRoute(cue));}
inline bool ListenerCue(Id cue){
    if(nr_feedback::ThirdPersonShot(cue)!=cue)return true;
    const auto* route=nr_feedback::WeaponRoute(cue);
    return route&&route->spatial[0]&&std::find(std::begin(route->spatial),std::end(route->spatial),cue)==std::end(route->spatial);
}
// A guessed NPC name is not a bank. When the weapon has only a defined
// player cue, use the same positioned emitter as the independent sound.
inline bool WorldOnly(Id source){
    const auto* route=nr_feedback::WeaponRoute(source);
    const auto legacy=nr_feedback::ThirdPersonShot(source);
    return route&&!route->spatial[0]&&legacy!=source&&nr_feedback::DefinedWeaponSound(source)&&
        !nr_feedback::DefinedWeaponSound(legacy);
}
inline Id ReplicaCue(Id source,bool numbered=true){
    const auto legacy=nr_feedback::ThirdPersonShot(source);
    const auto* route=nr_feedback::WeaponRoute(source);
    if(!route||!route->spatial[0])return numbered&&WorldOnly(source)?source:legacy;
    // Keep an authored spatial mix. Some older name-based mappings point to a cue
    // outside this weapon's settings, even though its player cue resolved.
    for(const auto spatial:route->spatial){
        if(spatial==source)return source;
        if(spatial==legacy)return legacy;
    }
    return route->spatial[0];
}
inline bool DischargeSite(Ptr caller){return caller==0x118457b||caller==0x118487e;}
inline bool KeepConstructor(Ptr caller,Id cue){return cue&&(caller==0x1184570||caller==0x1184873||Named(cue));}
inline constexpr Id MuzzleMs=28,SourceLife=350;
inline Id Gap(Id a,Id b){return a>=b?a-b:b-a;}
inline bool SourceExpired(Id at,Id now){return !at||LocalObservationAge(now,at)>SourceLife;}

struct Banks {
    std::array<Id,8> cue{};
    unsigned count{};
    Id fallback{};
    void Add(Id value){
        if(value&&count<cue.size()&&std::find(cue.begin(),cue.begin()+count,value)==cue.begin()+count)cue[count++]=value;
    }
    bool Has(Id value)const{return std::find(cue.begin(),cue.begin()+count,value)!=cue.begin()+count;}
    bool UsedFallback(unsigned nextBank)const{return fallback&&nextBank>count*2;}
    unsigned Size()const{return count*2+(fallback?2u:0u);}
};
inline Banks For(Id source,bool numbered=true){
    Banks banks;
    if(const auto* route=nr_feedback::WeaponRoute(source))for(const auto spatial:route->spatial)banks.Add(spatial);
    const auto legacy=nr_feedback::ThirdPersonShot(source);
    if(numbered&&WorldOnly(source))banks.Add(source);
    banks.Add(legacy);
    banks.Add(source);
    auto spare=nr_feedback::SparePistolCue(source);
    if(spare&&spare==legacy)spare=legacy==0x3190f7dadbaf65e1ULL?0xa8f796d8b52e8e9aULL:0xf6fc7dd1f86096b5ULL;
    if(spare&&!banks.Has(spare))banks.fallback=spare;
    return banks;
}
inline bool SameCue(Id a,Id b,bool numbered=true){
    if(a==b)return true;
    const auto left=For(a,numbered),right=For(b,numbered);
    return left.Has(b)||right.Has(a)||(left.count&&right.count&&left.cue[0]==right.cue[0]);
}

struct Owner {Ptr actor{},gun{};};
template<class Holder>
Owner Shooter(Ptr bound,Ptr owner,Ptr local,Ptr remote,Holder holder){
    if(!local||!remote||local==remote)return {};
    const auto seat=[&](Ptr p){return p&&(p==local||p==remote);};
    const auto identify=[&](Ptr p){return !p||seat(p)?p:holder(p);};
    const auto a=identify(bound),b=identify(owner);
    if(a&&b&&a!=b)return {};
    const auto actor=a?a:b;
    if(!seat(actor))return {};
    return {actor,bound&&a==actor&&bound!=actor?bound:owner&&b==actor&&owner!=actor?owner:0};
}

// The constructor and another stock SFX route can report the same shot.
// A matched pair is consumed once, preserving distinct automatic/burst shots.
template<class Samples,class Shot>
bool MergeSources(Samples& queue,const Shot& source){
    Shot* match{};Id best=9;
    for(auto& pending:queue){
        if(!pending.at||pending.shooter!=source.shooter||!pending.context.Same(source.context)||
           pending.context.binding!=source.context.binding)continue;
        if(source.event.objectId&&pending.event.objectId){
            if(source.event.objectId!=pending.event.objectId)continue;
            if(source.event.nativeDischarge&&!pending.event.nativeDischarge)pending=source;
            pending.pairedSource=true;return true;
        }
        if(pending.pairedSource||pending.event.nativeDischarge==source.event.nativeDischarge)continue;
        const auto gap=Gap(source.at,pending.at);
        if(gap<best&&SameCue(source.event.cue,pending.event.cue,false)){match=&pending;best=gap;}
    }
    if(!match)return false;
    if(source.event.nativeDischarge){
        const auto id=match->event.objectId;
        *match=source;
        if(!source.event.objectId)match->event.objectId=id;
    }
    match->pairedSource=true;return true;
}

template<class Shot,class Points>
void MatchMuzzle(Shot& sound,const Points& points){
    Id best=MuzzleMs+1;
    for(const auto& muzzle:points){
        if(!muzzle.at||muzzle.shooter!=sound.shooter||!muzzle.context.Same(sound.context)||
           muzzle.context.binding!=sound.context.binding)continue;
        const auto gap=Gap(muzzle.at,sound.at);
        if(gap<best){sound.event.start=muzzle.point;sound.event.origin=2;best=gap;}
    }
}

// A bank can return a process before the sound loads. Poll that same live
// generation on later ticks; advancing early would create a second sound.
template<class Attempt,class Check,class Issue>
bool Advance(const Banks& banks,Attempt& attempt,Check check,Issue issue,bool numbered=true){
    if(attempt.entry){
        const auto state=check(attempt.entry,attempt.generation);
        if(state==State::Pending)return false;
        attempt.entry=0;attempt.generation=0;
        if(state==State::Ready)return true;
        // Losing an accepted process does not prove the sound never started.
        if(numbered){attempt.bank=banks.Size();return false;}
    }
    if(!banks.count)return false;
    const auto exact=banks.count*2,total=banks.Size();
    while(attempt.bank<total){
        const auto index=attempt.bank++;
        const auto cue=index<exact?banks.cue[index%banks.count]:banks.fallback;
        const bool onActor=index<exact?index>=banks.count:index==exact+1;
        const auto state=issue(cue,onActor,attempt.entry,attempt.generation);
        if(state==State::Ready)return true;
        if(state==State::Pending){
            if(numbered&&!attempt.entry)attempt.bank=total; // Uncertain result without a pollable handle.
            return false;
        }
        attempt.entry=0;attempt.generation=0;
    }
    return false;
}
}
