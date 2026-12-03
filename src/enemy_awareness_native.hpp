#pragma once
#include "guest_hit_owners.hpp"
#include "r15_awareness.hpp"
#include "enemy_animation.hpp"
#include "enemy_awareness.hpp"
#include "run-join/native-encounter-start/pins.hpp"

namespace standalone::enemy_awareness {
using Actor=guest_combat::Actor;
using Pin=encounter_start_pin::Target;
inline constexpr Pin FindRecord{"perception record for a player handle",0x6c8b70,29,0xab10c913f2b6b157ULL};
inline constexpr Pin MakeAwareAt{"npc-make-aware-of-at",0x6412d0,64,0x571bfaff87b1dc3dULL};
inline constexpr std::array RetailPins{FindRecord,MakeAwareAt,
    Pin{"perception target handle comparison",0x6c8cc0,228,0x1a8f7198c92a317bULL},
    Pin{"stock per-target awareness query",0x63ebd5,34,0x1983dd5c04f9cb94ULL},
    Pin{"located awareness script call",0x641438,88,0xd920d92b161a5176ULL}};
using Lookup=std::uintptr_t(__fastcall*)(std::uintptr_t,const native_join::native::Handle*);
struct Entry {std::uintptr_t record{};std::uint8_t level{Unknown};};

inline bool Locate(Lookup find,std::uintptr_t component,const native_join::native::Handle& player,std::uintptr_t& record){
    __try{record=find(component,&player);return true;}
    __except(NR_FREEZE_FILTER(56, r15_context::NativeException(GetExceptionCode()))){return false;}
}
inline bool LowerLevel(std::uintptr_t record,unsigned expected,unsigned desired){
    if(!record||(record&3)||expected>4||desired>4||Strength(expected)<=Strength(desired))return false;
    // The script tick just re-resolved this NPC's perception entry for this player's handle.
    // A simultaneous native change to the level wins.
    __try{
        auto* level=reinterpret_cast<volatile LONG*>(record+12);
        return InterlockedCompareExchange(level,static_cast<LONG>(desired),static_cast<LONG>(expected))==static_cast<LONG>(expected);
    }__except(NR_FREEZE_FILTER(57, r15_context::NativeException(GetExceptionCode()))){return false;}
}
template<class Game> struct NativeSight {
    Game& game;const nr_enemy::Binding& binding;const Actor& npc;const std::array<Actor,2>& seats;Lookup find;
    bool Current(const Actor& player)const{
        const auto body=native_join::native::Resolve(player.handle);
        std::uintptr_t component{};
        return find&&binding.perception&&npc.id==binding.id&&npc.handle.generation==binding.generation&&
            npc.Matches(binding.actor)&&player.id!=npc.id&&player.Matches(body)&&
            nr_enemy::Read(binding.actor+0x3038,component)&&component==binding.perception;
    }
    Entry Read(unsigned seat)const{
        const auto& player=seats[seat];if(!Current(player))return {};
        std::uintptr_t entry{};std::int32_t value{};
        if(!Locate(find,binding.perception,player.handle,entry)||
           (entry&&((entry&3)||!nr_enemy::Read(entry+12,value)||value<0||value>4))||!Current(player))return {};
        return {entry,static_cast<std::uint8_t>(value)};
    }
    bool Apply(unsigned seat,const Entry& before,std::uint8_t desired,bool raise)const{
        const auto& player=seats[seat];
        const auto fresh=Read(seat);
        if(before.level==Unknown||fresh.record!=before.record||fresh.level!=before.level||desired>4)return false;
        if(!raise)return LowerLevel(fresh.record,before.level,desired);
        if(desired<2||Strength(desired)<=Strength(before.level))return false;
        nr_enemy::pose::NativePose location{};
        const auto body=native_join::native::Resolve(player.handle);
        if(!Current(player))return false;
        if(enemy_animation::ReadRoot(body,location)){
            alignas(16) const std::array<float,4> point{location.position[0],location.position[1],location.position[2],1};
            const std::uint64_t args[]{npc.id,player.id,reinterpret_cast<std::uintptr_t>(point.data()),desired};
            if(!Current(player))return false;
            game.Call(MakeAwareAt,4,args);
        }else{
            const std::uint64_t args[]{npc.id,player.id,desired};
            if(!Current(player))return false;
            game.Call(r15_awareness::Pins[2],3,args);
        }
        return !game.Faulted();
    }
};
inline std::uint8_t TargetPlayer(bool host,std::uint64_t selected,const std::array<Actor,2>& seats){
    for(unsigned p=0;p<2;++p)if(selected&&selected==seats[LocalSeat(host,p)].id)return static_cast<std::uint8_t>(p);
    return Unknown;
}
template<class Native>
inline Sight ReadPlayers(const Native& native,bool host,std::uint8_t target,std::array<Entry,2>& originals){
    Sight sight;sight.target=target;
    for(unsigned p=0;p<2;++p){
        originals[p]=native.Read(LocalSeat(host,p));
        sight.player[p]=originals[p].level;
    }
    return sight;
}
struct MirrorResult {Sight before{},after{};Changes sent{};};
template<class Native,class Current>
inline MirrorResult Mirror(const Native& native,Reconcile& controller,Time origin,Time deadline,Time now,
                           const Sight& owner,std::uint8_t localTarget,Current current){
    std::array<Entry,2> entries{};MirrorResult result;
    result.before=ReadPlayers(native,false,localTarget,entries);result.after=result.before;
    if(!current()){controller={};return result;}
    const auto plan=controller.Plan(origin,deadline,now,owner,result.before);
    for(unsigned p=0;p<2;++p){
        const auto bit=1u<<p;
        if(!((plan.raises|plan.calms)&bit))continue;
        const auto seat=LocalSeat(false,p);const bool raise=(plan.raises&bit)!=0;
        if(!current())break;
        if(native.Apply(seat,entries[p],owner.player[p],raise)){
            const auto actual=native.Read(seat);
            result.after.player[p]=actual.level;
            if(raise)result.sent.raises|=bit;
            else if(actual.level==owner.player[p])result.sent.calms|=bit;
        }
    }
    return result;
}
}
