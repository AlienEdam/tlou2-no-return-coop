#pragma once
#include "guest_hit_owners.hpp"

namespace standalone::melee_arguments {
// The retail object-argument accessor reads the argument array, length and cursor.
// It performs its ordinary process lookup and entity fallback without opening a script frame.
struct Cursor {
    const std::uint64_t* values;
    std::int32_t length,position;
};
static_assert(offsetof(Cursor,position)==0xc);

template<class Lookup,class Bound>
bool MatchWith(std::uint64_t attackerId,std::uintptr_t attacker,std::uint32_t attackerGeneration,
               std::uint64_t defenderId,std::uintptr_t defender,std::uint32_t defenderGeneration,
               Lookup lookup,Bound bound) {
    if(!attackerId||!defenderId||attackerId==defenderId||!attacker||!defender||attacker==defender||
       !attackerGeneration||!defenderGeneration)return false;
    const std::array<std::uint64_t,2> ids{attackerId,defenderId};
    Cursor cursor{ids.data(),2,0};
    if(lookup(cursor)!=attacker||cursor.position!=1||lookup(cursor)!=defender||cursor.position!=2)return false;
    return bound(attacker,attackerId,attackerGeneration)&&bound(defender,defenderId,defenderGeneration);
}

inline bool Match(std::uintptr_t game,std::uint64_t attackerId,std::uintptr_t attacker,std::uint32_t attackerGeneration,
                  std::uint64_t defenderId,std::uintptr_t defender,std::uint32_t defenderGeneration) {
    constexpr std::uintptr_t accessor=0x402820;
    if(!game)return false;
    // This infrequent melee start boundary also validates the complete leaf layout and its two lookup paths.
    std::array<std::uint8_t,0x7c> code{};
    if(!native_join::native::ReadBytes(game+accessor,code.data(),code.size()))return false;
    std::uint64_t digest=0xcbf29ce484222325ULL;
    for(auto x:code){digest^=x;digest*=0x100000001b3ULL;}
    if(digest!=0x5262d0e24774c27bULL)return false;
    using ObjectArgument=std::uintptr_t(__fastcall*)(Cursor*,int,bool);
    const auto lookup=[&](Cursor& value){return reinterpret_cast<ObjectArgument>(game+accessor)(&value,1,true);};
    const auto bound=[](std::uintptr_t object,std::uint64_t id,std::uint32_t generation){
        const auto identity=guest_combat::Identify(object);
        return identity.id==id&&identity.handle.generation==generation&&identity.Matches(object);
    };
    return MatchWith(attackerId,attacker,attackerGeneration,defenderId,defender,defenderGeneration,lookup,bound);
}
}
