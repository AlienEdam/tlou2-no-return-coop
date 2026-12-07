#pragma once
#include "enemy_death_presentation.hpp"
#include "tw_player_locator.hpp"

namespace standalone::enemy_death::retail {
namespace mem=native_join::native;
constexpr std::array<std::uintptr_t,3> Classes{0x2b9e658,0x2b9c020,0x2badd30};
constexpr std::uintptr_t Predicate=0x3f24d0;
inline bool Verify(std::uintptr_t base){
    if(!pin_match::Matches(base,{"native death predicate",Predicate,22,0x4543f1283179a52cULL}))return false;
    return tw_player_locator::MatchImagePointers(base,[&](auto pointers){
        for(auto table:Classes){
            std::uintptr_t method{};if(!mem::Read(base+table+0xce0,method)||method!=pointers+Predicate)return false;
        }
        return true;
    });
}
inline std::optional<bool> Invoke(std::uintptr_t base,std::uintptr_t actor){
    using Dead=bool(__fastcall*)(std::uintptr_t);
    __try{return reinterpret_cast<Dead>(base+Predicate)(actor);}
    __except(NR_FREEZE_FILTER(58, EXCEPTION_EXECUTE_HANDLER)){return {};}
}
inline Life ReadBound(std::uintptr_t base,std::uintptr_t body,Id localId,std::uint32_t expectedGeneration){
    if(!base||!body||!localId||!expectedGeneration)return Life::Unknown;
    std::uintptr_t table{},component{};Id id{};std::uint32_t generation{};
    const auto current=[&]{
        return mem::Read(body,table)&&std::find(Classes.begin(),Classes.end(),table-base)!=Classes.end()&&
            mem::Read(body+0x94,generation)&&generation==expectedGeneration&&mem::Read(body+0xc0,id)&&id==localId;
    };
    if(!current()||!mem::Read(body+0x610,component)||!component)return Life::Unknown;
    const auto dead=Invoke(base,body);std::uintptr_t after{};
    if(!dead||!current()||!mem::Read(body+0x610,after)||component!=after)return Life::Unknown;
    return *dead?Life::Dead:Life::Alive;
}
inline Life Read(std::uintptr_t base,const Identity& who){
    return who?ReadBound(base,who.actor,who.guestId,who.generation):Life::Unknown;
}
}
