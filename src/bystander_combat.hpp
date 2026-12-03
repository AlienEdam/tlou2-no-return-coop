#pragma once
#include "bystander_lease.hpp"
#include "enemy_death_native.hpp"
#include "bystander_clips.hpp"
#include "guest_hit_owners.hpp"
#include "r20_off_guard.hpp"
#include "tw_player_locator.hpp"

namespace standalone::bystander::combat {
using Actor=guest_combat::Actor;
using Pin=clips::Pin;
// The playable is not an NPC. These are the two retail implementations of
// character contact and hit reactions. Damage dispatch is upstream of both.
inline constexpr Pin Pins[]={
    {"runner reaction flag",0x6364cc,35,0x7d261f038a78ce3fULL},
    {"runner collider off",0x4fa560,8,0x8385b66941b5f63bULL},
    {"runner collider on",0x4fa5e0,8,0xe688aaead081f618ULL},
    {"copy contact body switch",0xdc00a0,103,0x49d6f471a8da930aULL},
    {"copy contact body request",0xdc0110,55,0x1ba273f886ed0910ULL},
    {"copy full body reaction predicate",0xcc1390,32,0x4baaa23cd69eb5deULL},
    {"copy full body disabled branch",0xcc14ce,17,0x7c0228c9853d7c57ULL},
    {"copy reaction candidate",0xcbb520,40,0xaf34c9e7414dec98ULL},
    {"copy reaction candidate disabled branch",0xcbb786,9,0x14e91dbf4b8a76c4ULL},
    {"copy partial reaction event",0xcbed90,32,0xb9f3041c64c9d39dULL},
    {"copy reaction event actor",0xcbeded,10,0xaed410f6d2465992ULL},
    {"copy partial reaction disabled branch",0xcbef9d,17,0xc12a08793f48b246ULL},
    {"runner standing body selection",0x50215e,44,0x337112e26433de89ULL},
    {"runner standing collider modes",0x480a22,93,0xae573671e025ca0aULL},
    {"character-is-down? virtual dispatch",0x2108859,31,0x6eb295e7206ad2ccULL},
    {"infected down state bit",0x3f24f0,10,0xb334cd08310be650ULL}
};
using Body=std::uintptr_t;
using ColliderFn=void(__fastcall*)(Body,bool);
using FullFn=bool(__fastcall*)(Body);
using CandidateFn=bool(__fastcall*)(Body,Body,Body);
using PartialFn=void(__fastcall*)(Body,Body);
inline ColliderFn stockCollider{};
inline FullFn stockFull{};
inline CandidateFn stockCandidate{};
inline PartialFn stockPartial{};
inline void __fastcall Collider(Body actor,bool enabled){
    const auto error=GetLastError();const bool disable=enabled&&CopyVictim(actor);
    SetLastError(error);stockCollider(actor,enabled&&!disable);
}
inline bool __fastcall Full(Body actor){
    const auto error=GetLastError();const bool disabled=Copy(actor);SetLastError(error);
    return !disabled&&stockFull(actor);
}
inline bool __fastcall Candidate(Body request,Body state,Body actor){
    const auto error=GetLastError();const bool disabled=Copy(actor);SetLastError(error);
    return !disabled&&stockCandidate(request,state,actor);
}
inline void __fastcall Partial(Body state,Body hit){
    const auto error=GetLastError();Body actor{};
    const bool disabled=leasedCopy.load()&&state&&mem::Read(state+0x118,actor)&&Copy(actor);
    SetLastError(error);if(!disabled)stockPartial(state,hit);
}
inline bool Prepare(Body base){
    for(const auto& pin:Pins)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    if(!tw_player_locator::MatchImagePointers(base,[&](auto pointers){
        std::uintptr_t method{};return mem::Read(base+0x2b9e658+0xce8,method)&&method==pointers+0x3f24f0;
    }))return false;
    const auto hook=[&](unsigned index,auto replacement,auto& stock){
        return MH_CreateHook(reinterpret_cast<void*>(base+Pins[index].rva),reinterpret_cast<void*>(replacement),
                             reinterpret_cast<void**>(&stock))==MH_OK;
    };
    return hook(3,&Collider,stockCollider)&&hook(5,&Full,stockFull)&&
           hook(7,&Candidate,stockCandidate)&&hook(9,&Partial,stockPartial);
}
inline bool Bound(const Actor& actor,Body body,bool copy,bool restoring=false){
    if(!body||body==mem::Player(0)||!actor.Matches(body))return false;
    if(!copy)return mem::Player(1)!=body&&r20_off_guard::Infected(body);
    Body vtable{};
    return mem::Read(body,vtable)&&vtable==mem::game+tw_player_locator::PlayerVtable&&
           (restoring||(mem::Seat(1)==actor.handle&&mem::Player(1)==body));
}
inline bool Read(const Actor& actor,Body body,bool copy,BodyFlags& flags,bool restoring=false){
    if(!Bound(actor,body,copy,restoring))return false;
    std::uint8_t collider{},reactions{};
    if(copy){
        if(!mem::Read(body+0x3ed5,collider))return false;
        flags={(collider&0x18)==0x18,true};return true;
    }
    if(!mem::Read(body+0x2aef,collider)||!mem::Read(body+0x2ae8,reactions))return false;
    flags=ReadRunnerFlags(collider,reactions);return true;
}
struct Result {const char* outcome{"unreadable or changed binding"};std::optional<BodyFlags> applied;};
inline const char* RunnerRestoreSkip(enemy_death::Life life,bool readable,std::uint8_t down){
    if(MayRestoreRunner(life==enemy_death::Life::Alive,readable,down))return nullptr;
    return life==enemy_death::Life::Dead?"dead runner":life!=enemy_death::Life::Alive?"life unreadable":
        !readable?"down state unreadable":"downed runner";
}
inline bool Apply(const Actor& actor,Body body,bool copy,BodyFlags wanted,bool restore,Result* result=nullptr){
    BodyFlags current{};
    if(!Read(actor,body,copy,current,restore))return false;
    if(copy){
        // Preserve stock's current requested state underneath the victim override.
        // The other contact shapes and the physical player's state never change.
        stockCollider(body,restore?current.collider:wanted.collider);
        if(result)result->applied=BodyFlags{restore?current.collider:wanted.collider,restore};
    }else{
        if(restore){
            const auto life=enemy_death::retail::ReadBound(mem::game,body,actor.id,actor.handle.generation);
            std::uint8_t down{};
            const bool readable=mem::Read(body+0x9dc,down);
            if(const auto* skip=RunnerRestoreSkip(life,readable,down)){
                if(result)result->outcome=skip;
                return false;
            }
            if(!Bound(actor,body,false,true))return false;
        }
        // The retail NPC exports implement these exact two bit operations. Use
        // only the owned bits so unrelated stock updates survive, even at cleanup.
        WriteRunnerFlags(*reinterpret_cast<std::uint8_t*>(body+0x2aef),*reinterpret_cast<std::uint8_t*>(body+0x2ae8),wanted);
        if(result)result->applied=wanted;
    }
    if(result)result->outcome="applied";
    return true;
}
template<class Note> bool MaintainRunner(const Actor& actor,Body body,unsigned victim,Note note){
    BodyFlags current{};
    if(!Read(actor,body,false,current))return false;
    const auto wanted=PresentationFlags(1,victim,current);
    if(current==wanted)return true;
    Result result;const bool ok=Apply(actor,body,false,wanted,false,&result);
    note(wanted,result);return ok;
}
}
